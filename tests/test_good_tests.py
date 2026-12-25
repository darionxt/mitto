"""The list of tests that have caught a real error."""

import ast
from pathlib import Path

from tests.conftest import GOOD_TESTS

_ROOT = Path(__file__).parent.parent


def test_each_good_test_is_still_there() -> None:
    # One that is renamed or moved would lose its mark without a word, and could then be deleted as any other.
    there = {
        f"{name}::{node.name}"
        for name in {test.partition("::")[0] for test in GOOD_TESTS}
        if (_ROOT / name).is_file()
        for node in ast.parse((_ROOT / name).read_text(encoding="utf-8")).body
        if isinstance(node, ast.FunctionDef)
    }

    assert sorted(GOOD_TESTS - there) == []
