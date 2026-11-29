"""Tests of how a Session answers a server that asks for a client certificate, through the real native core to servers on
loopback.

A Persona holds no client certificate, so a request and its preflight go on without one, as Chrome's do when its store
has none to choose from. Chrome for Testing 157 (157.0.8103.79), headless on macOS with no identity in its keychain, gave
what these tests expect of the same servers. The tests need no network connection, and are skipped when this machine has
no native library.
"""

import ssl
from pathlib import Path

import pytest

import mitto
from tests.local_certificates import TlsServer, generate_leaf, generate_root, serving

pytestmark = pytest.mark.usefixtures("native_library", "both_apis")

HOST = "localhost"


@pytest.mark.parametrize(
    "options",
    [
        pytest.param({}, id="navigation"),
        pytest.param({"kind": "fetch", "credentials": "include"}, id="fetch-include"),
        pytest.param({"kind": "fetch", "credentials": "omit"}, id="fetch-omit"),
    ],
)
def test_a_server_that_asks_for_a_certificate_gets_none(tmp_path: Path, options: dict[str, str]) -> None:
    root = generate_root()
    with (
        serving(TlsServer(tmp_path, generate_leaf(root, HOST), client_certificate=ssl.CERT_OPTIONAL)) as server,
        mitto.Session(additional_trust_anchors=[root.pem]) as session,
    ):
        response = session.get(f"https://{HOST}:{server.server_port}/", **options)  # pyright: ignore[reportArgumentType]

    assert response.status == 200
    assert server.requests == [("GET", False)]


def test_a_preflight_to_a_server_that_asks_for_one_goes_on_without_one(tmp_path: Path) -> None:
    root = generate_root()
    with (
        serving(TlsServer(tmp_path, generate_leaf(root, HOST), client_certificate=ssl.CERT_OPTIONAL)) as server,
        mitto.Session(additional_trust_anchors=[root.pem]) as session,
    ):
        server.response_headers = [("Access-Control-Allow-Origin", "*"), ("Access-Control-Allow-Headers", "*")]
        response = session.get(
            f"https://{HOST}:{server.server_port}/",
            kind="fetch",
            headers={"X-Probe": "1"},
            initiator="https://www.example.test/page",
        )

    assert response.status == 200
    assert server.requests == [("OPTIONS", False), ("GET", False)]


def test_a_server_that_requires_one_ends_the_request(tmp_path: Path) -> None:
    # The server ends the handshake with TLS 1.3's certificate_required alert, whose error this is. Another alert would
    # give another.
    root = generate_root()
    with (
        serving(TlsServer(tmp_path, generate_leaf(root, HOST), client_certificate=ssl.CERT_REQUIRED)) as server,
        mitto.Session(additional_trust_anchors=[root.pem]) as session,
        pytest.raises(mitto.TLSError) as caught,
    ):
        session.get(f"https://{HOST}:{server.server_port}/")

    assert caught.value.name == "ERR_BAD_SSL_CLIENT_AUTH_CERT"
    assert server.requests == []
