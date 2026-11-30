"""Tests of the HTML-setting methods with options in the Page program: setHTML() and setHTMLUnsafe() of an element and of a
shadow root, with each kind of Sanitizer, the scripts that runScripts lets run, and the trees that the parser builds when
a Sanitizer takes elements out of the middle of them.

tests/set_html_cases.js calls the methods and reads what each case gives or throws. The record of what Chrome 157 gave for
the same script is tests/data/set_html_cases.json, taken from headless Chrome for Testing over HTTP, as
tests/data/sanitizer_cases.json was. These run where MITTO_PAGE_PROGRAM names the Page program, as
tests/test_page_sanitizer.py does.
"""

import json
import os
import subprocess
from pathlib import Path

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "set_html_cases.js"
_CHROME = _TESTS / "data" / "set_html_cases.json"
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _chrome_cases(record_file: Path) -> dict[str, str]:
    record = json.loads(record_file.read_text(encoding="utf-8"))
    cases: dict[str, str] = record["cases"]
    return cases


_CHROME_CASES = _chrome_cases(_CHROME)


@pytest.fixture(scope="module")
def page_cases(program: Path) -> dict[str, str]:
    """Return what each case gave in the Page program."""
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
    cases: dict[str, str] = json.loads(result.stdout)
    return cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_case_gives_what_chrome_gave(page_cases: dict[str, str], name: str) -> None:
    assert page_cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(page_cases: dict[str, str]) -> None:
    assert sorted(page_cases) == sorted(_CHROME_CASES)
