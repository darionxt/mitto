"""Constructed style sheets and `adoptedStyleSheets`, as Chrome 157 has them.

tests/cssom_constructed_cases.js runs in the Page program, and on a Session for its cases with a frame, which the
program has none of. What it gives is compared with what Chrome gave for the same script, which
tests/data/cssom_constructed_cases.json holds. In a Page that a Session opened, the console has the warnings that
Chrome's has for an @import in a constructed sheet's text.

The recordings come from Chrome for Testing 157.0.8103.79 on macOS, headless, that of the cases twice with the same
result. docs/runtime.md, "The CSSOM", says what a Page's constructed sheets do.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT = (_TESTS / "cssom_constructed_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads(
    (_TESTS / "data" / "cssom_constructed_cases.json").read_text(encoding="utf-8"),
)["cases"]
_FRAME_CASES = [
    "sheets of other documents",
    "a shadow root that moves to another document",
    "the styles of a shadow tree that moves to another document",
]

# An @import after a rule is none, so it gives no warning, and insertRule() throws instead.
_IMPORTS_SCRIPT = """(() => {
  const sheet = new CSSStyleSheet();
  console.log("first");
  sheet.replaceSync("@import 'a.css'; a { } @import 'b.css';");
  console.log("replace()");
  sheet.replace("@import 'a.css';");
  console.log("after a rule");
  sheet.replaceSync("a { } @import 'a.css';");
  console.log("insertRule()");
  try { sheet.insertRule("@import 'a.css';"); } catch (e) { console.log(e.name); }
  const frame = document.querySelector("iframe");
  const other = new frame.contentWindow.CSSStyleSheet();
  console.log("a frame");
  other.replaceSync("@import 'a.css';");
  frame.remove();
  console.log("a frame that went");
  other.replaceSync("@import 'a.css';");
  console.log("end");
})()"""
_WARNING = (
    "warning",
    "@import rules are not allowed here. See "
    "https://github.com/WICG/construct-stylesheets/issues/119#issuecomment-588352418.",
)
_CHROME_CONSOLE = [
    ("log", "first"),
    _WARNING,
    ("log", "replace()"),
    _WARNING,
    ("log", "after a rule"),
    ("log", "insertRule()"),
    ("log", "SyntaxError"),
    ("log", "a frame"),
    _WARNING,
    ("log", "a frame that went"),
    ("log", "end"),
]


def _skip_without_the_page_program() -> None:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.mark.parametrize("name", [name for name in _CASES if name not in _FRAME_CASES])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_a_sheet_takes_a_base_url_with_its_feature() -> None:
    # As Chrome for Testing 157.0.8103.79 gave with --enable-blink-features=CSSStyleSheetInitBaseURL.
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    script = (
        "JSON.stringify(['http://base.test/a/', null, undefined, 'data:,', 'http://[/'].map((baseURL) => {"
        "  try { return new CSSStyleSheet({baseURL}).href; } catch (e) { return `${e.name}: ${e.message}`; }"
        "}))"
    )
    message = "Failed to construct 'CSSStyleSheet': The 'baseURL' provided in CSSStyleSheetInit is invalid."
    for flags, last in (
        (["--enable-blink-features=CSSStyleSheetInitBaseURL"], f"NotAllowedError: {message}"),
        ([], None),
    ):
        result = subprocess.run(
            [program, *flags, "--html=<!DOCTYPE html><body>", script],
            capture_output=True,
            encoding="utf-8",
            timeout=TIMEOUT_SECONDS,
            check=False,
        )
        assert (result.returncode, result.stderr) == (0, "")
        assert json.loads(result.stdout) == [None] * 4 + [last]


def test_the_cases_with_a_frame_give_what_chrome_gives() -> None:
    _skip_without_the_page_program()
    with RecordingServer() as server, mitto.Session() as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(page.evaluate(_SCRIPT, timeout=TIMEOUT_SECONDS))
    assert {name: record[name] for name in _FRAME_CASES} == {name: _CASES[name] for name in _FRAME_CASES}


def test_an_import_in_a_constructed_sheet_adds_chrome_s_console_warning() -> None:
    _skip_without_the_page_program()
    with RecordingServer() as server, mitto.Session() as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body><iframe></iframe>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            page.evaluate(_IMPORTS_SCRIPT, timeout=TIMEOUT_SECONDS)
            console = [(message.level, message.text) for message in page.console_messages]
    assert console == _CHROME_CONSOLE
