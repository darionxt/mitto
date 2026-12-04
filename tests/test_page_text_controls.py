"""A textarea's value, the selection of text controls and OpaqueRange in the Page program, as Chrome 157 has them.

tests/text_control_cases.js runs on tests/data/text_control_page.html, which a local server serves at 127.0.0.1 to a
Page that a Session opened, and each case's value is compared with what Chrome 157 on Windows gave for the same script
on the same page, in tests/data/text_control_cases.json: a textarea's value and default value, the selection of a
textarea and of each input type, setRangeText(), select(), the select and selectionchange events with their order and
timing, and how an OpaqueRange follows the edits of a value. The events of a task and an animation frame need a frame
of a Page, which a Session's page has.

The recording comes from the installed Chrome 157.0.8103.39 on Windows, the Persona's platform, since a selection of no
direction in a document of a frame is forward there and none on macOS (Blink's
EditingBehavior::ShouldConsiderSelectionAsDirectional()). Chrome for Testing 157.0.8103.79 on macOS gave the same values
for the same script but that direction. docs/runtime.md, "Forms", says what a Page does.

A recording over the DevTools protocol makes Blink's MayHaveMutationObservers() true in every document, so what a
defaultValue or a textContent of the same text does there, whether the Text node stays, is not what a user's Chrome does.
Those cases run on their own in the Page program, against what Chrome for Testing 157.0.8103.79 wrote with --dump-dom for
a page that ran the same script itself, with no DevTools protocol attached.
"""

import http.server
import json
import os
import subprocess
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "text_control_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "text_control_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "text_control_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the page at any path, as the recording's server did."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_PAGE)))
        self.end_headers()
        self.wfile.write(_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in a Session's Page, or skip if no Page program lies beside the native library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    server = QuietServer(("127.0.0.1", 0), _PageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_text_control_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


# A textarea's defaultValue set to the text of its sole Text child keeps that node, and so the selection and an
# OpaqueRange, while no mutation observer has observed a node of the document, as Blink's setTextContent() has it, and
# replaces it once one has. Chrome for Testing 157.0.8103.79 wrote "true|2,3,backward|1,4 false|0,0|0,0" for this
# script, run by the page itself, with --dump-dom and no DevTools protocol attached.
_SAME_DEFAULT_VALUE_SCRIPT = """(() => {
  const results = [];
  const t = document.createElement("textarea");
  t.textContent = "hello";
  const first = t.firstChild;
  t.setSelectionRange(2, 3, "backward");
  const range = t.createValueRange(1, 4);
  t.defaultValue = "hello";
  results.push(`${t.firstChild === first}|${t.selectionStart},${t.selectionEnd},${t.selectionDirection}|${range.startOffset},${range.endOffset}`);
  new MutationObserver(() => {}).observe(document.createElement("div"), { childList: true });
  const second = t.firstChild;
  t.defaultValue = "hello";
  results.push(`${t.firstChild === second}|${t.selectionStart},${t.selectionEnd}|${range.startOffset},${range.endOffset}`);
  return results.join(" ");
})()"""


def test_a_default_value_of_the_same_text_keeps_the_text_node_until_an_observer() -> None:
    program = os.environ.get("MITTO_PAGE_PROGRAM")
    if not program:
        pytest.skip("no Page program; set MITTO_PAGE_PROGRAM to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_SAME_DEFAULT_VALUE_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr, result.stdout) == (0, "", "true|2,3,backward|1,4 false|0,0|0,0\n")


# textContent of the same text as a sole Text child keeps that node, a div's and a textarea's, whose selection stays, and
# a div's is replaced once a mutation observer has observed a node of the document, as Blink's setTextContent() has it.
# Chrome for Testing 157.0.8103.79 wrote "true|true|2,backward false" for this script, run by the page itself, with
# --dump-dom and no DevTools protocol attached.
_SAME_TEXT_CONTENT_SCRIPT = """(() => {
  const results = [];
  const d = document.createElement("div");
  d.textContent = "same";
  const first = d.firstChild;
  d.textContent = "same";
  const t = document.createElement("textarea");
  t.textContent = "abc";
  const tc = t.firstChild;
  t.setSelectionRange(2, 2, "backward");
  t.textContent = "abc";
  results.push(`${d.firstChild === first}|${t.firstChild === tc}|${t.selectionStart},${t.selectionDirection}`);
  new MutationObserver(() => {}).observe(document.createElement("div"), { childList: true });
  const second = d.firstChild;
  d.textContent = "same";
  results.push(`${d.firstChild === second}`);
  return results.join(" ");
})()"""


def test_a_text_content_of_the_same_text_keeps_the_text_node_until_an_observer() -> None:
    program = os.environ.get("MITTO_PAGE_PROGRAM")
    if not program:
        pytest.skip("no Page program; set MITTO_PAGE_PROGRAM to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_SAME_TEXT_CONTENT_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr, result.stdout) == (0, "", "true|true|2,backward false\n")


# An anchor's text setter is textContent's, as Blink's IDL implements it, so text of its sole Text child keeps that
# node, and other text replaces it with one. Chrome for Testing 157.0.8103.79 wrote "true|false|1|u" for this script, run
# by the page itself, with --dump-dom and no DevTools protocol attached.
_ANCHOR_TEXT_SCRIPT = """(() => {
  const a = document.createElement("a");
  a.textContent = "t";
  const first = a.firstChild;
  a.text = "t";
  const kept = a.firstChild === first;
  a.text = "u";
  return `${kept}|${a.firstChild === first}|${a.childNodes.length}|${a.text}`;
})()"""


def test_an_anchor_text_of_the_same_text_keeps_the_text_node() -> None:
    program = os.environ.get("MITTO_PAGE_PROGRAM")
    if not program:
        pytest.skip("no Page program; set MITTO_PAGE_PROGRAM to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_ANCHOR_TEXT_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr, result.stdout) == (0, "", "true|false|1|u\n")


# normalize() merges a textarea's Text children, telling it of the longer data before the merged node goes, as Blink's
# DidModifyData() does, so an OpaqueRange's offsets collapse by that full replacement and the selection stays. Chrome for
# Testing 157.0.8103.79 wrote "\"abcd\"|1|1,3|0,0" for this script, run by the page itself, with --dump-dom and no
# DevTools protocol attached.
_NORMALIZE_SCRIPT = """(() => {
  const t = document.createElement("textarea");
  t.append("ab", "cd");
  t.setSelectionRange(1, 3, "backward");
  const r = t.createValueRange(1, 3);
  t.normalize();
  return `${JSON.stringify(t.value)}|${t.childNodes.length}|${t.selectionStart},${t.selectionEnd}|${r.startOffset},${r.endOffset}`;
})()"""


def test_normalize_tells_a_textarea_of_the_merged_text() -> None:
    program = os.environ.get("MITTO_PAGE_PROGRAM")
    if not program:
        pytest.skip("no Page program; set MITTO_PAGE_PROGRAM to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_NORMALIZE_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr, result.stdout) == (0, "", '"abcd"|1|1,3|0,0\n')
