"""Tests for how a Session resolves names, through the real native core to a DNS server and a capture server on loopback.

Names under .test are never looked up anywhere else, because each of these Sessions asks only its own DNS server. So the
tests need no network connection, and are skipped when this machine has no native library.
"""

import dataclasses
import socket
import socketserver
import threading
import time
from collections.abc import Iterator
from concurrent.futures import ThreadPoolExecutor
from types import TracebackType
from typing import Any, Self, cast

import pytest
from cryptography.exceptions import InvalidTag

from mitto import RequestError, RequestTimeoutError, Timeout
from mitto._native import Session
from tests.local_dns_server import (
    ECH_AEAD_AES_128_GCM,
    ECH_KDF_HKDF_SHA256,
    TYPE_A,
    TYPE_HTTPS,
    DnsQuery,
    LocalDnsServer,
    ech_config_list,
    https_record,
)
from tests.local_ech import EchKey
from tools.capture import HTTP2, HTTP3, CaptureServer
from tools.capture.client_hello import ClientHello
from tools.capture.normal_form import normal_hello
from tools.capture.recording import ConnectionRecord, Json, QuicConnectionRecord
from tools.capture.wire import Reader

pytestmark = pytest.mark.usefixtures("native_library")

HOST = "site.test"
PUBLIC_NAME = "public.test"
ECH_CONFIG_ID = 42

_EXTENSION_SERVER_NAME = 0
_EXTENSION_ENCRYPTED_CLIENT_HELLO = 65037
_ECH_OUTER = 0

# What Chrome 157 left out of its ClientHelloInner over TCP on 2026-11-07, next to its outer ClientHello: all that is
# for TLS 1.2 only. See docs/capture.md.
_TLS_1_2_EXTENSIONS = frozenset({"ec_point_formats", "extended_master_secret", "renegotiation_info", "session_ticket"})
_TLS_1_3_CIPHER_SUITES = frozenset(
    {"GREASE", "TLS_AES_128_GCM_SHA256", "TLS_AES_256_GCM_SHA384", "TLS_CHACHA20_POLY1305_SHA256"}
)
_INNER_ECH: Json = {"type": "encrypted_client_hello", "client_hello": "inner"}

# //net keeps an answer that it got over DNS for at least this long, whatever the record's time to live
# (kMinimumTTLSeconds in net/dns/host_resolver_manager_job.cc). Only then is the answer stale, and a connection starts on
# a stale answer only on the network that it came from, so nothing but waiting makes one.
_DNS_CACHE_SECONDS = 60
# How long a test waits for something that comes at once when the Session works, before the test fails.
_EVENT_SECONDS = 15


@dataclasses.dataclass(frozen=True, slots=True)
class OuterEch:
    """What a ClientHello's encrypted_client_hello extension says in the clear."""

    kdf: int
    aead: int
    config_id: int


def extension(hello: ClientHello, extension_type: int) -> Reader:
    return next(Reader(item.data) for item in hello.extensions if item.type == extension_type)


def server_name(hello: ClientHello) -> str:
    names = extension(hello, _EXTENSION_SERVER_NAME).vector(2)
    names.uint(1)
    return names.opaque(2).decode()


def outer_ech(hello: ClientHello) -> OuterEch:
    reader = extension(hello, _EXTENSION_ENCRYPTED_CLIENT_HELLO)
    assert reader.uint(1) == _ECH_OUTER
    return OuterEch(kdf=reader.uint(2), aead=reader.uint(2), config_id=reader.uint(1))


def client_hellos(server: CaptureServer) -> list[ClientHello]:
    hellos: list[ClientHello] = []
    for connection in server.recording(HTTP2).connections:
        assert isinstance(connection, ConnectionRecord)
        assert connection.client_hello is not None
        hellos.append(connection.client_hello.hello)
    return hellos


def quic_client_hellos(server: CaptureServer) -> list[ClientHello]:
    hellos: list[ClientHello] = []
    for connection in server.recording(HTTP3).connections:
        assert isinstance(connection, QuicConnectionRecord)
        hellos.append(connection.client_hello.hello)
    return hellos


