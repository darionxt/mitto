"""The buttons of a Page's mouse from Python, through both APIs: the events of a press and a release as Chrome 157 gives them,
what they focus and activate, who gets the mouse until the button is up, and how a call that cannot be played ends.

What Chrome on Windows gave for a click is in its Baseline, tests/baselines/157/input/click.json, which is replayed here.
docs/runtime.md, "Input", says what a Page does.
"""

import http.server
import threading
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from mitto._errors import PageInputError
from mitto._input import button_samples
from tests.local_server import QuietServer
from tools.capture.input_form import input_normal_form
from tools.parity import BASELINES_DIRECTORY
from tools.parity import input as input_check
from tools.parity.input import load_input_baselines, record_input

_TIMEOUT = 30

# Every document logs its own events, and those of a frame come behind the page's, with "frame-" before them. A button's
# event has its button, its buttons and its detail behind it.
_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; height: 600px; }
  div, button, input, label, iframe, a, dialog { position: absolute; margin: 0; padding: 0; border: 0; }
  div, button, iframe, a { width: 100px; height: 100px; }
  #b, #second { left: 200px; }
</style>
<script>
  const prefix = parent === window ? "" : "frame-";
  const log = [];
  const frameLog = [];
  function put(entry) { if (prefix) parent.postMessage(prefix + entry, "*"); else log.push(entry); }
  function nameOf(node) { return node === document ? "document" : node === window ? "window" : node.id || node.localName; }
  for (const type of ["pointerdown", "pointerup", "mousedown", "mouseup", "click", "auxclick", "dblclick", "contextmenu"]) {
    addEventListener(type, (event) => {
      put(`${type} ${nameOf(event.target)} ${event.button},${event.buttons},${event.detail}`);
    }, true);
  }
  for (const type of ["focus", "blur", "gotpointercapture", "lostpointercapture", "input", "change", "toggle", "close"]) {
    addEventListener(type, (event) => put(`${type} ${nameOf(event.target)}`), true);
  }
  // Takes the log, once every frame has sent what it logged before.
  const answers = [];
  addEventListener("message", ({data, source}) => {
    if (prefix) source.postMessage("", "*"); else if (data) frameLog.push(data); else answers.shift()();
  });
  // Tasks wait for a frame after a button, such as the one that a popover's toggle event comes with.
  async function taken() {
    await new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve)));
    await Promise.all([...document.querySelectorAll("iframe")].map((frame) => new Promise((resolve) => {
      answers.push(resolve);
      frame.contentWindow.postMessage("", "*");
    })));
    return [...log.splice(0), ...frameLog.splice(0)];
  }
