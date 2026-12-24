"""Styles that go by more than a rule and its element, as Chrome 157 has them.

tests/style_detail_cases.js has the case of the attributes that a selector compares, sibling-index() by the tree of its
sheet, what the children of a control inherit, attr() in a container query, and the margins of a frame's body. It runs
in the Page program, and on a Session for its cases with a frame, which the program has none of. What it gives is
compared with what Chrome gave for the same script, which tests/data/style_detail_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT = (_TESTS / "style_detail_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "style_detail_cases.json").read_text(encoding="utf-8"))["cases"]
_FRAME_CASES = ("a frame's margins", "a frame's margins that change", "an object's margins")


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


@pytest.fixture(scope="module")
def session_cases() -> dict[str, Any]:
    """Return what the cases gave in a Page of a Session, or skip without a Page program beside the library."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"]) as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(page.evaluate(_SCRIPT, timeout=TIMEOUT_SECONDS))
            return record


@pytest.mark.parametrize("name", [name for name in _CASES if name not in _FRAME_CASES])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


@pytest.mark.parametrize("name", _FRAME_CASES)
def test_a_case_with_a_frame_gives_what_chrome_gives(session_cases: dict[str, Any], name: str) -> None:
    assert session_cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)
