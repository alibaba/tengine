#!/usr/bin/env python3
"""
End-to-end HTTP/3 graceful reload regression suite using aioquic.

Regression for GitHub issue #2158:
  - In-flight rate-limited HTTP/3 downloads must complete across `tengine -t`
    followed by `tengine -s reload` across all three worker/listener topologies:
      1) 2 workers, `listen ... xquic reuseport`
      2) 2 workers, `listen ... xquic` (without reuseport)
      3) 1 worker,  `listen ... xquic`
  - `tengine -t` while an instance is running must preserve the reload intercom
    socket inode under /dev/shm/tengine_reload/xquic_reload#0.
  - `worker_shutdown_timeout` must tear down active HTTP/3 connections so old
    workers do not hang indefinitely after reload.
"""

import argparse
import asyncio
import os
from pathlib import Path
import re
import signal
import socket
import ssl
import subprocess
import tempfile
import time

from aioquic.asyncio import QuicConnectionProtocol, connect
from aioquic.h3.connection import H3_ALPN, H3Connection
from aioquic.h3.events import DataReceived, HeadersReceived
from aioquic.quic.configuration import QuicConfiguration
from aioquic.quic.events import ConnectionTerminated


DEFAULT_LUA_PACKAGE_PATH = (
    "/usr/share/tengine/lualib/?.lua;/usr/share/tengine/lualib/?/init.lua;;"
)
PAYLOAD_SIZE = 1500000
LIMIT_RATE = "300k"


class DownloadClient(QuicConnectionProtocol):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.h3 = H3Connection(self._quic)
        self.status = None
        self.worker_pid = None
        self.received = 0
        self.started = asyncio.Event()
        self.done = asyncio.get_running_loop().create_future()

    def start_request(self, path):
        stream_id = self._quic.get_next_available_stream_id()
        self.h3.send_headers(
            stream_id,
            [
                (b":method", b"GET"),
                (b":scheme", b"https"),
                (b":authority", b"example.com"),
                (b":path", path.encode()),
            ],
            end_stream=True,
        )
        self.transmit()

    def quic_event_received(self, event):
        if isinstance(event, ConnectionTerminated) and not self.done.done():
            self.done.set_result(
                ("terminated: " + (event.reason_phrase or str(event.error_code)),
                 self.status, self.worker_pid, self.received)
            )
        for item in self.h3.handle_event(event):
            if isinstance(item, HeadersReceived):
                hdrs = dict(item.headers)
                self.status = hdrs.get(b":status", b"").decode("ascii", "replace")
                if b"x-worker" in hdrs:
                    self.worker_pid = hdrs[b"x-worker"].decode("ascii", "replace")
            elif isinstance(item, DataReceived):
                self.received += len(item.data)
                if self.received > 0:
                    self.started.set()
                if item.stream_ended and not self.done.done():
                    self.done.set_result(
                        ("ok", self.status, self.worker_pid, self.received)
                    )


def choose_port():
    for _ in range(100):
        with socket.socket() as tcp, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
            tcp.bind(("127.0.0.1", 0))
            port = tcp.getsockname()[1]
            try:
                udp.bind(("127.0.0.1", port))
                return port
            except OSError:
                pass
    raise RuntimeError("no free TCP/UDP port pair")


def get_child_pids(master_pid):
    out = subprocess.check_output(
        ["ps", "-o", "pid=,ppid=", "-ax"], text=True, timeout=10
    )
    children = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 2 and parts[0].isdigit() and parts[1].isdigit():
            if int(parts[1]) == master_pid:
                children.add(parts[0])
    return children


