"""The sizes that layout gives the items and tracks of grids, as getComputedStyle() has them, and the places of their
positioned boxes, against Chrome 157.

tests/grid_cases.js runs in the Page program, and what it gives is compared with what Chrome gave for the same script,
which tests/data/grid_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "Layout", says how a Page lays a document out and what it cannot lay out yet.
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
# That of the window in which Chrome ran the script.
_VIEWPORT = "756x413"
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "grid_cases.json").read_text(encoding="utf-8"))["cases"]


# An item asks for a line whose name the repeats of the parent's tracks push past the end of the subgrid.
_NAME_WITHOUT_A_LINE = """
document.body.innerHTML = `
  <div style="display: grid; width: 100px; grid-template-columns: repeat(auto-fill, 50px)">
    <div style="display: grid; grid-column: 1 / -1; grid-template-columns: subgrid [a] [b]">
      <div id=item style="grid-column-start: b"></div></div></div>`;
JSON.stringify(getComputedStyle(document.getElementById("item")).width.endsWith("px"))
"""


def _run(script: str) -> str:
    """Return the value of `script` in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", f"--viewport={_VIEWPORT}", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program."""
    record: dict[str, Any] = json.loads(_run((_TESTS / "grid_cases.js").read_text(encoding="utf-8")))
    return record


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_a_name_without_a_line_does_not_end_the_program() -> None:
    # Chrome gave no value for this page within 15 s, so the size itself is not compared.
    assert _run(_NAME_WITHOUT_A_LINE).strip() == "true"
