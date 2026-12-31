"""Tests of the capture server through real sockets and real TLS, with Python's own TLS as the client."""

import base64
import contextlib
import errno
import hashlib
import html
import json
import logging
import random
import re
import select
import signal
import socket
import ssl
import subprocess
import sys
import time
from pathlib import Path

import pytest
from cryptography import x509
from cryptography.hazmat.primitives import serialization

from tests.capture import samples
from tests.capture.clients import (
    Http2Client,
    connect,
    http1_exchange,
    http1_get,
    read_http1_answer,
)
from tests.capture.http3_client import Http3Client
from tests.local_server import unused_ports
from tools.capture import (
    DEFAULT_HOST,
    HTTP1,
    HTTP2,
    HTTP3,
    KIND_PATHS,
    PLAIN_HTTP,
    CaptureServer,
    RequestKind,
    normal_form,
)
from tools.capture.cases import CASE_HOST, CROSS_SITE_HOST, HOST_NAMES
from tools.capture.http1 import Http1Request
from tools.capture.http2 import DATA, HEADERS, SETTINGS
from tools.capture.page import DONE_PATH
from tools.capture.probe import RecordValue, probe_script
from tools.capture.recording import SCRIPT, ConnectionRecord, QuicConnectionRecord
from tools.capture.script_delta import read_script_delta
from tools.capture.script_normal_form import read_script_raw_record
from tools.capture.script_page import (
    CROSS_SITE_FRAME,
    DEDICATED_WORKER,
    PAGE_PATH,
    RECORD_PATH,
    SAME_ORIGIN_FRAME,
    SRCDOC_FRAME,
)
from tools.capture.server import _TlsStream  # pyright: ignore[reportPrivateUsage]

_REPOSITORY = Path(__file__).parents[2]
_TIMEOUT_SECONDS = 10.0
# A path whose answer the server holds, and for how long at least.
_HELD_PATH = "/case/priority-image-in-viewport"
_HELD_SECONDS = 1.5


def free_ports(count: int, kind: socket.SocketKind = socket.SOCK_STREAM) -> list[int]:
    """Return different ports that are free now, and stay free for the command line to bind."""
    return unused_ports(count, kind)


def free_ports_for_tcp_and_udp(count: int) -> list[int]:
    """Return port numbers that both TCP and UDP can bind now, each different.

    Windows refuses a bind to a port in a range that it excludes, with WSAEACCES, and excludes some ranges for one of the
    two only, such as those that Docker's network reserves. So a number that one of them has free may be refused to the
    other.
    """
    return unused_ports(count, socket.SOCK_STREAM, socket.SOCK_DGRAM)


def wait_for_ended_connection(server: CaptureServer, protocol: str) -> ConnectionRecord:
    """Wait until the first connection on a port has ended in an error, which a real client's close does."""
    deadline = time.monotonic() + _TIMEOUT_SECONDS
    while time.monotonic() < deadline:
        connections = server.recording(protocol).connections
        if connections and connections[0].error is not None:
            connection = connections[0]
            assert isinstance(connection, ConnectionRecord)
            return connection
        time.sleep(0.01)
    raise AssertionError("the connection did not end")


def only_quic_connection(server: CaptureServer) -> QuicConnectionRecord:
    connections = server.recording(HTTP3).connections
    assert len(connections) == 1
    connection = connections[0]
    assert isinstance(connection, QuicConnectionRecord)
    return connection


def test_a_host_must_be_a_name_nothing_else_has() -> None:
    with pytest.raises(ValueError, match="localhost"):
        CaptureServer("example.com")


def test_prints_the_hash_of_the_certificate_it_serves() -> None:
    with CaptureServer() as server, connect(server.port(HTTP1)) as sock:
        der = sock.getpeercert(binary_form=True)
        assert der is not None
        certificate = x509.load_der_x509_certificate(der)
        spki = certificate.public_key().public_bytes(
            serialization.Encoding.DER, serialization.PublicFormat.SubjectPublicKeyInfo
        )
        assert server.spki_hash == base64.b64encode(hashlib.sha256(spki).digest()).decode()
        names = certificate.extensions.get_extension_for_class(x509.SubjectAlternativeName).value
        assert names.get_values_for_type(x509.DNSName) == [server.host, *HOST_NAMES]


def test_records_http1() -> None:
    with CaptureServer() as server:
        with connect(server.port(HTTP1)) as sock:
            response = http1_get(sock, "/fetch")
            http1_get(sock, "/missing")
        assert response.endswith(b"\r\n\r\nfetched\n")
        recording = server.recording(HTTP1)

    assert recording.authority == server.authority(HTTP1)
    connection = recording.connections[0]
    assert connection.alpn == "http/1.1"
    assert connection.tls_version is not None
    assert connection.cipher is not None
    assert [request.target for request in connection.requests] == ["/fetch", "/missing"]
    assert normal_form(recording)["requests"] == {
        "fetch": {"request_line": "GET /fetch HTTP/1.1", "headers": ["Host: capture.localhost", "Accept: */*"]}
    }


def test_records_http2() -> None:
    with CaptureServer() as server:
        with connect(server.port(HTTP2)) as sock:
            client = Http2Client(sock)
            assert client.get("/fetch") == (b"200", b"fetched\n")
            assert client.get("/missing") == (b"404", b"not found\n")
        recording = server.recording(HTTP2)

    connection = recording.connections[0]
    assert connection.alpn == "h2"
    assert connection.frames[0].type == SETTINGS
    assert [request.target for request in connection.requests] == ["/fetch", "/missing"]
    form = normal_form(recording)
    assert form["protocol"] == "h2"
    assert form["http2"] == {"preface": [{"type": "SETTINGS", "settings": ["INITIAL_WINDOW_SIZE: 65536"]}]}


