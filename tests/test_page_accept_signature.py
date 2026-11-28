"""Tests of Signature-based Subresource Integrity in a Page and a Session, on a local server.

tests/accept_signature_cases.js runs in a Page at an HTTP origin, with the same server's name "localhost" as the other
origin. tests/data/accept_signature_cases.json holds what Chrome for Testing 157 (157.0.8103.79), headless on macOS, gave
for the same script on the same server, twice with the same result: what each request did, which lines it sent, and the
console errors of integrity.
"""

import base64
import dataclasses
import hashlib
import http.server
import json
import threading
import urllib.parse
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
from cryptography.hazmat.primitives.serialization import Encoding, PublicFormat

import mitto
from mitto import _native
from mitto._response import to_response
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "accept_signature_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "accept_signature_cases.json").read_text(encoding="utf-8"))
_PAGE = b"<!doctype html><title>s</title><body>"
# A PNG of one pixel.
_PNG = base64.b64decode(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg=="
)
_TYPES = {
    "js": "text/javascript",
    "css": "text/css",
    "png": "image/png",
    "html": "text/html",
    "text": "text/plain",
}
# Two signing keys, the same on every run.
KEY_1 = Ed25519PrivateKey.from_private_bytes(bytes([1]) * 32)
KEY_2 = Ed25519PrivateKey.from_private_bytes(bytes([2]) * 32)


def public_key(key: Ed25519PrivateKey) -> bytes:
    """The 32 bytes of `key`'s public key."""
    return key.public_key().public_bytes(Encoding.Raw, PublicFormat.Raw)


def _b64(data: bytes) -> str:
    return base64.b64encode(data).decode()


def digest_line(spec: str, body: bytes) -> str | None:
    """The Unencoded-Digest line that `spec` names for `body`: right, wrong, of an unknown algorithm, or none."""
    return {
        "right": f"sha-256=:{_b64(hashlib.sha256(body).digest())}:",
        "wrong": f"sha-256=:{_b64(hashlib.sha256(b'x').digest())}:",
        "unknown": f"sha-1=:{_b64(hashlib.sha1(body).digest())}:",
        "none": None,
    }[spec]


class _Message:
    """What a signature covers of one request and its response."""

    def __init__(self, handler: http.server.BaseHTTPRequestHandler, status: int, lines: list[tuple[str, str]]) -> None:
        self.handler = handler
        self.status = status
        self.lines = lines

    def response_line(self, name: str) -> str | None:
        values = [value for line_name, value in self.lines if line_name.lower() == name]
        return ", ".join(values) if values else None

    def value(self, identifier: str) -> str | None:
        """The value of the component that `identifier` names, as RFC 9421 gives it, or None for one not there."""
        split = urllib.parse.urlsplit(self.handler.path)
        host = self.handler.headers["Host"]
        name, _, params = identifier.partition(";")
        name = name.strip('"')
        if name == "unencoded-digest":
            return self.response_line("unencoded-digest")
        if name == "@method":
            return self.handler.command
        if name == "@path":
            return split.path
        if name == "@query":
            return f"?{split.query}"
        if name == "@query-param":
            return urllib.parse.parse_qs(split.query).get("q", [""])[0]
        if name == "@authority":
            return host
        if name == "@scheme":
            return "http"
        if name == "@target-uri":
            return f"http://{host}{self.handler.path}"
        if name == "@status":
            return str(self.status)
        if "req" in params.split(";"):
            return self.handler.headers.get(name)
        value = self.response_line(name)
        if value is not None and "bs" in params.split(";"):
            return f":{_b64(value.encode())}:"
        return value