def ech_aead(form: dict[str, Json]) -> Json:
    """Return the AEAD that the encrypted_client_hello extension of a ClientHello's normal form names."""
    extensions = cast(list[dict[str, Json]], form["extensions"])
    return next(item["aead"] for item in extensions if item["type"] == "encrypted_client_hello")


def without_ech_aead(form: dict[str, Json]) -> dict[str, Json]:
    """Return a ClientHello's normal form without the AEAD of its encrypted_client_hello extension."""
    extensions: list[Json] = [
        {key: value for key, value in item.items() if key != "aead"}
        if item["type"] == "encrypted_client_hello"
        else item
        for item in cast(list[dict[str, Json]], form["extensions"])
    ]
    stripped: dict[str, Json] = {**form, "extensions": extensions}
    return stripped


def inner_form(outer: dict[str, Json], *, tls_1_2: bool) -> dict[str, Json]:
    """Return what the normal form of a ClientHelloInner should be, from that of its outer ClientHello.

    The inner one offers TLS 1.3 only, so it leaves out what the outer one has for TLS 1.2, which over QUIC is nothing.
    """
    extensions: list[Json] = []
    for item in cast(list[dict[str, Json]], outer["extensions"]):
        if item["type"] == "encrypted_client_hello":
            extensions.append(_INNER_ECH)
        elif not tls_1_2:
            extensions.append(item)
        elif item["type"] == "supported_versions":
            extensions.append({**item, "versions": [v for v in cast(list[Json], item["versions"]) if v != "TLS 1.2"]})
        elif item["type"] not in _TLS_1_2_EXTENSIONS:
            extensions.append(item)
    suites = cast(list[Json], outer["cipher_suites"])
    if tls_1_2:
        suites = [suite for suite in suites if suite in _TLS_1_3_CIPHER_SUITES]
    form: dict[str, Json] = {**outer, "cipher_suites": suites, "extensions": extensions}
    return form


