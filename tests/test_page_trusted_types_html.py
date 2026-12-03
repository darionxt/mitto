"""Tests of Trusted Types at a Page's sinks of HTML, on a local server.

Each case is a page whose policy, from a header line or a meta element, enforced or report-only, requires Trusted Types
for scripts, and whose script assigns markup to the sinks of HTML: innerHTML and outerHTML, insertAdjacentHTML(), an
iframe's srcdoc, DOMParser, a Range's contextual fragment, the HTML-setting methods and their streams, and
document.write(). One keeps an element of a frame whose policy enforces Trusted Types after removing the frame, whose
document then holds it to nothing, and one sends a policy with a byte that is not UTF-8. Some make a default policy,
whose createHTML() and createParserOptions() see each sink's value, and some a policy of their own, whose TrustedHTML
passes. The expected values in tests/data/trusted_types_html_cases.json, which holds each case's page too, are what
headless Chrome for Testing 157.0.8103.79 gave for the same pages, the same twice: what each assignment gave or threw,
what the default policy saw, the fields of each securitypolicyviolation event, and the console's lines.
"""

from __future__ import annotations

import contextlib
import http.server
import json
import threading
import time
from collections.abc import Generator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
# How long a case may go on saying more once it has found what Chrome did.
_SETTLE_SECONDS = 0.5
_DATA: dict[str, Any] = json.loads(
    (Path(__file__).parent / "data" / "trusted_types_html_cases.json").read_text(encoding="utf-8")
)
_CASES: dict[str, Any] = _DATA["cases"]
_AS_CHROME: dict[str, Any] = _DATA["record"]


class _Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        page = self.server.case.get(self.path)
        if page is None:
            self.send_error(404)
            return
        data = page["body"].encode("utf-8")
        self.send_response(200)
        # Header values go as Latin-1, as http.server sends them, so a case may send bytes that are not UTF-8.
        for name, value in page["headers"]:
            self.send_header(name, value)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _Server(QuietServer):
    """Serves a case's pages, its page at /p and any frame it loads."""

    def __init__(self, case: dict[str, Any]) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.case = case


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@contextlib.contextmanager
def _page_of(case: dict[str, Any]) -> Generator[Any]:
    """Open the page of `case` and give its Page."""
    server = _Server(case)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with (
            mitto.Session() as session,
            session._open_page(f"http://127.0.0.1:{server.server_port}/p", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            yield page
    finally:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_the_sinks_of_html_hold_markup_to_trusted_types_as_chrome_s_do(name: str) -> None:
    expected = _AS_CHROME[name]
    with _page_of(_CASES[name]) as page:
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        found: Any = None
        while found != expected["value"]:
            assert time.monotonic() < deadline, found
            time.sleep(0.05)
            found = json.loads(page.evaluate("JSON.stringify(window.out)", timeout=_TIMEOUT_SECONDS))
        time.sleep(_SETTLE_SECONDS)
        settled = json.loads(page.evaluate("JSON.stringify(window.out)", timeout=_TIMEOUT_SECONDS))
        console = [[message.level, message.text] for message in page.console_messages]
    assert settled == expected["value"]
    assert console == expected["console"]
