"""The wheel of a Page's mouse from Python, through both APIs: its events, who can cancel them, what they scroll and when
that ends, as Chrome 157 has it.

What Chrome on Windows gave for the wheel is in its Baseline, tests/baselines/157/input/wheel.json, which is replayed here.
docs/runtime.md, "Input", says what a Page does.
"""

import http.server
import itertools
import threading
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from mitto._errors import PageInputError
from mitto._input import button_samples, key_samples, wheel_samples
from tests.local_server import QuietServer
from tests.page_tasks import start_task
from tools.capture.input_form import input_normal_form
from tools.parity import BASELINES_DIRECTORY
from tools.parity import input as input_check
from tools.parity.input import load_input_baselines, record_input

_TIMEOUT = 30

# Up to so many milliseconds apart, the wheel's events go on scrolling what the first one did.
_LATCHING_TRANSACTION = 500

# Every document logs its own wheel, with its deltas, and the end of each scroll. The log of a frame goes to the page's,
# with "frame-" before each entry.
_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; }
  #tall, #wide { height: 3000px; }
  #wide { width: 5000px; }
  #box, #far { width: 200px; height: 200px; overflow: auto; }
  #far { position: absolute; top: 0; left: 300px; }
  #box > div { height: 350px; }
  iframe { display: block; width: 200px; height: 200px; border: 0; }
  #snap { position: relative; width: 500px; height: 500px; overflow: scroll; scroll-snap-type: x mandatory; }
  #space { width: 2000px; height: 2000px; }
  #snap > p { position: absolute; top: 0; width: 100px; height: 100px; margin: 0; scroll-snap-align: start; }
</style>
<script>
  const prefix = parent === window ? "" : "frame-";
  const log = [];
  const times = [];
  let ends = 0;
  let check = () => {};
  function put(entry) {
    if (prefix) { parent.postMessage(prefix + entry, "*"); return; }
    log.push(entry);
    if (/scrollend/.test(entry)) { ++ends; check(); }
  }
  function nameOf(node) { return node === document ? "document" : node.id || node.localName; }
  addEventListener("wheel", (event) => {
    times.push(event.timeStamp);
    put(`wheel ${nameOf(event.target)} ${event.deltaX},${event.deltaY}`);
  }, {capture: true, passive: true});
  addEventListener("scrollend", ({target}) => put(`scrollend ${nameOf(target)}`), true);
  addEventListener("message", ({data}) => put(data));
  const turns = () => log.filter((entry) => entry.startsWith("wheel"));
  // Waits until so many scrolls have ended.
  function ended(count) {
    return new Promise((resolve) => {
      check = () => { if (ends >= count) resolve(log.splice(0)); };
      check();
    });
  }
  // Waits until what an input has started has begun to show.
  function settled() {
    return new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(resolve))));
  }
