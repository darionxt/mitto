"""What the keys that a caller presses scroll in a Page that a Session opened, through both APIs.

How far a key goes is what Blink 157 computes: 40 CSS pixels for a line, 87.5% of what is seen for a page, and all of the
content for its ends. The cases of tests/key_scroll_cases.js have what Chrome 157 gave, on Windows but for those of
fieldsets, text fields, textareas and held keys, and those of tests/key_snap_cases.js what it gave on a Mac, as
tests/key_cases.py says. docs/runtime.md, "Scrolling", says what a Page does.
"""

import json
import threading
from collections.abc import Iterator
from typing import Any, NamedTuple

import pytest

import mitto
from mitto import _native
from tests.key_cases import empty_page, unlike_chrome
from tests.page_server import RecordingServer, Route

_TIMEOUT_SECONDS = 60
_LINE = 40
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_LONG = "<div style='width: 3000px; height: 5000px'></div>"
# The page with the case's markup, the element that the keys go to, and what the page hears of its scrolls.
_SET_UP = """([markup, focus]) => {
  document.body.innerHTML = markup;
  window.heard = [];
  for (const type of ["scroll", "scrollend"]) {
    document.addEventListener(type, () => heard.at(-1) === type || heard.push(type));
  }
  document.getElementById(focus)?.focus({ preventScroll: true });
}"""
# Where the viewport and the box "s" are, once neither has moved for 20 frames.
_REST = """(async () => {
  const read = () => [scrollX, scrollY, ...[document.getElementById("s")].filter(Boolean)
    .flatMap((box) => [box.scrollLeft, box.scrollTop])];
  let last = read();
  for (let same = 0; same < 20;) {
    await new Promise((resolve) => requestAnimationFrame(resolve));
    const now = read();
    same = now.join() === last.join() ? same + 1 : 0;
    last = now;
  }
  return last;
})()"""


class _View(NamedTuple):
    """What the viewport shows and how far it can scroll, in CSS pixels."""

    width: int
    height: int
    right: int
    bottom: int

    @property
    def page(self) -> int:
        return int(self.height * 0.875)

    def place(self, *offsets: int | str) -> list[int]:
        """The offsets, of which a name stands for one of the numbers above."""
        return [getattr(self, offset) if isinstance(offset, str) else offset for offset in offsets]


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as server:
        yield server