def test_records_http3() -> None:
    with CaptureServer() as server, Http3Client(server.port(HTTP3)) as client:
        assert client.get("/fetch") == (b"200", b"fetched\n")
        assert client.get("/missing") == (b"404", b"not found\n")
        recording = server.recording(HTTP3)

    assert recording.authority == server.authority(HTTP3)
    connection = recording.connections[0]
    assert isinstance(connection, QuicConnectionRecord)
    assert connection.alpn == "h3"
    assert connection.tls_version == "TLSv1.3"
    assert connection.cipher is not None
    assert connection.cipher.startswith("TLS_")
    assert connection.ip_version == 4
    assert connection.peer == "127.0.0.1"
    assert connection.error is None
    assert [request.target for request in connection.requests] == ["/fetch", "/missing"]
    assert connection.requests[0].headers[-1] == ("x-mitto", "test")
    assert connection.client_hello.hello.cipher_suites
    form = normal_form(recording)
    assert form["protocol"] == "h3"
    assert form["requests"] == {
        "fetch": {
            "headers": [
                ":method: GET",
                ":scheme: https",
                ":authority: <authority>",
                ":path: /fetch",
                "x-mitto: test",
            ]
        }
    }
    quic = form["quic"]
    assert isinstance(quic, dict)
    assert quic["version"] == "QUIC v1"


def test_records_http3_over_ipv6() -> None:
    with socket.socket(socket.AF_INET6, socket.SOCK_DGRAM) as probe:
        try:
            probe.bind(("::1", 0))
        except OSError:
            pytest.skip("no IPv6 loopback here")
    with CaptureServer() as server, Http3Client(server.port(HTTP3), address="::1") as client:
        assert client.get("/fetch") == (b"200", b"fetched\n")
        connection = only_quic_connection(server)
        assert connection.ip_version == 6
        assert connection.peer == "::1"


def test_http3_serves_more_than_one_client() -> None:
    with (
        CaptureServer() as server,
        Http3Client(server.port(HTTP3)) as first,
        Http3Client(server.port(HTTP3)) as second,
    ):
        assert first.get("/fetch")[0] == b"200"
        assert second.get("/image.png")[0] == b"200"
        assert first.get("/script.js")[0] == b"200"
        connections = server.recording(HTTP3).connections

    assert [[request.target for request in connection.requests] for connection in connections] == [
        ["/fetch", "/script.js"],
        ["/image.png"],
    ]


def test_connections_are_numbered_across_ports() -> None:
    with CaptureServer() as server:
        with connect(server.port(HTTP1)) as sock:
            http1_get(sock, "/")
        with Http3Client(server.port(HTTP3)) as client:
            client.get("/")
            connections = server.recording(HTTP3).connections
        with connect(server.port(HTTP2)) as sock:
            Http2Client(sock).get("/")

        assert [connection.id for connection in server.recording(HTTP1).connections] == [1]
        assert [connection.id for connection in connections] == [2]
        assert [connection.id for connection in server.recording(HTTP2).connections] == [3]


def test_http3_needs_h3_through_alpn() -> None:
    with CaptureServer() as server, Http3Client(server.port(HTTP3), alpn=["hq-interop"]) as client:
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while client.terminated is None:
            assert time.monotonic() < deadline
            client.pump()
        connection = only_quic_connection(server)

    assert connection.alpn is None
    assert connection.requests == ()


def test_survives_datagrams_that_are_not_quic(caplog: pytest.LogCaptureFixture) -> None:
    undecryptable = samples.initial_packet(bytes(1200), keys_from=b"other keys")
    with (
        caplog.at_level(logging.WARNING),
        CaptureServer() as server,
        socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock,
    ):
        address = ("127.0.0.1", server.port(HTTP3))
        for garbage in (b"", b"\x00", b"this is no QUIC packet", b"\xc0" + bytes(32), undecryptable):
            sock.sendto(garbage, address)
        with Http3Client(server.port(HTTP3)) as client:
            assert client.get("/fetch")[0] == b"200"
        assert len(server.recording(HTTP3).connections) == 1

    assert "opened no connection" in caplog.text


def test_tells_a_client_of_another_version_what_it_speaks() -> None:
    with (
        CaptureServer() as server,
        socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock,
    ):
        sock.settimeout(_TIMEOUT_SECONDS)
        probe = b"\xc0" + (0x1A2A3A4A).to_bytes(4) + b"\x01a\x01b" + bytes(1200)
        sock.sendto(probe, ("127.0.0.1", server.port(HTTP3)))
        reply = sock.recv(1 << 16)

    assert reply[1:5] == bytes(4)
    assert reply[-4:] == (1).to_bytes(4)


def test_records_an_http3_protocol_error_and_closes_the_connection() -> None:
    with CaptureServer() as server, Http3Client(server.port(HTTP3)) as client:
        assert client.get("/fetch")[0] == b"200"
        stream_id = client.quic.get_next_available_stream_id()
        client.quic.send_stream_data(stream_id, b"\x01\x03\xff\xff\xff", end_stream=True)
        client.flush()
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while client.terminated is None:
            assert time.monotonic() < deadline
            client.pump()
        connection = only_quic_connection(server)

    assert connection.error is not None
    assert "header section" in connection.error
    assert client.terminated.error_code == 0x101


def test_the_test_page_ends_with_the_done_path() -> None:
    with CaptureServer() as server, connect(server.port(HTTP1)) as sock:
        for kind in RequestKind:
            http1_get(sock, KIND_PATHS[kind])
        assert not server.wait_for_page(HTTP1, 0)
        http1_get(sock, DONE_PATH)
        assert server.wait_for_page(HTTP1, _TIMEOUT_SECONDS)
        assert not server.wait_for_page(HTTP2, 0)

        requests = normal_form(server.recording(HTTP1))["requests"]
        assert isinstance(requests, dict)
        assert list(requests) == ["navigation", "fetch", "script", "image"]


