#!/usr/bin/env python3

# Regression for incompatible CRYPTO_RWLOCK objects crossing the Tengine and
# libxquic.so TLS copies. Each request uses a fresh connection without resumption.
# The independent aioquic client must not share the server's Tongsuo libraries.
# Run with --binary for source/package builds, or --image for release images.

import argparse
import asyncio
from pathlib import Path
import os
import re
import signal
import socket
import ssl
import subprocess
import tempfile
import time
import uuid

from aioquic.asyncio import QuicConnectionProtocol, connect
from aioquic.h3.connection import H3_ALPN, H3Connection
from aioquic.h3.events import DataReceived, HeadersReceived


# Custom test configurations do not inherit the package's tengine.conf.
DEFAULT_LUA_PACKAGE_PATH = (
    "/usr/share/tengine/lualib/?.lua;/usr/share/tengine/lualib/?/init.lua;;"
)


class HTTP3Client(QuicConnectionProtocol):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self.http = H3Connection(self._quic)
        self.response = None
        self.headers = []
        self.body = bytearray()
        self.stream_id = None

    async def get(self, name):
        self.response = asyncio.get_running_loop().create_future()
        self.stream_id = self._quic.get_next_available_stream_id()
        self.http.send_headers(self.stream_id, [
            (b":method", b"GET"), (b":scheme", b"https"),
            (b":authority", name.encode()), (b":path", b"/"),
        ], end_stream=True)
        self.transmit()
        return await self.response

    def quic_event_received(self, event):
        for item in self.http.handle_event(event):
            if not isinstance(item, (HeadersReceived, DataReceived)):
                continue
            if item.stream_id != self.stream_id:
                continue
            if isinstance(item, HeadersReceived):
                self.headers.extend(item.headers)
            else:
                self.body.extend(item.data)
            if item.stream_ended and self.response and not self.response.done():
                self.response.set_result((dict(self.headers), bytes(self.body)))


def choose_port():
    # TCP and UDP listeners must share a number, just like listen 443 ssl/xquic.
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


def prepare_server(directory, prefix, port, workers, with_lua=True,
                   lua_package_path=DEFAULT_LUA_PACKAGE_PATH):
    # ngx_lua requires resty.core even when no Lua handler is configured.
    # lua_load_resty_core off has been a no-op since ngx_lua 0.10.16.
    lua_config = ""
    if with_lua:
        escaped_path = lua_package_path.replace("\\", "\\\\").replace('"', '\\"')
        lua_config = f'lua_package_path "{escaped_path}";'
    directory.chmod(0o755)
    for subdir in ("logs", "client_body_temp", "proxy_temp", "fastcgi_temp", "uwsgi_temp", "scgi_temp"):
        (directory / subdir).mkdir()
        (directory / subdir).chmod(0o777)
    servers = []
    for name, options in (("rsa.test", ["-newkey", "rsa:2048"]),
                          ("ec.test", ["-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256"])):
        subprocess.run(["openssl", "req", "-x509", "-nodes", "-days", "1", *options,
                        "-subj", f"/CN={name}", "-addext", f"subjectAltName=DNS:{name}",
                        "-keyout", str(directory / f"{name}.key"),
                        "-out", str(directory / f"{name}.crt")], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=30)
        # xquic reads its default key after the worker privilege drop.
        (directory / f"{name}.key").chmod(0o644)
        servers.append(f'''
    server {{
        listen 127.0.0.1:{port} ssl{' reuseport' if not servers else ''};
        listen 127.0.0.1:{port} xquic{' reuseport' if not servers else ''};
        server_name {name};
        ssl_certificate {prefix}/{name}.crt;
        ssl_certificate_key {prefix}/{name}.key;
        ssl_session_cache off;
        ssl_session_tickets off;
        add_header X-Worker $pid always;
        add_header X-Cert $server_name always;
        location / {{ return 200 "TLS OK\\n"; }}
    }}''')
    (directory / "nginx.conf").write_text(f'''
daemon off;
master_process on;
worker_processes {workers};
pid {prefix}/nginx.pid;
error_log {prefix}/logs/error.log notice;
events {{ worker_connections 1024; }}
xquic_log {prefix}/logs/xquic.log error;
http {{
    access_log {prefix}/logs/access.log;
    client_body_temp_path {prefix}/client_body_temp;
    proxy_temp_path {prefix}/proxy_temp;
    fastcgi_temp_path {prefix}/fastcgi_temp;
    uwsgi_temp_path {prefix}/uwsgi_temp;
    scgi_temp_path {prefix}/scgi_temp;
    {lua_config}
    xquic_ssl_certificate {prefix}/rsa.test.crt;
    xquic_ssl_certificate_key {prefix}/rsa.test.key;
    {''.join(servers)}
}}
''')


