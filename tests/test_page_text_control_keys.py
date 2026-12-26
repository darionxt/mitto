"""What keys do in the text controls of a Page that a Session opened, as Chrome 157 on Windows does it.

tests/key_cases.py says how the cases of tests/key_control_cases.js are played. docs/runtime.md, "Editing", says what a Page
does.
"""

from collections.abc import Iterator
from typing import Any

import pytest

from tests.key_cases import empty_page, unlike_chrome


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    with empty_page() as page:
        yield page


def test_keys_change_text_controls_as_in_chrome(page: Any) -> None:
    assert unlike_chrome(page, "control") == {}