def test_a_page_has_finished_only_once_its_last_answer_has_gone(monkeypatch: pytest.MonkeyPatch) -> None:
    """A run ends there and closes the server, and a client that still waited for the answer would never get it."""
    finished_before: list[bool] = []
    write = _TlsStream.write

    def noting(stream: _TlsStream, data: bytes) -> None:
        if data:
            finished_before.append(server.wait_for_page(HTTP1, 0))
        write(stream, data)

    monkeypatch.setattr(_TlsStream, "write", noting)
    with CaptureServer() as server:
        with connect(server.port(HTTP1)) as sock:
            http1_get(sock, DONE_PATH)
        assert server.wait_for_page(HTTP1, _TIMEOUT_SECONDS)

    assert finished_before == [False]


def test_holds_an_answer_over_http1_while_another_connection_is_answered() -> None:
    with CaptureServer() as server, connect(server.port(HTTP1)) as held, connect(server.port(HTTP1)) as other:
        started = time.monotonic()
        held.sendall(f"GET {_HELD_PATH} HTTP/1.1\r\nHost: {DEFAULT_HOST}\r\n\r\n".encode())
        other.sendall(f"GET /fetch HTTP/1.1\r\nHost: {DEFAULT_HOST}\r\n\r\n".encode())
        answer = read_http1_answer(held)
        # However late this client reads, the other answer was waiting before the held one came.
        other_was_answered = select.select([other], [], [], 0)[0] == [other]
        other_answer = read_http1_answer(other)

    assert answer.startswith(b"HTTP/1.1 200 OK\r\n")
    assert other_was_answered
    assert other_answer.endswith(b"\r\n\r\nfetched\n")
    assert time.monotonic() - started >= _HELD_SECONDS


def test_sends_a_held_answer_to_a_client_that_has_stopped_sending() -> None:
    with CaptureServer() as server, socket.create_connection(("127.0.0.1", server.port(PLAIN_HTTP))) as sock:
        sock.settimeout(_TIMEOUT_SECONDS)
        started = time.monotonic()
        sock.sendall(f"GET {_HELD_PATH} HTTP/1.1\r\nHost: {DEFAULT_HOST}\r\n\r\n".encode())
        sock.shutdown(socket.SHUT_WR)
        # The server closes the connection once it has nothing more to send.
        answer = b""
        while chunk := sock.recv(1 << 16):
            answer += chunk

    assert answer.startswith(b"HTTP/1.1 200 OK\r\n")
    assert time.monotonic() - started >= _HELD_SECONDS


def test_a_server_that_closes_does_not_wait_for_a_held_answer() -> None:
    with CaptureServer() as server, connect(server.port(HTTP1)) as sock:
        sock.sendall(f"GET {_HELD_PATH} HTTP/1.1\r\nHost: {DEFAULT_HOST}\r\n\r\n".encode())
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while not any(connection.requests for connection in server.recording(HTTP1).connections):
            assert time.monotonic() < deadline, "no request"
            time.sleep(0.01)
        started = time.monotonic()
        server.close()
        closed = time.monotonic()

    # Well before the answer would be due, which by then is nearly the whole hold away.
    assert closed - started < _HELD_SECONDS / 2


def test_holds_an_answer_over_http2_while_it_answers_the_connection_s_other_streams() -> None:
    with CaptureServer() as server, connect(server.port(HTTP2)) as sock:
        client = Http2Client(sock)
        started = time.monotonic()
        sock.sendall(
            samples.http2_request_frame(_HELD_PATH, stream_id=1, encoder=client.encoder)
            + samples.http2_request_frame("/fetch", stream_id=3, encoder=client.encoder)
        )
        frames = client.read_frames_until(DATA)
        frames += client.read_frames_until(DATA)

    assert [(frame.type, frame.stream_id) for frame in frames if frame.type in {HEADERS, DATA}] == [
        (HEADERS, 3),
        (DATA, 3),
        (HEADERS, 1),
        (DATA, 1),
    ]
    assert time.monotonic() - started >= _HELD_SECONDS


def test_holds_an_answer_over_http3_while_it_answers_the_connection_s_other_streams() -> None:
    with CaptureServer() as server, Http3Client(server.port(HTTP3)) as client:
        client.wait_for_handshake()
        started = time.monotonic()
        streams: list[int] = []
        for target in (_HELD_PATH, "/fetch"):
            stream_id = client.quic.get_next_available_stream_id()
            client.http.send_headers(
                stream_id,
                [
                    (b":method", b"GET"),
                    (b":scheme", b"https"),
                    (b":authority", server.authority(HTTP3).encode()),
                    (b":path", target.encode()),
                ],
                end_stream=True,
            )
            streams.append(stream_id)
        client.flush()
        held, other = streams
        while not {held, other} <= client.finished:
            assert time.monotonic() - started < _TIMEOUT_SECONDS, "no answer"
            client.pump()

    # In the order their headers came, however late this client read them.
    assert list(client.statuses.items()) == [(other, b"200"), (held, b"200")]
    assert time.monotonic() - started >= _HELD_SECONDS


def test_keeps_the_client_hello_of_a_connection_that_stopped_there() -> None:
    raw = samples.client_hello_records([samples.server_name()])
    with CaptureServer() as server:
        with socket.create_connection(("127.0.0.1", server.port(HTTP1)), timeout=_TIMEOUT_SECONDS) as sock:
            sock.sendall(raw)
        connection = wait_for_ended_connection(server, HTTP1)

    assert connection.client_hello is not None
    assert connection.client_hello.raw == raw
    assert connection.requests == ()
    assert connection.error is not None


def test_survives_a_client_that_does_not_speak_tls(caplog: pytest.LogCaptureFixture) -> None:
    with caplog.at_level(logging.WARNING), CaptureServer() as server:
        with socket.create_connection(("127.0.0.1", server.port(HTTP1)), timeout=_TIMEOUT_SECONDS) as sock:
            sock.sendall(b"GET / HTTP/1.1\r\n\r\n")
            assert sock.recv(1) == b""
        assert server.recording(HTTP1).connections == ()
        with connect(server.port(HTTP1)) as sock:
            assert http1_get(sock, "/fetch").startswith(b"HTTP/1.1 200")

    assert "before its ClientHello was complete" in caplog.text