_COMPONENTS = {
    "ud": ['"unencoded-digest";sf'],
    "method": ['"unencoded-digest";sf', '"@method";req'],
    "path": ['"unencoded-digest";sf', '"@path";req'],
    "query": ['"unencoded-digest";sf', '"@query";req'],
    "queryparam": ['"unencoded-digest";sf', '"@query-param";name="q";req'],
    "authority": ['"unencoded-digest";sf', '"@authority";req'],
    "scheme": ['"unencoded-digest";sf', '"@scheme";req'],
    "target": ['"unencoded-digest";sf', '"@target-uri";req'],
    "status": ['"unencoded-digest";sf', '"@status"'],
    "ctype": ['"unencoded-digest";sf', '"content-type"'],
    "accept": ['"unencoded-digest";sf', '"accept";req'],
    "bs": ['"unencoded-digest";sf', '"content-type";bs'],
    "nonce": ['"unencoded-digest";sf'],
    "unknown": ['"unencoded-digest";sf'],
    "missingheader": ['"unencoded-digest";sf', '"x-missing"'],
    "reqheader": ['"unencoded-digest";sf', '"sec-fetch-mode";req'],
}


def _signature(
    message: _Message,
    label: str,
    components: list[str],
    params: str,
    key: Ed25519PrivateKey,
) -> tuple[str, str]:
    """The entries of the Signature and Signature-Input lines of a signature by `key` over `components` with `params`,
    signed over what they cover, or over nothing for a component that is not there."""
    inner = f"({' '.join(components)})"
    base = "".join(f"{component}: {message.value(component) or ''}\n" for component in components)
    base += f'"@signature-params": {inner}{params}'
    return f"{label}=:{_b64(key.sign(base.encode()))}:", f"{label}={inner}{params}"


def signature_lines(message: _Message, spec: str, components_spec: str) -> list[tuple[str, str]]:
    """The Signature and Signature-Input lines that `spec` names, of components that `components_spec` names."""
    components = _COMPONENTS[components_spec]
    key_1 = f'keyid="{_b64(public_key(KEY_1))}"'
    key_2 = f'keyid="{_b64(public_key(KEY_2))}"'
    tag = 'tag="ed25519-integrity"'
    extra = {"nonce": ';nonce="abc"', "unknown": ";foo=1"}.get(components_spec, "")
    entries: list[tuple[str, str]]
    if spec == "none":
        return []
    if spec == "k1":
        entries = [_signature(message, "sig1", components, f";{key_1};{tag}{extra}", KEY_1)]
    elif spec == "k2":
        entries = [_signature(message, "sig1", components, f";{key_2};{tag}", KEY_2)]
    elif spec == "bad":
        entries = [_signature(message, "sig1", components, f";{key_1};{tag}", KEY_2)]
    elif spec == "expired":
        entries = [_signature(message, "sig1", components, f";{key_1};{tag};expires=1", KEY_1)]
    elif spec == "created":
        entries = [_signature(message, "sig1", components, f";created=4102444800;{key_1};{tag}", KEY_1)]
    elif spec == "othertag":
        entries = [_signature(message, "sig1", components, f';{key_1};tag="other"', KEY_2)]
    elif spec == "sritag":
        entries = [_signature(message, "sig1", components, f';{key_1};tag="sri"', KEY_1)]
    elif spec == "notag":
        entries = [_signature(message, "sig1", components, f";{key_1}", KEY_2)]
    elif spec == "nokeyid":
        entries = [_signature(message, "sig1", components, f";{tag}", KEY_2)]
    elif spec == "shortkey":
        short = f'keyid="{_b64(public_key(KEY_1)[:31])}"'
        entries = [_signature(message, "sig1", components, f";{short};{tag}", KEY_2)]
    elif spec == "alg":
        entries = [_signature(message, "sig1", components, f';{key_1};{tag};alg="ed25519"', KEY_2)]
    elif spec == "two":
        entries = [
            _signature(message, "sig1", components, f";{key_1};{tag}", KEY_1),
            _signature(message, "sig2", components, f";{key_2};{tag}", KEY_2),
        ]
    elif spec == "twobad":
        entries = [
            _signature(message, "sig1", components, f";{key_1};{tag}", KEY_1),
            _signature(message, "sig2", components, f";{key_1};{tag}", KEY_2),
        ]
    elif spec == "inputonly":
        _, entry = _signature(message, "sig1", components, f";{key_1};{tag}", KEY_2)
        return [("Signature-Input", entry)]
    elif spec == "nodigestcomponent":
        entries = [_signature(message, "sig1", ['"@method";req'], f";{key_1};{tag}", KEY_1)]
    elif spec == "notinnerlist":
        signature, _ = _signature(message, "sig1", components, f";{key_1};{tag}", KEY_2)
        return [("Signature", signature), ("Signature-Input", "sig1=?1")]
    elif spec == "parameterized":
        signature, entry = _signature(message, "sig1", components, f";{key_1};{tag}", KEY_2)
        return [("Signature", f"{signature};x=1"), ("Signature-Input", entry)]
    else:
        raise ValueError(spec)
    return [
        ("Signature", ", ".join(signature for signature, _ in entries)),
        ("Signature-Input", ", ".join(entry for _, entry in entries)),
    ]


