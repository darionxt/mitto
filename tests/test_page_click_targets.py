"""What a click does in a Page that a Session opened by what it meets in a summary or in an editing host, as in Chrome 157.

tests/click_target_cases.js has the cases, and tests/data/click_target_cases.json what Chrome for Testing 157.0.8103.79 on
Windows gave for each at the same empty page, its mouse played through the DevTools protocol. docs/runtime.md, "Input", says
what a Page does.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

from tests.key_cases import empty_page

_TIMEOUT = 30
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "click_target_cases.js").read_text(encoding="utf-8")
_CHROME: dict[str, str] = json.loads((_TESTS / "data" / "click_target_cases.json").read_text(encoding="utf-8"))["cases"]


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    with empty_page() as page:
        page.evaluate(_CASES, timeout=_TIMEOUT)
        yield page


def _click(page: Any, name: str) -> str:
    x, y = json.loads(page.evaluate(f"clickCases.start({json.dumps(name)})", timeout=_TIMEOUT))
    page.mouse.move([(x, y, 0)], timeout=_TIMEOUT)
    page.evaluate("clickCases.settled()", timeout=_TIMEOUT)
    page.mouse.down(timeout=_TIMEOUT)
    page.evaluate("clickCases.settled()", timeout=_TIMEOUT)
    page.mouse.up(timeout=_TIMEOUT)
    page.evaluate("clickCases.settled()", timeout=_TIMEOUT)
    result: str = page.evaluate("clickCases.result()", timeout=_TIMEOUT)
    return result


def test_a_click_does_what_it_does_in_chrome(page: Any) -> None:
    names: list[str] = json.loads(page.evaluate("clickCases.names()", timeout=_TIMEOUT))
    assert names == list(_CHROME)
    assert {name: _click(page, name) for name in names} == _CHROME
