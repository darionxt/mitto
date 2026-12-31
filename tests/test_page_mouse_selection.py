"""What a Page's mouse selects from Python, through both APIs, as Chrome 157 on Windows does it: a caret, a word, a
paragraph, with Shift, by a drag, in text fields, what neither a press nor a drag selects, and which clicks on a label
its control gets while something is selected.

The places are found by the text, so no font's widths matter. docs/runtime.md, "Input", says what a Page does.
"""

import http.server
import threading
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._input import button_samples
from tests.local_server import QuietServer

_TIMEOUT = 30

_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; height: 600px; font: 30px/40px Arial; }
  p, ul { margin: 0; }
  input { position: absolute; top: 200px; left: 0; width: 400px; height: 40px; margin: 0; padding: 0; border: 0;
    font: inherit; }
</style>
<script>
  const log = [];
  function nameOf(node) { return node.id || node.localName || node.nodeName; }
  for (const type of ["mousedown", "mouseup", "click", "dblclick", "selectstart", "select"]) {
    addEventListener(type, (event) => log.push(`${type} ${nameOf(event.target)}`), true);
  }
  addEventListener("contextmenu", (event) => event.preventDefault());
  // A place in the text of an element or a field, `part` of the way into the character at `offset`, from the side that
  // the text comes from, or behind the last one.
  function placeOf(name, offset, part) {
    let element = document.getElementById(name);
    const field = "value" in element ? element : null;
    if (field) {
      element = document.createElement("span");
      element.textContent = field.value;
      element.style.cssText = "position: absolute; top: 200px; left: 0; white-space: pre";
      document.body.append(element);
    }
    const text = document.createTreeWalker(element, NodeFilter.SHOW_TEXT).nextNode();
    const isEnd = offset === text.length;
    const range = new Range();
    range.setStart(text, isEnd ? offset - 1 : offset);
    range.setEnd(text, isEnd ? offset : offset + 1);
    const box = range.getBoundingClientRect();
    if (field) element.remove();
    const across = /[\\u05d0-\\u05ea]/.test(range.toString()) ? 1 - part : part;
    return [Math.round(isEnd ? box.right + 4 : box.left + box.width * across), Math.round(box.top + box.height / 2)];
  }
  // The anchor and the focus, or what a field has selected.
  function selected() {
    const field = document.activeElement;
    if (field.selectionStart !== undefined && field.selectionStart !== null) {
      return `${field.selectionStart}-${field.selectionEnd} ${field.selectionDirection}`;
    }
    const {type, anchorNode, anchorOffset, focusNode, focusOffset} = getSelection();
    const at = (node, offset) => `${nameOf(node.nodeType === Node.TEXT_NODE ? node.parentNode : node)}/${offset}`;
    return type === "None" ? type : `${at(anchorNode, anchorOffset)} ${at(focusNode, focusOffset)}`;
  }
  function settled() {
    return new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(done, 0))));
  }
</script><body>BODY</body>"""


@dataclass(frozen=True)
class Case:
    """What the mouse selects in a page, and the events that come with it.

    Attributes:
        body: What the page's body holds.
        steps: What happens, in turn: a place that the mouse moves to, in the viewport or in a text ("at p 3"; "at p 3 .9"
            is further into that character), a button that goes down ("+left") or comes up ("-left"), several of them in
            one input ("+left -left"), since a page counts clicks by the time between them, a key that does
            ("keydown Shift", "keyup Shift"), "look" for what is selected by then, or "settled" for two frames.
        selected: What each "look" gives, and the end.
        log: The events, each with its target.
    """

    body: str
    steps: Sequence[tuple[int, int] | str]
    selected: Sequence[str]
    log: Sequence[str]


# One pixel.
_IMAGE = "data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7"
_CLICK: Sequence[str] = ("+left", "-left")
_DOUBLE_CLICK = "+left -left +left -left"
_TRIPLE_CLICK = f"{_DOUBLE_CLICK} +left -left"
_TWO = '<p id="p">alpha beta gamma</p><p id="q">one two</p>'
_EDITABLE = f"<div contenteditable>{_TWO}</div>"
_FIELD = '<p id="p">alpha beta gamma</p><input id="field" value="alpha beta">'
# What a press that selects logs, and the click that it ends as.
_DOWN = ["mousedown p", "selectstart #text"]
_UP = ["mouseup p", "click p"]
_FIELD_CLICK = ["mousedown field", "mouseup field", "click field"]
_BIDI = '<p id="p">abc \u05d0\u05d1\u05d2 def</p>'
_LABEL = """<p id="p">one two</p><label id="l" for="c">alpha beta</label><input id="c" type="checkbox"><script>
  c.onfocus = () => log.push("focus c");
  c.onchange = () => log.push("change c");
