"""What a drop puts into the text fields and the editing hosts of a Page, through both APIs, as Chrome 157 does it: the
text and its place, what comes of the text that was dragged, the events and what cancels them, the undo, and the spaces
beside a word.

The first three cases are as a recording of Chrome 157 on Windows 11 has them, but for `textInput`, which it does not
log. The others are as Blink's own web tests have them, or its source. docs/runtime.md, "Input", says what a Page does.
"""

import http.server
import json
import threading
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass, replace
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT = 30

_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; height: 600px; font: 20px/30px Arial; }
  .place { position: absolute; width: 300px; height: 40px; font: inherit; }
</style>
<script>
  const log = [];
  let dragover = "";
  function nameOf(node) {
    return node.id || node.localName || node.nodeName;
  }
  function listenIn(target) {
    target.addEventListener("dragover", (event) => { dragover = `${nameOf(event.target)} ${event.clientX}`; });
    for (const type of ["drop", "dragend"]) {
      target.addEventListener(type, ({target, dataTransfer}) => {
        log.push(`${type} ${nameOf(target)} ${dataTransfer.dropEffect}`);
      }, true);
    }
    for (const type of ["focus", "blur"]) {
      target.addEventListener(type, ({target}) => { if (target.id) log.push(`${type} ${target.id}`); }, true);
    }
    target.addEventListener("textInput", ({target, data}) => {
      log.push(`textInput ${nameOf(target)} ${JSON.stringify(data)}`);
    }, true);
    for (const type of ["beforeinput", "input"]) {
      target.addEventListener(type, ({target, inputType, data, dataTransfer}) => {
        const brings = dataTransfer ? ` ${dataTransfer.getData("text/plain")}` : "";
        log.push(`${type} ${nameOf(target)} ${inputType} ${JSON.stringify(data)}${brings}`);
      }, true);
    }
  }
  listenIn(window);
  // Until the drag has been over the element `name`, `x` pixels from the left of its window.
  async function over(name, x) {
    while (dragover !== `${name} ${x}`) await new Promise((done) => setTimeout(done, 5));
  }
  function selected() {
    const {value, selectionStart, selectionEnd} = document.activeElement;
    return value === undefined ? getSelection().toString() : value.slice(selectionStart, selectionEnd);
  }
  function select(node, end) {
    getSelection().setBaseAndExtent(node.firstChild, 0, node.firstChild, end);
  }
