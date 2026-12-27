"""document.execCommand() and the queries beside it in a Page that a Session opened, as Chrome 157 gives them.

tests/exec_command_cases.js runs in a Page at an empty page that a local server gives, after
tests/edit_command_harness.js, whose markup and selections it uses, and each case's value is compared with what Chrome
157.0.8103.39 on Windows gave for the same script on the same page, in tests/data/exec_command_cases.json: which
commands are supported and enabled for a selection, their states and values, what a command returns, the events that it
fires and what it leaves, in text fields too, and errors. What becomes of a control whose paragraph joins another one is
in this file, as Chrome for Testing 157 gave it on a Mac. docs/runtime.md, "Editing", says what a Page does.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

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
# Joins a paragraph with the one before it, whose control a script has changed, and gives the paragraph and what the
# control has then.
_JOIN_SCRIPT = """(markup, change) => {
  document.body.innerHTML = `<div contenteditable><p>a</p><p>b${markup}c</p></div>`;
  const host = document.body.firstChild;
  host.focus();
  change(host.querySelector("input:last-of-type, textarea, select"));
  getSelection().collapse(host.lastChild.firstChild, 0);
  document.execCommand("delete");
  const { checked, indeterminate, value, selectedIndex, validationMessage } =
    host.querySelector("input:last-of-type, textarea, select");
  return JSON.stringify([host.innerHTML, { checked, indeterminate, value, selectedIndex, validationMessage }]);
}"""
# What Chrome for Testing 157.0.8103.79 gave on a Mac: the markup, the change, the paragraph, and the control.
_MOVED_CONTROLS: list[tuple[str, str, str, dict[str, Any]]] = [
    (
        '<input type="checkbox">',
        "(c) => { c.checked = true; c.indeterminate = true; }",
        '<input type="checkbox">',
        {"checked": False, "indeterminate": False, "value": "on", "validationMessage": ""},
    ),
    (
        '<input type="checkbox" checked="">',
        "(c) => { c.checked = false; }",
        '<input type="checkbox" checked="">',
        {"checked": True, "indeterminate": False, "value": "on", "validationMessage": ""},
    ),
    (
        '<input value="x">',
        "(c) => { c.value = 'typed'; }",
        '<input value="x">',
        {"checked": False, "indeterminate": False, "value": "x", "validationMessage": ""},
    ),
    (
        "<input>",
        "(c) => { c.value = 'typed'; c.setCustomValidity('bad'); }",
        "<input>",
        {"checked": False, "indeterminate": False, "value": "", "validationMessage": ""},
    ),
    (
        '<input type="range" min="0" max="9">',
        "(c) => { c.value = '2'; }",
        '<input type="range" min="0" max="9">',
        {"checked": False, "indeterminate": False, "value": "5", "validationMessage": ""},
    ),
    (
        "<textarea>x</textarea>",
        "(c) => { c.value = 'typed'; }",
        "<textarea></textarea>",
        {"value": "", "validationMessage": ""},
    ),
    (
        "<select><option>x</option><option>y</option></select>",
        "(c) => { c.selectedIndex = 1; }",
        "<select><option>x</option><option>y</option></select>",
        {"value": "x", "selectedIndex": 0, "validationMessage": ""},
    ),
]
# Runs insertHTML with a text and an image in places that take no text, and then in those that take the text alone, and
# gives what is left in each. An image that was asked for puts the name of its place into `seen`, as it is none.
_IMAGES_SCRIPT = """(() => {
  window.seen = [];
  const left = {};
  const run = (name, body) => {
    document.body.innerHTML = body;
    const place = document.body.firstChild;
    place.focus();
    if (place.setSelectionRange) place.setSelectionRange(1, 1);
    else getSelection().collapse(place.firstChild, 1);
    const markup = `x<img src="/${name}.png" onerror="seen.push('${name}')">`;
    const returned = document.execCommand("insertHTML", false, markup);
    left[name] = `${returned} ${place.value ?? place.innerHTML}`;
  };
  run("read-only", '<input value="ab" readonly>');
  run("not-editable", "<div tabindex=0>ab</div>");
  run("plain", '<div contenteditable="plaintext-only">ab</div>');
  run("input", '<input value="ab">');
  run("textarea", "<textarea>ab</textarea>");
  return JSON.stringify(left);
})()"""
_SEEN_SCRIPT = """new Promise((resolve) => {
  const look = () => (seen.length < 3 ? setTimeout(look, 10) : resolve(JSON.stringify(seen.sort())));
  look();
})"""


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


def test_a_control_that_moves_with_its_paragraph_starts_anew(native_library: Any) -> None:
    with empty_page() as page:
        for markup, change, moved, control in _MOVED_CONTROLS:
            result = page.evaluate(f"({_JOIN_SCRIPT})({json.dumps(markup)}, {change})", timeout=_TIMEOUT_SECONDS)
            assert json.loads(result) == [f"<p>ab{moved}c</p>", control], markup


def test_insert_html_asks_for_an_image_that_does_not_go_in(native_library: Any) -> None:
    """Chrome for Testing 157.0.8103.79 on a Mac did so too: the markup is parsed in the document."""
    with empty_page() as page:
        left = json.loads(page.evaluate(_IMAGES_SCRIPT, timeout=_TIMEOUT_SECONDS))
        assert left == {
            "read-only": "false ab",
            "not-editable": "false ab",
            "plain": "true axb",
            "input": "true axb",
            "textarea": "true axb",
        }
        assert json.loads(page.evaluate(_SEEN_SCRIPT, timeout=_TIMEOUT_SECONDS)) == ["input", "plain", "textarea"]
