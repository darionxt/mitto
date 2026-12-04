"""Constraint validation of form controls in the Page program and in a Page that a Session opened, as Chrome 157 has it.

tests/constraint_validation_cases.js runs on the markup of tests/data/constraint_validation_page.html, and each case's
value is compared with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, with its
interface in en-US, in tests/data/constraint_validation_cases.json: willValidate, the flags of validity,
validationMessage, setCustomValidity(), checkValidity() and reportValidity() with their invalid events, a form's and a
fieldset's validity, and the pseudo-classes :valid, :invalid, :in-range and :out-of-range. Chrome 157.0.8103.39 on
Windows gave the same. tests/constraint_validation_message_cases.js runs on an empty page, and each case's message is
compared with what Chrome 157.0.8103.39 gave on Windows, in tests/data/constraint_validation_message_cases.json: the
dates, times and numbers in the messages, as Windows' data for en-US formats them, where Chrome on macOS formats them
by its own. docs/runtime.md, "Forms", says what a Page does.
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
_MESSAGE_CASES = _TESTS / "constraint_validation_message_cases.js"
_CHROME_MESSAGE_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "constraint_validation_message_cases.json").read_text(encoding="utf-8")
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


def _run_program(script: str, *flags: str) -> str:
    """Return what `script` gave in the Page program on an empty page, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, *flags, "--html=<!DOCTYPE html><body>", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout


@pytest.fixture(scope="module")
def message_cases() -> dict[str, str]:
    """Return what each message case gave in the Page program, or skip if the environment names none."""
    page_cases: dict[str, str] = json.loads(_run_program(_MESSAGE_CASES.read_text(encoding="utf-8")))
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_MESSAGE_CASES))
def test_a_message_case_gives_what_chrome_on_windows_gives(message_cases: dict[str, str], name: str) -> None:
    assert message_cases.get(name) == _CHROME_MESSAGE_CASES[name]


def test_the_page_runs_every_message_case_that_chrome_ran(message_cases: dict[str, str]) -> None:
    assert list(message_cases) == list(_CHROME_MESSAGE_CASES)


# The two features of Blink's that constraint validation asks: ElementSpecificReadOnlyConstraintValidation, without
# which the readonly attribute bars every control, and CSSInRangeOutOfRangeReversedRanges, without which a time range
# across midnight is out of range for :in-range and :out-of-range as a plain one. Chrome for Testing 157.0.8103.79 gave
# the first value for this script on an empty page, and the second with
# --disable-blink-features=ElementSpecificReadOnlyConstraintValidation,CSSInRangeOutOfRangeReversedRanges.
_FEATURES_SCRIPT = """(() => {
  const make = (tag, attributes) => {
    const element = document.createElement(tag);
    for (const [name, value] of Object.entries(attributes)) element.setAttribute(name, value);
    return element;
  };
  const results = [];
  for (const tag of ["select", "button"]) {
    const element = make(tag, { readonly: "", required: "" });
    results.push(`${tag}:${element.willValidate}:${element.checkValidity()}`);
  }
  for (const value of ["22:00", "12:00"]) {
    const element = make("input", { type: "time", min: "21:00", max: "03:00" });
    element.value = value;
    results.push(`${value}:${element.matches(":in-range")}:${element.matches(":out-of-range")}:` +
      `${element.validity.rangeUnderflow}`);
  }
  return results.join(",");
})()"""
_CHROME_FEATURES_ON = "select:true:false,button:true:true,22:00:true:false:false,12:00:false:true:true"
_CHROME_FEATURES_OFF = "select:false:true,button:false:true,22:00:false:true:false,12:00:false:true:true"


def test_validation_follows_the_features_of_blink_that_it_asks() -> None:
    disabled = "--disable-blink-features=ElementSpecificReadOnlyConstraintValidation,CSSInRangeOutOfRangeReversedRanges"
    assert (_run_program(_FEATURES_SCRIPT).strip(), _run_program(_FEATURES_SCRIPT, disabled).strip()) == (
        _CHROME_FEATURES_ON,
        _CHROME_FEATURES_OFF,
    )


# A form's checkValidity() of 10,000 radio buttons of their own names, and that of 50,000 of one name and their removal:
# each finds its group among the form's radio buttons of its name, as Blink's RadioButtonGroupScope keeps them by name,
# rather than among all of them, the group's state is found once for them all, though a listener sets an attribute of
# each, and a removal takes a button out of its group with no look at the rest.
_RADIO_SCRIPT = """(() => {
  const form = document.createElement("form");
  // Element's append(), as a form's named getter would look among its controls for "append" each time.
  const append = Element.prototype.append;
  for (let i = 0; i < 10000; i++) {
    const radio = document.createElement("input");
    radio.type = "radio";
    radio.name = "r" + i;
    radio.required = true;
    append.call(form, radio);
  }
  document.body.append(form);
  let start = performance.now();
  const valid = form.checkValidity();
  const time = performance.now() - start;
  const group = document.createElement("form");
  for (let i = 0; i < 50000; i++) {
    const radio = document.createElement("input");
    radio.type = "radio";
    radio.name = "same";
    append.call(group, radio);
  }
  for (const radio of Array.prototype.slice.call(group.elements, 0, 10000)) radio.required = true;
  // An attribute that plays no part in the group's state leaves it as found.
  group.addEventListener("invalid", (event) => event.target.setAttribute("aria-invalid", "true"), true);
  start = performance.now();
  const groupValid = group.checkValidity();
  const groupTime = performance.now() - start;
  start = performance.now();
  group.textContent = "";
  return JSON.stringify({ valid, time, groupValid, groupTime, removal: performance.now() - start });
})()"""
_RADIO_BUDGET_MS = 1000
# 50,000 radio buttons of one name leave their form in about 9 ms on an M4, and took 557 ms with a look at the group for
# each.
_RADIO_REMOVAL_BUDGET_MS = 250
# The sanitizer jobs set these for their builds, which run five to ten times as slowly, so the budget doesn't hold there.
_SANITIZER_ENV_VARS = ("ASAN_OPTIONS", "UBSAN_OPTIONS")


@pytest.mark.alone
def test_a_form_of_many_radio_buttons_validates_in_proportion() -> None:
    """A form's checkValidity() looks at each radio button's own group once, and a removal at none.

    On a sanitizer build it skips: the hosted sanitizer runners run five to ten times as slowly, so the budget doesn't
    fit there.
    """
    if any(name in os.environ for name in _SANITIZER_ENV_VARS):
        pytest.skip("a sanitizer build, whose clock this budget doesn't fit")
    timing: dict[str, Any] = json.loads(_run_program(_RADIO_SCRIPT))
    assert timing["valid"] is False
    assert timing["time"] < _RADIO_BUDGET_MS
    assert timing["groupValid"] is False
    assert timing["groupTime"] < _RADIO_BUDGET_MS
    assert timing["removal"] < _RADIO_REMOVAL_BUDGET_MS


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