</script><body>BODY</body>"""

_WORDS = "alpha beta gamma delta epsilon zeta eta theta"
_TEXT = f"""<p id="p" style="margin: 0">{_WORDS}</p>
<input id="field" style="position: absolute; top: 200px; left: 0; width: 300px">
<div id="host" class="place" contenteditable style="top: 300px">one two</div>"""
_URL = "https://example.com/x"
_AREAS = """<textarea id="a" class="place" style="top: 0">Hello World</textarea>
<textarea id="b" class="place" style="top: 200px"></textarea>"""

_SELECT_ALPHA = "select(p, 5)"
_SELECT_ONE = "host.focus(); select(host, 3)"
_SELECT_HELLO = "a.focus(); a.setSelectionRange(0, 5)"
_VALUES = "[p.textContent, field.value, host.innerHTML, selected()]"


@dataclass(frozen=True)
class Case:
    """A drag of a text or a link, and what its drop does.

    Attributes:
        body: What the page's body holds.
        before: A script that runs before the drag, and selects what is dragged.
        start: Where the button goes down.
        way: The places that the mouse goes to, each with the element there and its offset from the left of its window.
        result: What `script` gives after the drop.
        script: An expression.
        log: The events from `before` to the end, or None where a case does not look at them.
        control_at: How many of the places come before Control goes down, or None if it stays up.
    """

    body: str
    before: str
    start: tuple[int, int]
    way: Sequence[tuple[tuple[int, int], str, int]]
    result: Any
    script: str = _VALUES
    log: Sequence[str] | None = None
    control_at: int | None = None


_FIELD = ((150, 210), "field", 150)
_HOST = ((150, 315), "host", 150)


def _drop_alpha_at(x: int, text: str, result: str) -> Case:
    """Return the drop of a word of the page into an editing host that has `text`, at `x`."""
    return Case(
        _TEXT.replace("one two", text),
        _SELECT_ALPHA,
        (20, 15),
        [((x, 315), "host", x)],
        result,
        r"host.textContent.replaceAll('\xa0', ' ')",
    )


CASES: Mapping[str, Case] = {
    "a selection of the page into a text field": Case(
        _TEXT,
        _SELECT_ALPHA,
        (20, 15),
        [_FIELD],
        [_WORDS, "alpha", "one two", "alpha"],
        log=[
            "drop field copy",
            'textInput field "alpha"',
            "focus field",
            'beforeinput field insertFromDrop "alpha"',
            'input field insertFromDrop "alpha"',
            "dragend #text copy",
        ],
    ),
    # As a copy has it: the text of the document, without what a user cannot select.
    "a selection that shows in capitals": Case(
        _TEXT.replace("margin: 0", "margin: 0; text-transform: uppercase").replace(
            "beta", '<span style="user-select: none">beta</span>'
        ),
        "getSelection().setBaseAndExtent(p.firstChild, 0, p.lastChild, 6)",
        (20, 15),
        [_FIELD],
        "alpha  gamma",
        "field.value",
    ),
    "a selection of the page into an editing host": Case(
        _TEXT,
        _SELECT_ALPHA,
        (20, 15),
        [_HOST],
        [_WORDS, "", "one two alpha", " alpha"],
        log=[
            "drop host copy",
            'textInput host ""',
            "focus host",
            "beforeinput host insertFromDrop null alpha",
            "input host insertFromDrop null alpha",
            "dragend #text copy",
        ],
    ),
    "a selection of an editing host into a text field": Case(
        _TEXT,
        _SELECT_ONE,
        (10, 315),
        [_FIELD],
        [_WORDS, "one", "&nbsp;two", "one"],
        log=[
            "focus host",
            "drop field move",
            'textInput field "one"',
            "beforeinput host deleteByDrag null",
            "input host deleteByDrag null",
            "blur host",
            "focus field",
            'beforeinput field insertFromDrop "one"',
            'input field insertFromDrop "one"',
            "dragend #text move",
        ],
    ),
    "a selection of a text field to its end": Case(
        _AREAS,
        _SELECT_HELLO,
        (20, 15),
        [((250, 15), "a", 250)],
        [" WorldHello", "Hello"],
        "[a.value, selected()]",
        log=[
            "focus a",
            "drop a move",
            'textInput a "Hello"',
            "beforeinput a deleteByDrag null",
            "input a deleteByDrag null",
            'beforeinput a insertFromDrop "Hello"',
            'input a insertFromDrop "Hello"',
            "dragend a move",
        ],
    ),
    "a selection of a text field to its end, with Control": Case(
        _AREAS,
        _SELECT_HELLO,
        (20, 15),
        [((200, 15), "a", 200), ((250, 15), "a", 250)],
        ["Hello WorldHello", "Hello"],
        "[a.value, selected()]",
        log=[
            "focus a",
            "drop a copy",
            'textInput a "Hello"',
            'beforeinput a insertFromDrop "Hello"',
            'input a insertFromDrop "Hello"',
            "dragend a copy",
        ],
        control_at=1,
    ),
    # Windows asks again what a drop would do as a key changes, though the mouse rests.
    "a selection of a text field, with Control at the end": Case(
        _AREAS,
        _SELECT_HELLO,
        (20, 15),
        [((250, 15), "a", 250)],
        ["Hello WorldHello", "Hello"],
        "[a.value, selected()]",
        log=[
            "focus a",
            "drop a copy",
            'textInput a "Hello"',
            'beforeinput a insertFromDrop "Hello"',
            'input a insertFromDrop "Hello"',
            "dragend a copy",
        ],
        control_at=1,
    ),
    "one undo for all that a drop did": Case(
        _AREAS,
        _SELECT_HELLO,
        (20, 15),
        [((150, 215), "b", 150)],
        [[" World", "Hello"], ["Hello World", ""], [" World", "Hello"]],
        """(() => {
          const values = [[a.value, b.value]];
          for (const command of ["undo", "redo"]) {
            document.execCommand(command);
            values.push([a.value, b.value]);
          }
          return values;
        })()""",
    ),
    "a textInput that is canceled": Case(
        _TEXT,
        f"{_SELECT_ONE}; addEventListener('textInput', (event) => event.preventDefault())",
        (10, 315),
        [_FIELD],
        [_WORDS, "", "one two", "one"],
        log=["focus host", "drop field move", 'textInput field "one"', "dragend #text move"],
    ),
    "a deleteByDrag that is canceled": Case(
        _TEXT,
        f"{_SELECT_ONE}; host.addEventListener('beforeinput', (event) => event.preventDefault())",
        (10, 315),
        [_FIELD],
        [_WORDS, "one", "one two", "one"],
    ),
    "an insertFromDrop that is canceled": Case(
        _TEXT,
        f"{_SELECT_ONE}; field.addEventListener('beforeinput', (event) => event.preventDefault())",
        (10, 315),
        [_FIELD],
        [_WORDS, "", "&nbsp;two", ""],
    ),
    "a drop that the page takes": Case(
        _TEXT,
        f"{_SELECT_ALPHA}; field.addEventListener('drop', (event) => event.preventDefault())",
        (20, 15),
        [_FIELD],
        [_WORDS, "", "one two", "alpha"],
        log=["drop field copy", "dragend #text copy"],
    ),
    "a selection into a field that cannot be edited": Case(
        _TEXT.replace("<input", "<input readonly"),
        _SELECT_ALPHA,
        (20, 15),
        [_FIELD],
        [_WORDS, "", "one two", "alpha"],
        log=["dragend #text none"],
    ),
    "a selection onto itself": Case(
        _TEXT,
        _SELECT_ONE,
        (10, 315),
        [((20, 315), "host", 20)],
        [_WORDS, "", "one two", "one"],
        log=["focus host", "dragend #text none"],
    ),
    # Its markup comes first in Chrome, so it makes no link. No space goes beside a URL.
    "a URL of the page into an editing host": Case(
        _TEXT.replace(_WORDS, _URL),
        f"select(p, {len(_URL)})",
        (20, 15),
        [_HOST],
        f"one two{_URL}",
        "host.innerHTML",
    ),
    "a link into a text field": Case(
        f'<a id="link" href="{_URL}">link</a>' + _TEXT.replace("<p ", "<p hidden "),
        "0",
        (20, 15),
        [_FIELD],
        _URL,
        "field.value",
    ),
    "a URL of a text field into another": Case(
        _AREAS.replace("Hello World", _URL),
        "a.focus(); a.select()",
        (20, 15),
        [((150, 215), "b", 150)],
        ["", _URL],
        "[a.value, b.value]",
    ),
    # A move with the button down goes to the frame that it is over, so the drag begins before it is there.
    "a selection into the document of a frame": Case(
        _TEXT + '<iframe id="f" class="place" style="top: 400px; left: 100px; border: 0"></iframe>',
        f"{_SELECT_ALPHA}; f.contentDocument.designMode = 'on'; f.contentDocument.body.id = 'inner'; "
        "f.contentDocument.body.style = 'margin: 0; height: 40px'; "
        "f.contentWindow.addEventListener('dragover', ({clientX}) => { dragover = `inner ${clientX}`; })",
        (20, 15),
        [((40, 15), "p", 40), ((150, 415), "inner", 50)],
        [_WORDS, "alpha"],
        "[p.textContent, f.contentDocument.body.textContent]",
    ),
    "a word before a space": _drop_alpha_at(34, "one two", "one alpha two"),
    "a word in a word": _drop_alpha_at(22, "one two", "on alpha e two"),
    "a word before a comma": _drop_alpha_at(34, "one, two", "one alpha, two"),
    "a word behind a bracket": _drop_alpha_at(8, "(one)", "(alpha one)"),
}

_BODIES: Sequence[str] = list(dict.fromkeys(case.body for case in CASES.values()))


class _BodyHandler(http.server.BaseHTTPRequestHandler):
    """Gives each of the pages at its number, such as /0."""

    def do_GET(self) -> None:
        data = _PAGE.replace("BODY", _BODIES[int(self.path.strip("/"))]).encode()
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
    with QuietServer(("127.0.0.1", 0), _BodyHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


def _open_page(session: mitto.Session, url: str, case: Case) -> Any:
    return session._open_page(f"{url}{_BODIES.index(case.body)}", timeout=_TIMEOUT)  # pyright: ignore[reportPrivateUsage]


def _drag(page: Any, case: Case) -> None:
    page.evaluate(f"{case.before}; 0", timeout=_TIMEOUT)
    page.mouse.move([(*case.start, 0)], timeout=_TIMEOUT)
    page.mouse.down(timeout=_TIMEOUT)
    for count, (place, name, x) in enumerate(case.way):
        if case.control_at == count:
            page.keyboard.down("Control", timeout=_TIMEOUT)
        page.mouse.move([(*place, 0)], timeout=_TIMEOUT)
        page.evaluate(f"over({json.dumps(name)}, {x}).then(() => 0)", timeout=_TIMEOUT)
    if case.control_at == len(case.way):
        page.keyboard.down("Control", timeout=_TIMEOUT)
    page.mouse.up(timeout=_TIMEOUT)


@pytest.mark.parametrize("name", CASES)
def test_a_drop_puts_in_what_chrome_puts_in(session: mitto.Session, url: str, name: str) -> None:
    case = CASES[name]
    with _open_page(session, url, case) as page:
        _drag(page, case)
        if case.log is not None:
            assert page.evaluate("log", timeout=_TIMEOUT) == case.log
        assert page.evaluate(case.script, timeout=_TIMEOUT) == case.result
        assert page.known_gaps == []


# A URL that is selected in a text control has no markup in Chrome either, and becomes a link.
@pytest.mark.parametrize(
    "changes",
    [
        pytest.param({}, id="link"),
        pytest.param(
            {"before": f"field.value = '{_URL}'; field.focus(); field.select()", "start": (20, 212)}, id="field"
        ),
    ],
)
def test_a_link_dropped_into_an_editing_host_is_a_known_gap(
    session: mitto.Session, url: str, changes: dict[str, Any]
) -> None:
    case = CASES["a link into a text field"]
    with _open_page(session, url, case) as page:
        _drag(page, replace(case, way=[_HOST], **changes))
        assert page.evaluate("host.innerHTML", timeout=_TIMEOUT) == "one two"
        assert page.known_gaps == ["DragEvent.prototype.dataTransfer"]
