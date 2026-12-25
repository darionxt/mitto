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


@functools.cache
def _run(program: str, recording: str) -> dict[str, Any]:
    """Return what the cases of one script give in the Page program."""
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", f"--viewport={_VIEWPORT}", "-"],
        input=(_TESTS / f"{recording}_cases.js").read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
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