</script>"""
_SELECT_P = "getSelection().selectAllChildren(p);"
# What a press on the label's text logs, and the click that it ends as.
_LABEL_DOWN = ["mousedown l", "selectstart #text"]
_LABEL_UP = ["mouseup l", "click l"]
_CHECKED = ["click c", "change c"]

CASES: Mapping[str, Case] = {
    "a click": Case(_TWO, ["at p 2", "+left", "look", "-left"], ["p/2 p/2"] * 2, [*_DOWN, *_UP]),
    "a click behind the text": Case(_TWO, ["at p 16", *_CLICK], ["p/16 p/16"], ["mousedown p", "selectstart p", *_UP]),
    # On Windows the word has the space behind it, but not the one before.
    "a double click": Case(
        _TWO,
        ["at p 7", "+left -left +left", "look", "-left"],
        ["p/6 p/11"] * 2,
        [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p"],
    ),
    "a double click on the last word": Case(
        _TWO, ["at p 12", _DOUBLE_CLICK], ["p/11 p/16"], [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p"]
    ),
    # A paragraph has the break behind it.
    "a triple click": Case(
        _TWO,
        ["at p 7", _TRIPLE_CLICK],
        ["p/0 q/0"],
        [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p", *_DOWN, *_UP],
    ),
    "Shift and a click": Case(
        _TWO,
        ["at p 2", *_CLICK, "keydown Shift", "at p 12", *_CLICK, "look", "at p 7", *_CLICK, "keyup Shift"],
        ["p/2 p/12", "p/2 p/7"],
        [*_DOWN, *_UP] * 3,
    ),
    "Shift and a click before the anchor": Case(
        _TWO,
        ["at p 7", *_CLICK, "keydown Shift", "at p 12", *_CLICK, "at p 2", *_CLICK, "keyup Shift"],
        ["p/7 p/2"],
        [*_DOWN, *_UP] * 3,
    ),
    "Shift and a click after a double click": Case(
        _TWO,
        ["at p 7", _DOUBLE_CLICK, "keydown Shift", "at p 12", *_CLICK, "look", "at p 2", *_CLICK, "keyup Shift"],
        ["p/6 p/16", "p/10 p/0"],
        [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p", *_DOWN, *_UP, *_DOWN, *_UP],
    ),
    # The press moves the caret, and neither the moves nor the release do. As Chrome for Testing 157.0.8103.79 gave on
    # macOS, and as selection/contenteditable/modifying-selection-with-non-primary-mouse-button.tentative.html of
    # web-platform-tests has it.
    "the middle button": Case(
        _EDITABLE,
        ["at p 2", *_CLICK, "look", "at q 3", "+middle", "look", "at p 7", "-middle"],
        ["p/2 p/2", "q/3 q/3", "q/3 q/3"],
        [*_DOWN, *_UP, "mousedown q", "selectstart #text", "mouseup p"],
    ),
    "Shift and the middle button": Case(
        _EDITABLE,
        ["at p 2", *_CLICK, "keydown Shift", "at q 3", "+middle", "-middle", "keyup Shift"],
        ["p/2 q/3"],
        [*_DOWN, *_UP, "mousedown q", "selectstart #text", "mouseup q"],
    ),
    "the middle button on what is selected": Case(
        _TWO + "<script>getSelection().setBaseAndExtent(p.firstChild, 0, p.firstChild, 5);</script>",
        ["at p 2", "look", "+middle", "look", "-middle"],
        ["p/0 p/5", "p/0 p/5", "None"],
        ["mousedown p", "mouseup p"],
    ),
    # Typing over the word ends the selecting by words. By Blink's source, not recorded.
    "Shift and a click after typing over a word": Case(
        '<p id="p" contenteditable>alpha beta gamma</p>',
        ["at p 7", _DOUBLE_CLICK, "keydown x", "keyup x", "look", "keydown Shift", "at p 9", *_CLICK, "keyup Shift"],
        ["p/7 p/7", "p/7 p/9"],
        [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p", *_DOWN, *_UP],
    ),
    "a drag": Case(
        _TWO, ["at p 2", "+left", "at p 5", "look", "at p 8", "-left"], ["p/2 p/5", "p/2 p/8"], [*_DOWN, *_UP]
    ),
    "a drag back": Case(_TWO, ["at p 8", "+left", "at p 2", "-left"], ["p/8 p/2"], [*_DOWN, *_UP]),
    "a drag that returns": Case(
        _TWO, ["at p 5", "+left", "at p 8", "at p 5", "look", "at p 2", "-left"], ["p/5 p/5", "p/5 p/2"], [*_DOWN, *_UP]
    ),
    "a drag into another paragraph": Case(
        _TWO, ["at p 2", "+left", "at q 5", "-left"], ["p/2 q/5"], [*_DOWN, "mouseup q", "click body"]
    ),
    "a drag of words": Case(
        _TWO,
        ["at p 7", "+left -left +left", "at p 12", "look", "at p 2", "-left"],
        ["p/6 p/16", "p/10 p/0"],
        [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p"],
    ),
    "a drag of paragraphs": Case(
        _TWO,
        ["at p 7", "+left -left +left -left +left", "at q 5", "-left"],
        ["p/0 q/7"],
        [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p", *_DOWN, "mouseup q", "click body"],
    ),
    "a selectstart that is canceled": Case(
        _TWO + "<script>p.onselectstart = () => false;</script>",
        ["at p 2", "+left", "at p 8", "-left"],
        ["None"],
        [*_DOWN, *_UP],
    ),
    "a mousedown that is canceled": Case(
        _TWO + "<script>p.onmousedown = () => false;</script>",
        ["at p 2", "+left", "at p 8", "-left"],
        ["None"],
        ["mousedown p", *_UP],
    ),
    # A move has no default action, so canceling it stops nothing.
    "a mousemove that is canceled": Case(
        _TWO + "<script>onmousemove = (event) => event.preventDefault();</script>",
        ["at p 2", "+left", "at p 8", "-left"],
        ["p/2 p/8"],
        [*_DOWN, *_UP],
    ),
    # The press may begin a drag of the selection, so only the release drops it.
    "a click in the selection": Case(
        _TWO + "<script>getSelection().setBaseAndExtent(p.firstChild, 0, p.firstChild, 5);</script>",
        ["at p 2", "+left", "look", "-left"],
        ["p/0 p/5", "None"],
        ["mousedown p", *_UP],
    ),
    "a click in the selection of an editing host": Case(
        '<p id="p" contenteditable>alpha beta</p>'
        "<script>p.focus(); getSelection().setBaseAndExtent(p.firstChild, 0, p.firstChild, 5);</script>",
        ["at p 2", "+left", "look", "-left"],
        ["p/0 p/5", "p/2 p/2"],
        ["mousedown p", *_UP],
    ),
    "the right button in the selection": Case(
        _TWO + "<script>getSelection().setBaseAndExtent(p.firstChild, 0, p.firstChild, 5);</script>",
        ["at p 2", "+right", "-right"],
        ["p/0 p/5"],
        ["mousedown p", "mouseup p"],
    ),
    "the right button beside the selection": Case(
        _TWO + "<script>getSelection().setBaseAndExtent(p.firstChild, 0, p.firstChild, 5);</script>",
        ["at p 8", "+right", "-right"],
        ["p/8 p/8"],
        [*_DOWN, "mouseup p"],
    ),
    "what user-select lets nobody select": Case(
        '<p id="p">alpha beta gamma</p><p id="q" style="user-select: none">one two</p>',
        ["at p 2", "+left", "at p 8", "-left", "at q 1", "+left", "at q 5", "-left"],
        ["p/2 p/8"],
        [*_DOWN, *_UP, "mousedown q", "mouseup q", "click q"],
    ),
    "what user-select selects as a whole": Case(
        '<p id="p">alpha <b id="b" style="user-select: all">beta</b> gamma</p>',
        ["at b 2", *_CLICK],
        ["b/0 b/4"],
        ["mousedown b", "selectstart #text", "mouseup b", "click b"],
    ),
    "a triple click beside what user-select excludes": Case(
        '<p id="p">one <b id="b" style="user-select: none">two</b> three</p>',
        ["at p 1", _TRIPLE_CLICK],
        ["p/0 p/4"],
        [*_DOWN, *_UP, *_DOWN, *_UP, "dblclick p", *_DOWN, *_UP],
    ),
    # A link that can be dragged is, and its text is not selected.
    "a link that is not draggable": Case(
        '<a id="a" href="#x" draggable="false">alpha beta</a>',
        ["at a 2", "+left", "at a 8", "-left"],
        ["None"],
        ["mousedown a", "mouseup a", "click a"],
    ),
    "the text of a button": Case(
        '<button id="b" style="width: 200px; height: 100px; font: inherit">alpha beta</button>',
        [(80, 50), "+left", (120, 50), "-left"],
        ["None"],
        ["mousedown b", "mouseup b", "click b"],
    ),
    "an image": Case(
        '<img id="i" src="data:image/gif;base64,R0lGODlhAQABAIAAAAAAAP///yH5BAEAAAAALAAAAAABAAEAAAIBRAA7"'
        ' style="display: block; width: 100px; height: 100px"><p id="p">alpha</p>',
        [(50, 50), *_CLICK],
        ["None"],
        ["mousedown i", "mouseup i", "click i"],
    ),
    "the text of ::before": Case(
        '<style>p::before { content: "XXX"; }</style>' + _TWO,
        [(20, 20), *_CLICK],
        ["p/0 p/0"],
        ["mousedown p", "selectstart p", *_UP],
    ),
    "the text of ::after": Case(
        '<style>p::after { content: "XXX"; }</style>' + _TWO,
        ["at p 16", *_CLICK],
        ["p/16 p/16"],
        ["mousedown p", "selectstart p", *_UP],
    ),
    "the text of a marker": Case(
        '<ul style="padding-left: 300px; list-style: outside \'XXXXXX\'"><li id="p">alpha beta</li></ul>',
        [(280, 20), *_CLICK],
        ["p/0 p/0"],
        ["mousedown p", "selectstart p", *_UP],
    ),
    "a click in a field": Case(_FIELD, ["at field 2", *_CLICK], ["2-2 forward"], _FIELD_CLICK),
    "a double click in a field": Case(
        _FIELD,
        ["at field 2", _DOUBLE_CLICK],
        ["0-6 forward"],
        [*_FIELD_CLICK, *_FIELD_CLICK, "dblclick field", "select field"],
    ),
    "a triple click in a field": Case(
        _FIELD,
        ["at field 2", _TRIPLE_CLICK],
        ["0-10 forward"],
        [*_FIELD_CLICK, *_FIELD_CLICK, "dblclick field", "select field", *_FIELD_CLICK, "select field"],
    ),
    "a drag back in a field": Case(
        _FIELD, ["at field 8", "+left", "at field 2", "-left"], ["2-8 backward"], [*_FIELD_CLICK, "select field"]
    ),
    # It goes on in the field, by the place across.
    "a drag out of a field": Case(
        _FIELD,
        ["at field 2", "+left", "at p 8", "-left"],
        ["2-8 forward"],
        ["mousedown field", "mouseup p", "click body", "select field"],
    ),
    # What the listener selected is not the press's, so the release leaves it.
    "a field that selects its text on focus": Case(
        _FIELD + "<script>field.onfocus = () => field.select();</script>",
        ["at field 2", "+left", "settled", "look", "-left"],
        ["0-10 forward"] * 2,
        ["mousedown field", "select field", "mouseup field", "click field", "select field"],
    ),
    # A drag into a run of the other direction selects what the mouse went over there, from either side of it.
    "a drag into a run from its left": Case(
        _BIDI, ["at p 6 .9", "+left", "at p 5 .9", "-left"], ["p/7 p/6"], [*_DOWN, *_UP]
    ),
    "a drag into a run from its right": Case(
        _BIDI, ["at p 4 .1", "+left", "at p 5 .9", "-left"], ["p/4 p/6"], [*_DOWN, *_UP]
    ),
    "a drag into a run from outside": Case(
        _BIDI, ["at p 1", "+left", "at p 5 .9", "-left"], ["p/1 p/6"], [*_DOWN, *_UP]
    ),
    # Alt selects the text of a link, which is then neither dragged nor followed.
    "Alt and a drag over a link": Case(
        '<a id="a" href="#x">alpha beta</a>',
        ["keydown Alt", "at a 2", "+left", "at a 8", "-left", "keyup Alt"],
        ["a/2 a/8"],
        ["mousedown a", "selectstart #text", "mouseup a"],
    ),
    # Chrome for Testing 157.0.8103.79 on Linux gave these twice, but for the space behind the word that a double click
    # selects on Windows alone.
    "a drag over a label": Case(
        _LABEL, ["at l 2", "+left", "at l 8", "-left"], ["l/2 l/8"], [*_LABEL_DOWN, *_LABEL_UP]
    ),
    "a double click on a label": Case(
        _LABEL,
        ["at l 2", _DOUBLE_CLICK],
        ["l/0 l/6"],
        [
            *_LABEL_DOWN,
            *_LABEL_UP,
            "focus c",
            *_CHECKED,
            *_LABEL_DOWN,
            *_LABEL_UP,
            *_CHECKED,
            "dblclick l",
        ],
    ),
    "a click on an image in a label while a text is selected": Case(
        _LABEL.replace("alpha", f'<img id="i" width="40" height="40" src="{_IMAGE}">alpha'),
        ["at p 0", "+left", "at p 7", "-left", (20, 60), *_CLICK],
        ["p/0 p/7"],
        [*_DOWN, *_UP, "mousedown i", "mouseup i", "click i", "focus c", *_CHECKED],
    ),
    # The press selects anew.
    "a click on a label while another text is selected": Case(
        _LABEL,
        ["at p 0", "+left", "at p 7", "-left", "at l 2", *_CLICK],
        ["l/2 l/2"],
        [*_DOWN, *_UP, *_LABEL_DOWN, *_LABEL_UP, "focus c", *_CHECKED],
    ),
    "a click on the selected text of a label": Case(
        _LABEL,
        ["at l 2", "+left", "at l 8", "-left", "look", "at l 4", *_CLICK],
        ["l/2 l/8", "None"],
        [*_LABEL_DOWN, *_LABEL_UP, "mousedown l", *_LABEL_UP, "focus c", *_CHECKED],
    ),
    # The press then leaves what is selected, wherever that is.
    "a click on a label whose mousedown is canceled": Case(
        f"{_LABEL}<script>l.onmousedown = () => false; {_SELECT_P}</script>",
        ["at l 2", *_CLICK],
        ["p/0 p/1"],
        ["mousedown l", *_LABEL_UP],
    ),
    "a click on a label that can't be selected": Case(
        f"{_LABEL}<script>l.onmousedown = () => false; l.style.userSelect = 'none'; {_SELECT_P}</script>",
        ["at l 2", *_CLICK],
        ["p/0 p/1"],
        ["mousedown l", *_LABEL_UP, "focus c", *_CHECKED],
    ),
    # The first has a place and is a single click, the second counts none, a plain event has no default action, and
    # click() has no place.
    "a script's clicks on a label": Case(
        f"""{_LABEL}<script>
          {_SELECT_P}
          l.dispatchEvent(new MouseEvent("click", {{detail: 1}}));
          l.dispatchEvent(new MouseEvent("click"));
          l.dispatchEvent(new Event("click"));
          c.blur();
          l.click();
        </script>""",
        [],
        ["p/0 p/1"],
        ["click l", "click l", *_CHECKED, "click l", "click l", "focus c", *_CHECKED],
    ),
}


def page_of(case: Case) -> str:
    return _PAGE.replace("BODY", case.body)


class _CaseHandler(http.server.BaseHTTPRequestHandler):
    """Gives the page of each case at its number, such as /0."""

    def do_GET(self) -> None:
        data = page_of(list(CASES.values())[int(self.path.strip("/"))]).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def session(native_library: Any, both_apis: str) -> Iterator[mitto.Session]:
    """A Session through each API in turn, or a skipped test if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    # At a scale of 1, so that each place is a pixel of the display.
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session:
        yield session


