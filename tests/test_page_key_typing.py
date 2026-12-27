"""What keys do to editable text in a Page that a Session opened, as Chrome 157 on Windows does it.

The cases of a paragraph with the host of a shadow tree come from Chrome for Testing 157 on a Mac. tests/key_cases.py
says how the cases of tests/key_edit_cases.js are played. docs/runtime.md, "Editing", says what a Page
does.
"""

from collections.abc import Iterator
from typing import Any

import pytest

from tests.key_cases import empty_page, unlike_chrome

# What docs/runtime.md names as Known Gaps.
_GAPS = {
    # A paragraph that joins another one looks like that one.
    "Backspace in a text that is styled",
    # What is typed next keeps no style of a deleted text.
    "Backspace of all of an inline element",
    # The commands that format do nothing.
    "Control and B and a letter",
    "Control and B of a range",
    # A copy has no HTML, so a paste in rich text puts in the lines of its text.
    "Control and C, Control and V",
    "Control and V of a bold text",
    "Control and V of two paragraphs",
    "Control and X, Control and V",
}


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    with empty_page() as page:
        yield page


def test_typing_changes_a_text_as_in_chrome(page: Any) -> None:
    unlike = unlike_chrome(page, "edit")
    assert {name: results for name, results in unlike.items() if name not in _GAPS} == {}
    # A gap that has gone leaves the list above.
    assert set(unlike) == _GAPS