def test_records_a_protocol_error_and_closes_the_connection() -> None:
    with CaptureServer() as server:
        with connect(server.port(HTTP2)) as sock:
            sock.sendall(b"this is no HTTP/2 preface")
            # Closing with data unread resets the connection on Windows, which can reach the server before the preface.
            with contextlib.suppress(OSError):
                while sock.recv(1 << 16):
                    pass
        connection = wait_for_ended_connection(server, HTTP2)

    assert connection.error is not None
    assert "preface" in connection.error


def test_starts_only_once() -> None:
    with CaptureServer() as server, pytest.raises(RuntimeError, match="started before"):
        server.start()


def steer_tcp_binds(monkeypatch: pytest.MonkeyPatch, ports: list[int]) -> None:
    """Send each TCP bind to port 0 to the next of ports, while any are left.

    Args:
        monkeypatch: Undoes this when the test ends.
        ports: The numbers, in the order the binds get them.
    """
    real_bind = socket.socket.bind
    left = list(ports)

    def bind(sock: socket.socket, address: tuple[str, int]) -> None:
        host, port = address
        if sock.type == socket.SOCK_STREAM and port == 0 and left:
            port = left.pop(0)
        real_bind(sock, (host, port))

    monkeypatch.setattr(socket.socket, "bind", bind)


def steer_http3_port(monkeypatch: pytest.MonkeyPatch, first: int) -> None:
    """Make a server whose HTTP/3 port is 0 try the port first, before those that it draws."""
    real_sample = random.sample

    def sample(population: range, count: int) -> list[int]:
        return [first, *real_sample(population, count)]

    monkeypatch.setattr(random, "sample", sample)


def test_a_chosen_http3_port_does_not_take_the_number_of_a_tcp_port(monkeypatch: pytest.MonkeyPatch) -> None:
    """TCP to the HTTP/3 port must be refused, not reach another port's listener and get a response."""
    taken = free_ports_for_tcp_and_udp(1)[0]
    steer_http3_port(monkeypatch, taken)

    with CaptureServer(http1_port=taken) as server:
        assert server.port(HTTP3) != taken


@pytest.mark.parametrize(
    ("family", "address"),
    [
        (socket.AF_INET, "127.0.0.1"),
        (socket.AF_INET, "0.0.0.0"),
        (socket.AF_INET6, "::1"),
        (socket.AF_INET6, "::"),
    ],
)
def test_a_chosen_http3_port_does_not_take_the_number_of_a_tcp_port_of_another_server(
    monkeypatch: pytest.MonkeyPatch, family: socket.AddressFamily, address: str
) -> None:
    """A client that tries TCP beside QUIC would take that server's certificate for this one's."""
    taken = free_ports_for_tcp_and_udp(1)[0]
    steer_http3_port(monkeypatch, taken)

    with contextlib.ExitStack() as sockets:
        try:
            sockets.enter_context(socket.socket(family, socket.SOCK_STREAM)).bind((address, taken))
        except OSError as error:
            pytest.skip(f"cannot bind {address}: {error}")
        with CaptureServer() as server:
            assert server.port(HTTP3) != taken


def test_a_chosen_http3_port_does_not_take_a_udp_port_of_another_server(monkeypatch: pytest.MonkeyPatch) -> None:
    taken = free_ports_for_tcp_and_udp(1)[0]
    steer_http3_port(monkeypatch, taken)

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as other:
        other.bind(("127.0.0.1", taken))
        with CaptureServer() as server:
            assert server.port(HTTP3) != taken


def test_a_chosen_tcp_port_does_not_take_the_number_of_a_named_http3_port(monkeypatch: pytest.MonkeyPatch) -> None:
    named = free_ports_for_tcp_and_udp(1)[0]
    steer_tcp_binds(monkeypatch, [named])

    with CaptureServer(http3_port=named) as server:
        assert server.port(HTTP3) == named
        assert named not in (server.port(HTTP1), server.port(HTTP2))


def test_named_ports_may_share_a_number_across_tcp_and_udp() -> None:
    port = free_ports_for_tcp_and_udp(1)[0]

    with CaptureServer(http1_port=port, http3_port=port) as server:
        assert server.port(HTTP1) == server.port(HTTP3) == port


def refuse_binds(
    monkeypatch: pytest.MonkeyPatch, kind: socket.SocketKind, error_number: int, times: int | None
) -> list[OSError]:
    """Make the binds of sockets of a kind fail, as the system may refuse them, and return each error they raise.

    So the server's socket factories fail as they would: socket.create_server() raises an error of its own with the same
    errno, as it did on a hosted Windows runner, and a UDP socket raises the bind's error itself.

    Args:
        monkeypatch: Undoes this when the test ends.
        kind: The kind of socket whose binds fail.
        error_number: The errno they fail with. Each error's message is "bind N refused", N counting from 1.
        times: How many binds fail before the rest go through, or None for all of them.
    """
    real_bind = socket.socket.bind
    raised: list[OSError] = []

    def bind(sock: socket.socket, address: tuple[str, int]) -> None:
        if sock.type == kind and (times is None or len(raised) < times):
            error = OSError(error_number, f"bind {len(raised) + 1} refused")
            raised.append(error)
            raise error
        real_bind(sock, address)

    monkeypatch.setattr(socket.socket, "bind", bind)
    return raised


