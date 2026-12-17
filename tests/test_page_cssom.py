"""The style sheets and rules that a page reads and changes, as Chrome 157 has them.

tests/cssom_cases.js runs in the Page program, with the sheets of style elements, and tests/cssom_loading_cases.js in a
Page whose links and @import rules load from a local server, which serves the routes of tests/data/cssom_loading_cases.json
on two ports. What each gives is compared with what Chrome gave for the same script, which the two files of tests/data
hold.

The recordings come from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "The CSSOM", says what a Page's sheets do.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"


def _read_data(name: str) -> dict[str, Any]:
    data: dict[str, Any] = json.loads((_TESTS / "data" / name).read_text(encoding="utf-8"))
    return data


_CASES: dict[str, Any] = _read_data("cssom_cases.json")["cases"]
_LOADING = _read_data("cssom_loading_cases.json")
_LOADING_CASES: dict[str, Any] = _LOADING["cases"]


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "-"],
        input=(_TESTS / "cssom_cases.js").read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.fixture(scope="module")
def loading_cases() -> dict[str, Any]:
    """Return what the loading cases gave in a Page, or skip if no Page program lies beside the native library."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, RecordingServer() as other, mitto.Session() as session:
        for each in (server, other):
            for path, (content_type, body, headers) in _LOADING["routes"].items():
                each.route(path, body.encode(), content_type, list(headers.items()))
            each.routes["/redirect.css"] = Route(b"", 302, [("Location", "sub/redirected.css")])
            each.routes["/no-response.css"] = Route(no_response=True)
        script = (_TESTS / "cssom_loading_cases.js").read_text(encoding="utf-8")
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(
                page.evaluate(f"({script})({json.dumps(other.origin)})", timeout=TIMEOUT_SECONDS)
            )
    return record


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


@pytest.mark.parametrize("name", list(_LOADING_CASES))
def test_a_loading_case_gives_what_chrome_gives(loading_cases: dict[str, Any], name: str) -> None:
    assert loading_cases[name] == _LOADING_CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)
