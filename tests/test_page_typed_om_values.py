"""The values of the CSS Typed OM that a page makes itself, as Chrome 157 has them.

tests/typed_om_value_cases.js runs in the Page program. What it gives is compared with what Chrome gave for the same
script, which tests/data/typed_om_value_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "The Typed OM", says what a Page's values do.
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
_SCRIPT = (_TESTS / "typed_om_value_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads(
    (_TESTS / "data" / "typed_om_value_cases.json").read_text(encoding="utf-8"),
)["cases"]

# Functions that stop Chrome's renderer, or use a node that calc() has none of, which a Page has to outlive.
_CHROME_CRASHES = [
    "new CSSUnitValue(1, '__qem')",
    "new CSSScale(new CSSMathSum(CSS.fr(1), CSS.fr(1)), 1)",
    "new CSSScale(new CSSMathNegate(new CSSMathProduct(CSS.fr(1), CSS.fr(1))), 1)",
]


def _run(script: str) -> str:
    """Return what `script` gives in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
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
    record: dict[str, Any] = json.loads(_run(_SCRIPT))
    return record


@pytest.mark.parametrize("name", _CASES)
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_a_product_of_many_sums_takes_no_more_than_its_error() -> None:
    # Chrome gives the same error for 16 such sums, as the recording has it, with twice the memory for each one more.
    product = "new CSSMathProduct(...Array(64).fill(new CSSMathSum(CSS.px(1), CSS.em(1))))"
    script = (
        f"(() => {{ try {{ return {product}.to('px'); }} catch (e) {{ return `${{e.name}}: ${{e.message}}`; }} }})()"
    )
    assert "TypeError" in _run(script)


@pytest.mark.parametrize("expression", _CHROME_CRASHES)
def test_what_crashes_chrome_throws(expression: str) -> None:
    script = f"(() => {{ try {{ return String({expression}); }} catch (e) {{ return e.name; }} }})()"
    assert _run(script).strip() == "TypeError"


def test_a_known_gap_gives_a_value_with_no_text() -> None:
    # docs/runtime.md, "The Typed OM": where Chrome gives 10px and a matrix(), a Page gives values that CSS has no text
    # for, of the interfaces Chrome's are of, and a transform with such a component has none either.
    script = """(() => {
        const parsed = CSSStyleValue.parse('width', '10px');
        const matrix = new CSSMatrixComponent(new DOMMatrixReadOnly());
        const transform = new CSSTransformValue([new CSSRotate(CSS.deg(1)), matrix]);
        return [Object.getPrototypeOf(parsed) === CSSStyleValue.prototype, String(parsed),
                Object.getPrototypeOf(matrix) === CSSMatrixComponent.prototype, String(matrix), matrix.is2D,
                transform.length, String(transform)].join('|');
    })()"""
    assert _run(script).strip() == "true||true||false|2|"
