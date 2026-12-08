"""Selects and their options in the Page program, as Chrome 157 gives them.

tests/select_option_cases.js runs on the markup of tests/data/select_option_page.html, and each case's value is compared
with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in
tests/data/select_option_cases.json: the selectedness that parsing and scripts give a select's options, selectedIndex,
value, length, the option list, options, selectedOptions, add(), remove() and the indexed setter, an option's text,
label, value, index, selected and form, and the pseudo-classes that read them. docs/runtime.md, "Forms", says what a Page
does.
"""

import json
import os
import subprocess
from pathlib import Path

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "select_option_cases.js"
_PAGE = (_TESTS / "data" / "select_option_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "select_option_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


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
def test_a_select_option_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
