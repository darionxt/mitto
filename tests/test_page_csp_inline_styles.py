"""Tests of Content-Security-Policy at a Page's style elements, style attributes and base element, on a local server.

Each case is a page whose policies, from header lines or a meta element, enforced or report-only, hold its styles to
style-src, its fallback default-src, style-src-elem or style-src-attr, with nonces, hashes, 'unsafe-inline',
'unsafe-hashes' and 'report-sample', or its base element to base-uri, or a page with none, the regression guard. The
parser makes style elements in the head and the body, one of which imports a sheet, and style attributes of HTML, SVG
and MathML elements, in the document and in a template; a meta policy comes after some of them; and a script sets style
attributes by setAttribute(), setAttributeNS(), an Attr's value and toggleAttribute(), to the same value again, in
another namespace and on an element in no document, copies elements, inserts style elements, empty, of another type,
with nonces as an attribute and by the IDL attribute, and changes a style element's text and type, as well as giving
innerHTML, DOMParser and a document of createHTMLDocument() style attributes and style elements. The base element's URL,
parsed or set, is of the document's origin, its scheme upgraded to https, on another port, of another origin or encoded,
not valid, a malformed data: URL, scheme-relative with a space in its host, and goes. One case is an XHTML document. The
expected values in tests/data/csp_inline_styles_cases.json, which holds each case's pages too, are what headless Chrome
for Testing 157.0.8103.79 gave for the same pages, the same twice: what each call gave or threw, which style elements
fired load or error, the document's base URL, which imports and images the window fetched, the fields of each
securitypolicyviolation event at the document, and the page's console lines.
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
    (Path(__file__).parent / "data" / "csp_inline_styles_cases.json").read_text(encoding="utf-8")
)
_CASES: dict[str, Any] = _DATA["cases"]
_AS_CHROME: dict[str, Any] = _DATA["record"]


class _Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        page = self.server.case.get(self.path.split("?")[0])
        if page is None:
            self.send_error(404)
            return
        data = page["body"].encode("utf-8")
        self.send_response(200)
        for name, value in page["headers"]:
            self.send_header(name, value)
        if not any(name.lower() == "content-type" for name, _ in page["headers"]):
            self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _Server(QuietServer):
    """Serves a case's pages: its page at /p, and the sheet, image and icon that it loads."""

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
def _page_of(case: dict[str, Any]) -> Generator[tuple[Any, str]]:
    """Open the page of `case` and give its Page and the server's origin, which the record writes as {A}."""
    server = _Server(case)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    origin = f"127.0.0.1:{server.server_port}"
    try:
        with (
            mitto.Session() as session,
            session._open_page(f"http://{origin}/p", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            yield page, origin
    finally:
        server.shutdown()
        server.server_close()


def _out_of(page: Any) -> Any:
    """What the page's script wrote, or None before it has run."""
    return json.loads(page.evaluate("JSON.stringify(window.out ?? null)", timeout=_TIMEOUT_SECONDS))


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_inline_styles_and_base_hold_to_the_policy_as_chrome_s_do(name: str) -> None:
    expected = _AS_CHROME[name]
    events = len(expected["value"]["events"])
    with _page_of(_CASES[name]) as (page, origin):
        # The case says when it is done; the violation events come later, from tasks.
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        found = _out_of(page)
        while (found is None or not found.get("done") or len(found["events"]) < events) and (
            time.monotonic() < deadline
        ):
            time.sleep(0.05)
            found = _out_of(page)
        time.sleep(_SETTLE_SECONDS)
        settled = _out_of(page)
        console = [[message.level, message.text.replace(origin, "{A}")] for message in page.console_messages]
    assert settled == expected["value"]
    assert console == expected["console"]
