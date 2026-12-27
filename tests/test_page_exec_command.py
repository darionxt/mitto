"""document.execCommand() and the queries beside it in a Page that a Session opened, as Chrome 157 gives them.

tests/exec_command_cases.js runs in a Page at an empty page that a local server gives, after
tests/edit_command_harness.js, whose markup and selections it uses, and each case's value is compared with what Chrome
157.0.8103.39 on Windows gave for the same script on the same page, in tests/data/exec_command_cases.json: which
commands are supported and enabled for a selection, their states and values, what a command returns, the events that it
fires and what it leaves, in text fields too, and errors. docs/runtime.md, "Editing", says what a Page does.
"""

import json
from collections.abc import Iterator
from pathlib import Path

import pytest

from mitto import _native
from tests.key_cases import empty_page

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_HARNESS = (_TESTS / "edit_command_harness.js").read_text(encoding="utf-8")
_SCRIPT = (_TESTS / "exec_command_cases.js").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "exec_command_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


@pytest.fixture(scope="module")
def cases() -> Iterator[dict[str, str]]:
    """Yield what each case gave in a Page, or skip without the library and a Page program."""
    if _native.find_library() is None:
        pytest.skip("no native library")
    # The script's value is what stands after its comment.
    value = _SCRIPT[_SCRIPT.index("(() => {") :]
    with empty_page() as page:
        yield json.loads(page.evaluate(f"(() => {{ {_HARNESS}\nreturn {value}; }})()", timeout=_TIMEOUT_SECONDS))


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_command_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases[name] == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
