"""Tests of the Origin interface in a Page, on a local server.

tests/origin_cases.js runs in a Page at an HTTP origin, with frames of its own origin, of another origin of its site,
of another site and sandboxed, and gives what Origin gives: new opaque origins, the origins of strings that parse as
URLs and the errors of those that do not, how tuple origins compare for the same origin and the same site, and the
origins of links, URL objects, windows, a worker's global scope, message events of messages and of event streams, and
blob:null URLs of a worker and of opaque frames, or the TypeError of what gives none. tests/data/origin_cases.json holds what headless Chrome for Testing 157.0.8103.79 gave for the same script, with
the page's URL as PAGE and its origin as ORIGIN.
"""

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

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "origin_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "origin_cases.json").read_text(encoding="utf-8"))
_EVENT_STREAM = b"data: x\n\n"


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def page_url() -> Iterator[str]:
    """The URL of an empty page on 127.0.0.1, with the port of a second such server as its query.

    Each server gives an empty document for any path but these: /stream, an event stream of one event that any origin
    may read, /redirect?to=URL, a redirect to URL, /report?r=TEXT, which keeps TEXT, /reports, what it kept as a JSON
    list, and /reset, which forgets it.
    """
    reports: list[str] = []

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            if self.path.startswith("/report?r="):
                reports.append(urllib.parse.unquote(self.path.split("=", 1)[1]))
                self._send(b"", "text/plain")
            elif self.path == "/reports":
                self._send(json.dumps(reports).encode(), "application/json")
            elif self.path == "/reset":
                reports.clear()
                self._send(b"", "text/plain")
            elif self.path.startswith("/redirect?to="):
                self.send_response(302)
                self.send_header("Location", urllib.parse.unquote(self.path.split("=", 1)[1]))
                self.send_header("Content-Length", "0")
                self.end_headers()
            elif self.path.startswith("/stream"):
                self._send(
                    _EVENT_STREAM,
                    "text/event-stream",
                    ("Access-Control-Allow-Origin", "*"),
                    ("Cache-Control", "no-store"),
                )
            else:
                self._send(b"<!doctype html><title>t</title><body>", "text/html")

        def _send(self, body: bytes, content_type: str, *headers: tuple[str, str]) -> None:
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            for name, value in headers:
                self.send_header(name, value)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    servers = [QuietServer(("127.0.0.1", 0), Handler) for _ in range(2)]
    for server in servers:
        threading.Thread(target=server.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{servers[0].server_port}/app/page?{servers[1].server_port}"
    for server in servers:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
def test_origins_are_chrome_s(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)

    expected = _AS_CHROME["record"]
    assert set(record) == set(expected)
    for section, value in expected.items():
        assert record[section] == value, section