@pytest.fixture
def page(native_library: Any, both_apis: str, server: RecordingServer) -> Iterator[Any]:
    """Open a Page at an empty page through each API in turn, or skip without a Page program."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    machine = mitto.Machine.draw(seed=1, scale=1.0)
    with (
        mitto.Session(machine=machine) as session,
        session._open_page(server.page("/", _PAGE), timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        yield page


def _set_up(page: Any, markup: str, focus: str = "") -> _View:
    page.evaluate(f"({_SET_UP})({json.dumps([markup, focus])})", timeout=_TIMEOUT_SECONDS)
    root = "document.documentElement"
    return _View(
        *page.evaluate(
            f"[{root}.clientWidth, {root}.clientHeight, {root}.scrollWidth - {root}.clientWidth,"
            f" {root}.scrollHeight - {root}.clientHeight]",
            timeout=_TIMEOUT_SECONDS,
        )
    )


def _press(page: Any, *keys: str) -> list[int]:
    """Press each key, and return where the scrolls end."""
    for key in keys:
        page.press(key, timeout=_TIMEOUT_SECONDS)
    return _rest(page)


def _rest(page: Any) -> list[int]:
    return page.evaluate(_REST, timeout=_TIMEOUT_SECONDS)


@pytest.mark.parametrize(
    ("keys", "expected"),
    [
        (["ArrowDown", "ArrowDown", "ArrowRight", "ArrowUp"], (_LINE, _LINE)),
        (["ArrowUp", "ArrowLeft"], (0, 0)),
        (["Space"], (0, "page")),
        (["Space", "Space", "Shift+Space"], (0, "page")),
        (["PageDown", "PageDown", "PageUp"], (0, "page")),
        (["End"], (0, "bottom")),
        (["Control+End"], (0, "bottom")),
        (["Control+ArrowDown", "Shift+ArrowDown", "Alt+ArrowDown", "Control+PageDown"], (0, 0)),
    ],
)
def test_keys_scroll_the_document(page: Any, keys: list[str], expected: tuple[int | str, int | str]) -> None:
    view = _set_up(page, _LONG)
    assert _press(page, *keys) == view.place(*expected)


def test_a_key_as_a_scroll_ends_is_not_lost(page: Any) -> None:
    view = _set_up(page, _LONG)
    # The scroll of a key takes 150 ms, and its last frame may come up to one later.
    for milliseconds in range(136, 184, 4):
        page.evaluate("scrollTo(0, 0)", timeout=_TIMEOUT_SECONDS)
        page.keyboard.down("PageDown", timeout=_TIMEOUT_SECONDS)
        page.keyboard.up("PageDown", after=0, timeout=_TIMEOUT_SECONDS)
        page.keyboard.down("PageDown", after=milliseconds / 1000, timeout=_TIMEOUT_SECONDS)
        page.keyboard.up("PageDown", timeout=_TIMEOUT_SECONDS)
        assert _rest(page) == [0, 2 * view.page], milliseconds


@pytest.mark.parametrize("key", ["Home", "Control+Home"])
def test_home_scrolls_back_to_the_start(page: Any, key: str) -> None:
    _set_up(page, _LONG)
    page.evaluate("scrollTo(100, 1000)", timeout=_TIMEOUT_SECONDS)
    assert _press(page, key) == [100, 0]


def _box(style: str = "", height: int = 2000) -> str:
    """The markup of a box of 200 pixels that can have the focus, before what makes the document scroll."""
    return (
        f"<div id=s tabindex=0 style='width: 200px; height: 200px; overflow: auto; scrollbar-width: none; {style}'>"
        f"<div style='width: 500px; height: {height}px'></div></div>{_LONG}"
    )


def test_keys_scroll_the_box_with_the_focus(page: Any) -> None:
    _set_up(page, _box(), focus="s")
    assert _press(page, "ArrowDown", "PageDown", "ArrowRight") == [0, 0, _LINE, _LINE + 175]


def test_a_box_at_its_end_gives_the_key_to_what_is_around_it(page: Any) -> None:
    _set_up(page, _box(height=300), focus="s")
    assert _press(page, "End") == [0, 0, 0, 100]
    assert _press(page, "ArrowDown") == [0, _LINE, 0, 100]


def test_a_box_that_keeps_its_scrolls_does_not(page: Any) -> None:
    _set_up(page, _box("overscroll-behavior: contain", height=300), focus="s")
    assert _press(page, "End") == [0, 0, 0, 100]
    assert _press(page, "ArrowDown") == [0, 0, 0, 100]


def test_keys_leave_a_hidden_box_alone(page: Any) -> None:
    _set_up(page, _box("overflow: hidden"), focus="s")
    assert _press(page, "ArrowDown") == [0, _LINE, 0, 0]


def test_space_follows_the_writing_mode(page: Any) -> None:
    # Wider than two windows of any Machine, so that a page of it fits.
    view = _set_up(page, "<div style='width: 9000px; height: 5000px'></div>")
    page.evaluate("document.documentElement.style.writingMode = 'vertical-rl'", timeout=_TIMEOUT_SECONDS)
    assert _press(page, "Space") == [-int(view.width * 0.875), 0]


@pytest.mark.parametrize(("key", "type"), [("PageDown", "keydown"), ("Space", "keypress")])
def test_a_key_that_a_listener_cancels_scrolls_nothing(page: Any, key: str, type: str) -> None:
    _set_up(page, _LONG)
    page.evaluate(
        f"addEventListener('{type}', (event) => event.preventDefault(), {{ once: true }})", timeout=_TIMEOUT_SECONDS
    )
    assert _press(page, key) == [0, 0]


def test_a_frame_that_does_not_scroll_gives_the_keys_but_space_to_its_parent(page: Any) -> None:
    view = _set_up(page, f"<iframe id=f srcdoc='<p>a'></iframe>{_LONG}")
    page.evaluate(
        "(async () => {"
        "  if (!frames[0].document.querySelector('p')) await new Promise((resolve) => (f.onload = resolve));"
        "  frames[0].focus();"
        "})()",
        timeout=_TIMEOUT_SECONDS,
    )
    assert _press(page, "Space") == [0, 0]
    assert _press(page, "PageDown") == [0, view.page]


def test_scrollend_waits_for_the_key_to_come_up(page: Any) -> None:
    view = _set_up(page, _LONG)
    page.keyboard.down("PageDown", timeout=_TIMEOUT_SECONDS)
    assert _rest(page) == [0, view.page]
    assert page.evaluate("heard", timeout=_TIMEOUT_SECONDS) == ["scroll"]
    page.keyboard.up("PageDown", timeout=_TIMEOUT_SECONDS)
    assert _rest(page) == [0, view.page]
    assert page.evaluate("heard", timeout=_TIMEOUT_SECONDS) == ["scroll", "scrollend"]


def test_scrollend_follows_the_scroll_of_a_key_that_is_up(page: Any) -> None:
    _set_up(page, _LONG)
    _press(page, "PageDown")
    assert page.evaluate("heard", timeout=_TIMEOUT_SECONDS) == ["scroll", "scrollend"]


def test_what_a_key_brings_under_the_mouse_is_hovered_while_the_key_is_down(page: Any) -> None:
    _set_up(page, '<div style="height: 80px"></div><div id="next" style="height: 5000px"></div>')
    page.mouse.move([(50, 60, 0)], timeout=_TIMEOUT_SECONDS)
    is_hovered = "document.getElementById('next').matches(':hover')"
    assert page.evaluate(is_hovered, timeout=_TIMEOUT_SECONDS) is False
    page.keyboard.down("ArrowDown", timeout=_TIMEOUT_SECONDS)
    assert _rest(page) == [0, _LINE]
    assert page.evaluate(f"[{is_hovered}, ...heard]", timeout=_TIMEOUT_SECONDS) == [True, "scroll"]
    page.keyboard.up("ArrowDown", timeout=_TIMEOUT_SECONDS)


def _on_first_scroll(page: Any, call: str) -> None:
    page.evaluate(f"document.addEventListener('scroll', () => {call}, {{ once: true }})", timeout=_TIMEOUT_SECONDS)


def test_a_script_that_scrolls_at_once_moves_the_scroll_of_a_key(page: Any) -> None:
    view = _set_up(page, _LONG)
    _on_first_scroll(page, "scrollBy(0, 100)")
    assert _press(page, "PageDown") == [0, view.page + 100]


def test_a_smooth_scroll_of_a_script_ends_the_one_of_a_key(page: Any) -> None:
    _set_up(page, _LONG)
    _on_first_scroll(page, "scrollTo({ top: 10, behavior: 'smooth' })")
    assert _press(page, "PageDown") == [0, 10]


# A document that a reload holds at a script, before the part that makes it long. It scrolls a little before that.
_RELOADED = """<!doctype html><body style="margin: 0"><input id="i" style="position: absolute; top: 0">
<div id="d" tabindex="0" style="height: 400px"></div>
<script>
  if (parent.loads++) document.write('<script src="/held.js"><\\/script>');
