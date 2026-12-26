"""What the keys do by themselves in a Page that a Session opened, as Chrome 157 on Windows does it.

tests/key_cases.py says how the cases of tests/key_action_cases.js are played. docs/runtime.md, "Input", says what a Page
does.
"""

from collections.abc import Iterator
from typing import Any

import pytest

from tests.key_cases import empty_page, unlike_chrome

_TIMEOUT_SECONDS = 60
# What docs/runtime.md names as a Known Gap: no key edits a text field yet, so Enter fires no beforeinput in one.
_GAPS = {"Enter in a search field of a form", "Enter in a search field without a form"}


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    with empty_page() as page:
        yield page


def test_the_keys_do_what_they_do_in_chrome(page: Any) -> None:
    unlike = unlike_chrome(page, "action")
    assert {name: results for name, results in unlike.items() if name not in _GAPS} == {}
    # A gap that has gone leaves the list above.
    assert set(unlike) == _GAPS


def test_tasks_wait_for_the_frame_that_a_key_asked_for(page: Any) -> None:
    script = """addEventListener("keydown", () => {
      const first = [];
      firsts.push(first);
      setTimeout(() => first.push("timer"));
      scheduler.postTask(() => first.push("task"), { priority: "user-blocking" });
      const channel = new MessageChannel();
      channel.port1.onmessage = () => first.push("message");
      channel.port2.postMessage(null);
      requestAnimationFrame(() => first.push("frame"));
    })"""
    page.evaluate(f"window.firsts = []; {script}", timeout=_TIMEOUT_SECONDS)
    for _ in range(5):
        page.press("a", timeout=_TIMEOUT_SECONDS)
    page.evaluate(
        "(async () => { while (firsts.some((first) => first.length < 4)) await new Promise((r) => setTimeout(r, 10)); })()",
        timeout=_TIMEOUT_SECONDS,
    )
    # They wait for 50 ms at most, and a busy machine may start a frame later than that.
    assert page.evaluate("firsts.filter(([first]) => first === 'frame').length", timeout=_TIMEOUT_SECONDS) >= 3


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