</script><body>BODY</body>"""

# What a press and a release on one element give: the names of the element, and which button.
_NUMBERS = {"left": (0, 1), "middle": (1, 4), "right": (2, 2)}


def _down(name: str, button: str = "left", *, count: int = 1) -> list[str]:
    number, bit = _NUMBERS[button]
    return [f"pointerdown {name} {number},{bit},0", f"mousedown {name} {number},{bit},{count}"]


def _up(name: str, button: str = "left", *, count: int = 1) -> list[str]:
    number, _ = _NUMBERS[button]
    return [f"pointerup {name} {number},0,0", f"mouseup {name} {number},0,{count}"]


def _click(name: str, button: str = "left", *, count: int = 1) -> list[str]:
    number, _ = _NUMBERS[button]
    clicked = f"{'click' if button == 'left' else 'auxclick'} {name} {number},0,{count}"
    return [*_down(name, button, count=count), *_up(name, button, count=count), clicked]


def _in_frame(*entries: str) -> list[str]:
    return [f"frame-{entry}" for entry in entries]


@dataclass(frozen=True)
class Case:
    """What a page logs as the mouse does something in it.

    Attributes:
        body: What the page's body holds. "OTHER" stands for the address of another site with the same pages.
        steps: What happens, in turn: a place that the mouse moves to, a button that goes down ("+left") or comes up
            ("-left"), several of them in one input ("+left -left"), since a page counts clicks by the time between them,
            a key ("press Tab") or a script.
        log: What the page logs, without the moves.
        script: A script that then gives `result`.
    """

    body: str
    steps: Sequence[tuple[int, int] | str]
    log: Sequence[str]
    script: str = "0"
    result: object = 0


_TWO = '<div id="a"></div><div id="b"></div>'
_CLICK: Sequence[str] = ("+left", "-left")
_ACTIVE = "[...document.querySelectorAll(':active')].map(nameOf)"

CASES: Mapping[str, Case] = {
    "a click": Case(_TWO, [(50, 50), *_CLICK], _click("a")),
    "the middle button": Case(_TWO, [(50, 50), "+middle", "-middle"], _click("a", "middle")),
    "the right button": Case(_TWO, [(50, 50), "+right", "-right"], [*_click("a", "right"), "contextmenu a 2,0,0"]),
    "a double click": Case(
        _TWO,
        [(50, 50), "+left -left +left -left"],
        [*_click("a"), *_click("a", count=2), "dblclick a 0,0,2"],
    ),
    "four clicks": Case(
        _TWO,
        [(50, 50), "+left -left +left -left +left -left +left -left"],
        [
            *_click("a"),
            *_click("a", count=2),
            "dblclick a 0,0,2",
            *_click("a", count=3),
            *_click("a", count=4),
        ],
    ),
    "clicks at two places": Case(_TWO, [(50, 50), *_CLICK, (250, 50), *_CLICK], [*_click("a"), *_click("b")]),
    # The second button to go down and the first to come up are moves to a pointer.
    "two buttons at once": Case(
        _TWO,
        [(50, 50), "+left", "+right", "-left", "-right"],
        [
            *_down("a"),
            "mousedown a 2,3,1",
            "mouseup a 0,2,1",
            "click a 0,2,1",
            # The first release has ended what a click needs.
            "pointerup a 2,0,0",
            "mouseup a 2,0,0",
            "contextmenu a 2,0,0",
        ],
    ),
    "a release on another element": Case(
        _TWO, [(50, 50), "+left", (250, 50), "-left"], [*_down("a"), *_up("b"), "click body 0,0,1"]
    ),
    "a pointerdown that is canceled": Case(
        _TWO + "<script>a.onpointerdown = (event) => event.preventDefault();</script>",
        [(50, 50), *_CLICK],
        ["pointerdown a 0,1,0", "pointerup a 0,0,0", "click a 0,0,1"],
    ),
    "an element that goes at mousedown": Case(
        _TWO + "<script>a.onmousedown = () => a.remove();</script>",
        [(50, 50), *_CLICK],
        [*_down("a"), *_up("body")],
    ),
    "an element that takes the focus": Case(
        '<input id="field" style="width: 100px; height: 100px">',
        [(50, 50), *_CLICK, (50, 300), *_CLICK],
        [*_down("field"), "focus field", *_click("field")[2:], *_down("body"), "blur field", *_click("body")[2:]],
    ),
    "a mousedown that is canceled": Case(
        '<input id="field" style="width: 100px; height: 100px"><script>field.onmousedown = () => false;</script>',
        [(50, 50), *_CLICK],
        _click("field"),
        "document.activeElement.localName",
        "body",
    ),
    "what Tab goes on from": Case(
        '<button id="first"></button><div id="b">text</div><button id="last" style="left: 400px"></button>',
        [(250, 50), *_CLICK, "press Tab"],
        [*_click("b"), "focus last"],
    ),
    "a label": Case(
        '<label id="l" style="width: 100px; height: 50px">text</label><input id="c" type="checkbox" style="top: 100px">'
        "<script>l.htmlFor = 'c';</script>",
        [(50, 25), "+left", "-left"],
        [*_down("l"), *_up("l"), "click l 0,0,1", "focus c", "click c 0,0,1", "input c", "change c"],
        "c.checked",
        True,
    ),
    # The label holds its control down with it, also as that loses the focus to the press.
    "a pressed label": Case(
        '<label id="l" style="width: 100px; height: 50px">text</label><input id="c" type="checkbox" style="top: 100px">'
        "<script>l.htmlFor = 'c'; c.focus();</script>",
        [(50, 25), "+left"],
        ["focus c", *_down("l"), "blur c"],
        _ACTIVE,
        ["html", "body", "l", "c"],
    ),
    "a pressed element": Case(
        '<div id="a"><button id="button"></button></div>',
        [(50, 50), "+left"],
        [*_down("button"), "focus button"],
        _ACTIVE,
        ["html", "body", "a", "button"],
    ),
    "a pressed element that the mouse leaves": Case(
        _TWO, [(50, 50), "+left", (250, 50)], _down("a"), _ACTIVE, ["html", "body", "a"]
    ),
    "a released element": Case(_TWO, [(50, 50), *_CLICK], _click("a"), _ACTIVE, []),
    # What has captured the pointer gets the events of the mouse too, and the click.
    "a captured pointer": Case(
        _TWO + "<script>a.onpointerdown = (event) => a.setPointerCapture(event.pointerId);</script>",
        [(50, 50), "+left", (250, 50), "-left"],
        [*_down("a"), "gotpointercapture a", *_up("a"), "lostpointercapture a", "click a 0,0,1"],
        "a.hasPointerCapture(1)",
        False,
    ),
    "a capture that a script ends": Case(
        _TWO
        + """<script>
          a.onpointerdown = (event) => a.setPointerCapture(event.pointerId);
          a.onpointermove = (event) => { if (event.clientX > 200) a.releasePointerCapture(event.pointerId); };
        </script>""",
        [(50, 50), "+left", (250, 50), (260, 50), "-left"],
        [*_down("a"), "gotpointercapture a", "lostpointercapture a", *_up("b"), "click body 0,0,1"],
    ),
    "a frame of the page's site": Case(
        '<iframe src="/frame"></iframe>',
        [(50, 50), *_CLICK],
        ["blur window", *_in_frame(*_down("inside"), "focus window", *_click("inside")[2:])],
    ),
    # The frame that a button went down in has the mouse until it is up, unless it is the page's own.
    "a release outside the frame": Case(
        '<iframe src="/frame"></iframe>',
        [(50, 50), "+left", (50, 300), "-left"],
        ["blur window", *_in_frame(*_down("inside"), "focus window", *_up("html"), "click html 0,0,1")],
    ),
    "a release outside a frame of another site": Case(
        '<iframe src="OTHER/frame"></iframe>',
        [(50, 50), "+left", (50, 300), "-left"],
        ["blur window", *_in_frame(*_down("inside"), "focus window", *_up("html"), "click html 0,0,1")],
    ),
    "a release in a frame": Case(
        '<div id="a" style="top: 200px"></div><iframe src="OTHER/frame"></iframe>',
        [(50, 250), "+left", (50, 50), "-left"],
        [*_down("a"), *_in_frame("pointerup inside 0,0,0", "mouseup inside 0,0,0")],
    ),
    "a click outside a popover": Case(
        '<div id="a"></div><div id="p" popover style="inset: auto; top: 200px"></div><script>p.showPopover();</script>',
        [(50, 50), *_CLICK],
        ["toggle p", *_click("a"), "toggle p"],
        "p.matches(':popover-open')",
        False,
    ),
    "a click in a popover": Case(
        '<div id="p" popover style="inset: auto; top: 200px"></div><script>p.showPopover();</script>',
        [(50, 250), *_CLICK],
        ["toggle p", *_click("p")],
        "p.matches(':popover-open')",
        True,
    ),
    "the menu key on an element": Case(
        '<button id="button"></button><script>button.focus();</script>',
        ["press ContextMenu", "press Shift+F10"],
        ["focus button", *["contextmenu button -1,0,0"] * 2],
    ),
    "the menu key without a focus": Case(_TWO, ["press ContextMenu"], ["contextmenu a -1,0,0"]),
}

_FRAME = '<div id="inside" style="width: 80px; height: 80px"></div>'


class _CaseHandler(http.server.BaseHTTPRequestHandler):
    """Gives the page of each case at its number, such as /0, and what the frames show at /frame."""

    def do_GET(self) -> None:
        name = self.path.strip("/")
        body = _FRAME if name == "frame" else list(CASES.values())[int(name)].body if name.isdecimal() else _TWO
        other = f"http://localhost:{cast(http.server.HTTPServer, self.server).server_port}"
        data = _PAGE.replace("BODY", body.replace("OTHER", other)).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any, both_apis: str) -> None:
    """Run a test through each API in turn, or skip it if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def url() -> Iterator[str]:
    with QuietServer(("127.0.0.1", 0), _CaseHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


@pytest.fixture
def session(page_program: None) -> Iterator[mitto.Session]:
    # At a scale of 1, so that each place is a pixel of the display.
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Any:
    return session._open_page(url, timeout=_TIMEOUT)  # pyright: ignore[reportPrivateUsage]


@pytest.fixture
def page(session: mitto.Session, url: str) -> Iterator[Any]:
    with _open_page(session, url) as page:
        yield page


def _do(page: Any, step: tuple[int, int] | str) -> None:
    if not isinstance(step, str):
        page.mouse.move([(*step, 0)], timeout=_TIMEOUT)
    elif step[0] in "+-" and " " in step:
        buttons = [button_samples(button[1:], down=button[0] == "+", after=None) for button in step.split()]
        page._play(b"".join(buttons), _TIMEOUT)
    elif step.startswith("+"):
        page.mouse.down(step[1:], timeout=_TIMEOUT)
    elif step.startswith("-"):
        page.mouse.up(step[1:], timeout=_TIMEOUT)
    elif step.startswith("press "):
        page.press(step.removeprefix("press "), hold=0, timeout=_TIMEOUT)
    else:
        page.evaluate(f"{{ {step} }} 0", timeout=_TIMEOUT)


def _taken(page: Any) -> list[str]:
    return page.evaluate("taken()", timeout=_TIMEOUT)


@pytest.mark.parametrize("name", CASES)
def test_the_events_of_a_button_are_chromes(session: mitto.Session, url: str, name: str) -> None:
    case = CASES[name]
    with _open_page(session, f"{url}{list(CASES).index(name)}") as page:
        for step in case.steps:
            _do(page, step)
        assert _taken(page) == case.log
        assert page.evaluate(case.script, timeout=_TIMEOUT) == case.result


def test_a_click_is_as_recorded(page_program: None, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(input_check, "Session", mitto.Session)
    [baseline] = [
        item
        for item in load_input_baselines(BASELINES_DIRECTORY)
        if item.release == "157" and item.baseline.case == "click"
    ]

    record = record_input(baseline).record

    assert record is not None
    form = input_normal_form(record)
    assert form["events"] == baseline.baseline.form["events"]
    assert form["end"] == baseline.baseline.form["end"]


def test_a_press_activates_the_window(page: Any) -> None:
    page.evaluate(
        """globalThis.seen = [];
        const state = () => `${navigator.userActivation.hasBeenActive},${navigator.userActivation.isActive}`;
        for (const type of ["pointermove", "pointerdown", "click"]) {
          a.addEventListener(type, () => seen.push(`${type} ${state()}`), {once: true});
        }
        0""",
        timeout=_TIMEOUT,
    )
    for step in ((50, 50), *_CLICK):
        _do(page, step)
    assert page.evaluate("seen", timeout=_TIMEOUT) == [
        "pointermove false,false",
        "pointerdown true,true",
        "click true,true",
    ]


# By the source of Blink's HitTestResult, HTMLAreaElement and Document, which has :active for an area without a box.
def test_a_click_on_an_area_of_an_image_map_follows_its_link(page: Any) -> None:
    page.evaluate(
        """document.body.innerHTML = `<img usemap="#map" style="position: absolute; width: 100px; height: 100px">
          <map name=map><area id=area href="#to" coords="20,20,60,60"></map>`; 0""",
        timeout=_TIMEOUT,
    )
    _do(page, (40, 40))
    _do(page, "+left")
    assert page.evaluate(_ACTIVE, timeout=_TIMEOUT) == ["html", "body", "map", "area"]
    _do(page, "-left")
    page.evaluate(
        """new Promise((resolve) => {
          if (location.hash === "#to") resolve(0);
          addEventListener("hashchange", () => resolve(0));
        })""",
        timeout=_TIMEOUT,
    )
    assert page.evaluate("location.hash", timeout=_TIMEOUT) == "#to"
    assert page.evaluate(_ACTIVE, timeout=_TIMEOUT) == []
    assert _taken(page) == [*_down("area"), "focus area", *_click("area")[2:]]


def test_a_capture_needs_a_pointer_that_is_there(page: Any) -> None:
    script = """((id, element) => {
      try { element.setPointerCapture(id); return "taken"; } catch (error) { return `${error.name}: ${error.message}`; }
    })"""
    assert page.evaluate(f"{script}(2, a)", timeout=_TIMEOUT) == (
        "NotFoundError: Failed to execute 'setPointerCapture' on 'Element': No active pointer with the given id is found."
    )
    detached = page.evaluate(f"{script}(1, document.createElement('div'))", timeout=_TIMEOUT)
    assert detached.startswith("InvalidStateError")
    # Without a button that is down, it takes nothing.
    _do(page, (50, 50))
    assert page.evaluate(f"{script}(1, a)", timeout=_TIMEOUT) == "taken"
    assert page.evaluate("a.hasPointerCapture(1)", timeout=_TIMEOUT) is False


# By Blink's source, which looks for the capture before what is under the mouse.
def test_a_raw_update_goes_to_the_element_that_has_the_pointer(page: Any) -> None:
    page.evaluate(
        """globalThis.raw = [];
        a.addEventListener("pointerdown", ({pointerId}) => a.setPointerCapture(pointerId));
        addEventListener("pointerrawupdate", ({target, clientX}) => {
          // Windows may say again where the mouse is after a button.
          if (raw.at(-1) !== `${target.id} ${clientX}`) raw.push(`${target.id} ${clientX}`);
        });
        0""",
        timeout=_TIMEOUT,
    )
    for step in ((50, 50), "+left", (250, 50)):
        _do(page, step)
    assert page.evaluate("[isSecureContext, raw]", timeout=_TIMEOUT) == [True, ["a 50", "a 250"]]
    for step in ("-left", (260, 50)):
        _do(page, step)
    assert page.evaluate("raw.at(-1)", timeout=_TIMEOUT) == "b 260"


def test_a_button_is_pressed_in_the_viewport_alone(page: Any) -> None:
    with pytest.raises(PageInputError, match="viewport"):
        page.mouse.down(timeout=_TIMEOUT)
    _do(page, (50, 50))
    page.mouse.down(timeout=_TIMEOUT)
    with pytest.raises(ValueError, match="already down"):
        page.mouse.down(timeout=_TIMEOUT)
    page.mouse.up(timeout=_TIMEOUT)
    with pytest.raises(ValueError, match="already up"):
        page.mouse.up(timeout=_TIMEOUT)
    # What was refused changed nothing.
    page.mouse.down("right", timeout=_TIMEOUT)
    page.mouse.up("right", timeout=_TIMEOUT)
    assert _taken(page) == [*_click("a"), *_click("a", "right"), "contextmenu a 2,0,0"]


def test_webdrivers_pointer_clicks_an_element(page: Any) -> None:
    actions: list[dict[str, object]] = [
        {"type": "pointerMove", "x": 0, "y": 0, "origin": {"selector": "#b"}},
        {"type": "pointerDown", "button": 0},
        {"type": "pause", "duration": 20},
        {"type": "pointerUp", "button": 0},
    ]
    page.evaluate("addEventListener('click', ({clientX, clientY}) => { globalThis.at = [clientX, clientY]; }); 0")
    page._perform_actions([{"type": "pointer", "id": "mouse", "actions": actions}], timeout=_TIMEOUT)
    assert _taken(page) == _click("b")
    assert page.evaluate("at", timeout=_TIMEOUT) == [250, 50]
    actions[0]["origin"] = {"selector": "#missing"}
    with pytest.raises(PageInputError, match="#missing"):
        page._perform_actions([{"type": "pointer", "id": "mouse", "actions": actions}], timeout=_TIMEOUT)
