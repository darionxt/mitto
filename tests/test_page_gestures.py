"""What a hand does in a Page from Python, through both APIs: click(), hover(), drag(), scroll() and type() on real pages.

How the hand moves is tests/test_gestures.py's; here is where a Page says that an element is, what covers it, and that the
page gets its events there. docs/runtime.md, "Input", says what a Page does.
"""

import http.server
import os
import sys
import threading
from collections.abc import Callable, Iterator, Mapping, Sequence
from concurrent.futures import Future, ThreadPoolExecutor
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._errors import PageError, PageInputError, PageTimeoutError
from tests.local_server import QuietServer

_TIMEOUT = 60

# Logs what the mouse does where, but for its moves, of which it counts those that no element of the page gets.
_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; height: 600px; }
  #a, #b { position: absolute; top: 200px; left: 300px; width: 120px; height: 40px; }
  #b { left: 600px; }
  .box { overflow: auto; width: 300px; height: 200px; }
</style>
<script>
  const log = [];
  function nameOf(node) { return node.id || node.localName || "document"; }
  for (const type of ["mousedown", "mouseup", "click", "auxclick", "dblclick", "wheel", "keydown"]) {
    addEventListener(type, (event) => log.push(`${type} ${nameOf(event.target)}`), {capture: true, passive: true});
  }
  addEventListener("mouseover", (event) => log.push(`over ${nameOf(event.target)}`), true);
  let last;
  addEventListener("mousemove", (event) => { last = event; }, true);
  // The log without what the mouse was over on its way.
  function taken() { return log.splice(0).filter((entry) => !entry.startsWith("over ")); }
  function isLastMoveIn(element) {
    const {left, top, right, bottom} = element.getBoundingClientRect();
    return left <= last.clientX && last.clientX < right && top <= last.clientY && last.clientY < bottom;
  }
</script><body>BODY</body>"""

_TWO = '<button id="a">A</button><button id="b">B</button>'
_BELOW = f'{_TWO}<div style="height: 5000px"></div><button id="c">C</button><div style="height: 5000px"></div>'
_IN_BOXES = """<div style="height: 3000px"></div>
<div class="box" id="outer"><div style="height: 900px"></div>
  <div class="box" id="inner" style="width: 280px; height: 150px">
    <div style="height: 700px; width: 2000px"></div><button id="c" style="margin-left: 1200px">C</button>
    <div style="height: 700px"></div>
  </div><div style="height: 900px"></div>
