"""The geometry interfaces in a Page, as Chrome 157 gives them.

tests/geometry_interface_cases.js runs on an empty document in the Page program, and
tests/geometry_interface_session_cases.js in a Page of a Session, whose workers and frames work as Chrome's do. Each case's value is
compared with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in
tests/data/geometry_interface_cases.json: points, quads and matrices, their constructors, transforms, strings and JSON,
their structured clones, and what a worker has of them. docs/runtime.md, "What the DOM has", says what a Page does.
"""

import json
import os
import subprocess
from pathlib import Path

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "geometry_interface_cases.js"
_SESSION_CASES = _TESTS / "geometry_interface_session_cases.js"
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
# The cases that docs/runtime.md lists among the Known Gaps of the bindings, by name.
_KNOWN_GAPS = {
    "matrix: scale with undefined": "an undefined optional argument before a given one is left out, not converted",
}
_RECORD = json.loads((_TESTS / "data" / "geometry_interface_cases.json").read_text(encoding="utf-8"))
_CHROME_CASES: dict[str, str] = _RECORD["cases"]
_CHROME_SESSION_CASES: dict[str, str] = _RECORD["session_cases"]


def _run_in_program(script: str) -> str:
    """Return what `script` gave in the Page program at the case page, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={_PAGE}", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case of the window gave in the Page program."""
    page_cases: dict[str, str] = json.loads(_run_in_program(_CASES.read_text(encoding="utf-8")))
    return page_cases


@pytest.fixture(scope="module")
def session_cases() -> dict[str, str]:
    """Return what each case of workers and frames gave in a Page of a Session, or skip if there is no Page program beside the
    library."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"]) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: str = page.evaluate(_SESSION_CASES.read_text(encoding="utf-8"), timeout=TIMEOUT_SECONDS)
    page_cases: dict[str, str] = json.loads(record)
    return page_cases


@pytest.mark.parametrize(
    "name",
    [
        pytest.param(name, marks=pytest.mark.xfail(reason=_KNOWN_GAPS[name], strict=True))
        if name in _KNOWN_GAPS
        else name
        for name in _CHROME_CASES
    ],
)
def test_a_geometry_interface_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


@pytest.mark.parametrize("name", list(_CHROME_SESSION_CASES))
def test_a_case_of_workers_and_frames_gives_what_chrome_gives(session_cases: dict[str, str], name: str) -> None:
    assert session_cases.get(name) == _CHROME_SESSION_CASES[name]


def test_the_page_runs_every_case_of_workers_and_frames_that_chrome_ran(session_cases: dict[str, str]) -> None:
    assert list(session_cases) == list(_CHROME_SESSION_CASES)


def test_a_perspective_of_none_in_a_string_is_no_perspective() -> None:
    # Chrome 157's renderer crashes on it, so Chrome gave no value to record: a Page takes it as the CSS Transforms spec
    # does, as perspective(none) is in a style.
    script = """JSON.stringify([
      new DOMMatrix("perspective(none)"),
      new DOMMatrix([1, 2, 3, 4, 5, 6]).setMatrixValue("perspective(none) translateX(1px)"),
    ].map((m) => Array.from(m.toFloat64Array()).join(",")))"""
    identity = "1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1"
    assert json.loads(_run_in_program(script)) == [identity, "1,0,0,0,0,1,0,0,0,0,1,0,1,0,0,1"]