@pytest.mark.parametrize("kind", [socket.SOCK_STREAM, socket.SOCK_DGRAM], ids=["tcp", "udp"])
def test_tries_a_bind_again_that_finds_no_buffer_space(
    monkeypatch: pytest.MonkeyPatch, kind: socket.SocketKind
) -> None:
    """Windows refuses a bind of a loopback port now and then with WSAENOBUFS, for which errno.ENOBUFS stands there."""
    refused = refuse_binds(monkeypatch, kind, errno.ENOBUFS, times=2)

    with CaptureServer() as server, connect(server.port(HTTP1)), Http3Client(server.port(HTTP3)) as client:
        assert client.get("/fetch")[0] == b"200"

    assert len(refused) == 2


@pytest.mark.parametrize("kind", [socket.SOCK_STREAM, socket.SOCK_DGRAM], ids=["tcp", "udp"])
def test_gives_up_on_a_bind_that_finds_no_buffer_space_try_after_try(
    monkeypatch: pytest.MonkeyPatch, kind: socket.SocketKind
) -> None:
    refused = refuse_binds(monkeypatch, kind, errno.ENOBUFS, times=None)

    with pytest.raises(OSError, match="refused") as caught:
        CaptureServer().start()

    assert len(refused) > 1
    assert caught.value.errno == errno.ENOBUFS
    # The error of the last try, whose message socket.create_server() gives the address too.
    assert str(caught.value).startswith(str(refused[-1]))


