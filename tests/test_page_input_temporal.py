"""The input types of dates and times, valueAsDate, valueAsNumber and stepping in the Page program, as Chrome 157 has them.

tests/input_temporal_cases.js runs on the markup of tests/data/input_temporal_page.html, and each case's value is compared
with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in
tests/data/input_temporal_cases.json: what each of date, month, week, time and datetime-local keeps of a value, its
number, its Date in UTC, and how stepUp() and stepDown() step it and the number and range types. Every Date comes from
Date.UTC(), so that no time zone enters. docs/runtime.md, "Forms", says what a Page does.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "input_temporal_cases.js"
_PAGE = (_TESTS / "data" / "input_temporal_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "input_temporal_cases.json").read_text(encoding="utf-8"))[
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
def test_an_input_temporal_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


# valueAsDate of an input of a frame, through the parent's getter: a Date of the input's realm, as Chrome for Testing
# 157.0.8103.79 gave "true|false|2026-12-03T00:00:00.000Z" for this script on an empty page. It needs a frame's
# document, which a Page that a Session opened has, on about:blank too.
_REALM_SCRIPT = """(() => {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const other = frame.contentDocument.createElement("input");
  other.type = "date";
  other.value = "2026-12-03";
  const get = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "valueAsDate").get;
  const date = get.call(other);
  const result = `${date instanceof frame.contentWindow.Date}|${date instanceof Date}|${date.toISOString()}`;
  frame.remove();
  return result;
})()"""


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.mark.usefixtures("page_program")
def test_value_as_date_is_a_date_of_the_input_s_realm() -> None:
    with mitto.Session() as session, session._open_page("about:blank", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(_REALM_SCRIPT, timeout=_TIMEOUT_SECONDS) == "true|false|2026-12-03T00:00:00.000Z"
