"""Tests of a paint worklet's global scope in the Page program.

These run where MITTO_PAGE_PROGRAM names the Page program, as tests/test_page_program.py does. tests/paint_worklet_cases.js
runs in the program's --paint-worklet, a paint worklet's context beside its window's, and what it says is compared with
what Chrome 157.0.8103.79 said in a module of CSS.paintWorklet, which tests/data/paint_worklet_cases.json keeps.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_WRONG_ARGUMENTS = 2
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "paint_worklet_cases.js"
_CHROME: list[list[Any]] = json.loads((_TESTS / "data" / "paint_worklet_cases.json").read_text(encoding="utf-8"))[
    "said"
]


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _run(program: Path, *arguments: str, stdin: str | None = None) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [program, *arguments],
        input=stdin,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )


@pytest.fixture(scope="module")
def said(program: Path) -> dict[str, list[Any]]:
    """What the script says in the worklet, by the name of each case."""
    result = _run(program, "--paint-worklet", "-", stdin=_CASES.read_text(encoding="utf-8"))
    assert (result.returncode, result.stderr) == (0, "")
    return {name: values for name, *values in json.loads(result.stdout)}


@pytest.mark.parametrize(
    ("name", "values"), [(name, values) for name, *values in _CHROME], ids=[name for name, *_ in _CHROME]
)
def test_a_paint_worklets_scope_says_what_chromes_does(
    said: dict[str, list[Any]], name: str, values: list[Any]
) -> None:
    assert said[name] == values


def test_a_worklet_has_no_document_to_build(program: Path) -> None:
    result = _run(program, "--paint-worklet", "--html=<p>", "1")

    assert result.returncode == _WRONG_ARGUMENTS


@pytest.mark.parametrize(
    "options", [("--worker", "--paint-worklet"), ("--paint-worklet", "--worker")], ids=["worker-first", "worklet-first"]
)
def test_a_script_runs_in_one_kind_of_scope(program: Path, options: tuple[str, str]) -> None:
    result = _run(program, *options, "1")

    assert result.returncode == _WRONG_ARGUMENTS
    assert result.stderr.startswith("usage: ")


def test_a_worklet_imports_nothing_by_a_call(program: Path) -> None:
    # What Chrome 157.0.8103.79 said in a module of CSS.paintWorklet.
    script = "import('https://a.test/a.js').catch((e) => JSON.stringify([e.name, e.message]))"

    result = _run(program, "--paint-worklet", script)

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == ["TypeError", "import() is disallowed on WorkletGlobalScope."]
