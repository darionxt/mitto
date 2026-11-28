"""Tests of a response's Unencoded-Digest line in a Page, on a local server.

tests/unencoded_digest_cases.js runs in a Page at an HTTP origin, with the same server's name "localhost" as the other
origin. tests/data/unencoded_digest_cases.json holds what Chrome for Testing 157 (157.0.8103.79), headless on macOS, gave
for the same script on the same server, twice with the same result: what each request did, and the console errors that
name the line.
"""

import base64
import gzip
import hashlib
import http.server
import json
import threading
import urllib.parse
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "unencoded_digest_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "unencoded_digest_cases.json").read_text(encoding="utf-8"))
_PAGE = b"<!doctype html><title>u</title><body>"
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


def _item(name: str, digest: bytes) -> str:
    return f"{name}=:{base64.b64encode(digest).decode()}:"


def digest_lines(spec: str, body: bytes, sent: bytes) -> list[str]:
    """The Unencoded-Digest lines that `spec` names, for the decoded `body`, which went as `sent`."""
    right256 = _item("sha-256", hashlib.sha256(body).digest())
    right512 = _item("sha-512", hashlib.sha512(body).digest())
    wrong256 = _item("sha-256", hashlib.sha256(b"x").digest())
    wrong512 = _item("sha-512", hashlib.sha512(b"x").digest())
    return {
        "none": [],
        "right256": [right256],
        "right512": [right512],
        "both": [f"{right256}, {right512}"],
        "wrong256": [wrong256],
        "wrong512": [wrong512],
        "rightwrong": [f"{right256}, {wrong512}"],
        "unknown": [_item("sha-1", hashlib.sha1(b"x").digest())],
        "malformed": ["sha-256=:abc"],
        "short": [_item("sha-256", hashlib.sha256(b"x").digest()[:31])],
        "string": ['sha-256="abc"'],
        "innerlist": [f"sha-256=({wrong256.partition('=')[2]})"],
        "params": [f"{wrong256};a=1"],
        "upper": [wrong256.replace("sha-256", "SHA-256")],
        "split": [right256, right512],
        "splitwrong": [right256, wrong512],
        "encoded": [_item("sha-256", hashlib.sha256(sent).digest())],
    }[spec]


class DigestServer(QuietServer):
    """A server of a blank page at / and of /r, whose query names a response: `d` the Unencoded-Digest lines (see
    digest_lines()), `b` the body, `type` its kind, `enc=gzip` a gzipped body, `acao=1` CORS for any origin, `status` its
    status and `cache=1` no Cache-Control: no-store. /go redirects to /r with its own query."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.host = f"127.0.0.1:{self.server_port}"
        # How often /r answered each value of `n`, which /hits?n= tells.
        self.hits: dict[str, int] = {}


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def _respond(self) -> None:
        url = urllib.parse.urlsplit(self.path)
        server = self.server
        assert isinstance(server, DigestServer)
        query = {name: values[0] for name, values in urllib.parse.parse_qs(url.query, keep_blank_values=True).items()}
        if url.path == "/hits":
            self._send(200, [("Content-Type", "text/plain")], str(server.hits.get(query.get("n", ""), 0)).encode())
            return
        if url.path == "/r" and "n" in query:
            server.hits[query["n"]] = server.hits.get(query["n"], 0) + 1
        if url.path == "/go":
            self._send(302, [("Location", f"/r?{url.query}")], b"")
            return
        if url.path != "/r":
            self._send(200, [("Content-Type", "text/html")], _PAGE)
            return
        kind = query.get("type", "text")
        body = _PNG if kind == "png" else query.get("b", "hello").encode()
        sent = gzip.compress(body, mtime=0) if query.get("enc") == "gzip" else body
        lines = [("Content-Type", _TYPES[kind])]
        if not query.get("cache"):
            lines.append(("Cache-Control", "no-store"))
        if query.get("enc") == "gzip":
            lines.append(("Content-Encoding", "gzip"))
        if query.get("acao"):
            lines.append(("Access-Control-Allow-Origin", "*"))
        lines += [("Unencoded-Digest", value) for value in digest_lines(query.get("d", "none"), body, sent)]
        self._send(int(query.get("status", "200")), lines, sent)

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

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server() -> Iterator[DigestServer]:
    """The server of the cases."""
    server = DigestServer()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield server
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_requests_take_a_response_s_unencoded_digest_as_chrome_s(server: DigestServer) -> None:
    page_url = f"http://{server.host}/?other=localhost:{server.server_port}"
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        outcomes = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        errors = [
            message.text.replace(str(server.server_port), "PORT")
            for message in page.console_messages
            if "unencoded-digest" in message.text
        ]

    assert outcomes == _AS_CHROME["outcomes"]
    assert sorted(errors) == sorted(_AS_CHROME["console"])
