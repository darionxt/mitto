"""Where layout breaks boxes across columns, as scripts read their places and sizes, against Chrome 157.

tests/column_cases.js runs in the Page program, once in a document in standards mode and once in one in quirks mode. What
it gives is compared with what Chrome gave for the same script, which tests/data/column_cases.json holds for both.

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
# The start of each document, by its mode.
_DOCUMENTS = {"standards": "<!DOCTYPE html><body>", "quirks": "<body>"}
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "column_cases.json").read_text(encoding="utf-8"))


@pytest.fixture(scope="module")
def cases() -> dict[str, dict[str, Any]]:
    """Return what the cases gave in the Page program in each mode, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    script = (_TESTS / "column_cases.js").read_text(encoding="utf-8")
    records: dict[str, dict[str, Any]] = {}
    for mode, document in _DOCUMENTS.items():
        result = subprocess.run(
            [program, f"--html={document}", f"--viewport={_VIEWPORT}", "-"],
            input=script,
            capture_output=True,
            encoding="utf-8",
            timeout=TIMEOUT_SECONDS,
            check=False,
        )
        assert (result.returncode, result.stderr) == (0, "")
        records[mode] = json.loads(result.stdout)
    return records


@pytest.mark.parametrize(("mode", "name"), [(mode, name) for mode in _DOCUMENTS for name in _CASES[mode]])
def test_a_case_gives_what_chrome_gives(cases: dict[str, dict[str, Any]], mode: str, name: str) -> None:
    assert cases[mode][name] == _CASES[mode][name]


@pytest.mark.parametrize("mode", list(_DOCUMENTS))
def test_the_cases_are_those_of_the_recording(cases: dict[str, dict[str, Any]], mode: str) -> None:
    assert list(cases[mode]) == list(_CASES[mode])