class SignatureServer(QuietServer):
    """A server of a blank page at / and of /r, whose query names a response: `s` its signatures and `c` what they
    cover (see signature_lines()), `d` its Unencoded-Digest line, `b` the body, `type` its kind, `acao=1` CORS for any
    origin, `status` its status, `ach=1` an Accept-CH line, `csd=1` a Clear-Site-Data line of client hints, and `p`
    the signatures of a preflight's answer, which allows anything. /go redirects to
    /r with its own query, and /seen?n= tells the method and lines of each request whose query had that `n`."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.host = f"127.0.0.1:{self.server_port}"
        self.seen: dict[str, list[dict[str, Any]]] = {}


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _respond(self) -> None:
        url = urllib.parse.urlsplit(self.path)
        server = self.server
        assert isinstance(server, SignatureServer)
        query = {name: values[0] for name, values in urllib.parse.parse_qs(url.query, keep_blank_values=True).items()}
        if url.path == "/seen":
            body = json.dumps(server.seen.get(query.get("n", ""), [])).encode()
            self._send(200, [("Content-Type", "application/json"), ("Cache-Control", "no-store")], body)
            return
        if "n" in query:
            server.seen.setdefault(query["n"], []).append({"method": self.command, "lines": list(self.headers.items())})
        if self.command == "OPTIONS":
            # A preflight's answer, which allows any line and method, with the signatures that `p` names.
            lines = [
                ("Access-Control-Allow-Origin", "*"),
                ("Access-Control-Allow-Headers", "*"),
                ("Access-Control-Allow-Methods", "*"),
                ("Unencoded-Digest", digest_line("right", b"") or ""),
            ]
            lines += signature_lines(_Message(self, 204, lines), query.get("p", "none"), "ud")
            self._send(204, lines, b"")
            return
        if url.path == "/go":
            self._send(302, [("Location", f"/r?{url.query}"), ("Cache-Control", "no-store")], b"")
            return
        if url.path != "/r":
            self._send(200, [("Content-Type", "text/html")], _PAGE)
            return
        kind = query.get("type", "text")
        body = _PNG if kind == "png" else query.get("b", "hello").encode()
        status = int(query.get("status", "200"))
        lines = [("Content-Type", _TYPES[kind]), ("Cache-Control", "no-store")]
        if query.get("acao"):
            lines.append(("Access-Control-Allow-Origin", "*"))
        if query.get("ach"):
            lines.append(("Accept-CH", "sec-ch-ua-arch"))
        if query.get("csd"):
            lines.append(("Clear-Site-Data", '"clientHints"'))
        digest = digest_line(query.get("d", "right"), body)
        if digest is not None:
            lines.append(("Unencoded-Digest", digest))
        lines += signature_lines(_Message(self, status, lines), query.get("s", "none"), query.get("c", "ud"))
        self._send(status, lines, body)

    def _send(self, status: int, lines: list[tuple[str, str]], body: bytes) -> None:
        self.send_response(status)
        for name, value in lines:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def do_GET(self) -> None:
        self._respond()

    def do_HEAD(self) -> None:
        self._respond()

    def do_OPTIONS(self) -> None:
        self._respond()

    def log_message(self, format: str, *args: Any) -> None:
        pass


def page_url(server: SignatureServer) -> str:
    """The page of the cases, which names the other origin and the two keys."""
    return (
        f"http://{server.host}/?other=localhost:{server.server_port}"
        f"&k1={urllib.parse.quote(_b64(public_key(KEY_1)))}&k2={urllib.parse.quote(_b64(public_key(KEY_2)))}"
    )


def is_integrity_error(text: str) -> bool:
    """Whether a console message is one of integrity's."""
    return "ntegrity" in text or "unencoded-digest" in text or "signed" in text


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server() -> Iterator[SignatureServer]:
    """The server of the cases."""
    server = SignatureServer()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield server
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_requests_take_signatures_and_integrity_keys_as_chrome_s(server: SignatureServer) -> None:
    with (
        mitto.Session() as session,
        session._open_page(page_url(server), timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcomes = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        errors = [
            message.text.replace(str(server.server_port), "PORT")
            for message in page.console_messages
            if is_integrity_error(message.text)
        ]

    assert outcomes == _AS_CHROME["outcomes"]
    assert sorted(errors) == sorted(_AS_CHROME["console"])


@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize(("spec", "blocked"), [("none", False), ("k1", False), ("bad", True), ("expired", True)])
def test_a_session_holds_a_response_to_its_signatures(server: SignatureServer, spec: str, blocked: bool) -> None:
    # As Chrome's network service holds every response, a navigation's too, which shows its error page.
    url = f"http://{server.host}/r?s={spec}"
    with mitto.Session() as session:
        if not blocked:
            assert session.get(url).text == "hello"
            return
        with pytest.raises(mitto.RequestError) as caught:
            session.get(url)

    assert caught.value.name == "ERR_BLOCKED_BY_RESPONSE"


@pytest.mark.usefixtures("native_library")
def test_a_callers_own_accept_signature_counts_for_a_preflight(server: SignatureServer) -> None:
    # As a script's does: CorsURLLoader looks at the request's lines before URLLoader would write its own, whether or
    # not the native Session is told that the line is the caller's.
    url = f"http://localhost:{server.server_port}/r?s=none&acao=1&n=caller"
    with mitto.Session() as session:
        state = session._state  # pyright: ignore[reportPrivateUsage]
        built = state.build(
            "GET",
            url,
            {"kind": "fetch", "initiator": f"http://{server.host}/", "headers": {"Accept-Signature": "mine"}},
        )
        built["fetch"] = dataclasses.replace(built["fetch"], fixed_headers=())
        native = session._native  # pyright: ignore[reportPrivateUsage]
        assert to_response(native.request(**built)).text == "hello"

    seen = [
        (request["method"], {name.lower(): value for name, value in request["lines"]})
        for request in server.seen["caller"]
    ]
    assert [
        (method, lines.get("access-control-request-headers"), lines.get("accept-signature")) for method, lines in seen
    ] == [("OPTIONS", "accept-signature", None), ("GET", None, "mine")]


@pytest.mark.usefixtures("native_library")
def test_a_response_that_its_signatures_block_still_clears_client_hints(server: SignatureServer) -> None:
    # Chrome's network delegate reads Clear-Site-Data as the headers come, before URLLoader checks the signatures.
    with mitto.Session() as session:
        session.get(f"http://{server.host}/r?ach=1")
        session.get(f"http://{server.host}/r?n=before")
        with pytest.raises(mitto.RequestError):
            session.get(f"http://{server.host}/r?s=bad&csd=1")
        session.get(f"http://{server.host}/r?n=after")

    def arch(n: str) -> str | None:
        return {name.lower(): value for name, value in server.seen[n][0]["lines"]}.get("sec-ch-ua-arch")

    assert arch("before") is not None
    assert arch("after") is None