@pytest.fixture
def url() -> Iterator[str]:
    with QuietServer(("127.0.0.1", 0), _CaseHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


def place_script(step: str) -> str:
    """Return the script that gives the place of a step such as "at p 3 .9"."""
    _, name, offset, *part = step.split()
    return f"placeOf({name!r}, {offset}, {part[0] if part else '.25'})"


def _do(page: Any, step: tuple[int, int] | str, looks: list[str]) -> None:
    if not isinstance(step, str):
        page.mouse.move([(*step, 0)], timeout=_TIMEOUT)
    elif step.startswith("at "):
        x, y = page.evaluate(place_script(step), timeout=_TIMEOUT)
        page.mouse.move([(x, y, 0)], timeout=_TIMEOUT)
    elif step[0] in "+-" and " " in step:
        buttons = [button_samples(button[1:], down=button[0] == "+", after=None) for button in step.split()]
        page._play(b"".join(buttons), _TIMEOUT)
    elif step.startswith("+"):
        page.mouse.down(step[1:], timeout=_TIMEOUT)
    elif step.startswith("-"):
        page.mouse.up(step[1:], timeout=_TIMEOUT)
    elif step.startswith("keydown "):
        page.keyboard.down(step.removeprefix("keydown "), timeout=_TIMEOUT)
    elif step.startswith("keyup "):
        page.keyboard.up(step.removeprefix("keyup "), timeout=_TIMEOUT)
    elif step == "look":
        looks.append(page.evaluate("selected()", timeout=_TIMEOUT))
    elif step == "settled":
        page.evaluate("settled().then(() => 0)", timeout=_TIMEOUT)
    else:
        raise ValueError(step)


@pytest.mark.parametrize("name", CASES)
def test_the_mouse_selects_as_in_chrome(session: mitto.Session, url: str, name: str) -> None:
    case = CASES[name]
    looks: list[str] = []
    with session._open_page(f"{url}{list(CASES).index(name)}", timeout=_TIMEOUT) as page:  # pyright: ignore[reportPrivateUsage]
        for step in case.steps:
            _do(page, step, looks)
        _do(page, "look", looks)
        log = page.evaluate("log", timeout=_TIMEOUT)
    assert looks == list(case.selected)
    assert log == list(case.log)
