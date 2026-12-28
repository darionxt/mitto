"""Event Timing's entries for what a user does in a Page, through both APIs, as Chrome 157 gives them: which events have
one, the interaction each is part of, its target, when an observer hears of it and what the page counts.

docs/runtime.md, "The Performance Timeline", says what a Page does.
"""

import http.server
import threading
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from mitto._input import button_samples
from tests.local_server import QuietServer

_TIMEOUT = 30

# Work of 20 ms at each start of an input makes every entry of it long enough for an observer, which hears of none that
# takes less than 16 ms, whenever its frame comes. The entries of the mouse coming in are left out but in their own case.
_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; height: 600px; }
  div, button, input, iframe, label {
    position: absolute; box-sizing: border-box; margin: 0; padding: 0; border: 0; width: 100px; height: 100px;
  }
  label > input { left: 200px; }
</style>
<script>
  const log = [];
  const work = new Map(["pointerdown", "pointerup", "keydown", "keypress", "keyup"].map((type) => [type, 20]));
  const skipped = new Set(["pointerover", "pointerenter", "pointerout", "pointerleave", "mouseover", "mouseout"]);
  function busy(milliseconds) {
    const end = performance.now() + milliseconds;
    while (performance.now() < end);
  }
  for (const type of ["pointerover", "pointerdown", "pointerup", "dblclick", "keydown", "keypress", "keyup",
    "compositionend"]) {
    addEventListener(type, () => busy(work.get(type) ?? 0), true);
  }
  const nameOf = (node) => node ? node.id || node.localName : "-";
  // An entry with its interaction's ID, which numbered() then makes the number of the interaction in the page.
  const put = (list, into = log) => {
    for (const entry of list.getEntries()) {
      if (skipped.has(entry.name)) continue;
      const wrong = entry.duration % 8 || entry.processingStart < entry.startTime ||
        entry.processingEnd < entry.processingStart || (entry.entryType === "event" && entry.duration < 16);
      const said = `${entry.entryType} ${entry.name} ${nameOf(entry.target)}`;
      into.push([said, entry.interactionId, wrong ? " wrong" : "", entry.duration]);
    }
  };
  // The entry of the first input goes first: which of the two observers is called first goes by whether an entry of the
  // mouse coming in took long enough to wake the other one, and so by when a frame came.
  const numbered = (entries) => {
    const first = Math.min(...entries.map((entry) => entry[1]).filter(Boolean));
    const isFirstInput = (entry) => entry[0].startsWith("first-input");
    return [...entries.filter(isFirstInput), ...entries.filter((entry) => !isFirstInput(entry))].map((entry) =>
      `${entry[0]} ${entry[1] && (entry[1] - first) / 7 + 1}${entry[2]}`);
  };
  // Those that an observer hears of which names no shortest duration, and which a later one still gets.
  const long = () => log.filter((entry) => entry[0].startsWith("event") && entry[3] >= 104);
  const observe = (options, into = log) => new PerformanceObserver((list) => put(list, into)).observe(options);
  observe({type: "event", durationThreshold: 16});
  observe({type: "first-input"});
  const wait = (milliseconds) => new Promise((resolve) => setTimeout(resolve, milliseconds));
  // Once some frames have come and gone, the page has heard of everything before them.
  const settled = async () => {
    for (let i = 0; i < 4; ++i) await new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 30)));
  };
  // Every type with a count, in the order of the map, and the count of the interactions.
  const counts = () => [...performance.eventCounts].filter(([, count]) => count).map((entry) => entry.join(" "))
    .concat(`interactions ${performance.interactionCount}`);
