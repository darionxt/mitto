"""Tests of shadow trees in the Page program: attachShadow() and its checks, what a shadow root says of itself, its
tree's place in the document, its markup, cloning, and selectors in its context.

tests/shadow_dom_cases.js attaches shadow roots, moves nodes in and out of their trees and reads what each case gives or
throws. The record of what Chrome 157 gave for the same script is tests/data/shadow_dom_cases.json, taken from headless
Chrome for Testing over HTTP, as tests/data/element_cases.json was. These run where MITTO_PAGE_PROGRAM names the Page
program, as tests/test_page_elements.py does.
"""

import json
import os
import subprocess
from pathlib import Path

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "shadow_dom_cases.js"
_CHROME = _TESTS / "data" / "shadow_dom_cases.json"
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


@pytest.fixture(scope="module")
def page_cases(program: Path) -> dict[str, str]:
    """Return what each case gave in the Page program."""
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={_PAGE}", "-"],
        input=_CASES.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    cases: dict[str, str] = json.loads(result.stdout)
    return cases


def _chrome_cases() -> dict[str, str]:
    record = json.loads(_CHROME.read_text(encoding="utf-8"))
    cases: dict[str, str] = record["cases"]
    return cases


_CHROME_CASES = _chrome_cases()


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_case_gives_what_chrome_gave(page_cases: dict[str, str], name: str) -> None:
    assert page_cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(page_cases: dict[str, str]) -> None:
    assert sorted(page_cases) == sorted(_CHROME_CASES)


def test_a_manual_root_writes_no_slot_assignment_without_its_feature(program: Path) -> None:
    # As Chrome for Testing 157.0.8103.79 gave the same script with --disable-blink-features=ShadowRootSlotAssignment:
    # the root keeps its mode, but getHTML() writes no shadowrootslotassignment.
    script = (
        'const e = document.createElement("div");'
        'const r = e.attachShadow({mode: "open", serializable: true, slotAssignment: "manual"});'
        "JSON.stringify([e.getHTML({serializableShadowRoots: true}), r.slotAssignment])"
    )
    result = subprocess.run(
        [program, "--disable-blink-features=ShadowRootSlotAssignment", f"--html={_PAGE}", script],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == [
        '<template shadowrootmode="open" shadowrootserializable=""></template>',
        "manual",
    ]
