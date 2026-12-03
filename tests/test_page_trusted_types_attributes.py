"""Tests of Trusted Types at a Page's sinks of scripts and script URLs, and of policy names, on a local server.

Each case is a page whose policy, from a header line or a meta element, enforced or report-only, requires Trusted Types
for scripts or names the policies that it allows. Its script sets the attributes that take a trusted type, an event
handler's content attribute, a script's src, an iframe's srcdoc, an embed's src, an object's data and codebase and an
SVG script's href, through setAttribute(), setAttributeNS(), setAttributeNode(), a NamedNodeMap and an Attr, the
properties that take one, a script's src, text and textContent, an embed's src, an object's data and codeBase and an
SVG script's href, and attributes and properties that take none, and makes policies of names that the trusted-types
directive allows or refuses. Some make a default policy, whose createHTML(), createScript() and createScriptURL() see
each sink's value, one of which changes the element while its attribute is checked, and one gives an SVG script an href
while its xlink:href takes a value, and some a policy of their own, whose trusted types pass where their type is the
sink's. The expected values in
tests/data/trusted_types_attributes_cases.json, which holds each case's page too, are what headless Chrome for Testing
157.0.8103.79 gave for the same pages, the same twice: what each assignment gave or threw, what the default policy saw,
the fields of each securitypolicyviolation event, and the console's lines.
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
    (Path(__file__).parent / "data" / "trusted_types_attributes_cases.json").read_text(encoding="utf-8")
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
        for name, value in page["headers"]:
            self.send_header(name, value)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _Server(QuietServer):
    """Serves a case's page at /p."""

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


def _out_of(page: Any) -> Any:
    """What the page's script wrote, or None before it has run."""
    return json.loads(page.evaluate("JSON.stringify(window.out ?? null)", timeout=_TIMEOUT_SECONDS))


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_the_sinks_of_scripts_and_policy_names_hold_to_trusted_types_as_chrome_s_do(name: str) -> None:
    expected = _AS_CHROME[name]
    events = len(expected["value"]["events"])
    with _page_of(_CASES[name]) as page:
        # Only the violation events come later, from tasks; the rest is there once the script has run.
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        found = _out_of(page)
        while (found is None or len(found["events"]) < events) and time.monotonic() < deadline:
            time.sleep(0.05)
            found = _out_of(page)
        time.sleep(_SETTLE_SECONDS)
        settled = _out_of(page)
        console = [[message.level, message.text] for message in page.console_messages]
    assert settled == expected["value"]
    assert console == expected["console"]