</div><div style="height: 3000px"></div>"""

# Elements that a person can click, each "#c", which is where the events go unless the case names another one.
_CLICKED: Mapping[str, tuple[str, str]] = {
    "a button": ('<button id="c">C</button>', "c"),
    "a part of it": (
        '<div id="c" style="width: 80px; height: 80px"><b id="d" style="display: block; height: 80px">D</b></div>',
        "d",
    ),
    "a link of several lines": (
        '<p style="width: 200px">Some words before <a id="c" href="#x">and a link that goes on for lines</a>, and more</p>',
        "c",
    ),
    "a transformed one": (
        '<div id="c" style="width: 50px; height: 50px; translate: 500px 300px; rotate: 20deg; scale: 3"></div>',
        "c",
    ),
    "a thin one that is rotated": (
        '<div id="c" style="width: 300px; height: 6px; translate: 400px 300px; rotate: 45deg"></div>',
        "c",
    ),
    "one that half shows": (
        '<div style="overflow: hidden; width: 100px; height: 20px"><div id="c" style="width: 400px; height: 400px"></div></div>',
        "c",
    ),
    "one in a shadow tree": (
        '<div id="c" style="width: 200px"></div><script>c.attachShadow({mode: "open"}).innerHTML = "<button>C</button>";</script>',
        "c",
    ),
    "one line high": ('<div id="c" style="width: 200px; height: 1px"></div>', "c"),
    "a frame": (
        '<iframe id="c" srcdoc="<p>text" style="position: absolute; width: 300px; height: 150px"></iframe>',
        "",
    ),
    "one below": (_BELOW, "c"),
    "one in boxes that scroll": (_IN_BOXES, "c"),
    "one in a box that shows in part": (
        '<div class="box" style="height: 3000px"><div style="height: 2500px"></div><button id="c">C</button>'
        '<div style="height: 2500px"></div></div>',
        "c",
    ),
    "a fixed one on a page that has scrolled": (
        '<button id="c" style="position: fixed; top: 300px">C</button><div style="height: 5000px"></div>'
        "<script>scrollTo(0, 2000);</script>",
        "c",
    ),
}

# Elements that a person can't click, with what the error says.
_NOT_CLICKED: Mapping[str, tuple[str, str]] = {
    "none": (_TWO, "no element matches '#c'"),
    "one without a box": ('<button id="c" hidden>C</button>', "nothing shows of the element that matches '#c'"),
    "an invisible one": ('<button id="c" style="visibility: hidden">C</button>', "nothing shows"),
    "an empty one": ('<div id="c"></div>', "nothing shows"),
    "one in a closed details": ('<details><summary>S</summary><button id="c">C</button></details>', "nothing shows"),
    "one outside the page": ('<button id="c" style="position: absolute; left: -500px">C</button>', "nothing shows"),
    "one that is clipped": (
        '<div style="overflow: hidden; height: 100px"><div style="height: 200px"></div><button id="c">C</button></div>',
        "nothing shows",
    ),
    "one under a cover": (
        '<button id="c">C</button><div id="veil" style="position: fixed; inset: 0"></div>',
        "<div id=\"veil\"> covers the element that matches '#c'",
    ),
    "one that lets the mouse through": (
        '<main><button id="c" style="pointer-events: none">C</button></main>',
        "<main> covers the element that matches '#c'",
    ),
}


class _Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        name = self.path.strip("/")
        bodies = [body for body, _ in [*_CLICKED.values(), *_NOT_CLICKED.values()]]
        body = _BELOW if name == "below" else bodies[int(name)] if name.isdecimal() else _TWO
        data = _PAGE.replace("BODY", body).encode()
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
    with QuietServer(("127.0.0.1", 0), _Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


# A pixel of the display is a CSS pixel, or two thirds of one.
@pytest.fixture(params=[1.0, 1.5])
def session(page_program: None, request: pytest.FixtureRequest) -> Iterator[mitto.Session]:
    scale: float = request.param
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=scale)
    with mitto.Session(machine=machine, _allow_popups=True) as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Any:
    return session._open_page(url, timeout=_TIMEOUT)  # pyright: ignore[reportPrivateUsage]


@pytest.fixture
def page(session: mitto.Session, url: str) -> Iterator[Any]:
    with _open_page(session, url) as page:
        yield page


def _taken(page: Any) -> list[str]:
    return page.evaluate("taken()", timeout=_TIMEOUT)


def _clicked(name: str) -> list[str]:
    return [f"mousedown {name}", f"mouseup {name}", f"click {name}"]


@pytest.mark.parametrize("name", _CLICKED)
def test_a_click_reaches_what_a_person_can_click(session: mitto.Session, url: str, name: str) -> None:
    _, target = _CLICKED[name]
    with _open_page(session, f"{url}{list(_CLICKED).index(name)}") as page:
        page.click("#c", timeout=_TIMEOUT)
        entries = [entry for entry in _taken(page) if not entry.startswith("wheel ")]
        # What a frame shows gets the events of the mouse, and the page none.
        assert entries == (_clicked(target) if target else [])


@pytest.mark.parametrize("name", _NOT_CLICKED)
def test_a_click_says_why_a_person_can_not_click(session: mitto.Session, url: str, name: str) -> None:
    _, message = _NOT_CLICKED[name]
    with _open_page(session, f"{url}{len(_CLICKED) + list(_NOT_CLICKED).index(name)}") as page:
        with pytest.raises(PageInputError) as error:
            page.click("#c", timeout=_TIMEOUT)
        assert message in str(error.value)
        assert _taken(page) == []


def test_a_click_at_a_place_goes_there(page: Any) -> None:
    page.click((310, 210), timeout=_TIMEOUT)
    assert _taken(page) == _clicked("a")
    assert page.evaluate("[last.clientX, last.clientY]", timeout=_TIMEOUT) == [310, 210]
    with pytest.raises(PageInputError, match="outside the viewport"):
        page.click((10, 5000), timeout=_TIMEOUT)


@pytest.mark.parametrize(
    ("options", "log"),
    [
        ({"button": "right"}, ["mousedown a", "mouseup a", "auxclick a"]),
        ({"button": "middle"}, ["mousedown a", "mouseup a", "auxclick a"]),
        ({"count": 2}, [*_clicked("a"), *_clicked("a"), "dblclick a"]),
    ],
)
def test_a_click_takes_a_button_and_a_count(page: Any, options: Mapping[str, Any], log: Sequence[str]) -> None:
    page.click("#a", **options, timeout=_TIMEOUT)
    assert _taken(page) == log


def test_a_click_is_a_persons_to_the_page(page: Any) -> None:
    page.evaluate(
        "a.onclick = (event) => { globalThis.seen = [event.isTrusted, navigator.userActivation.isActive]; }; 0",
        timeout=_TIMEOUT,
    )
    page.click("#a", timeout=_TIMEOUT)
    assert page.evaluate("seen", timeout=_TIMEOUT) == [True, True]


def test_the_mouse_comes_from_outside_and_stays_where_it_was(page: Any) -> None:
    page.evaluate(
        "globalThis.moves = []; addEventListener('mousemove', (event) => "
        "{ for (const move of event.getCoalescedEvents?.() ?? [event]) moves.push([move.clientX, move.clientY]); }); 0",
        timeout=_TIMEOUT,
    )
    page.hover("#a", timeout=_TIMEOUT)
    assert page.evaluate("isLastMoveIn(a)", timeout=_TIMEOUT)
    [[x, y], *_] = page.evaluate("moves", timeout=_TIMEOUT)
    width, height = page.evaluate("[innerWidth, innerHeight]", timeout=_TIMEOUT)
    # Within one report of a fast hand of an edge.
    assert min(x, y, width - x, height - y) < 200
    before = page.evaluate("moves.length", timeout=_TIMEOUT)
    page.hover("#b", timeout=_TIMEOUT)
    [[x, y], *_] = page.evaluate(f"moves.slice({before})", timeout=_TIMEOUT)
    left, top, width, height = 300, 200, 120, 40
    assert left - 50 < x < left + width + 100
    assert top - 50 < y < top + height + 50
    assert _taken(page) == []


def test_an_element_that_moves_away_once_is_followed(page: Any) -> None:
    page.evaluate("a.addEventListener('mouseover', () => { a.style.left = '600px'; b.remove(); }, {once: true}); 0")
    page.click("#a", timeout=_TIMEOUT)
    assert _taken(page) == _clicked("a")


def test_what_covers_one_place_of_an_element_does_not_keep_the_mouse_from_another(page: Any) -> None:
    page.mouse.move([(302, 220, 0)], timeout=_TIMEOUT)
    page.evaluate(
        "a.insertAdjacentHTML('afterend', '<div id=veil style=\"position: absolute; top: 200px; left: 300px; "
        "width: 6px; height: 40px\"></div>'); 0",
        timeout=_TIMEOUT,
    )
    page.click("#a", timeout=_TIMEOUT)
    assert _taken(page) == _clicked("a")


def test_a_drag_goes_from_one_element_to_the_other(page: Any) -> None:
    page.drag("#a", "#b", timeout=_TIMEOUT)
    assert _taken(page) == ["mousedown a", "mouseup b", "click body"]


def test_a_drag_ends_on_what_covers_its_end(page: Any) -> None:
    page.evaluate(
        "b.insertAdjacentHTML('afterend', '<div id=veil style=\"position: absolute; top: 200px; left: 600px; "
        "width: 120px; height: 40px\"></div>'); 0",
        timeout=_TIMEOUT,
    )
    page.drag("#a", "#b", timeout=_TIMEOUT)
    assert _taken(page) == ["mousedown a", "mouseup veil", "click body"]


def test_clicks_at_once_each_press_their_own_element(page: Any) -> None:
    for _ in range(3):
        with ThreadPoolExecutor(2) as pool:
            for click in [pool.submit(page.click, target, timeout=_TIMEOUT) for target in ("#a", "#b")]:
                click.result()
        # Two clicks in a row on one element may be a double click.
        log = [entry for entry in _taken(page) if not entry.startswith("dblclick ")]
        assert sorted([log[:3], log[3:]]) == [_clicked("a"), _clicked("b")]


def _begin_long_move(page: Any, pool: ThreadPoolExecutor) -> Future[None]:
    """Have another thread take the mouse for longer than a test takes, and return once it has it."""
    moves = pool.submit(page.mouse.move, [(10, 10, 0), (20, 20, 100)], timeout=2 * _TIMEOUT)
    seen = "new Promise((resolve) => { if (last) resolve(); addEventListener('mousemove', () => resolve()); })"
    page.evaluate(seen, timeout=_TIMEOUT)
    return moves


def test_a_call_waits_for_the_mouse_no_longer_than_its_timeout(page: Any) -> None:
    with ThreadPoolExecutor(1) as pool:
        moves = _begin_long_move(page, pool)
        with pytest.raises(PageTimeoutError):
            page.click("#a", timeout=0.1)
        assert _taken(page) == []
        page.close()
        with pytest.raises(ValueError, match="closed"):
            moves.result()


def test_a_call_that_waits_for_the_mouse_ends_with_its_popup(page: Any, url: str) -> None:
    page.evaluate(f"globalThis.opened = open({url!r}); 0", timeout=_TIMEOUT)
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    popup.wait_for_load(timeout=_TIMEOUT)
    with ThreadPoolExecutor(2) as pool:
        moves = _begin_long_move(page, pool)
        click = pool.submit(popup.click, "#a", timeout=_TIMEOUT)
        page.evaluate("opened.close(); 0", timeout=_TIMEOUT)
        with pytest.raises(PageError, match="destroyed"):
            click.result()
        assert not moves.done()
        page.close()
        with pytest.raises(ValueError, match="closed"):
            moves.result()


def test_a_viewport_wider_than_a_mouse_can_go_has_the_gestures(page_program: None, url: str) -> None:
    machine = mitto.Machine.draw(
        seed=1,
        display_width=40_000,
        display_height=1080,
        scale=1,
        work_area_x=0,
        work_area_y=0,
        work_area_width=40_000,
        work_area_height=1040,
        window_state="maximised",
        window_x=0,
        window_y=0,
        window_width=40_000,
        window_height=1040,
        viewport_width=40_000,
        viewport_height=920,
    )
    with mitto.Session(machine=machine) as session, _open_page(session, url) as page:
        page.evaluate("document.body.innerHTML = '<div id=c style=\"height: 40px\"></div>'; 0", timeout=_TIMEOUT)
        page.mouse.move([(32_767, 100, 0)], timeout=_TIMEOUT)
        page.click("#c", timeout=_TIMEOUT)
        assert _taken(page) == _clicked("c")


def test_the_wheel_scrolls_what_the_mouse_is_over(session: mitto.Session, url: str) -> None:
    with _open_page(session, f"{url}below") as page:
        page.scroll(3, timeout=_TIMEOUT)
        page.evaluate("new Promise((resolve) => { if (scrollY >= 300) resolve(); onscrollend = resolve; })")
        assert page.evaluate("scrollY", timeout=_TIMEOUT) == pytest.approx(300, abs=1)
        page.click("#c", timeout=_TIMEOUT)
        assert page.evaluate("isLastMoveIn(c)", timeout=_TIMEOUT)


def test_typing_clicks_the_field_that_it_types_into(page: Any) -> None:
    page.evaluate("document.body.innerHTML = '<input id=c><input id=d>'; 0", timeout=_TIMEOUT)
    page.type("#d", "ab", timeout=_TIMEOUT)
    assert _taken(page) == [*_clicked("d"), "keydown d", "keydown d"]
    page.type("#d", "c", timeout=_TIMEOUT)
    assert _taken(page) == ["keydown d"]


def test_a_popup_has_the_gestures_and_ends_them_as_it_closes(page: Any, url: str) -> None:
    page.evaluate(f"open({url!r}); 0", timeout=_TIMEOUT)
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    popup.wait_for_load(timeout=_TIMEOUT)
    popup.click("#b", timeout=_TIMEOUT)
    assert popup.evaluate("taken()", timeout=_TIMEOUT) == _clicked("b")
    assert _taken(page) == []
    popup.evaluate("a.onclick = () => close(); 0", timeout=_TIMEOUT)
    popup.click("#a", timeout=_TIMEOUT)
    with pytest.raises(PageError, match="destroyed"):
        popup.hover("#b", timeout=_TIMEOUT)


def _click_by_hand(popup: Any) -> None:
    popup.mouse.move([(350, 220, 0)], timeout=_TIMEOUT)
    popup.mouse.down(timeout=_TIMEOUT)
    popup.mouse.up(timeout=_TIMEOUT)


# The inputs whose last event closes the popup, each with that event.
_CLOSING: Mapping[str, tuple[str, Callable[[Any], None]]] = {
    "click()": ("click", lambda popup: popup.click("#a", hold=0, timeout=_TIMEOUT)),
    "mouse.up()": ("click", _click_by_hand),
    "press()": ("keyup", lambda popup: popup.press("a", hold=0, timeout=_TIMEOUT)),
    "mouse.move()": ("mousemove", lambda popup: popup.mouse.move([(350, 220, 0)], timeout=_TIMEOUT)),
}


@pytest.mark.parametrize("name", _CLOSING)
def test_an_input_whose_last_event_closes_its_window_has_been_played(page: Any, url: str, name: str) -> None:
    event, play = _CLOSING[name]
    # On one processor, the page's thread often runs the event, and the close, before the thread that plays the samples
    # goes on. The end of the input has to have gone with the event.
    if sys.platform == "linux":
        for thread in Path(f"/proc/{page.process_id}/task").iterdir():
            os.sched_setaffinity(int(thread.name), {min(os.sched_getaffinity(0))})
    for _ in range(10):
        page.evaluate(f"open({url!r}); 0", timeout=_TIMEOUT)
        popup = page.wait_for_popup(timeout=_TIMEOUT)
        popup.wait_for_load(timeout=_TIMEOUT)
        popup.evaluate(f"addEventListener({event!r}, () => close()); 0", timeout=_TIMEOUT)
        play(popup)
        # The window goes a little later than its event.
        page.evaluate("new Promise((resolve) => setTimeout(resolve))", timeout=_TIMEOUT)
        with pytest.raises(PageError, match="destroyed"):
            popup.hover("#b", timeout=_TIMEOUT)


def test_looking_for_an_element_runs_nothing_of_the_page(page: Any) -> None:
    page.evaluate(
        "globalThis.calls = 0; for (const name of ['querySelector', 'elementFromPoint', 'getClientRects']) "
        "for (const prototype of [Document.prototype, Element.prototype]) if (name in prototype) "
        "{ const own = prototype[name]; prototype[name] = function (...rest) { ++calls; return own.apply(this, rest); }; } 0",
        timeout=_TIMEOUT,
    )
    page.click("#a", timeout=_TIMEOUT)
    assert page.evaluate("calls", timeout=_TIMEOUT) == 0