</script><body>BODY</body>"""


@dataclass(frozen=True)
class Case:
    """What a page hears of its input.

    Attributes:
        body: What the page's body holds.
        steps: What happens, in turn: a place that the mouse moves to, a button that goes down ("+left") or comes up
            ("-left"), several of them in one input, 20 milliseconds apart ("+left -left"), since a page counts clicks by
            the time between them, "pause" and milliseconds, a key ("press Space"), "settle" for some frames, or a script.
        log: What the observers get: the type of the entry, the event, its target and the number of its interaction, 0
            for none.
        result: What `script` gives in the end.
        script: A script whose promise, if it gives one, is waited for.
        needs_frame: Whether the page asks for frames before its log is read.
    """

    body: str
    steps: Sequence[tuple[int, int] | str]
    log: Sequence[str]
    script: str = "0"
    result: object = 0
    needs_frame: bool = True


_ONE = '<div id="a"></div>'
_CLICK: Sequence[tuple[int, int] | str] = ((50, 50), "+left", "pause 20", "-left")
_SLOW_CLICK: Sequence[tuple[int, int] | str] = ((50, 50), "+left", "pause 300", "-left")
_ACTIVE_RULE = "<style>#a:active { color: red }</style>"


def _click(name: str = "a", number: int = 1) -> list[str]:
    return [
        f"event pointerdown {name} {number}",
        f"event mousedown {name} 0",
        f"event pointerup {name} {number}",
        f"event mouseup {name} 0",
        f"event click {name} {number}",
    ]


def _first_click(name: str = "a") -> list[str]:
    return [f"first-input pointerdown {name} 1", *_click(name)]


_KEY = ["first-input keydown body 1", "event keydown body 1", "event keypress body 1", "event keyup body 1"]
_CLICK_COUNTS = [
    "pointerdown 1",
    "pointerenter 4",
    "mousedown 1",
    "mouseup 1",
    "pointerover 1",
    "mouseover 1",
    "pointerup 1",
    "click 1",
    "interactions 1",
]

CASES: Mapping[str, Case] = {
    "a click": Case(_ONE, _CLICK, _first_click(), "counts()", _CLICK_COUNTS),
    "a click that changes no style, without a frame of the page's own": Case(
        _ONE, _CLICK, _first_click(), needs_frame=False
    ),
    "a click that changes a style, without a frame of the page's own": Case(
        _ACTIVE_RULE + _ONE, _CLICK, _first_click(), needs_frame=False
    ),
    # Every key asks for a frame, whether it changes something or not.
    "the first key, without a frame of the page's own": Case(_ONE, ["press a"], _KEY, needs_frame=False),
    "a later key, without a frame of the page's own": Case(
        _ONE, ["press a", "settle", "log.length = 0", "press a"], _KEY[1:], needs_frame=False
    ),
    "a key": Case(_ONE, ["press a"], _KEY, "counts()", ["keydown 1", "keyup 1", "keypress 1", "interactions 1"]),
    # A dblclick has the time at which it was made, not the time of the button, so it has an entry for its own work.
    "two clicks": Case(
        '<script>work.set("dblclick", 20)</script>' + _ONE,
        [(50, 50), "+left -left +left -left"],
        [*_first_click(), *_click(number=2), "event dblclick a 0"],
        "performance.interactionCount",
        2,
    ),
    "the mouse comes in": Case(
        '<script>skipped.clear(); work.set("pointerover", 20)</script>' + _ONE,
        [(50, 50)],
        ["event pointerover a 0", *["event pointerenter - 0"] * 4, "event mouseover a 0"],
    ),
    # A pointerdown learns which interaction it is part of from the pointerup, so nothing after it goes out before.
    "a button held": Case(
        '<script>let held; addEventListener("mousedown", () => setTimeout(() => held = log.length, 300))</script>'
        + _ONE,
        [(50, 50), "+left", "pause 500", "-left"],
        _first_click(),
        "held",
    ),
    "Space on a button": Case(
        '<button id="a"></button><script>a.focus()</script>',
        ["press Space"],
        [
            "first-input keydown a 1",
            "event keydown a 1",
            "event keypress a 1",
            "event keyup a 1",
            "event click a 1",
        ],
        "performance.interactionCount",
        1,
    ),
    "a click on a label": Case(
        '<label id="a"><input type="checkbox" id="b"></label>',
        _CLICK,
        [*_first_click(), "event click b 0"],
        "performance.eventCounts.get('click')",
        2,
    ),
    "a click that takes its target out": Case(
        '<div id="a" onclick="this.remove()"></div>',
        _CLICK,
        _first_click("-"),
    ),
    "a click in a shadow tree": Case(
        '<div id="a"><template shadowrootmode="open"><button id="b" style="width: 100px; height: 100px"></button>'
        "</template></div>",
        _CLICK,
        _first_click(),
    ),
    # What a script dispatches has no entry, but a compositionend does.
    "events of a script": Case(
        _ONE,
        [
            'work.set("compositionend", 20); a.click(); a.dispatchEvent(new PointerEvent("pointerdown"));'
            'a.dispatchEvent(new KeyboardEvent("keydown")); a.dispatchEvent(new CompositionEvent("compositionend"))'
        ],
        ["event compositionend a 0"],
        "counts()",
        ["compositionend 1", "interactions 0"],
    ),
    "a click in a frame": Case(
        '<script>const inFrame = []; function observeIn(window) { for (const type of ["event", "first-input"]) '
        "new window.PerformanceObserver((list) => put(list, inFrame)).observe({type, durationThreshold: 16}); }</script>"
        '<iframe id="a" srcdoc="<!DOCTYPE html><style>body { margin: 0; height: 100px }</style><script>'
        "parent.observeIn(window);"
        "for (const type of ['pointerdown', 'pointerup']) addEventListener(type, () => parent.busy(20), true)"
        '</script>"></iframe>',
        _CLICK,
        [],
        "[numbered(inFrame), performance.interactionCount, frames[0].performance.interactionCount]",
        [_first_click("body"), 0, 1],
    ),
    "what an observer hears that comes later": Case(
        '<script>work.set("pointerdown", 120)</script>' + _ONE,
        _SLOW_CLICK,
        _first_click(),
        """(async () => {
          const later = [];
          observe({type: "event", durationThreshold: 16, buffered: true}, later);
          await settled();
          observe({type: "first-input", buffered: true}, later);
          await settled();
          const all = performance.getEntries().filter((entry) => entry.interactionId !== undefined);
          return [numbered(later).slice(1, 3), later.at(-1)[0], later.length === long().length + 1,
            all.map((entry) => entry.entryType)];
        })()""",
        [["event pointerdown a 1", "event mousedown a 0"], "first-input pointerdown a", True, ["first-input"]],
    ),
    "an observer that names no shortest duration": Case(
        '<script>work.set("pointerup", 120); const own = [], longer = []; observe({type: "event"}, own);'
        'observe({type: "event", durationThreshold: 5000}, longer)</script>' + _ONE,
        _SLOW_CLICK,
        _first_click(),
        "[numbered(own).slice(-3), own.join() === long().join(), longer]",
        [["event pointerup a 1", "event mouseup a 0", "event click a 1"], True, []],
    ),
    "what an entry says as JSON": Case(
        "<script>let first; new PerformanceObserver((list) => { first = list.getEntries()[0]; }).observe("
        '{type: "first-input"})</script>' + _ONE,
        _CLICK,
        _first_click(),
        """[Object.keys(first.toJSON()), first.cancelable, String(first), first.target === a, "targetSelector" in first,
          first.name, first.startTime === first.toJSON().startTime, performance.getEntriesByType("event").length]""",
        [
            [
                "name",
                "entryType",
                "startTime",
                "duration",
                "navigationId",
                "interactionId",
                "processingStart",
                "processingEnd",
                "cancelable",
            ],
            True,
            "[object PerformanceEventTiming]",
            True,
            False,
            "pointerdown",
            True,
            0,
        ],
    ),
}

# Chrome on macOS has the contextmenu come with the press of the button.
WINDOWS_CASES: Mapping[str, Case] = {
    "a click of the right button": Case(
        _ONE,
        [(50, 50), "+right", "pause 20", "-right"],
        [
            "first-input pointerdown a 1",
            "event pointerdown a 1",
            "event mousedown a 0",
            "event pointerup a 1",
            "event mouseup a 0",
            "event auxclick a 0",
            "event contextmenu a 0",
        ],
        "performance.interactionCount",
        1,
    ),
}
ALL_CASES: Mapping[str, Case] = {**CASES, **WINDOWS_CASES}


class CaseHandler(http.server.BaseHTTPRequestHandler):
    """Gives the page of each case at its number, such as /0."""

    def do_GET(self) -> None:
        name = self.path.strip("/")
        body = list(ALL_CASES.values())[int(name)].body if name.isdecimal() else _ONE
        data = _PAGE.replace("BODY", body).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def url() -> Iterator[str]:
    with QuietServer(("127.0.0.1", 0), CaseHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{cast(http.server.HTTPServer, server).server_port}/"
        server.shutdown()


@pytest.fixture
def session(native_library: Any, both_apis: str) -> Iterator[mitto.Session]:
    """A Session of each API in turn, or a skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    # At a scale of 1, so that each place is a pixel of the display.
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session:
        yield session


