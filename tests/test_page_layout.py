"""The sizes that layout gives the boxes of a page, as getComputedStyle() has them, against Chrome 157.

tests/layout_cases.js and tests/inline_cases.js run in the Page program, and what each gives is compared with what
Chrome gave for the same script, which tests/data/layout_cases.json and tests/data/inline_cases.json hold.

The recordings come from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "Layout", says how a Page lays a document out and what it cannot lay out yet.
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
# That of the window in which Chrome ran the script.
_VIEWPORT = "756x413"
_RECORDINGS = ("layout", "inline")
_CASES: dict[str, dict[str, Any]] = {
    recording: json.loads((_TESTS / "data" / f"{recording}_cases.json").read_text(encoding="utf-8"))["cases"]
    for recording in _RECORDINGS
}
# Two floats that fit beside each other in the window, but not beside its scrollbar. One is lower than the window, two
# are higher. No innerWidth comes before them, as Chrome lays a page out that has no layout yet when a script reads it.
_FLOATS = """
document.body.style.margin = 0;
document.body.innerHTML = '<div style="float: left; width: calc(50vw - 3px); height: 70vh"></div>'.repeat(2);
"""
_LAY_OUT = "getComputedStyle(document.body).width;"
# The statements, and how much of the window's width the body lacks after them.
_FIRST_LAYOUTS = {
    "first layout": (_FLOATS, 15),
    "after a layout": (_LAY_OUT + _FLOATS, 0),
    "kept by a later layout": (_FLOATS + _LAY_OUT + "document.body.style.paddingTop = '1px';", 15),
    "overflow hidden": ("document.documentElement.style.overflow = 'hidden';" + _FLOATS, 0),
}


def _evaluate(program: str, script: str) -> Any:
    """Return what `script` gives as JSON in the Page program."""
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


@functools.cache
def _run(program: str, recording: str) -> dict[str, Any]:
    """Return what the cases of one script give in the Page program."""
    record: dict[str, Any] = _evaluate(program, (_TESTS / f"{recording}_cases.js").read_text(encoding="utf-8"))
    return record


@pytest.fixture(scope="module")
def program() -> str:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return path


@pytest.mark.parametrize(
    ("recording", "name"), [(recording, name) for recording in _CASES for name in _CASES[recording]]
)
def test_a_case_gives_what_chrome_gives(program: str, recording: str, name: str) -> None:
    assert _run(program, recording)[name] == _CASES[recording][name]


@pytest.mark.parametrize("recording", _RECORDINGS)
def test_the_cases_are_those_of_the_recording(program: str, recording: str) -> None:
    assert list(_run(program, recording)) == list(_CASES[recording])


def test_the_first_style_of_a_document_that_goes_by_a_size_is_a_pseudo_elements(program: str) -> None:
    # It has the document laid out, as every later one does. Chrome gives the same.
    tops = _evaluate(
        program,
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
        })()""",
    )
    assert tops == ["2px", "2px", "1px"]


@pytest.mark.parametrize("name", list(_FIRST_LAYOUTS))
def test_the_first_layout_starts_with_the_scrollbar_of_the_window(program: str, name: str) -> None:
    # The values are those of Chrome for Testing 157.0.8103.79 on macOS, headless, with a page for each, twice the same.
    statements, expected = _FIRST_LAYOUTS[name]
    missing = _evaluate(program, f"{statements} innerWidth - parseFloat(getComputedStyle(document.body).width)")
    assert missing == expected