async def https_request(port, name, cafile=None):
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    if cafile:
        context.load_verify_locations(cafile=cafile)
    else:
        context.check_hostname = False
        context.verify_mode = ssl.CERT_NONE
    reader, writer = await asyncio.open_connection("127.0.0.1", port, ssl=context,
                                                   server_hostname=name)
    try:
        writer.write(f"GET / HTTP/1.1\r\nHost: {name}\r\nConnection: close\r\n\r\n".encode())
        await writer.drain()
        response = await reader.read()
        if not response.startswith(b"HTTP/1.1 200 ") or not response.endswith(b"TLS OK\n"):
            raise AssertionError(f"invalid HTTPS response: {response!r}")
        match = re.search(rb"(?im)^X-Worker: (\d+)\r?$", response)
        if not match:
            raise AssertionError("HTTPS response has no worker PID")
        if not re.search(rb"(?im)^X-Cert: " + re.escape(name.encode()) + rb"\r?$", response):
            raise AssertionError("HTTPS SNI selected the wrong server")
        return match[1].decode()
    finally:
        writer.close()
        await writer.wait_closed()


async def http3_request(port, name, cafile=None):
    from aioquic.quic.configuration import QuicConfiguration
    config = QuicConfiguration(is_client=True, alpn_protocols=H3_ALPN,
                               server_name=name,
                               verify_mode=ssl.CERT_REQUIRED if cafile else ssl.CERT_NONE)
    if cafile:
        config.load_verify_locations(cafile=str(cafile))
    async with connect("127.0.0.1", port, configuration=config,
                       create_protocol=HTTP3Client) as client:
        headers, body = await client.get(name)
        if headers.get(b":status") != b"200" or body != b"TLS OK\n":
            raise AssertionError(f"invalid HTTP/3 response: {headers!r}, {body!r}")
        if b"x-worker" not in headers:
            raise AssertionError("HTTP/3 response has no worker PID")
        if headers.get(b"x-cert") != name.encode():
            raise AssertionError("HTTP/3 SNI selected the wrong server")
        return headers[b"x-worker"].decode()


async def exercise(port, rounds, workers, timeout, startup_alive, certificates=None):
    def cafile(name):
        return certificates / f"{name}.crt" if certificates else None

    # Only startup is retried. A failed handshake after readiness is a failure,
    # not a success hidden by retries or a fallback to HTTP/1.1.
    deadline = time.monotonic() + 20
    while True:
        try:
            await asyncio.wait_for(https_request(port, "rsa.test", cafile("rsa.test")), timeout)
            break
        except (OSError, asyncio.TimeoutError):
            if not startup_alive():
                raise RuntimeError("nginx exited before HTTPS readiness")
            if time.monotonic() >= deadline:
                raise
            await asyncio.sleep(0.1)
    h3_pids, tls_pids = set(), set()
    for iteration in range(rounds):
        for name in ("rsa.test", "ec.test"):
            try:
                h3_pids.add(await asyncio.wait_for(http3_request(port, name, cafile(name)), timeout))
                # Check TCP TLS immediately after each QUIC handshake.
                tls_pids.add(await asyncio.wait_for(https_request(port, name, cafile(name)), timeout))
            except Exception as error:
                raise AssertionError(f"round {iteration + 1}, SNI {name}: {type(error).__name__}: {error}") from error
        if (iteration + 1) % 8 == 0:
            print(f"ok: {2 * (iteration + 1)} fresh HTTP/3 and HTTPS connections", flush=True)
    # Random client ports spread reuseport traffic across the four workers.
    # A crash/restart also changes a PID and must not look like recovery.
    if len(h3_pids) != workers or tls_pids != h3_pids:
        raise AssertionError(f"worker coverage changed/incomplete: H3={h3_pids}, HTTPS={tls_pids}")
    print(f"PASS: {2 * rounds} HTTP/3 + {2 * rounds} HTTPS connections, "
          f"RSA/EC SNI, all {workers} workers responsive", flush=True)


