"""Tests of navigator.registerProtocolHandler() and unregisterProtocolHandler() in a Page, on a local server.

tests/protocol_handler_cases.js runs in a Page at http://127.0.0.1:A/app/page?B and gives what each call gave: the
schemes and URLs that web-platform-tests try and more, the order of the checks, the conversion of the arguments, base
URLs, and the navigators of frames, borrowed, removed, navigated away from, sandboxed and of another origin.
tests/data/protocol_handler_cases.json holds what headless Chrome for Testing 157.0.8103.79, in en-US, gave for the
same script, what its console said meanwhile, and the first line of what it said of a refusal that no script caught.
"""

import http.server
import json
import threading
import time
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
_CASES = (_TESTS / "protocol_handler_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "protocol_handler_cases.json").read_text(encoding="utf-8"))
_UNCAUGHT = "<!doctype html><script>navigator.registerProtocolHandler('x', '%s');</script>"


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

    Each server gives /echo?HTML the decoded HTML as a document, and any other path an empty one.
    """

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            if self.path.startswith("/echo?"):
                body = urllib.parse.unquote(self.path.split("?", 1)[1]).encode()
            else:
                body = b"<!doctype html><title>t</title><body>"
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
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
def test_protocol_handler_calls_are_chrome_s(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        console = [message.text for message in page.console_messages]
        gaps = page.known_gaps

    expected = _AS_CHROME["record"]
    assert set(record) == set(expected)
    for section, value in expected.items():
        assert record[section] == value, section
    # Chrome writes nothing for a call, refused or not: the one line is the warning of the sandboxed frame that keeps
    # its origin.
    assert console == _AS_CHROME["console"]
    assert not [gap for gap in gaps if "ProtocolHandler" in gap]


@pytest.mark.usefixtures("page_program")
def test_a_refusal_that_no_script_catches_is_chrome_s(page_url: str) -> None:
    origin = page_url.split("/app/", 1)[0]
    url = f"{origin}/echo?{urllib.parse.quote(_UNCAUGHT)}"
    expected = _AS_CHROME["uncaught"]
    with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        end = time.monotonic() + 15
        while len(page.uncaught_errors) < len(expected) and time.monotonic() < end:
            time.sleep(0.05)
        uncaught = [text.split("\n", 1)[0] for text in page.uncaught_errors]

    assert uncaught == expected


@pytest.mark.usefixtures("page_program")
def test_a_url_whose_percent_s_only_a_dot_segment_holds_passes(page_url: str) -> None:
    """The Known Gap of docs/runtime.md: Chrome's browser finds no "%s" in the full URL and ends the renderer."""
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        register = page.evaluate("navigator.registerProtocolHandler('mailto', 'a/%s/../b')", timeout=_TIMEOUT_SECONDS)
        unregister = page.evaluate(
            "navigator.unregisterProtocolHandler('mailto', 'a/%s/../b')", timeout=_TIMEOUT_SECONDS
        )
        after = page.evaluate("document.readyState", timeout=_TIMEOUT_SECONDS)

    assert (register, unregister, after) == (None, None, "complete")
