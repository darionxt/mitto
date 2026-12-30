"""What a press of the mouse leaves behind in a Page that a Session opened, as in Chrome 157.

Where the keys scroll from afterwards, whether the focus that it gave shows a ring, whether the activation that it gave
the page is used up, and what gets the mouse until the button is up. tests/mouse_press_cases.js has the cases, and
tests/data/mouse_press_cases.json what Chrome for Testing 157.0.8103.79 on Windows gave for each at the same empty page,
its input played through the DevTools protocol. docs/runtime.md, "Input", says what a Page does.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

from tests.key_cases import empty_page

_TIMEOUT = 30
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "mouse_press_cases.js").read_text(encoding="utf-8")
_CHROME: dict[str, str] = json.loads((_TESTS / "data" / "mouse_press_cases.json").read_text(encoding="utf-8"))["cases"]


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    with empty_page() as page:
        page.evaluate(_CASES, timeout=_TIMEOUT)
        yield page


def _play(page: Any, step: str) -> None:
    what, _, which = step.partition(" ")
    if what == "do":
        page.evaluate("pressCases.act()", timeout=_TIMEOUT)
    elif what == "key":
        page.press(which, timeout=_TIMEOUT)
    else:
        x, y = json.loads(page.evaluate(f"pressCases.place({json.dumps(which)})", timeout=_TIMEOUT))
        page.mouse.move([(x, y, 0)], timeout=_TIMEOUT)
        if what != "up":
            page.mouse.down(timeout=_TIMEOUT)
        if what != "down":
            page.mouse.up(timeout=_TIMEOUT)


def _run(page: Any, name: str) -> str:
    for step in json.loads(page.evaluate(f"pressCases.start({json.dumps(name)})", timeout=_TIMEOUT)):
        _play(page, step)
        page.evaluate("pressCases.settled()", timeout=_TIMEOUT)
    result: str = page.evaluate("pressCases.result()", timeout=_TIMEOUT)
    return result


def test_a_press_leaves_behind_what_it_leaves_in_chrome(page: Any) -> None:
    names: list[str] = json.loads(page.evaluate("pressCases.names()", timeout=_TIMEOUT))
    assert names == list(_CHROME)
    assert {name: _run(page, name) for name in names} == _CHROME
