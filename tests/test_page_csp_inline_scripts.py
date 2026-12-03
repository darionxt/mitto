"""Tests of Content-Security-Policy at a Page's inline scripts, eval and WebAssembly, on a local server.

Each case is a page whose policies, from header lines or a meta element, enforced or report-only, hold its scripts to
script-src, its fallback default-src, script-src-elem or script-src-attr, with nonces, hashes of three algorithms,
'unsafe-inline', 'unsafe-hashes', 'strict-dynamic', 'unsafe-eval', 'wasm-unsafe-eval' and 'report-sample', or a page
with none, the regression guard. Its script compiles strings with eval() and the Function constructor, passes strings
to setTimeout() and setInterval(), compiles and instantiates WebAssembly, inserts inline scripts with and without the
nonce, among them ones whose attributes make them not nonceable and one that document.write() gives the parser, sets
handlers of HTML, SVG and MathML elements and of a body, which are the window's, and a handler that the parser set
before a later meta policy compiles under it, and navigates itself, a link, new and existing frames, a sandboxed one
among them, and new windows to javascript: URLs, one of which the frame's own policy refuses. One runs code in a
frame's initial about:blank, which takes its parent's policies, and then in the same window's next document, which has
none. Two cases add Trusted Types, one starts workers whose own responses have policies or none, and two run in a
Session of the Chrome 155 Persona, which checks a handler only as it compiles. The expected values in
tests/data/csp_inline_scripts_cases.json, which holds each case's pages too, are what headless Chrome for Testing
157.0.8103.79 gave for the same pages, the same twice: what each call gave or threw, which scripts and handlers ran,
the fields of each securitypolicyviolation event at the document, a frame's and a worker's too, and the page's console
lines. The Chrome 155 Persona's cases were recorded with --disable-blink-features=CheckCSPOnInlineScriptAttributeSet,
the feature that it turns off.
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
from mitto._persona import WINDOWS_PERSONAS
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
# How long a case may go on saying more once it has found what Chrome did.
_SETTLE_SECONDS = 0.5
_DATA: dict[str, Any] = json.loads(
    (Path(__file__).parent / "data" / "csp_inline_scripts_cases.json").read_text(encoding="utf-8")
)
_CASES: dict[str, Any] = _DATA["cases"]
# The Chrome Release of the Persona that a case's Session presents, where it is not the Engine Release's.
_PERSONAS: dict[str, str] = _DATA["personas"]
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
        if not any(name.lower() == "content-type" for name, _ in page["headers"]):
            self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _Server(QuietServer):
    """Serves a case's pages, its page at /p and the frames and workers that it loads."""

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
def _page_of(case: dict[str, Any], release: str | None = None) -> Generator[tuple[Any, str]]:
    """Open the page of `case` in a Session of the Persona of `release`, by default the Engine Release's, and give its
    Page and the server's origin, which the record writes as {A}."""
    server = _Server(case)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    origin = f"127.0.0.1:{server.server_port}"
    session_of = mitto.Session() if release is None else mitto.Session(persona=WINDOWS_PERSONAS[release])
    try:
        with (
            session_of as session,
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
def test_inline_script_eval_and_wasm_hold_to_the_policy_as_chrome_s_do(name: str) -> None:
    expected = _AS_CHROME[name]
    events = len(expected["value"]["events"])
    with _page_of(_CASES[name], _PERSONAS.get(name)) as (page, origin):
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
