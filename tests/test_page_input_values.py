"""Input values in the Page program, as Chrome 157 gives them.

tests/input_value_cases.js runs on the markup of tests/data/input_value_page.html, whose parser sets the attributes of some
inputs in either order, and each case's value is compared with what Chrome for Testing 157.0.8103.79 gave for the same
script on the same markup, in tests/data/input_value_cases.json: the modes of the value IDL attribute, each type's value
sanitization, the dirty value flag, a change of type, the parser's attributes, a copy, and the pseudo-classes that read
the value. docs/runtime.md, "Forms", says what a Page does.
"""

import json
import os
import subprocess
from pathlib import Path

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "input_value_cases.js"
_PAGE = (_TESTS / "data" / "input_value_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "input_value_cases.json").read_text(encoding="utf-8"))[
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
def test_an_input_value_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_an_email_value_keeps_its_domain_without_the_idn_feature() -> None:
    # Chrome for Testing 157.0.8103.79 gave these with --disable-blink-features=SanitizeIDNEmailFormInput, where it
    # writes the domains in ASCII with the feature on.
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    script = """(() => {
      const div = document.createElement("div");
      div.innerHTML = '<input value="user@exämple.com" type="email">' +
        '<input value="a@exämple.com, b@exämple.com" type="email" multiple>';
      const input = document.createElement("input");
      input.setAttribute("value", "user@exämple.com");
      input.type = "email";
      return [...Array.from(div.children, (child) => child.value), input.value].join("|");
    })();"""
    result = subprocess.run(
        [program, "--disable-blink-features=SanitizeIDNEmailFormInput", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    assert result.stdout.strip() == "user@exämple.com|a@exämple.com,b@exämple.com|user@exämple.com"
