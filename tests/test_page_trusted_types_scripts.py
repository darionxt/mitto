"""Tests of Trusted Types at a Page's script execution, on a local server.

Each case is a page whose policy, from a header line or a meta element, enforced or report-only, requires Trusted Types
for scripts, or a page with none, the regression guard. Its script compiles strings with eval(), indirect eval and the
Function constructors, passes strings to setTimeout() and setInterval(), inserts script elements whose text a
TrustedScript, the parser, in one piece or as two writes give it, or something else gave, the API among the parser's
pieces too, as well as a new empty script, one with src alone and one whose text a setter that a frame's pagehide runs
writes while another setter replaces its children, starts workers and imports scripts into them, and navigates itself or
a sandboxed frame to a javascript: URL or opens one in a new window, which the pop-up blocker refuses. Some make a
default policy, whose createScript() and createScriptURL() see each value and may change it or give null. One starts a
worker whose own response requires Trusted Types beside one whose does not, and two let a frame's initial about:blank,
which its creator's policy holds or not, take the next document in the same window. Four give a script its text, by a
setter, the parser or a setter in a frame without a policy, then change its children but not their text, splitting the
Text or appending an empty one, before a later meta element or the adopting document requires Trusted Types, and the
script still runs; an HTML script and an SVG one whose type was unknown at first are among them. Four more set a
script's text or textContent to the text it has, which keeps a sole Text child and prepares nothing unless a mutation
observer has observed the document: a parsed script, scripts whose type was unknown when they went in, their text split,
normalized or emptied, an SVG script, the same under an observer, a script that the parser holds open between two
writes under a policy, and scripts whose default policy keeps or changes the text. The expected values in
tests/data/trusted_types_scripts_cases.json, which holds each case's pages too, are what headless Chrome for Testing
157.0.8103.79 gave for the same pages, the same twice: what each call gave or threw, which scripts ran, what the default
policy saw, the records an observer got, the fields of each securitypolicyviolation event at the document, and the
page's console lines, which a worker's lines are among. Those eight were recorded with --dump-dom and no DevTools
protocol, which can change what a same-text child change does; their console lines come from Chrome's log, at the level
that the DevTools records give the same lines. The violation of a page that navigates itself to a javascript: URL names
no place where its parser has ended its pump, and the parser's place where it has yielded, as on a busy machine, which
Chrome for Testing gave now and then for the same page. Four more cases slow its script past the parser's budget, so
that the parser always yields, as Chrome's did each time: two in the body, one in the head right before the body, where
Chrome's parser first looks at the clock after the token that follows the one that made the body, and one followed by
an element that removes the body as it is inserted, after which Chrome's parser still yields.
"""

from __future__ import annotations

import contextlib
import copy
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
    (Path(__file__).parent / "data" / "trusted_types_scripts_cases.json").read_text(encoding="utf-8")
)
_CASES: dict[str, Any] = _DATA["cases"]
_AS_CHROME: dict[str, Any] = _DATA["record"]

# The javascript: URL of these cases runs from a task that their script posts, and the parser goes on from a later one.
# Once the parser's budget of 10 milliseconds has run out, it yields after the token that follows the script, so the
# URL's task runs while the parser is there, and the violation names that place, the sourceFile, lineNumber and
# columnNumber of its event, as Blink's CaptureSourceLocation() takes it from a parser that is parsing. Chrome for
# Testing 157.0.8103.79 gave it now and then for these pages, and each time for the same pages with a script that waits
# 15 milliseconds on its first line, which javascript-url-slow-script and javascript-url-report-only-slow-script record.
_PLACE_ONCE_THE_PARSER_YIELDED = {
    "javascript-url": ["/p", 11, 165],
    "javascript-url-report-only": ["/p", 11, 165],
}
_PLACE = slice(6, 9)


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
    """Serves a case's pages, its page at /p and the workers, scripts and frames that it loads."""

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


def _as_chrome_gave(name: str, settled: Any) -> Any:
    """What Chrome gave for the case `name`: its record, or with the place that its violation names once the parser has
    yielded, where the case can have it and `settled`'s violation names that place."""
    expected = _AS_CHROME[name]["value"]
    place = _PLACE_ONCE_THE_PARSER_YIELDED.get(name)
    events = settled and settled.get("events")
    if place is None or not events or events[0][_PLACE] != place:
        return expected
    yielded = copy.deepcopy(expected)
    yielded["events"][0][_PLACE] = place
    return yielded


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_script_execution_holds_to_trusted_types_as_chrome_s_does(name: str) -> None:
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
    assert settled == _as_chrome_gave(name, settled)
    assert console == expected["console"]