def _do(page: Any, step: tuple[int, int] | str) -> None:
    if not isinstance(step, str):
        page.mouse.move([(*step, 0)], timeout=_TIMEOUT)
    elif step[0] in "+-" and " " in step:
        buttons = [button_samples(button[1:], down=button[0] == "+", after=0.02) for button in step.split()]
        page._play(b"".join(buttons), _TIMEOUT)
    elif step.startswith("+"):
        page.mouse.down(step[1:], timeout=_TIMEOUT)
    elif step.startswith("-"):
        page.mouse.up(step[1:], timeout=_TIMEOUT)
    elif step.startswith("pause "):
        page.evaluate(f"wait({step.removeprefix('pause ')})", timeout=_TIMEOUT)
    elif step.startswith("press "):
        page.press(step.removeprefix("press "), hold=0, timeout=_TIMEOUT)
    elif step == "settle":
        page.evaluate("settled()", timeout=_TIMEOUT)
    else:
        page.evaluate(f"{{ {step} }} 0", timeout=_TIMEOUT)


@pytest.mark.parametrize("name", ALL_CASES)
def test_a_page_hears_of_its_input_as_in_chrome(session: mitto.Session, url: str, name: str) -> None:
    case = ALL_CASES[name]
    with session._open_page(  # pyright: ignore[reportPrivateUsage]
        f"{url}{list(ALL_CASES).index(name)}", timeout=_TIMEOUT
    ) as page:
        page.evaluate("settled()", timeout=_TIMEOUT)
        for step in case.steps:
            _do(page, step)
        page.evaluate("settled()" if case.needs_frame else "wait(500)", timeout=_TIMEOUT)
        assert page.evaluate("numbered(log)", timeout=_TIMEOUT) == case.log
        assert page.evaluate(case.script, timeout=_TIMEOUT) == case.result
