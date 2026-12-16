"""CSS.supports() and CSS.escape() in the Page program, as Chrome 157 has them.

tests/css_cases.js runs in the Page program, with the names and value keywords of tests/data/css_cases.json before it,
and what it gives is compared with what Chrome gave for the same script, which the file holds:

- each property's name, with a CSS-wide keyword and with var(), which says which names a declaration can have;
- each property whose keywords are all it takes, with every keyword that one of them takes;
- declarations, conditions and strings of their own.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "CSS values and declarations", says what a Page parses.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

# Longer than the cases take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TESTS = Path(__file__).resolve().parent
_SCRIPT = (_TESTS / "css_cases.js").read_text(encoding="utf-8")
_CHROME: dict[str, Any] = json.loads((_TESTS / "data" / "css_cases.json").read_text(encoding="utf-8"))
_NAMES: list[str] = _CHROME["names"].split()
_UNKNOWN_NAMES: list[str] = _CHROME["unknown_names"].split()
_VALUES: dict[str, list[str]] = {name: keywords.split() for name, keywords in _CHROME["values"].items()}
_CASES: dict[str, str] = _CHROME["cases"]


@pytest.fixture(scope="module")
def page() -> dict[str, Any]:
    """Return what the script gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    every_keyword = sorted({keyword for keywords in _VALUES.values() for keyword in keywords})
    inputs = {"properties": list(_VALUES), "values": every_keyword}
    result = subprocess.run(
        [program, "-"],
        input=f"const names = {json.dumps(_NAMES + _UNKNOWN_NAMES)};\nconst keywords = {json.dumps(inputs)};\n{_SCRIPT}",
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.mark.parametrize("kind", ["names", "references"])
def test_a_declaration_can_have_the_names_that_chrome_has(page: dict[str, Any], kind: str) -> None:
    # A Known Gap's name is one of them: what it lacks is its values.
    assert page[kind] == _NAMES


@pytest.mark.parametrize("name", list(_VALUES))
def test_a_property_of_keywords_takes_those_that_chrome_takes(page: dict[str, Any], name: str) -> None:
    assert page["values"][name] == _VALUES[name]


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(page: dict[str, Any], name: str) -> None:
    assert page["cases"].get(name) == _CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(page: dict[str, Any]) -> None:
    assert list(page["cases"]) == list(_CASES)