def test_a_look_over_tcp_that_finds_no_buffer_space_does_not_pass_for_a_taken_number(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    """The server looks again at the number that it drew for HTTP/3 before it goes on to another."""
    drawn = free_ports_for_tcp_and_udp(1)[0]
    steer_http3_port(monkeypatch, drawn)
    real_bind = socket.socket.bind
    looked: list[int] = []

    def bind(sock: socket.socket, address: tuple[str, int]) -> None:
        # The look alone binds this address.
        if address[0] == "0.0.0.0":
            looked.append(address[1])
            if len(looked) < 3:
                raise OSError(errno.ENOBUFS, "no buffer space")
        real_bind(sock, address)

    monkeypatch.setattr(socket.socket, "bind", bind)

    with CaptureServer():
        assert looked[:3] == [drawn] * 3


def test_does_not_try_again_a_bind_that_fails_otherwise(monkeypatch: pytest.MonkeyPatch) -> None:
    refused = refuse_binds(monkeypatch, socket.SOCK_STREAM, errno.EACCES, times=None)

    with pytest.raises(OSError, match="bind 1 refused") as caught:
        CaptureServer().start()

    assert len(refused) == 1
    assert caught.value.errno == errno.EACCES


def test_command_line_writes_the_recordings_of_its_runs(tmp_path: Path) -> None:
    # Named ports, as by default: a server that starts twice gets away with it on port 0.
    http1_port, http2_port, plain_http_port, proxy_port, script_port = free_ports(5)
    http3_port = free_ports(1, socket.SOCK_DGRAM)[0]
    command = [
        sys.executable,
        "-m",
        "tools.capture",
        "--out",
        str(tmp_path),
        "--script-port",
        str(script_port),
        "--http1-port",
        str(http1_port),
        "--http2-port",
        str(http2_port),
        "--http3-port",
        str(http3_port),
        "--plain-http-port",
        str(plain_http_port),
        "--proxy-port",
        str(proxy_port),
        "--runs",
        "http1",
        "http2",
        "http3",
    ]
    with subprocess.Popen(
        command, cwd=_REPOSITORY, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True
    ) as process:
        assert process.stdout is not None
        ports: dict[str, int] = {}
        printed: list[str] = []
        while len(ports) < 3:
            line = process.stdout.readline()
            printed.append(line)
            match = re.match(r"(HTTP/1\.1|HTTP/2|HTTP/3): +https://capture\.localhost:(\d+)/", line)
            if match is not None:
                ports[match.group(1)] = int(match.group(2))
            assert line, "".join(printed)
        assert ports == {"HTTP/1.1": http1_port, "HTTP/2": http2_port, "HTTP/3": http3_port}
        while "--origin-to-force-quic-on" not in "".join(printed):
            printed.append(process.stdout.readline())
            assert printed[-1], "".join(printed)
        assert f"--origin-to-force-quic-on=capture.localhost:{http3_port}" in "".join(printed)
        with Http3Client(http3_port) as http3_client:
            for kind in RequestKind:
                http3_client.get(KIND_PATHS[kind])
            http3_client.get(DONE_PATH)
        for port_name, port in ports.items():
            if port_name == "HTTP/3":
                continue
            with connect(port) as sock:
                if port_name == "HTTP/1.1":
                    for kind in RequestKind:
                        http1_get(sock, KIND_PATHS[kind])
                    http1_get(sock, DONE_PATH)
                else:
                    client = Http2Client(sock)
                    for kind in RequestKind:
                        client.get(KIND_PATHS[kind])
                    client.get(DONE_PATH)
        output = process.stdout.read()
        assert process.wait(_TIMEOUT_SECONDS) == 0, output

    for stem, protocol, client_hello_start in (
        ("http1", "http/1.1", "1603"),
        ("http2", "h2", "1603"),
        ("http3", "h3", "01"),
    ):
        form = json.loads((tmp_path / f"{stem}.json").read_text(encoding="utf-8"))
        assert form["protocol"] == protocol
        assert list(form["requests"]) == ["navigation", "fetch", "script", "image"]
        raw_form = json.loads((tmp_path / f"{stem}.raw.json").read_text(encoding="utf-8"))
        assert raw_form["connections"][0]["client_hello"].startswith(client_hello_start)
        assert raw_form["connections"][0]["peer"] == "127.0.0.1"


def test_command_line_explains_a_port_in_use(tmp_path: Path) -> None:
    with CaptureServer() as server:
        command = [
            sys.executable,
            "-m",
            "tools.capture",
            "--out",
            str(tmp_path),
            "--http1-port",
            str(server.port(HTTP1)),
            "--http2-port",
            str(free_ports(1)[0]),
        ]
        result = subprocess.run(command, cwd=_REPOSITORY, capture_output=True, text=True, check=False)

    assert result.returncode == 1
    assert "--http1-port" in result.stderr
    assert "Traceback" not in result.stderr


def test_command_line_explains_a_udp_port_in_use(tmp_path: Path) -> None:
    with CaptureServer() as server:
        command = [
            sys.executable,
            "-m",
            "tools.capture",
            "--out",
            str(tmp_path),
            "--http3-port",
            str(server.port(HTTP3)),
            "--http1-port",
            str(free_ports(1)[0]),
            "--http2-port",
            str(free_ports(1)[0]),
        ]
        result = subprocess.run(command, cwd=_REPOSITORY, capture_output=True, text=True, check=False)

    assert result.returncode == 1
    assert "--http3-port" in result.stderr
    assert "Traceback" not in result.stderr


def test_command_line_refuses_another_host(tmp_path: Path) -> None:
    command = [sys.executable, "-m", "tools.capture", "--out", str(tmp_path), "--host", "example.com"]

    result = subprocess.run(command, cwd=_REPOSITORY, capture_output=True, text=True, check=False)

    assert result.returncode == 2
    assert "localhost" in result.stderr


def test_the_page_of_a_script_fingerprint_runs_the_probe_and_takes_its_record() -> None:
    record = b'{"format": 2, "objects": [], "values": {}, "reports": []}'
    with CaptureServer() as server:
        authority = server.authority(SCRIPT, host=CASE_HOST)
        with connect(server.port(SCRIPT), host=CASE_HOST) as sock:
            assert sock.selected_alpn_protocol() == "http/1.1"
            page = http1_exchange(sock, "GET", PAGE_PATH, authority=authority)
            posted = http1_exchange(sock, "POST", RECORD_PATH, authority=authority, body=record)
            other = http1_exchange(sock, "GET", KIND_PATHS[RequestKind.NAVIGATION], authority=authority)
        assert server.wait_for_page(SCRIPT, _TIMEOUT_SECONDS, done_path=RECORD_PATH)
        recording = server.recording(SCRIPT, host=CASE_HOST)

    text = page.body.decode()
    assert (page.status, page.headers["cache-control"]) == (200, "no-store")
    assert json.dumps(probe_script()).replace("<", "\\u003c") in text
    assert text.count("</script>") == 1
    # Nothing that would be a property of the window, which the probe reads.
    assert " id=" not in text
    assert " name=" not in text
    assert (posted.status, other.status) == (200, 404)
    (connection,) = recording.connections
    assert isinstance(connection, ConnectionRecord)
    request = connection.requests[1]
    assert isinstance(request, Http1Request)
    assert request.body == record


def test_command_line_writes_the_record_of_a_script_fingerprint_and_its_normal_form(tmp_path: Path) -> None:
    ports = free_ports(5)
    http3_port = free_ports(1, socket.SOCK_DGRAM)[0]
    record: dict[str, RecordValue] = {
        "format": 2,
        "objects": [{"path": "globalThis", "kind": "instance", "get": [["innerWidth", 1371], ["origin", "x"]]}],
        "values": {},
        "reports": [],
    }
    command = [
        sys.executable,
        "-m",
        "tools.capture",
        "--out",
        str(tmp_path),
        *("--http1-port", str(ports[0]), "--http2-port", str(ports[1]), "--http3-port", str(http3_port)),
        *("--plain-http-port", str(ports[2]), "--proxy-port", str(ports[3]), "--script-port", str(ports[4])),
        "--runs",
        "script/page",
    ]
    with subprocess.Popen(
        command, cwd=_REPOSITORY, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True
    ) as process:
        assert process.stdout is not None
        printed: list[str] = []
        while not printed or not printed[-1].startswith("Waiting"):
            printed.append(process.stdout.readline())
            assert printed[-1], "".join(printed)
        assert f"Script Fingerprint of a top-level page: https://capture.test:{ports[4]}{PAGE_PATH}\n" in printed
        with connect(ports[4], host=CASE_HOST) as sock:
            http1_exchange(
                sock, "POST", RECORD_PATH, authority=f"{CASE_HOST}:{ports[4]}", body=json.dumps(record).encode()
            )
        output = process.stdout.read()
        assert process.wait(_TIMEOUT_SECONDS) == 0, output

    (run,) = json.loads((tmp_path / "runs.json").read_text(encoding="utf-8"))["runs"]
    assert (run["name"], run["fingerprint"]) == ("script/page", "script")
    raw = read_script_raw_record((tmp_path / "script" / "page.raw.json").read_text(encoding="utf-8"))
    assert (raw.url, raw.peers, raw.record) == (f"https://capture.test:{ports[4]}{PAGE_PATH}", ("127.0.0.1",), record)
    form = (tmp_path / "script" / "page.json").read_text(encoding="utf-8")
    assert '  ["innerWidth", "<machine>"],' in form.splitlines()


def test_command_line_explains_a_page_that_posted_no_record(tmp_path: Path) -> None:
    ports = free_ports(5)
    http3_port = free_ports(1, socket.SOCK_DGRAM)[0]
    command = [
        sys.executable,
        "-m",
        "tools.capture",
        "--out",
        str(tmp_path),
        *("--http1-port", str(ports[0]), "--http2-port", str(ports[1]), "--http3-port", str(http3_port)),
        *("--plain-http-port", str(ports[2]), "--proxy-port", str(ports[3]), "--script-port", str(ports[4])),
        "--runs",
        "script/page",
    ]
    with subprocess.Popen(
        command, cwd=_REPOSITORY, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
    ) as process:
        assert process.stdout is not None
        while not process.stdout.readline().startswith("Waiting"):
            assert process.poll() is None
        with connect(ports[4], host=CASE_HOST) as sock:
            http1_exchange(sock, "POST", RECORD_PATH, authority=f"{CASE_HOST}:{ports[4]}", body=b"[]")
        _, errors = process.communicate(timeout=_TIMEOUT_SECONDS)

    assert process.returncode == 1
    assert "the page posted no record of the probe" in errors
    assert not (tmp_path / "script" / "page.json").exists()


def get_script_page(server: CaptureServer, path: str, host: str = CASE_HOST) -> tuple[int, str, str]:
    """Return the status, the content type and the text of a path on the route of the Script Fingerprint's pages."""
    with connect(server.port(SCRIPT), offered=("http/1.1",), host=host) as sock:
        answer = http1_exchange(sock, "GET", path, authority=server.authority(SCRIPT, host=host))
    return answer.status, answer.headers["content-type"], answer.body.decode()


def frame_source(parent: str) -> str:
    (source,) = re.findall(r'<iframe src="([^"]*)"></iframe>', parent)
    return source


def test_a_frame_of_a_script_fingerprint_runs_the_markup_and_probe_of_the_top_level_page() -> None:
    probe = json.dumps(probe_script()).replace("<", "\\u003c")
    with CaptureServer() as server:
        _, _, parent = get_script_page(server, SAME_ORIGIN_FRAME.start_path)
        status, content_type, frame = get_script_page(server, frame_source(parent))
        _, _, page = get_script_page(server, PAGE_PATH)

    assert frame_source(parent) == "/script/same-origin-frame/frame"
    assert (status, content_type) == (200, "text/html; charset=utf-8")
    assert probe in frame
    assert f'fetch("{SAME_ORIGIN_FRAME.done_path}", {{method: "POST", body: record}})' in frame
    # The same markup, with a wait for the frame's size before the probe.
    assert frame.split("<script>")[0] == page.split("<script>")[0]
    assert "innerWidth === 0" in frame
    assert "innerWidth" not in page.replace(probe, "")


def test_a_frame_of_another_site_is_at_its_name_on_the_same_port() -> None:
    with CaptureServer() as server:
        _, _, parent = get_script_page(server, CROSS_SITE_FRAME.start_path)
        port = server.port(SCRIPT)
        source = frame_source(parent)
        status, _, frame = get_script_page(server, source.partition(str(port))[2], host=CROSS_SITE_HOST)

    assert source == f"https://{CROSS_SITE_HOST}:{port}/script/cross-site-frame/frame"
    assert status == 200
    assert f'fetch("{CROSS_SITE_FRAME.done_path}", ' in frame


def test_a_srcdoc_frame_holds_the_frames_markup_and_probe() -> None:
    with CaptureServer() as server:
        _, _, parent = get_script_page(server, SRCDOC_FRAME.start_path)

    (document,) = re.findall(r'<iframe srcdoc="([^"]*)"></iframe>', parent)
    frame = html.unescape(document)
    assert frame.startswith("<!doctype html>")
    assert json.dumps(probe_script()).replace("<", "\\u003c") in frame
    assert f'fetch("{SRCDOC_FRAME.done_path}", ' in frame
    assert "<" not in document


def test_the_worker_of_a_script_fingerprint_runs_the_probe_and_posts_its_record_itself() -> None:
    with CaptureServer() as server:
        _, _, parent = get_script_page(server, DEDICATED_WORKER.start_path)
        (source,) = re.findall(r'new Worker\("([^"]*)"\)', parent)
        status, content_type, script = get_script_page(server, source)

    assert source == "/script/worker/worker.js"
    assert (status, content_type) == (200, "text/javascript; charset=utf-8")
    assert json.dumps(probe_script()).replace("<", "\\u003c") in script
    assert f'fetch("{DEDICATED_WORKER.done_path}", {{method: "POST", body: record}})' in script
    # Nothing that would be a property of the worker's global object, which the probe reads.
    assert script.startswith("setTimeout(() => {\n  (0, eval)(")


def record_with(inner_width: RecordValue) -> bytes:
    record: dict[str, RecordValue] = {
        "format": 2,
        "objects": [{"path": "globalThis", "kind": "instance", "get": [["innerWidth", inner_width], ["name", ""]]}],
        "values": {},
        "reports": [],
    }
    return json.dumps(record).encode()


def test_command_line_writes_what_a_later_case_differs_in_from_the_first(tmp_path: Path) -> None:
    ports = free_ports(5)
    http3_port = free_ports(1, socket.SOCK_DGRAM)[0]
    command = [
        sys.executable,
        "-m",
        "tools.capture",
        "--out",
        str(tmp_path),
        *("--http1-port", str(ports[0]), "--http2-port", str(ports[1]), "--http3-port", str(http3_port)),
        *("--plain-http-port", str(ports[2]), "--proxy-port", str(ports[3]), "--script-port", str(ports[4])),
        "--runs",
        "script/page",
        "script/same_origin_frame",
    ]
    authority = f"{CASE_HOST}:{ports[4]}"
    with subprocess.Popen(
        command, cwd=_REPOSITORY, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True
    ) as process:
        assert process.stdout is not None
        while not process.stdout.readline().startswith("Waiting"):
            assert process.poll() is None
        with connect(ports[4], host=CASE_HOST) as sock:
            http1_exchange(sock, "POST", RECORD_PATH, authority=authority, body=record_with(1371))
        time.sleep(0.5)
        with connect(ports[4], host=CASE_HOST) as sock:
            http1_exchange(sock, "POST", SAME_ORIGIN_FRAME.done_path, authority=authority, body=record_with(300))
        output = process.stdout.read()
        assert process.wait(_TIMEOUT_SECONDS) == 0, output

    delta = read_script_delta((tmp_path / "script" / "same_origin_frame.json").read_text(encoding="utf-8"))
    assert delta["objects"] == [{"path": "globalThis", "get": [["innerWidth", 300]]}]
    assert (tmp_path / "script" / "same_origin_frame.raw.json").is_file()
    assert "differs from script/page.json" in output


def start_script_runs(tmp_path: Path, *runs: str) -> tuple[subprocess.Popen[str], int]:
    """Start the command line for some runs of the Script Fingerprint, wait until it waits for their records, and return
    it with the port of their pages."""
    ports = free_ports(5)
    http3_port = free_ports(1, socket.SOCK_DGRAM)[0]
    command = [
        sys.executable,
        "-m",
        "tools.capture",
        "--out",
        str(tmp_path),
        *("--http1-port", str(ports[0]), "--http2-port", str(ports[1]), "--http3-port", str(http3_port)),
        *("--plain-http-port", str(ports[2]), "--proxy-port", str(ports[3]), "--script-port", str(ports[4])),
        "--runs",
        *runs,
    ]
    process = subprocess.Popen(
        command, cwd=_REPOSITORY, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, bufsize=1
    )
    assert process.stdout is not None
    while not process.stdout.readline().startswith("Waiting"):
        assert process.poll() is None
    return process, ports[4]


def post_record(port: int, path: str, body: bytes) -> None:
    with connect(port, host=CASE_HOST) as sock:
        http1_exchange(sock, "POST", path, authority=f"{CASE_HOST}:{port}", body=body)


def test_command_line_writes_a_later_case_that_came_first_once_the_first_is_written(tmp_path: Path) -> None:
    process, port = start_script_runs(tmp_path, "script/page", "script/worker")
    with process:
        post_record(port, DEDICATED_WORKER.done_path, record_with(0))
        # The worker's record is in, and the server has nothing to keep what differs from yet.
        time.sleep(0.5)
        assert not (tmp_path / "script" / "worker.json").exists()
        post_record(port, RECORD_PATH, record_with(1371))
        output, errors = process.communicate(timeout=_TIMEOUT_SECONDS)

    assert process.returncode == 0, errors
    delta = read_script_delta((tmp_path / "script" / "worker.json").read_text(encoding="utf-8"))
    assert delta["objects"] == [{"path": "globalThis", "get": [["innerWidth", 0]]}]
    written = [line for line in output.splitlines() if "wrote" in line]
    assert [line.partition(":")[0] for line in written] == [
        "Script Fingerprint of a top-level page",
        "Script Fingerprint of a dedicated worker",
    ]


def test_command_line_writes_no_later_case_when_the_first_posts_no_record(tmp_path: Path) -> None:
    process, port = start_script_runs(tmp_path, "script/page", "script/worker")
    with process:
        post_record(port, DEDICATED_WORKER.done_path, record_with(0))
        post_record(port, RECORD_PATH, b"[]")
        _, errors = process.communicate(timeout=_TIMEOUT_SECONDS)

    assert process.returncode == 1
    assert "Script Fingerprint of a top-level page: the page posted no record of the probe" in errors
    assert (
        "Script Fingerprint of a dedicated worker: wrote only "
        f"{tmp_path / 'script' / 'worker.raw.json'}, since Script Fingerprint of a top-level page has no Normal Form"
    ) in errors
    assert not (tmp_path / "script" / "worker.json").exists()


@pytest.mark.skipif(sys.platform == "win32", reason="Windows has no SIGINT to send to a process")
def test_command_line_stopped_early_names_a_later_case_whose_first_never_came(tmp_path: Path) -> None:
    process, port = start_script_runs(tmp_path, "script/page", "script/worker", "script/same_origin_frame")
    with process:
        post_record(port, DEDICATED_WORKER.done_path, record_with(0))
        time.sleep(0.5)
        process.send_signal(signal.SIGINT)
        _, errors = process.communicate(timeout=_TIMEOUT_SECONDS)

    assert process.returncode == 130, errors
    assert "Script Fingerprint of a dedicated worker: its record came, but nothing was written for it" in errors
    assert "frame" not in errors
    assert not (tmp_path / "script" / "worker.json").exists()


def test_command_line_refuses_a_later_case_without_the_first(tmp_path: Path) -> None:
    result = subprocess.run(
        [sys.executable, "-m", "tools.capture", "--out", str(tmp_path), "--runs", "script/worker"],
        cwd=_REPOSITORY,
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 2
    assert "script/page" in result.stderr


class _TricklingSocket:
    """A socket that has a byte of `data` every `every` seconds, and waits as long as its timeout says for one."""

    def __init__(self, data: bytes, every: float) -> None:
        self._data = data
        self._every = every
        self._timeout: float | None = None

    def settimeout(self, timeout: float | None) -> None:
        self._timeout = timeout

    def recv(self, size: int) -> bytes:
        if self._timeout is not None and self._timeout < self._every:
            time.sleep(self._timeout)
            raise TimeoutError
        time.sleep(self._every)
        byte, self._data = self._data[:1], self._data[1:]
        return byte

    def sendall(self, data: bytes) -> None:
        pass


def test_a_tls_read_ends_when_its_time_is_up_though_a_record_still_comes_a_byte_at_a_time() -> None:
    """So a held answer goes when it is due, though the client is still sending its next request."""
    # The header of a record of 20 bytes, and its first 19.
    record = bytes([0x16, 0x03, 0x01, 0x00, 20]) + bytes(19)
    sock = _TricklingSocket(record, every=0.05)
    stream = _TlsStream(sock, ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER))  # pyright: ignore[reportArgumentType]

    with pytest.raises(TimeoutError):
        stream.read(0.12)


def test_a_tls_read_ends_when_its_time_is_up_though_the_bytes_of_a_record_come_without_a_pause() -> None:
    # A record of 2000 bytes, of which a byte comes every half a millisecond, sooner than any wait for one would end.
    record = bytes([0x16, 0x03, 0x01, 0x07, 0xD0]) + bytes(1999)
    sock = _TricklingSocket(record, every=0.0005)
    stream = _TlsStream(sock, ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER))  # pyright: ignore[reportArgumentType]

    with pytest.raises(TimeoutError):
        stream.read(0.05)