class CountingListener(socketserver.TCPServer):
    """Accepts connections on loopback and counts them. It closes each at once, or keeps it open between hold() and
    release(). Use it as a context manager."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), socketserver.BaseRequestHandler)
        self._accepted = 0
        self._changed = threading.Condition()
        self._holding = False
        self._held: list[socket.socket] = []

    def __enter__(self) -> Self:
        # A short interval, because shutdown() takes this long to be noticed.
        threading.Thread(target=self.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
        return self

    def __exit__(
        self, exc_type: type[BaseException] | None, exc: BaseException | None, traceback: TracebackType | None
    ) -> None:
        self.shutdown()
        self.release()
        self.server_close()

    @property
    def port(self) -> int:
        return self.server_address[1]

    @property
    def accepted(self) -> int:
        """How many connections it has accepted."""
        with self._changed:
            return self._accepted

    def hold(self) -> None:
        """Keep each connection that it accepts from now on open, until release()."""
        with self._changed:
            self._holding = True

    def release(self) -> None:
        """Close the connections kept open, and close each at once again."""
        with self._changed:
            self._holding = False
            for connection in self._held:
                self.shutdown_request(connection)
            self._held.clear()

    def wait_for(self, accepted: int, timeout: float) -> bool:
        """Wait until it has accepted that many connections. Returns whether it has."""
        with self._changed:
            return self._changed.wait_for(lambda: self._accepted >= accepted, timeout)

    def process_request(self, request: Any, client_address: Any) -> None:
        with self._changed:
            self._accepted += 1
            self._changed.notify_all()
            if self._holding:
                self._held.append(request)
                return
        self.shutdown_request(request)


@pytest.fixture
def capture_server() -> Iterator[CaptureServer]:
    with CaptureServer() as server:
        yield server


def test_an_https_record_with_ech_puts_real_ech_in_the_client_hello(capture_server: CaptureServer) -> None:
    record = https_record(HOST, alpn=[HTTP2], ech=ech_config_list(ECH_CONFIG_ID, PUBLIC_NAME))

    with (
        LocalDnsServer(record) as dns,
        Session(ignore_certificate_errors_spki_list=[capture_server.spki_hash], dns_nameserver=dns.address) as session,
    ):
        response = session.request(f"https://{HOST}:{capture_server.port(HTTP2)}/")

    first, retry = client_hellos(capture_server)
    assert server_name(first) == PUBLIC_NAME
    assert outer_ech(first) == OuterEch(ECH_KDF_HKDF_SHA256, ECH_AEAD_AES_128_GCM, ECH_CONFIG_ID)
    # The capture server knows no ECH, so it completes the handshake for the public name and offers no new configuration.
    # The client then connects again in the clear, with what it sends to a host that has no configuration.
    assert server_name(retry) == HOST
    assert response.status == 200


def test_real_ech_looks_like_ech_grease_from_outside(capture_server: CaptureServer) -> None:
    key = EchKey.generate(ECH_CONFIG_ID, PUBLIC_NAME)

    with (
        LocalDnsServer(https_record(HOST, alpn=[HTTP2], ech=key.config_list)) as dns,
        Session(ignore_certificate_errors_spki_list=[capture_server.spki_hash], dns_nameserver=dns.address) as session,
    ):
        session.request(f"https://{HOST}:{capture_server.port(HTTP2)}/")

    real, grease = client_hellos(capture_server)
    assert server_name(key.inner_client_hello(real)) == HOST
    # GREASE has a random configuration ID, which can be this one by chance.
    with pytest.raises((ValueError, InvalidTag)):
        key.inner_client_hello(grease)
    # Chrome 155, 156 and 157 sent the same: with real ECH, their ClientHello had the normal form of their Baselines,
    # which hold GREASE. Real ECH takes the record's one AEAD, and GREASE takes AES-128-GCM only on a processor with AES
    # instructions, so that one field follows the Host.
    assert ech_aead(normal_hello(real)) == "AES-128-GCM"
    assert without_ech_aead(normal_hello(real)) == without_ech_aead(normal_hello(grease))


def test_the_client_hello_inner_offers_tls_1_3_only(capture_server: CaptureServer) -> None:
    key = EchKey.generate(ECH_CONFIG_ID, PUBLIC_NAME)

    with (
        LocalDnsServer(https_record(HOST, alpn=[HTTP2], ech=key.config_list)) as dns,
        Session(ignore_certificate_errors_spki_list=[capture_server.spki_hash], dns_nameserver=dns.address) as session,
    ):
        session.request(f"https://{HOST}:{capture_server.port(HTTP2)}/")

    outer, _ = client_hellos(capture_server)
    inner = key.inner_client_hello(outer)
    assert server_name(inner) == HOST
    assert normal_hello(inner) == inner_form(normal_hello(outer), tls_1_2=True)


def test_over_quic_the_client_hello_inner_differs_only_in_its_type(capture_server: CaptureServer) -> None:
    key = EchKey.generate(ECH_CONFIG_ID, PUBLIC_NAME)

    with (
        LocalDnsServer(https_record(HOST, alpn=[HTTP3], ech=key.config_list)) as dns,
        # As in the test of an h3 record below, this only lifts //net's refusal of QUIC to a private certificate.
        Session(
            ignore_certificate_errors_spki_list=[capture_server.spki_hash],
            origins_to_force_quic_on=[f"{HOST}:1"],
            dns_nameserver=dns.address,
        ) as session,
        # The capture server knows no ECH. Over QUIC, //net does not connect again without it, as it does over TCP.
        pytest.raises(RequestError),
    ):
        session.request(f"https://{HOST}:{capture_server.port(HTTP3)}/")

    outer, *_ = quic_client_hellos(capture_server)
    inner = key.inner_client_hello(outer)
    assert server_name(outer) == PUBLIC_NAME
    assert server_name(inner) == HOST
    assert normal_hello(inner) == inner_form(normal_hello(outer), tls_1_2=False)


def test_an_https_record_without_ech_leaves_ech_grease_in_the_client_hello(capture_server: CaptureServer) -> None:
    with (
        LocalDnsServer(https_record(HOST, alpn=[HTTP2])) as dns,
        Session(ignore_certificate_errors_spki_list=[capture_server.spki_hash], dns_nameserver=dns.address) as session,
    ):
        response = session.request(f"https://{HOST}:{capture_server.port(HTTP2)}/")

    (hello,) = client_hellos(capture_server)
    assert server_name(hello) == HOST
    assert outer_ech(hello).kdf == ECH_KDF_HKDF_SHA256
    assert response.status == 200


def test_no_https_record_leaves_ech_grease_in_the_client_hello(capture_server: CaptureServer) -> None:
    with (
        LocalDnsServer() as dns,
        Session(ignore_certificate_errors_spki_list=[capture_server.spki_hash], dns_nameserver=dns.address) as session,
    ):
        response = session.request(f"https://{HOST}:{capture_server.port(HTTP2)}/")

    (hello,) = client_hellos(capture_server)
    assert server_name(hello) == HOST
    assert response.status == 200


def test_a_session_asks_for_the_address_and_the_https_record(capture_server: CaptureServer) -> None:
    port = capture_server.port(HTTP2)

    with (
        LocalDnsServer() as dns,
        Session(ignore_certificate_errors_spki_list=[capture_server.spki_hash], dns_nameserver=dns.address) as session,
    ):
        session.request(f"https://{HOST}:{port}/")

    assert DnsQuery(HOST, TYPE_A) in dns.queries
    assert DnsQuery(f"_{port}._https.{HOST}", TYPE_HTTPS) in dns.queries


def test_a_session_asks_only_its_own_dns_server(capture_server: CaptureServer) -> None:
    with (
        LocalDnsServer() as asked,
        LocalDnsServer() as other,
        Session(
            ignore_certificate_errors_spki_list=[capture_server.spki_hash], dns_nameserver=asked.address
        ) as session,
        Session(dns_nameserver=other.address),
    ):
        session.request(f"https://{HOST}:{capture_server.port(HTTP2)}/")

    assert asked.queries
    assert not other.queries


def test_an_h3_https_record_brings_a_first_request_over_h3(capture_server: CaptureServer) -> None:
    with (
        LocalDnsServer(https_record(HOST, alpn=[HTTP3])) as dns,
        # This port takes no requests, so it forces nothing. It only lifts //net's refusal of QUIC to a private
        # certificate for the host, which a public server does not need.
        Session(
            ignore_certificate_errors_spki_list=[capture_server.spki_hash],
            origins_to_force_quic_on=[f"{HOST}:1"],
            dns_nameserver=dns.address,
        ) as session,
    ):
        response = session.request(f"https://{HOST}:{capture_server.port(HTTP3)}/")

    assert response.protocol == HTTP3


def test_a_connection_over_tls_starts_on_a_stale_answer_while_dns_answers_again() -> None:
    with CountingListener() as listener, LocalDnsServer() as dns, Session(dns_nameserver=dns.address) as session:
        url = f"https://{HOST}:{listener.port}/"
        address = DnsQuery(HOST, TYPE_A)
        deadline = Timeout(total=_EVENT_SECONDS)
        # A lookup that a connection outruns is cancelled before it goes into the cache, so the first answers to the
        # address last: //net sends AAAA before A, and puts the lookup in the cache as the last answer comes, before
        # any connection can start on it. The listener closes each connection, so each request fails.
        dns.hold(TYPE_A)
        with ThreadPoolExecutor(max_workers=1) as pool:
            first = pool.submit(session.request, url, timeout=deadline)
            try:
                asked = dns.wait_for(address, _EVENT_SECONDS) and dns.wait_for(
                    DnsQuery(f"_{listener.port}._https.{HOST}", TYPE_HTTPS), _EVENT_SECONDS
                )
            finally:
                dns.release()
            assert isinstance(first.exception(2 * _EVENT_SECONDS), RequestError)
        assert asked
        cached = len(dns.queries)
        with pytest.raises(RequestError):
            session.request(url, timeout=deadline)
        assert len(dns.queries) == cached
        time.sleep(_DNS_CACHE_SECONDS + 1)

        accepted = listener.accepted
        dns.hold()
        listener.hold()
        with ThreadPoolExecutor(max_workers=1) as pool:
            second = pool.submit(session.request, url, timeout=deadline)
            try:
                # The connection stays open, so nothing about it can be what starts the new lookup.
                connected = listener.wait_for(accepted + 1, _EVENT_SECONDS)
                refreshing = dns.wait_for(address, _EVENT_SECONDS, since=cached)
            finally:
                listener.release()
                dns.release()
            failure = second.exception(2 * _EVENT_SECONDS)

    assert connected
    assert refreshing
    # It failed as the listener closed the connection, and not on its deadline.
    assert isinstance(failure, RequestError)
    assert not isinstance(failure, RequestTimeoutError)
