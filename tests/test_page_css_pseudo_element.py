"""Element.pseudo() and CSSPseudoElement, as Chrome 157 has them.

tests/css_pseudo_element_cases.js runs in the Page program. What it gives is compared with what Chrome gave for the
same script, which tests/data/css_pseudo_element_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "The CSSOM", says what a Page's objects of pseudo-elements do.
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
_SCRIPT = (_TESTS / "css_pseudo_element_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads(
    (_TESTS / "data" / "css_pseudo_element_cases.json").read_text(encoding="utf-8"),
)["cases"]


def _run_page_program(script: str, *flags: str) -> str:
    """Return what the Page program prints for `script`, or skip if the environment names no program."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, *flags, "--html=<!DOCTYPE html><body>", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program."""
    record: dict[str, Any] = json.loads(_run_page_program(_SCRIPT))
    return record


@pytest.mark.parametrize("name", _CASES)
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_an_object_lasts_as_long_as_something_holds_it() -> None:
    # An element keeps the objects of its pseudo-elements weakly, as in Blink, and each keeps the one that it is on.
    # gc() is V8's, which --expose-gc gives the Page program. Chrome for Testing gave the same with that flag.
    script = """(async () => {
        const element = document.body;
        let gone;
        let old;
        let parent;
        let control;
        (() => {
            gone = new WeakRef(element.pseudo('::before'));
            old = element.pseudo('::view-transition-old(a)');
            parent = new WeakRef(old.parent);
            control = new WeakRef({});
        })();
        await new Promise((resolve) => setTimeout(resolve));
        gc();
        await new Promise((resolve) => setTimeout(resolve));
        gc();
        return [
            gone.deref() === undefined,
            parent.deref() !== undefined && parent.deref() === old.parent,
            element.pseudo('::view-transition-old(a)') === old,
            control.deref() === undefined,
        ].join();
    })()"""
    assert _run_page_program(script, "--js-flags=--expose-gc") == "true,true,true,true\n"
