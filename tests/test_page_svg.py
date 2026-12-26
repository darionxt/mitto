"""The boxes and the geometry of SVG elements in a page, against Chrome 157.

tests/svg_cases.js runs in the Page program, and what it gives is compared with what Chrome gave for the same script,
which tests/data/svg_cases.json holds. The program's own window has no frame, so nothing in it takes the focus: the case
of the focus counts in a Page that a Session opened.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "SVG", says what the members read and what they cannot read yet.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
# That of the window in which Chrome ran the script.
_VIEWPORT = "756x413"
_SCRIPT = (_TESTS / "svg_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "svg_cases.json").read_text(encoding="utf-8"))["cases"]

_FOCUS_CASE = "focus in an icon"

# What a Page gives in place of Chrome's values: these elements have no box yet.
_KNOWN_GAPS: dict[str, dict[str, str | bool]] = {
    "sprites without a box": {"use": "0x0"},
    # What is in a foreignObject has no viewport.
    "lengths of elements in an icon": {"in_foreign": "0 0 0 0"},
    _FOCUS_CASE: dict.fromkeys(("text", "tspan", "image", "use", "foreign"), False),
}


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases give in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", f"--viewport={_VIEWPORT}", "-"],
        input=_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.mark.parametrize("name", [name for name in _CASES if name != _FOCUS_CASE])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name] | _KNOWN_GAPS.get(name, {})


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_the_elements_of_an_icon_have_the_focus_as_in_chrome() -> None:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    with mitto.Session() as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        cases: dict[str, Any] = json.loads(page.evaluate(_SCRIPT, timeout=TIMEOUT_SECONDS))
    assert cases[_FOCUS_CASE] == _CASES[_FOCUS_CASE] | _KNOWN_GAPS[_FOCUS_CASE]
