"""The sizes that layout gives the boxes of a page, as getComputedStyle() has them, against Chrome 157.

tests/layout_cases.js runs in the Page program, and what it gives is compared with what Chrome gave for the same script,
which tests/data/layout_cases.json holds.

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
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "layout_cases.json").read_text(encoding="utf-8"))["cases"]


def _evaluate(script: str) -> Any:
    """Return what `script` gives as JSON in the Page program, or skip if the environment names none."""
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
    return json.loads(result.stdout)


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program."""
    record: dict[str, Any] = _evaluate((_TESTS / "layout_cases.js").read_text(encoding="utf-8"))
    return record


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_the_first_style_of_a_document_that_goes_by_a_size_is_a_pseudo_elements() -> None:
    # It has the document laid out, as every later one does. Chrome gives the same.
    tops = _evaluate(
        """(() => {
          document.body.innerHTML = `<style>#c::before { top: 1px }
            @container (width > 100px) { #c::before { top: 2px } }</style>
            <div style="width: 500px"><div id=c style="container-type: inline-size"></div></div>`;
          const c = document.getElementById("c");
          const read = () => getComputedStyle(c, "::before").top;
          const tops = [read(), read()];
          c.parentNode.style.width = "90px";
          tops.push(read());
          return JSON.stringify(tops);
        })()"""
    )
    assert tops == ["2px", "2px", "1px"]