</script><body>BODY</body>"""

_TALL = '<div id="tall"></div>'
_BOX = '<div id="box"><div id="inner"></div></div><div id="tall"></div>'
_SNAP = (
    '<div id="snap"><div id="space"></div><p id="first"></p><p id="second" style="left: 120px"></p>'
    '<p id="third" style="left: 240px"></p></div>'
)
_BODIES: Mapping[str, str] = {
    "": _TALL,
    "wide": '<div id="wide"></div>',
    "box": _BOX,
    "snap": _SNAP,
    "frame": '<iframe src="/"></iframe><div id="tall"></div>',
    "other": '<iframe src="OTHER/"></iframe><div id="tall"></div>',
}


class _BodyHandler(http.server.BaseHTTPRequestHandler):
    """Gives the page of each body at its name."""

    def do_GET(self) -> None:
        body = _BODIES.get(self.path.strip("/"))
        other = f"http://localhost:{cast(http.server.HTTPServer, self.server).server_port}"
        data = b"" if body is None else _PAGE.replace("BODY", body.replace("OTHER", other)).encode()
        self.send_response(404 if body is None else 200)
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
    with QuietServer(("127.0.0.1", 0), _BodyHandler) as server:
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
    page = session._open_page(url, timeout=_TIMEOUT)  # pyright: ignore[reportPrivateUsage]
    page.mouse.move([(100, 100, 0)], timeout=_TIMEOUT)
    return page


@pytest.fixture
def page(session: mitto.Session, url: str) -> Iterator[Any]:
    with _open_page(session, url) as page:
        yield page


def _evaluate(page: Any, script: str) -> Any:
    return page.evaluate(script, timeout=_TIMEOUT)


def _notch(page: Any, dy: float = 100, dx: float = 0) -> None:
    page.mouse.wheel(dx, dy, timeout=_TIMEOUT)


@dataclass(frozen=True)
class Case:
    """What a notch of the wheel does to a page, whose mouse is at 100,100.

    Attributes:
        body: The name of the page's body.
        log: What the page logs until the scroll has ended.
        place: A script that gives `at`, what has scrolled and how far.
        at: See `place`.
        prepare: A script that runs before.
        turn: How far the wheel turns to the right and down.
        key: A key that is down meanwhile.
    """

    body: str
    log: Sequence[str]
    place: str
    at: object
    prepare: str = ""
    turn: tuple[float, float] = (0, 100)
    key: str | None = None


CASES: Mapping[str, Case] = {
    "the page": Case("", ["wheel tall 0,100", "scrollend document"], "scrollY", 100),
    "a part of a notch": Case("", ["wheel tall 0,25", "scrollend document"], "scrollY", 25, turn=(0, 25)),
    "sideways": Case("wide", ["wheel wide 100,0", "scrollend document"], "[scrollX, scrollY]", [100, 0], turn=(100, 0)),
    # The event says what the wheel did, and the scroll goes the other way.
    "with Shift": Case(
        "wide", ["wheel wide 0,100", "scrollend document"], "[scrollX, scrollY]", [100, 0], key="ShiftLeft"
    ),
    "a box": Case("box", ["wheel inner 0,100", "scrollend box"], "[box.scrollTop, scrollY]", [100, 0]),
    "a box at its end": Case(
        "box",
        ["wheel inner 0,100", "scrollend document"],
        "[box.scrollTop, scrollY]",
        [150, 100],
        prepare="box.scrollTop = 150; await ended(1);",
    ),
    "a box that hides what is over": Case(
        "box",
        ["wheel inner 0,100", "scrollend document"],
        "[box.scrollTop, scrollY]",
        [0, 100],
        prepare="box.style.overflow = 'hidden';",
    ),
    "a frame": Case(
        "frame",
        ["frame-wheel tall 0,100", "frame-scrollend document"],
        "[frames[0].scrollY, scrollY]",
        [100, 0],
    ),
    "a frame of another site": Case("other", ["frame-wheel tall 0,100", "frame-scrollend document"], "scrollY", 0),
    # Where Blink's own web test, fast/scroll-snap/snaps-after-wheel-scrolling.html, has the box go. The next position in
    # the direction comes first, not the nearest.
    "to the next snap position": Case(
        "snap", ["wheel space 10,0", "scrollend snap"], "snap.scrollLeft", 120, turn=(10, 0)
    ),
    "back to the last snap position": Case(
        "snap",
        ["wheel space -10,0", "scrollend snap"],
        "snap.scrollLeft",
        0,
        prepare="snap.scrollLeft = 120; await ended(1);",
        turn=(-10, 0),
    ),
    "over a snap position": Case(
        "snap", ["wheel space 140,0", "scrollend snap"], "snap.scrollLeft", 240, turn=(140, 0)
    ),
    "over the last snap position": Case(
        "snap", ["wheel space 300,0", "scrollend snap"], "snap.scrollLeft", 240, turn=(300, 0)
    ),
    "along the axis without snap positions": Case(
        "snap", ["wheel space 0,100", "scrollend snap"], "[snap.scrollLeft, snap.scrollTop]", [0, 100]
    ),
}


@pytest.mark.parametrize("name", CASES)
def test_a_notch_scrolls_what_chrome_scrolls(session: mitto.Session, url: str, name: str) -> None:
    case = CASES[name]
    with _open_page(session, f"{url}{case.body}") as page:
        ends = _evaluate(page, f"(async () => {{ {case.prepare} return ends; }})()")
        if case.key:
            page.keyboard.down(case.key, timeout=_TIMEOUT)
        page.mouse.wheel(*case.turn, timeout=_TIMEOUT)
        assert _evaluate(page, f"ended({ends + 1})") == case.log
        assert _evaluate(page, case.place) == case.at


def test_the_wheel_is_as_recorded(page_program: None, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(input_check, "Session", mitto.Session)
    [baseline] = [
        item
        for item in load_input_baselines(BASELINES_DIRECTORY)
        if item.release == "157" and item.baseline.case == "wheel"
    ]

    record = record_input(baseline).record

    assert record is not None
    form = input_normal_form(record)
    assert form["events"] == baseline.baseline.form["events"]
    assert form["end"] == baseline.baseline.form["end"]


def test_an_event_of_the_wheel_has_what_chromes_has(page: Any) -> None:
    _evaluate(
        page,
        """{ const fields = ["deltaX", "deltaY", "deltaZ", "deltaMode", "wheelDelta", "wheelDeltaX", "wheelDeltaY",
          "clientX", "clientY", "button", "buttons", "detail", "bubbles", "composed", "cancelable", "isTrusted"];
        addEventListener("wheel", (event) => { globalThis.seen = fields.map((name) => event[name]); }, {passive: true});
        } 0""",
    )
    _notch(page, dy=-50)
    seen = _evaluate(page, "seen")
    assert seen == [0, -50, 0, 0, 60, 0, 60, 100, 100, 0, 0, 0, True, True, False, True]


def test_both_ways_at_once_are_one_event_for_a_passive_listener(page: Any) -> None:
    # Windows gives an event for each way. Nothing waits for an answer to the first, so both wait for the same frame.
    _notch(page, dx=100)
    assert _evaluate(page, "turns()") == ["wheel tall 100,100"]


def test_both_ways_at_once_are_two_events_for_a_listener_that_may_cancel(page: Any) -> None:
    # The second waits for the answer to the first.
    _evaluate(page, 'addEventListener("wheel", () => {}, {passive: false}); settled()')
    _notch(page, dx=100)
    _evaluate(page, "settled()")
    assert _evaluate(page, "turns()") == ["wheel tall 0,100", "wheel tall 100,0"]


_KEY = key_samples("a", down=True, after=None) + key_samples("a", down=False, after=None)
_CLICK = button_samples("left", down=True, after=None) + button_samples("left", down=False, after=None)


# As Blink's MainThreadEventQueue and MouseWheelEventQueue say. DevTools' Input domain can't bring it about, since it keeps
# the wheel back until the page has a frame.
@pytest.mark.parametrize(
    ("between", "is_passive", "seen"),
    [
        (_KEY, True, ["wheel tall 0,300", "keydown", "keyup"]),
        (_CLICK, True, ["wheel tall 0,300", "mousedown", "mouseup"]),
        # The second turn waits for the answer to the first.
        (_KEY, False, ["wheel tall 0,100", "keydown", "keyup", "wheel tall 0,200"]),
        # It has another key than the first.
        (key_samples("Shift", down=True, after=None), True, ["wheel tall 0,100", "keydown", "wheel tall 0,200"]),
    ],
    ids=["a-key", "a-click", "a-listener-that-may-cancel", "Shift"],
)
def test_a_turn_joins_the_one_before_other_input_while_both_wait(
    page: Any, between: bytes, is_passive: bool, seen: list[str]
) -> None:
    _evaluate(
        page,
        f"""{{
          tall.addEventListener("wheel", () => {{}}, {{passive: {str(is_passive).lower()}}});
          for (const type of ["keydown", "keyup", "mousedown", "mouseup"]) addEventListener(type, () => put(type), true);
        }} settled()""",
    )
    start_task(
        page,
        """
          const pending = () => navigator.scheduling.isInputPending({includeContinuous: true});
          let end = performance.now() + 20_000;
          while (performance.now() < end && !pending()) {}
          end = performance.now() + 500;
          while (performance.now() < end) {}
        """,
    )
    page._play(wheel_samples(0, 100, after=None) + between + wheel_samples(0, 200, after=None), _TIMEOUT)
    _evaluate(page, "settled()")
    assert _evaluate(page, "log.filter((entry) => !entry.startsWith('scrollend'))") == seen


def test_a_canceled_event_scrolls_nothing(page: Any) -> None:
    _evaluate(
        page,
        """globalThis.seen = [];
        tall.addEventListener("wheel", (event) => { seen.push(event.cancelable); event.preventDefault(); }); 0""",
    )
    _notch(page)
    _notch(page)
    _evaluate(page, "settled()")
    # Each can be canceled, as long as none has scrolled.
    assert _evaluate(page, "[seen, scrollY]") == [[True, True], 0]


def test_the_events_of_a_scroll_that_runs_cannot_be_canceled(page: Any) -> None:
    _evaluate(
        page,
        """globalThis.seen = [];
        tall.addEventListener("wheel", (event) => {
          seen.push(event.cancelable);
          if (seen.length > 1) event.preventDefault();
        }); 0""",
    )
    _notch(page)
    _notch(page)
    [first, second], times = _evaluate(page, "[seen, times]")
    assert first
    # A computer that is busy may be late for the second, which then starts a scroll of its own.
    is_late = times[1] - times[0] >= _LATCHING_TRANSACTION
    assert second == is_late
    _evaluate(page, "ended(1)")
    assert _evaluate(page, "scrollY") == (100 if is_late else 200)


def test_a_listener_of_the_window_is_passive(page: Any) -> None:
    _evaluate(
        page,
        """addEventListener("wheel", (event) => {
          event.preventDefault();
          globalThis.seen = [event.cancelable, event.defaultPrevented];
        }); 0""",
    )
    _notch(page)
    _evaluate(page, "ended(1)")
    assert _evaluate(page, "[seen, scrollY]") == [[False, False], 100]


def test_the_old_type_has_the_events_that_nothing_else_there_takes(page: Any) -> None:
    _evaluate(
        page,
        """globalThis.seen = [];
        for (const [node, type] of [[tall, "mousewheel"], [document.body, "mousewheel"], [document.body, "wheel"]]) {
          node.addEventListener(type, (event) => seen.push(`${nameOf(node)} ${event.type}`));
        } 0""",
    )
    _notch(page)
    assert _evaluate(page, "seen") == ["tall mousewheel", "body wheel"]


def test_the_wheel_keeps_to_the_box_that_it_scrolls(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}box") as page:
        for _ in range(3):
            _notch(page)
        times = _evaluate(page, "times")
        _evaluate(page, "ended(1)")
        if all(later - before < _LATCHING_TRANSACTION for before, later in itertools.pairwise(times)):
            assert _evaluate(page, "[box.scrollTop, scrollY]") == [150, 0]
        # Once that has ended, the page scrolls on.
        before = _evaluate(page, "(async () => { await settled(); return scrollY; })()")
        _notch(page)
        _evaluate(page, f"(async () => {{ while (scrollY < {before + 100}) await settled(); }})()")
        assert _evaluate(page, "box.scrollTop") == 150


def test_a_scroll_that_runs_keeps_the_wheel_as_the_mouse_moves_on(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}box") as page:
        _evaluate(
            page,
            """globalThis.seen = [];
            addEventListener("wheel", (event) => { seen.push([event.cancelable, box.scrollTop]); }, {passive: false});
            0""",
        )
        _notch(page)
        page.mouse.move([(100, 300, 0)], timeout=_TIMEOUT)
        _notch(page)
        _evaluate(page, "ended(1)")
        [first, second] = _evaluate(page, "seen")
        # The mouse has gone far enough for a wheel of its own, whose first event can be canceled.
        assert first == [True, 0]
        assert second[0] is True
        # A computer that is busy may be late for the second, and the box's scroll is over then.
        if second[1] < 100:
            assert _evaluate(page, "[box.scrollTop, scrollY]") == [150, 0]


def test_a_scroll_is_smooth_and_has_one_end(page: Any) -> None:
    _evaluate(page, 'globalThis.places = []; addEventListener("scroll", () => places.push(scrollY)); 0')
    _notch(page, dy=400)
    assert _evaluate(page, "ended(1)") == ["wheel tall 0,400", "scrollend document"]
    places = _evaluate(page, "places")
    assert places == sorted(places)
    assert places[-1] == 400
    # A computer that is busy shows fewer of its frames, yet not the end alone.
    assert len(places) > 1


def test_a_turn_back_goes_the_other_way(page: Any) -> None:
    _notch(page, dy=300)
    _evaluate(page, "ended(1)")
    _notch(page, dy=-100)
    _evaluate(page, "ended(2)")
    assert _evaluate(page, "scrollY") == 200


def test_the_wheel_ends_a_scripts_scroll(page: Any) -> None:
    _evaluate(
        page,
        """scrollTo({top: 2000, behavior: "smooth"});
        new Promise((resolve) => {
          addEventListener("scroll", () => { if (scrollY > 200) resolve(0); });
        })""",
    )
    _notch(page, dy=-100)
    _evaluate(page, "ended(1)")
    assert _evaluate(page, "scrollY") < 2000


def test_a_turn_that_scrolls_nothing_leaves_a_scripts_scroll(page: Any) -> None:
    _evaluate(page, "scrollTo({top: 2000, behavior: 'smooth'}); 0")
    page.mouse.wheel(-100, 0, timeout=_TIMEOUT)
    _evaluate(page, "ended(1)")
    assert _evaluate(page, "scrollY") == 2000


def test_a_box_that_goes_ends_its_scroll(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}box") as page:
        _notch(page)
        _evaluate(page, "box.remove(); settled()")
        _notch(page)
        _evaluate(page, "(async () => { await settled(); return log; })()")
        assert _evaluate(page, "document.querySelector('#box')") is None


def test_the_hover_follows_a_scroll(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}box") as page:
        assert _evaluate(page, "box.matches(':hover')") is True
        _evaluate(page, "box.style.overflow = 'hidden'; settled()")
        _notch(page, dy=300)
        _evaluate(page, "ended(1)")
        _evaluate(page, "(async () => { while (!tall.matches(':hover')) await settled(); })()")
        assert _evaluate(page, "box.matches(':hover')") is False


def test_the_wheel_activates_nothing(page: Any) -> None:
    _notch(page)
    assert _evaluate(page, "[navigator.userActivation.hasBeenActive, document.activeElement.localName]") == [
        False,
        "body",
    ]


def test_the_wheel_turns_in_the_viewport_alone(page: Any) -> None:
    page.mouse.move([(-10, 100, 0)], timeout=_TIMEOUT)
    with pytest.raises(PageInputError, match="viewport"):
        _notch(page)
    page.mouse.move([(100, 100, 0)], timeout=_TIMEOUT)
    _notch(page)
    assert _evaluate(page, "log") == ["wheel tall 0,100"]


def test_webdrivers_wheel_scrolls_at_once(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}box") as page:
        _evaluate(page, 'globalThis.places = []; box.addEventListener("scroll", () => places.push(box.scrollTop)); 0')
        scroll = {"type": "scroll", "x": 0, "y": 0, "deltaX": 0, "deltaY": 30, "origin": {"selectors": ["#box"]}}
        page._perform_actions([{"type": "wheel", "id": "wheel", "actions": [scroll]}], timeout=_TIMEOUT)
        assert _evaluate(page, "ended(1)") == ["wheel inner 0,30", "scrollend box"]
        assert _evaluate(page, "places") == [30]


def _log_snaps(page: Any) -> None:
    _evaluate(
        page,
        """globalThis.places = [];
        globalThis.snaps = [];
        snap.addEventListener("scroll", () => places.push(snap.scrollLeft));
        for (const type of ["scrollsnapchanging", "scrollsnapchange"]) {
          snap.addEventListener(type, (event) => snaps.push(`${type} ${event.snapTargetInline?.id}`));
        } 0""",
    )


# WebDriver's wheel counts in pixels, as a touchpad does, so the nearest position is the one.
@pytest.mark.parametrize(
    ("dx", "place", "snaps"), [(70, 120, ["scrollsnapchanging second", "scrollsnapchange second"]), (50, 0, [])]
)
def test_webdrivers_wheel_snaps_to_the_nearest_position(
    session: mitto.Session, url: str, dx: int, place: int, snaps: list[str]
) -> None:
    with _open_page(session, f"{url}snap") as page:
        _log_snaps(page)
        scroll = {"type": "scroll", "x": 0, "y": 0, "deltaX": dx, "deltaY": 0, "origin": {"selectors": ["#snap"]}}
        page._perform_actions([{"type": "wheel", "id": "wheel", "actions": [scroll]}], timeout=_TIMEOUT)
        assert _evaluate(page, "ended(1)") == [f"wheel space {dx},0", "scrollend snap"]
        _evaluate(page, "settled()")
        assert _evaluate(page, "[places.at(-1), snaps]") == [place, snaps]


def test_the_page_hears_of_the_snap_once(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}snap") as page:
        _log_snaps(page)
        _notch(page, dy=0, dx=10)
        _evaluate(page, "ended(1)")
        _evaluate(page, "settled()")
        places, snaps, ends = _evaluate(page, "[places, snaps, ends]")
        # It goes on from where the wheel took it, without a way back and without another end.
        assert places == sorted(places)
        assert (places[-1], ends) == (120, 1)
        assert snaps == ["scrollsnapchanging second", "scrollsnapchange second"]


def test_the_wheel_goes_on_from_a_snap(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}snap") as page:
        _notch(page, dy=0, dx=10)
        _evaluate(page, "ended(1)")
        _notch(page, dy=0, dx=10)
        _evaluate(page, "ended(2)")
        assert _evaluate(page, "snap.scrollLeft") == 240
