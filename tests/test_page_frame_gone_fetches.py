"""Tests of a frame's fetches, body reads and XMLHttpRequest when the frame goes with them in flight, in a Page, on a
local server.

tests/frames_gone_fetch_cases.js runs in a Page at an HTTP origin. tests/data/frames_gone_fetch_cases.json holds what
Chrome for Testing 157 (157.0.8103.79), headless on macOS, gave for the same script on the same server, twice with the
same result.
"""

import http.server
import json
import threading
import urllib.parse
from collections.abc import Iterator
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "frames_gone_fetch_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "frames_gone_fetch_cases.json").read_text(encoding="utf-8"))
# Longer than a case waits for what it holds.
_HOLD_SECONDS = 30


class _Server(QuietServer):
    # What each id holds until /release?id= lets it go, and the path of each request but /seen and /release.
    released: dict[str, threading.Event]
    seen: list[str]
    lock: threading.Lock

    def event(self, name: str) -> threading.Event:
        with self.lock:
            return self.released.setdefault(name, threading.Event())


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def answer(self, body: bytes, content_type: str = "text/plain") -> None:
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:
        server = cast(_Server, self.server)
        url = urllib.parse.urlsplit(self.path)
        name = urllib.parse.parse_qs(url.query).get("id", [""])[0]
        if url.path not in ("/seen", "/release"):
            with server.lock:
                server.seen.append(self.path)
        if url.path == "/blank":
            self.answer(b"<!doctype html><title>b</title><body>", "text/html")
        elif url.path == "/held":
            server.event(name).wait(_HOLD_SECONDS)
            if "redirect" in urllib.parse.parse_qs(url.query, keep_blank_values=True):
                self.send_response(302)
                self.send_header("Location", f"/after?id={name}")
                self.send_header("Content-Length", "0")
                self.end_headers()
            else:
                self.answer(b"held")
        elif url.path == "/after":
            self.answer(b"after")
        elif url.path == "/slow":
            # Half of the body at once, and the rest once it is let go.
            self.send_response(200)
            self.send_header("Content-Type", "text/plain")
            self.send_header("Content-Length", "8")
            self.end_headers()
            self.wfile.write(b"abcd")
            self.wfile.flush()
            server.event(name).wait(_HOLD_SECONDS)
            self.wfile.write(b"efgh")
        elif url.path == "/release":
            server.event(name).set()
            self.answer(b"ok")
        elif url.path == "/seen":
            with server.lock:
                seen = json.dumps(server.seen).encode()
            self.answer(seen, "application/json")
        else:
            self.send_error(404)

    def do_POST(self) -> None:
        left = int(self.headers.get("Content-Length") or 0)
        while left > 0:
            read = self.rfile.read(min(left, 65536))
            if not read:
                break
            left -= len(read)
        self.do_GET()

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
def server() -> Iterator[_Server]:
    """The server of the cases."""
    server = _Server(("127.0.0.1", 0), _Handler)
    server.released = {}
    server.seen = []
    server.lock = threading.Lock()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield server
    for event in list(server.released.values()):
        event.set()
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_fetches_end_as_in_chrome_when_it_goes(server: _Server) -> None:
    with (
        mitto.Session() as session,
        session._open_page(f"http://127.0.0.1:{server.server_port}/blank", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcomes = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)

    assert outcomes == _AS_CHROME["outcomes"]
