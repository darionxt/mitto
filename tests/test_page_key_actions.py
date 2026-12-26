"""What the keys do by themselves in a Page that a Session opened, as Chrome 157 on Windows does it.

tests/key_cases.py says how the cases of tests/key_action_cases.js are played. docs/runtime.md, "Input", says what a Page
does.
"""

from collections.abc import Iterator
from typing import Any

import pytest

from tests.key_cases import empty_page, unlike_chrome

_TIMEOUT_SECONDS = 60


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    with empty_page() as page:
        yield page


def test_the_keys_do_what_they_do_in_chrome(page: Any) -> None:
    assert unlike_chrome(page, "action") == {}


def test_control_and_a_in_a_text_field_leaves_the_document_around_it(page: Any) -> None:
    script = """(() => {
      document.body.innerHTML = `<p>text around</p><input id="a" value="field">`;
      window.targets = [];
      addEventListener("selectstart", (event) => targets.push(event.target.nodeName));
      document.getElementById("a").focus();
    })()"""
    page.evaluate(script, timeout=_TIMEOUT_SECONDS)
    page.press("Control+a", timeout=_TIMEOUT_SECONDS)
    left = page.evaluate('[targets.includes("BODY"), getSelection().containsNode(document.querySelector("p"), true)]')
    assert left == [False, False]