def print_server_logs(directory):
    for filename in ("console.log", "logs/error.log", "logs/xquic.log"):
        path = directory / filename
        if path.exists():
            print(f"--- {filename} ---\n{path.read_text(errors='replace')[-20000:]}", flush=True)


def check_server(command, directory, console):
    # Check syntax first; ngx_lua skips VM initialization under -t, so runtime
    # dependency loading is still checked by the actual server startup below.
    try:
        subprocess.run(command + ["-t"], stdout=console, stderr=subprocess.STDOUT,
                       check=True, timeout=20)
    except (subprocess.CalledProcessError, subprocess.TimeoutExpired) as error:
        print_server_logs(directory)
        raise RuntimeError("nginx configuration check failed before TLS handshakes") from error


def main():
    parser = argparse.ArgumentParser()
    target = parser.add_mutually_exclusive_group(required=True)
    target.add_argument("--binary")
    target.add_argument("--image")
    parser.add_argument("--lua-package-path", default=DEFAULT_LUA_PACKAGE_PATH,
                        help="Lua module search path inside the server environment; "
                             "override for uninstalled source builds")
    parser.add_argument("--rounds", type=int, default=32)
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("--timeout", type=float, default=5)
    args = parser.parse_args()
    if args.rounds < 1 or args.workers < 1 or args.timeout <= 0:
        parser.error("rounds, workers and timeout must be positive")
    banner_command = [str(Path(args.binary).resolve()), "-V"] if args.binary else [
        "docker", "run", "--rm", "--entrypoint", "/usr/sbin/tengine", args.image, "-V"]
    banner = subprocess.check_output(banner_command, stderr=subprocess.STDOUT,
                                     text=True, timeout=20)
    if "ngx_http_xquic_module" not in banner:
        raise RuntimeError("HTTP/3 regression requires ngx_http_xquic_module; refusing to skip")
    container = f"tengine-h3-regression-{uuid.uuid4().hex[:12]}"
    with tempfile.TemporaryDirectory(prefix="tengine-h3-") as temporary:
        directory = Path(temporary)
        prefix = "/regression" if args.image else str(directory)
        port = choose_port()
        prepare_server(directory, prefix, port, args.workers,
                       with_lua="ngx_http_lua_module" in banner,
                       lua_package_path=args.lua_package_path)
        command = [str(Path(args.binary).resolve())] if args.binary else [
            "docker", "run", "--rm", "--name", container, "--network", "host",
            "-v", f"{directory}:/regression", "--entrypoint", "/usr/sbin/tengine", args.image]
        command += ["-p", prefix + "/", "-c", prefix + "/nginx.conf", "-e", "stderr"]
        with (directory / "console.log").open("w") as console:
            check_server(command, directory, console)
            process = subprocess.Popen(command, stdout=console, stderr=subprocess.STDOUT,
                                       start_new_session=True)
            try:
                asyncio.run(exercise(port, args.rounds, args.workers, args.timeout,
                                     lambda: process.poll() is None, certificates=directory))
                errors = (directory / "logs/error.log").read_text(errors="replace")
                if re.search(r"\[emerg\]|worker process \d+ exited", errors):
                    raise AssertionError("worker exited or fatal error during handshakes")
            except BaseException:
                print_server_logs(directory)
                raise
            finally:
                # Graceful shutdown cannot finish when a worker is stuck in futex.
                # Bound teardown and kill only this test's own process group/container.
                if args.image:
                    subprocess.run(["docker", "rm", "-f", container], timeout=20,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                else:
                    try:
                        os.killpg(process.pid, signal.SIGTERM)
                    except ProcessLookupError:
                        pass
                try:
                    process.wait(timeout=3)
                except subprocess.TimeoutExpired:
                    pass
                # Also cover orphaned workers if the master already exited.
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                process.wait(timeout=3)


if __name__ == "__main__":
    main()
