"""Registered custom properties in the Page program, as Chrome 157 has them.

tests/registered_property_cases.js has CSS.registerProperty() itself, and tests/registered_property_style_cases.js what
it and @property rules change in the styles of a page. Both run in the Page program, and what they give is compared with
what Chrome gave for the same scripts, which the files of the same names in tests/data hold.

The recordings come from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "Computed style", says what a Page does with a registration.
"""

import functools
import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

from tests.page_server import TIMEOUT_SECONDS

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPTS = ("registered_property_cases", "registered_property_style_cases")
_CASES: dict[str, dict[str, Any]] = {
    script: json.loads((_TESTS / "data" / f"{script}.json").read_text(encoding="utf-8"))["cases"] for script in _SCRIPTS
}


@functools.cache
def _cases(script: str) -> dict[str, Any]:
    """Return what the script's cases gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=(_TESTS / f"{script}.js").read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.mark.parametrize(("script", "name"), [(script, name) for script in _SCRIPTS for name in _CASES[script]])
def test_a_case_gives_what_chrome_gives(script: str, name: str) -> None:
    assert _cases(script)[name] == _CASES[script][name]


@pytest.mark.parametrize("script", _SCRIPTS)
def test_the_cases_are_those_of_the_recording(script: str) -> None:
    assert list(_cases(script)) == list(_CASES[script])