def prepare_instance(directory, port, workers, reuseport, shutdown_timeout,
                     with_lua, lua_package_path, limit_rate=LIMIT_RATE):
    directory.chmod(0o755)
    for subdir in (
        "logs",
        "html",
        "client_body_temp",
        "proxy_temp",
        "fastcgi_temp",
        "uwsgi_temp",
        "scgi_temp",
    ):
        (directory / subdir).mkdir()
        (directory / subdir).chmod(0o777)

    (directory / "html/big").write_bytes(os.urandom(PAYLOAD_SIZE))

    subprocess.run(
        [
            "openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes",
            "-days", "1", "-subj", "/CN=example.com",
            "-keyout", str(directory / "key.pem"),
            "-out", str(directory / "cert.pem"),
        ],
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        timeout=30,
    )
    (directory / "key.pem").chmod(0o644)

    lua_config = ""
    if with_lua:
        escaped = lua_package_path.replace("\\", "\\\\").replace('"', '\\"')
        lua_config = f'lua_package_path "{escaped}";'

    rp = " reuseport" if reuseport else ""
    (directory / "nginx.conf").write_text(f"""
daemon off;
master_process on;
worker_processes {workers};
worker_shutdown_timeout {shutdown_timeout};
pid {directory}/nginx.pid;
error_log {directory}/logs/error.log notice;
events {{ worker_connections 512; }}
xquic_log {directory}/logs/xquic.log error;
http {{
    access_log off;
    client_body_temp_path {directory}/client_body_temp;
    proxy_temp_path {directory}/proxy_temp;
    fastcgi_temp_path {directory}/fastcgi_temp;
    uwsgi_temp_path {directory}/uwsgi_temp;
    scgi_temp_path {directory}/scgi_temp;
    {lua_config}
    xquic_ssl_certificate     {directory}/cert.pem;
    xquic_ssl_certificate_key {directory}/key.pem;
    server {{
        listen 127.0.0.1:{port} ssl{rp};
        listen 127.0.0.1:{port} xquic{rp};
        server_name example.com;
        ssl_certificate     {directory}/cert.pem;
        ssl_certificate_key {directory}/key.pem;
        root {directory}/html;
        add_header X-Worker $pid always;
        location = /ping {{ return 200 "OK\\n"; }}
        location = /big  {{ limit_rate {limit_rate}; }}
    }}
}}
""")


def print_logs(directory):
    for name in ("console.log", "logs/error.log", "logs/xquic.log"):
        path = directory / name
        if path.exists():
            print(f"--- {name} ---\n{path.read_text(errors='replace')[-20000:]}", flush=True)


async def single_h3_get(port, path, idle_timeout=20.0):
    conf = QuicConfiguration(
        is_client=True,
        alpn_protocols=H3_ALPN,
        server_name="example.com",
        verify_mode=ssl.CERT_NONE,
        idle_timeout=idle_timeout,
    )
    async with connect(
        "127.0.0.1", port, configuration=conf, create_protocol=DownloadClient
    ) as client:
        client.start_request(path)
        return await asyncio.wait_for(client.done, timeout=idle_timeout + 5)


async def wait_ready(port, alive):
    deadline = time.monotonic() + 20
    while True:
        try:
            res = await asyncio.wait_for(single_h3_get(port, "/ping", idle_timeout=5.0), timeout=6.0)
            if res[0] == "ok" and res[1] == "200":
                return
        except Exception:
            if not alive():
                raise RuntimeError("tengine exited before HTTP/3 readiness")
            if time.monotonic() >= deadline:
                raise
            await asyncio.sleep(0.2)


