#!/usr/bin/env python3

# Check the regression client's real network path, assertions and time bounds
# against a small independent TLS/HTTP3 fixture, without a Tengine build.

import asyncio
from pathlib import Path
import re
import ssl
import tempfile
import unittest

from aioquic.asyncio import QuicConnectionProtocol, serve
from aioquic.h3.connection import H3_ALPN, H3Connection
from aioquic.h3.events import HeadersReceived
from aioquic.quic.configuration import QuicConfiguration

import test_tls_repeated_handshakes as regression


class FixtureServer(QuicConnectionProtocol):
    def __init__(self, *args, fixture, **kwargs):
        super().__init__(*args, **kwargs)
        self.fixture = fixture
        self.http = H3Connection(self._quic)

    def quic_event_received(self, event):
        for item in self.http.handle_event(event):
            if not isinstance(item, HeadersReceived):
                continue
            self.fixture.requests += 1
            if self.fixture.hang_after is not None and self.fixture.requests > self.fixture.hang_after:
                continue
            name = dict(item.headers)[b":authority"]
            self.http.send_headers(item.stream_id, [
                (b":status", b"200"), (b"x-worker", b"12345"), (b"x-cert", name),
            ])
            self.http.send_data(item.stream_id, self.fixture.body, end_stream=True)
            self.transmit()


class RegressionClientTest(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        directory = Path(self.temp.name)
        self.directory = directory
        self.port = regression.choose_port()
        regression.prepare_server(directory, str(directory), self.port, 1)
        self.requests = 0
        self.hang_after = None
        self.body = b"TLS OK\n"
        self.tls_pid = b"12345"
        contexts = {}
        for name in ("rsa.test", "ec.test"):
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            context.load_cert_chain(directory / f"{name}.crt", directory / f"{name}.key")
            contexts[name] = context
        contexts["rsa.test"].set_servername_callback(
            lambda connection, name, context: setattr(connection, "context", contexts[name]))
        self.tls = await asyncio.start_server(self.https, "127.0.0.1", self.port,
                                              ssl=contexts["rsa.test"])
        config = QuicConfiguration(is_client=False, alpn_protocols=H3_ALPN)
        config.load_cert_chain(directory / "rsa.test.crt", directory / "rsa.test.key")
        self.h3 = await serve("127.0.0.1", self.port, configuration=config,
                              create_protocol=lambda *args, **kwargs:
                              FixtureServer(*args, fixture=self, **kwargs))

    async def asyncTearDown(self):
        self.h3.close()
        self.tls.close()
        await self.tls.wait_closed()
        await asyncio.sleep(0)

    async def https(self, reader, writer):
        try:
            request = await reader.readuntil(b"\r\n\r\n")
            name = re.search(rb"Host: ([^\r]+)", request)[1]
            writer.write(b"HTTP/1.1 200 OK\r\nContent-Length: 7\r\nX-Worker: "
                         + self.tls_pid + b"\r\nX-Cert: " + name
                         + b"\r\nConnection: close\r\n\r\nTLS OK\n")
            await writer.drain()
        finally:
            writer.close()
            await writer.wait_closed()

    async def test_shared_listener_has_only_one_reuseport_option(self):
        config = (self.directory / "nginx.conf").read_text()
        self.assertEqual(config.count("xquic reuseport;"), 1)
        self.assertEqual(config.count("ssl reuseport;"), 1)
        self.assertEqual(config.count(f"listen 127.0.0.1:{self.port} xquic"), 2)

    async def test_fresh_connections_and_https_health(self):
        await regression.exercise(self.port, 2, 1, 2, lambda: True)
        self.assertEqual(self.requests, 4)

    async def test_trusted_rsa_and_ec_handshake_paths(self):
        for name in ("rsa.test", "ec.test"):
            self.assertEqual(await regression.https_request(
                self.port, name, self.directory / f"{name}.crt"), "12345")
        self.assertEqual(await regression.http3_request(
            self.port, "rsa.test", self.directory / "rsa.test.crt"), "12345")

    async def test_wrong_http3_certificate_is_not_accepted(self):
        with self.assertRaises(ConnectionError):
            await asyncio.wait_for(regression.http3_request(
                self.port, "ec.test", self.directory / "ec.test.crt"), 2)

    async def test_hang_after_first_request_fails_with_timeout(self):
        self.hang_after = 1
        with self.assertRaisesRegex(AssertionError, "TimeoutError"):
            await asyncio.wait_for(regression.exercise(self.port, 2, 1, 0.5, lambda: True), 5)

    async def test_bad_http3_body_is_not_accepted(self):
        self.body = b"NOT OK\n"
        with self.assertRaisesRegex(AssertionError, "invalid HTTP/3 response"):
            await regression.exercise(self.port, 1, 1, 2, lambda: True)

    async def test_different_worker_sets_fail(self):
        self.tls_pid = b"54321"
        with self.assertRaisesRegex(AssertionError, "worker coverage"):
            await regression.exercise(self.port, 1, 1, 2, lambda: True)


if __name__ == "__main__":
    unittest.main(verbosity=2)
