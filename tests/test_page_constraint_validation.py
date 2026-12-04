"""Constraint validation of form controls in the Page program and in a Page that a Session opened, as Chrome 157 has it.

tests/constraint_validation_cases.js runs on the markup of tests/data/constraint_validation_page.html, and each case's
value is compared with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, with its
interface in en-US, in tests/data/constraint_validation_cases.json: willValidate, the flags of validity,
validationMessage, setCustomValidity(), checkValidity() and reportValidity() with their invalid events, a form's and a
fieldset's validity, and the pseudo-classes :valid, :invalid, :in-range and :out-of-range. No case reads a message that
formats a date or a time for the locale, which a Page leaves as the value (#281's part F2). docs/runtime.md, "Forms",
says what a Page does.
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

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "constraint_validation_cases.js"
_PAGE = (_TESTS / "data" / "constraint_validation_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "constraint_validation_cases.json").read_text(encoding="utf-8")
)["cases"]


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={_PAGE}", "-"],
        input=_CASES.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    page_cases: dict[str, str] = json.loads(result.stdout)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_constraint_validation_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


# A pattern that does not compile: what Chrome for Testing 157.0.8103.79 gave for this script on an empty page, and the
# errors it added to the console, which the DevTools protocol's Log domain gave from the source "rendering". The type
# keeps the last pattern it compiled, so the same pattern adds no second error, and a new type compiles it again. The
# console needs a Page that a Session opened, as the Page program's --html page keeps none.
_PATTERN_SCRIPT = """(() => {
  const element = document.createElement("input");
  element.value = "a";
  const results = [];
  element.pattern = "(";
  results.push(element.validity.patternMismatch, element.validity.patternMismatch);
  element.pattern = "[)";
  results.push(element.checkValidity());
  element.pattern = "x";
  element.pattern = "(";
  results.push(element.validity.patternMismatch);
  element.type = "search";
  results.push(element.validity.patternMismatch);
  return results.join(",");
})()"""
_UNTERMINATED = (
    "Pattern attribute value ( is not a valid regular expression: Uncaught SyntaxError: Failed to read the "
    "'patternMismatch' property from 'ValidityState': Invalid regular expression: /(/v: Unterminated group"
)
_CHROME_PATTERN_CONSOLE = [
    _UNTERMINATED,
    "Pattern attribute value [) is not a valid regular expression: Uncaught SyntaxError: Failed to execute "
    "'checkValidity' on 'HTMLInputElement': Invalid regular expression: /[)/v: Invalid character in character class",
    _UNTERMINATED,
    _UNTERMINATED,
]
_EMPTY_PAGE = b"<!DOCTYPE html><body>"


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the empty page at any path."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_EMPTY_PAGE)))
        self.end_headers()
        self.wfile.write(_EMPTY_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


def test_a_pattern_that_does_not_compile_adds_chrome_s_console_error() -> None:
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
            result = page.evaluate(_PATTERN_SCRIPT, timeout=_TIMEOUT_SECONDS)
            errors = [message.text for message in page.console_messages if message.level == "error"]
    finally:
        server.shutdown()
        server.server_close()
    assert (result, errors) == ("false,false,true,false,false", _CHROME_PATTERN_CONSOLE)