async def run_download_reload_scenario(binary, directory, port, base_cmd,
                                       concurrency, alive):
    await wait_ready(port, alive)

    master_pid = int((directory / "nginx.pid").read_text().strip())
    old_workers = get_child_pids(master_pid)
    if not old_workers:
        raise AssertionError("could not observe initial worker PIDs")

    reload_sock0 = Path("/dev/shm/tengine_reload/xquic_reload#0")
    ino_before = reload_sock0.stat().st_ino if reload_sock0.exists() else None

    started_events = []

    async def download_one():
        conf = QuicConfiguration(
            is_client=True,
            alpn_protocols=H3_ALPN,
            server_name="example.com",
            verify_mode=ssl.CERT_NONE,
            idle_timeout=20.0,
        )
        async with connect(
            "127.0.0.1", port, configuration=conf, create_protocol=DownloadClient
        ) as client:
            started_events.append(client.started)
            client.start_request("/big")
            return await asyncio.wait_for(client.done, timeout=30.0)

    tasks = [asyncio.create_task(download_one()) for _ in range(concurrency)]

    # Wait until every client has established QUIC and received initial body bytes.
    deadline = time.monotonic() + 10.0
    while len(started_events) < concurrency or not all(ev.is_set() for ev in started_events):
        if time.monotonic() >= deadline:
            raise AssertionError("timed out waiting for in-flight HTTP/3 downloads to start")
        await asyncio.sleep(0.1)

    # Run `tengine -t` right before reload (mirrors real operations).
    test_res = subprocess.run(
        base_cmd + ["-t"],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=20,
    )
    if test_res.returncode != 0:
        raise AssertionError(f"tengine -t failed while running:\n{test_res.stdout}")

    if ino_before is not None:
        ino_after = reload_sock0.stat().st_ino if reload_sock0.exists() else None
        if ino_after != ino_before:
            raise AssertionError(
                f"tengine -t replaced {reload_sock0}: inode {ino_before} -> {ino_after}"
            )

    # Trigger graceful reload via `tengine -s reload`.
    reload_res = subprocess.run(
        base_cmd + ["-s", "reload"],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=20,
    )
    if reload_res.returncode != 0:
        raise AssertionError(f"tengine -s reload failed:\n{reload_res.stdout}")

    results = await asyncio.gather(*tasks)
    for idx, (status_str, http_status, worker_pid, nbytes) in enumerate(results):
        if status_str != "ok" or http_status != "200" or nbytes != PAYLOAD_SIZE:
            raise AssertionError(
                f"download #{idx} failed across reload: "
                f"result={status_str}, status={http_status}, bytes={nbytes}/{PAYLOAD_SIZE}"
            )
        if worker_pid not in old_workers:
            raise AssertionError(
                f"download #{idx} worker_pid={worker_pid} not in old_workers={old_workers}"
            )

    # Post-reload fresh HTTP/3 requests must succeed on new workers.
    saw_new_worker = False
    for _ in range(20):
        res = await single_h3_get(port, "/ping", idle_timeout=5.0)
        if res[0] != "ok" or res[1] != "200":
            raise AssertionError(f"post-reload /ping failed: {res}")
        if res[2] and res[2] not in old_workers:
            saw_new_worker = True
            break
        await asyncio.sleep(0.2)
    if not saw_new_worker:
        raise AssertionError("fresh HTTP/3 requests did not reach a new worker after reload")


async def run_shutdown_timeout_scenario(directory, port, base_cmd, alive):
    await wait_ready(port, alive)

    master_pid = int((directory / "nginx.pid").read_text().strip())
    old_workers = get_child_pids(master_pid)
    if not old_workers:
        raise AssertionError("could not observe initial worker PIDs for timeout test")

    started = asyncio.Event()

    async def slow_download():
        conf = QuicConfiguration(
            is_client=True,
            alpn_protocols=H3_ALPN,
            server_name="example.com",
            verify_mode=ssl.CERT_NONE,
            idle_timeout=30.0,
        )
        async with connect(
            "127.0.0.1", port, configuration=conf, create_protocol=DownloadClient
        ) as client:
            client.start_request("/big")
            await asyncio.wait_for(client.started.wait(), timeout=10.0)
            started.set()
            return await asyncio.wait_for(client.done, timeout=15.0)

    task = asyncio.create_task(slow_download())
    await asyncio.wait_for(started.wait(), timeout=10.0)

    reload_res = subprocess.run(
        base_cmd + ["-s", "reload"],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        timeout=20,
    )
    if reload_res.returncode != 0:
        raise AssertionError(f"reload failed in shutdown_timeout test:\n{reload_res.stdout}")

    # With worker_shutdown_timeout=2s, old worker must close the active QUIC
    # connection and exit promptly instead of hanging until idle_timeout=30s.
    res = await task
    if res[0] == "ok" and res[3] == PAYLOAD_SIZE:
        raise AssertionError("expected slow download to be closed by worker_shutdown_timeout")

    deadline = time.monotonic() + 8.0
    while time.monotonic() < deadline:
        live = get_child_pids(master_pid)
        if not (old_workers & live):
            return
        await asyncio.sleep(0.2)
    raise AssertionError(
        f"old workers {old_workers & get_child_pids(master_pid)} failed to exit "
        "within worker_shutdown_timeout"
    )


