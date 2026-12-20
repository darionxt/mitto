"""The members of at-rules such as @container, @counter-style and @font-feature-values, as Chrome 157 has them.

tests/cssom_more_rules_cases.js runs in the Page program, and on a Session for its case with a frame, which the program
has none of. What it gives is compared with what Chrome gave for the same script, which
tests/data/cssom_more_rules_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "The CSSOM", says what a Page's rules do.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT = (_TESTS / "cssom_more_rules_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads(
    (_TESTS / "data" / "cssom_more_rules_cases.json").read_text(encoding="utf-8"),
)["cases"]
_FRAME_CASES = ["the realms of what they give"]


def _run(script: str) -> subprocess.CompletedProcess[str]:
    """Run a script in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program."""
    result = _run(_SCRIPT)
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.mark.parametrize("name", [name for name in _CASES if name not in _FRAME_CASES])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_the_cases_with_a_frame_give_what_chrome_gives() -> None:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session() as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(page.evaluate(_SCRIPT, timeout=TIMEOUT_SECONDS))
    assert {name: record[name] for name in _FRAME_CASES} == {name: _CASES[name] for name in _FRAME_CASES}


def test_a_counter_style_without_a_sheet_takes_a_change() -> None:
    # Chrome's renderer crashes here, so that no recording has it.
    result = _run(
        """
        const style = document.createElement('style');
        style.textContent = '@counter-style a { symbols: b }';
        document.head.append(style);
        const rule = style.sheet.cssRules[0];
        style.sheet.deleteRule(0);
        rule.name = 'c';
        rule.symbols = 'd';
        rule.cssText
        """
    )
    assert (result.returncode, result.stdout.strip(), result.stderr) == (0, "@counter-style c { symbols: d; }", "")