</script>
<div style="height: 5000px"></div>"""
_SCROLL_AND_RELOAD = """(async () => {
  window.loads = 0;
  const frame = document.createElement("iframe");
  frame.src = "/document";
  document.body.append(frame);
  await new Promise((resolve) => (frame.onload = resolve));
  const old = frame.contentDocument;
  frame.contentWindow.scrollTo(0, 1500);
  for (let i = 0; i < 3; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
  frame.contentWindow.location.reload();
  while (loads < 2) await new Promise((resolve) => requestAnimationFrame(resolve));
  window.reloaded = new Promise((resolve) => (frame.onload = resolve));
})()"""
# Settles once the frame has not moved for 20 frames.
_FRAME_RESTS = """(async () => {
  for (let same = 0, last = frames[0].scrollY; same < 20; last = frames[0].scrollY) {
    await new Promise((resolve) => requestAnimationFrame(resolve));
    same = frames[0].scrollY === last ? same + 1 : 0;
  }
})()"""
_AFTER_THE_RELOAD = """(async () => {
  await reloaded;
  for (let i = 0; i < 3; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
  return [frames[0].scrollY, frames[0].document.getElementById("i").value];
})()"""


@pytest.mark.parametrize(
    ("focus", "keys", "expected"),
    [
        ("i", [], [1500, ""]),
        ("i", ["a"], [0, "a"]),
        ("i", ["ArrowRight"], [1500, ""]),
        ("d", ["ArrowDown"], [_LINE, ""]),
        ("d", ["Shift"], [1500, ""]),
    ],
)
def test_a_key_that_scrolls_or_shows_the_caret_ends_what_a_reload_scrolls_back(
    page: Any, server: RecordingServer, focus: str, keys: list[str], expected: list[int | str]
) -> None:
    # As Chrome for Testing 157 gave it on a Mac: an arrow key moves no caret in an empty field, and so shows none.
    held = threading.Event()
    server.routes["/held.js"] = Route(headers=[("Content-Type", "text/javascript")], hold=held)
    server.page("/document", _RELOADED)
    try:
        page.evaluate(_SCROLL_AND_RELOAD, timeout=_TIMEOUT_SECONDS)
        focused = f"frames[0].document.getElementById('{focus}').focus({{ preventScroll: true }})"
        page.evaluate(focused, timeout=_TIMEOUT_SECONDS)
        for key in keys:
            page.press(key, timeout=_TIMEOUT_SECONDS)
        page.evaluate(_FRAME_RESTS, timeout=_TIMEOUT_SECONDS)
    finally:
        held.set()
    assert page.evaluate(_AFTER_THE_RELOAD, timeout=_TIMEOUT_SECONDS) == expected


# What docs/runtime.md names as a Known Gap: an option has no box that could scroll into view.
_WITHOUT_A_BOX = {"the arrows of a list box scroll it"}


def test_keys_scroll_as_in_chrome(native_library: Any, both_apis: str) -> None:
    with empty_page() as page:
        unlike = unlike_chrome(page, "scroll")
    assert {name: results for name, results in unlike.items() if name not in _WITHOUT_A_BOX} == {}
    # A gap that has gone leaves the list above.
    assert set(unlike) == _WITHOUT_A_BOX


def test_the_caret_scrolls_into_view_as_in_chrome(native_library: Any, both_apis: str) -> None:
    with empty_page() as page:
        assert unlike_chrome(page, "reveal") == {}


def test_a_key_snaps_as_in_chrome(native_library: Any, both_apis: str) -> None:
    with empty_page() as page:
        assert unlike_chrome(page, "snap") == {}
