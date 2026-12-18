"""The computed values of the properties that paint a box and of generated content, as Chrome 157 gives them.

tests/style_paint_cases.js runs in the Page program, and what it gives is compared with what Chrome gave for the same
script, which tests/data/style_paint_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result. No value of
it needs the element's box, which a Page has not yet, but in the cases of _KNOWN_GAPS.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

from tests.page_server import TIMEOUT_SECONDS

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT = (_TESTS / "style_paint_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "style_paint_cases.json").read_text(encoding="utf-8"))["cases"]
# The cases that a Page does not give as Chrome does, with why.
_KNOWN_GAPS = {
    "text beside a float that inherits its shape at another zoom": (
        "a Page lays out no box yet, and a shape that shape-outside: inherit takes across a zoom change keeps the"
        " parent's zoom for layout (docs/runtime.md, Known Gaps)"
    ),
}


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


@pytest.mark.parametrize(
    "name",
    [
        pytest.param(name, marks=pytest.mark.xfail(reason=_KNOWN_GAPS[name], strict=True))
        if name in _KNOWN_GAPS
        else name
        for name in _CASES
    ],
)
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)