def run_case(label, binary, with_lua, lua_package_path, workers, reuseport,
             shutdown_timeout, mode, concurrency=6):
    with tempfile.TemporaryDirectory(prefix="tengine-h3-reload-") as tmp:
        directory = Path(tmp)
        port = choose_port()
        limit_rate = "10k" if mode == "shutdown_timeout" else LIMIT_RATE
        prepare_instance(
            directory, port, workers, reuseport, shutdown_timeout,
            with_lua, lua_package_path, limit_rate=limit_rate,
        )
        base_cmd = [
            str(Path(binary).resolve()),
            "-p", str(directory) + "/",
            "-c", str(directory / "nginx.conf"),
        ]
        with (directory / "console.log").open("w") as console:
            proc = subprocess.Popen(
                base_cmd,
                stdout=console,
                stderr=subprocess.STDOUT,
                start_new_session=True,
            )
            try:
                if mode == "reload":
                    asyncio.run(
                        run_download_reload_scenario(
                            binary, directory, port, base_cmd, concurrency,
                            lambda: proc.poll() is None,
                        )
                    )
                else:
                    asyncio.run(
                        run_shutdown_timeout_scenario(
                            directory, port, base_cmd, lambda: proc.poll() is None
                        )
                    )
                errors = (directory / "logs/error.log").read_text(errors="replace")
                if re.search(r"\[emerg\]|open socket #\d+ left in connection", errors):
                    raise AssertionError(f"fatal error or socket leak in error.log:\n{errors}")
                print(f"PASS: {label}", flush=True)
            except BaseException:
                print(f"FAIL: {label}", flush=True)
                print_logs(directory)
                raise
            finally:
                try:
                    os.killpg(proc.pid, signal.SIGTERM)
                except ProcessLookupError:
                    pass
                try:
                    proc.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    try:
                        os.killpg(proc.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                    proc.wait(timeout=3)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", required=True)
    parser.add_argument("--lua-package-path", default=DEFAULT_LUA_PACKAGE_PATH)
    parser.add_argument("--concurrency", type=int, default=6)
    args = parser.parse_args()

    banner = subprocess.check_output(
        [str(Path(args.binary).resolve()), "-V"],
        stderr=subprocess.STDOUT,
        text=True,
        timeout=20,
    )
    if "ngx_http_xquic_module" not in banner:
        raise RuntimeError("HTTP/3 reload test requires ngx_http_xquic_module; refusing to skip")
    with_lua = "ngx_http_lua_module" in banner

    cases = [
        ("2 workers + xquic reuseport",     2, True,  "30s", "reload"),
        ("2 workers + xquic non-reuseport", 2, False, "30s", "reload"),
        ("1 worker  + xquic",               1, False, "30s", "reload"),
        ("worker_shutdown_timeout closes active H3", 2, True, "2s", "shutdown_timeout"),
    ]
    for label, workers, reuseport, timeout_str, mode in cases:
        run_case(
            label, args.binary, with_lua, args.lua_package_path,
            workers, reuseport, timeout_str, mode, concurrency=args.concurrency,
        )


if __name__ == "__main__":
    main()
