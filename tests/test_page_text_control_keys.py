"""What keys do in the text controls of a Page that a Session opened, as Chrome 157 on Windows does it.

tests/key_cases.py says how the cases of tests/key_control_cases.js are played. docs/runtime.md, "Editing", says what a Page
does.
"""

from collections.abc import Iterator
from typing import Any

import pytest

from tests.key_cases import empty_page, unlike_chrome

# What docs/runtime.md names as Known Gaps: the parts of a date or time input take no keys, and the keys that copy, cut and
# paste change nothing.
_GAPS = {
    "typing a time",
    "Control and C, Control and V in a field",
    "Control and V of a longer text than fits",
    "Control and V of two lines in a field",
    "Control and V of two lines in a text area",
}


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    with empty_page() as page:
        yield page


def test_keys_change_text_controls_as_in_chrome(page: Any) -> None:
    unlike = unlike_chrome(page, "control")
    assert {name: results for name, results in unlike.items() if name not in _GAPS} == {}
    # A gap that has gone leaves the list above.
    assert set(unlike) == _GAPS
