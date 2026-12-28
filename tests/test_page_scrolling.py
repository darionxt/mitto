"""Scrolling in a Page that a Session opened, as Chrome 157 gives it.

tests/scroll_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared with
what Chrome 157.0.8103.39 on Windows gave for the same script on the same page, in tests/data/scroll_cases.json: how
far a script scrolls a box and the viewport, the scroll and scrollend events and the frames that they fire in, the
promises, what keeps an offset, sticky boxes, the scrollbars' sizes and visualViewport. The recording is Windows'
because the Persona's scrollbars are, and holds each scale of a display that Chrome was started with. In the same way
tests/scroll_into_view_cases.js scrolls elements into view, and is compared with tests/data/scroll_into_view_cases.json,
tests/scroll_snap_cases.js has scrollers snap to what is in them, tests/scroll_anchor_cases.js moves what shows in them,
tests/scroll_container_cases.js styles their scrollbars, tests/anchored_scroll_cases.js places boxes by anchors in them,
and tests/scroll_state_cases.js asks for the scroll-state() of containers. Those are compared with
tests/data/scroll_snap_cases.json, tests/data/scroll_anchor_cases.json, tests/data/scroll_container_cases.json,
tests/data/anchored_scroll_cases.json and tests/data/scroll_state_cases.json, which Chrome 157.0.8103.79 on macOS gave,
as nothing in them is Windows' own. tests/smooth_scroll_cases.js scrolls smoothly, and each frame is compared with
Chrome's in tests/data/smooth_scroll_cases.json. docs/runtime.md, "Scrolling", says what a Page does.
"""

import json
import os
import subprocess
import sys
from collections.abc import Generator, Iterator
from contextlib import contextmanager
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import RecordingServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_TESTS = Path(__file__).resolve().parent
_SMOOTH_CASES = (_TESTS / "smooth_scroll_cases.js").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"


def _chrome_cases(script: str) -> dict[float, dict[str, Any]]:
    """Return what Chrome gave for a script's cases at each scale."""
    recorded: dict[str, Any] = json.loads((_TESTS / "data" / f"{script}.json").read_text(encoding="utf-8"))
    # What it gave at a scale of 1, and the cases that another scale gives another value.
    at_one: dict[str, Any] = recorded["cases"]
    return {1: at_one} | {float(scale): at_one | changed for scale, changed in recorded["scales"].items()}


_SCRIPTS = (
    "scroll_cases",
    "scroll_into_view_cases",
    "scroll_snap_cases",
    "scroll_anchor_cases",
    "scroll_container_cases",
    "anchored_scroll_cases",
    "scroll_state_cases",
)
_CHROME_CASES = {script: _chrome_cases(script) for script in _SCRIPTS}
# The case of scroll_anchor_cases.js in which Chrome keeps the lines before the first that changed.
_KEPT_LINES = "a transform of a box in a line of a block with a formatting context of its own"
_LAYS_KEPT_LINES_OUT = pytest.mark.xfail(
    reason="a Page lays out the lines that Chrome keeps", raises=AssertionError, strict=True
)
# At the scale of 1 a scroller's background says how Chrome's compositor scrolls it, and at 1.5 it does not.
_CHROME_SMOOTH_CASES: dict[float, dict[str, Any]] = {
    float(scale): cases
    for scale, cases in json.loads((_TESTS / "data" / "smooth_scroll_cases.json").read_text(encoding="utf-8"))[
        "scales"
    ].items()
}


@contextmanager
def _open_page(*, scale: float = 1, body: str = "", **display: Any) -> Generator[Page]:
    """Open a Page of a display at `scale`, at a page with `body`."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=0, scale=scale, **display)
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE + body)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            yield page


def _evaluate(script: str, *, scale: float = 1, body: str = "", **display: Any) -> tuple[Any, tuple[str, ...]]:
    """Return what `script` gives in a Page of a display at `scale`, and the known gaps that the Page reports."""
    with _open_page(scale=scale, body=body, **display) as page:
        result = page.evaluate(script, timeout=_TIMEOUT_SECONDS)
        return result, tuple(page.known_gaps)


def _compare(script: str, scale: float) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what each case of a script gives in a Page, and what it gave in Chrome, at a scale."""
    result, _ = _evaluate((_TESTS / f"{script}.js").read_text(encoding="utf-8"), scale=scale)
    return json.loads(result), _CHROME_CASES[script][scale]


# Each script has a fixture with the scales as its own parameters: pytest would run the script again for each case if
# a test gave the fixture its parameters beside the case's name.
@pytest.fixture(scope="module", params=list(_CHROME_CASES["scroll_cases"]), ids=lambda scale: f"scale {scale:g}")
def compared(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    return _compare("scroll_cases", request.param)


@pytest.mark.parametrize("name", list(_CHROME_CASES["scroll_cases"][1]))
def test_a_case_gives_what_chrome_gives(compared: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_that_chrome_ran(compared: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared
    assert list(page) == list(chrome)


@pytest.fixture(
    scope="module", params=list(_CHROME_CASES["scroll_into_view_cases"]), ids=lambda scale: f"scale {scale:g}"
)
def compared_into_view(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    return _compare("scroll_into_view_cases", request.param)


@pytest.mark.parametrize("name", list(_CHROME_CASES["scroll_into_view_cases"][1]))
def test_a_scroll_into_view_goes_as_in_chrome(
    compared_into_view: tuple[dict[str, Any], dict[str, Any]], name: str
) -> None:
    page, chrome = compared_into_view
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_scroll_into_view_that_chrome_ran(
    compared_into_view: tuple[dict[str, Any], dict[str, Any]],
) -> None:
    page, chrome = compared_into_view
    assert list(page) == list(chrome)


@pytest.fixture(scope="module", params=list(_CHROME_CASES["scroll_snap_cases"]), ids=lambda scale: f"scale {scale:g}")
def compared_snaps(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    return _compare("scroll_snap_cases", request.param)


@pytest.mark.parametrize("name", list(_CHROME_CASES["scroll_snap_cases"][1]))
def test_a_scroller_snaps_as_in_chrome(compared_snaps: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared_snaps
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_snap_that_chrome_ran(compared_snaps: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared_snaps
    assert list(page) == list(chrome)


@pytest.fixture(scope="module", params=list(_CHROME_CASES["scroll_anchor_cases"]), ids=lambda scale: f"scale {scale:g}")
def compared_anchors(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    return _compare("scroll_anchor_cases", request.param)


@pytest.mark.parametrize("name", [name for name in _CHROME_CASES["scroll_anchor_cases"][1] if name != _KEPT_LINES])
def test_a_layout_keeps_what_shows_as_in_chrome(
    compared_anchors: tuple[dict[str, Any], dict[str, Any]], name: str
) -> None:
    page, chrome = compared_anchors
    assert page.get(name) == chrome[name]


@pytest.mark.parametrize(
    ("block", "change"),
    [
        pytest.param(block, change, marks=() if change == "nothing" else _LAYS_KEPT_LINES_OUT)
        for block, changes in _CHROME_CASES["scroll_anchor_cases"][1][_KEPT_LINES].items()
        for change in changes
    ],
)
def test_a_change_after_the_line_of_the_box_that_is_held(
    compared_anchors: tuple[dict[str, Any], dict[str, Any]], block: str, change: str
) -> None:
    page, chrome = compared_anchors
    assert page[_KEPT_LINES][block][change] == chrome[_KEPT_LINES][block][change]


def test_the_page_runs_every_anchor_case_that_chrome_ran(
    compared_anchors: tuple[dict[str, Any], dict[str, Any]],
) -> None:
    page, chrome = compared_anchors
    assert list(page) == list(chrome)


@pytest.fixture(
    scope="module", params=list(_CHROME_CASES["scroll_container_cases"]), ids=lambda scale: f"scale {scale:g}"
)
def compared_containers(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    return _compare("scroll_container_cases", request.param)


@pytest.mark.parametrize("name", list(_CHROME_CASES["scroll_container_cases"][1]))
def test_the_style_of_a_scroller_counts_as_in_chrome(
    compared_containers: tuple[dict[str, Any], dict[str, Any]], name: str
) -> None:
    page, chrome = compared_containers
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_of_a_scroller_s_style_that_chrome_ran(
    compared_containers: tuple[dict[str, Any], dict[str, Any]],
) -> None:
    page, chrome = compared_containers
    assert list(page) == list(chrome)


@pytest.fixture(
    scope="module", params=list(_CHROME_CASES["anchored_scroll_cases"]), ids=lambda scale: f"scale {scale:g}"
)
def compared_anchored_boxes(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    return _compare("anchored_scroll_cases", request.param)


@pytest.mark.parametrize("name", list(_CHROME_CASES["anchored_scroll_cases"][1]))
def test_an_anchored_box_goes_along_with_scrollers_as_in_chrome(
    compared_anchored_boxes: tuple[dict[str, Any], dict[str, Any]], name: str
) -> None:
    page, chrome = compared_anchored_boxes
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_of_an_anchored_box_that_chrome_ran(
    compared_anchored_boxes: tuple[dict[str, Any], dict[str, Any]],
) -> None:
    page, chrome = compared_anchored_boxes
    assert list(page) == list(chrome)


@pytest.fixture(scope="module", params=list(_CHROME_CASES["scroll_state_cases"]), ids=lambda scale: f"scale {scale:g}")
def compared_scroll_states(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    return _compare("scroll_state_cases", request.param)


@pytest.mark.parametrize("name", list(_CHROME_CASES["scroll_state_cases"][1]))
def test_queries_find_the_scroll_state_of_a_container_as_in_chrome(
    compared_scroll_states: tuple[dict[str, Any], dict[str, Any]], name: str
) -> None:
    page, chrome = compared_scroll_states
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_of_a_scroll_state_that_chrome_ran(
    compared_scroll_states: tuple[dict[str, Any], dict[str, Any]],
) -> None:
    page, chrome = compared_scroll_states
    assert list(page) == list(chrome)


@pytest.fixture(scope="module", params=list(_CHROME_SMOOTH_CASES), ids=lambda scale: f"scale {scale:g}")
def smooth(request: pytest.FixtureRequest) -> Iterator[tuple[Page, float]]:
    """Yield a Page that the smooth scrolls run in, one after another, and its scale."""
    with _open_page(scale=request.param) as page:
        yield page, request.param


# A script of its own for each case, whose scroll takes up to two seconds: one for all of them outlasts any limit on a
# machine that misses many frames.
@pytest.mark.parametrize("name", list(_CHROME_SMOOTH_CASES[1]))
def test_a_smooth_scroll_goes_as_in_chrome(smooth: tuple[Page, float], name: str) -> None:
    opened, scale = smooth
    page = json.loads(opened.evaluate(f"({_SMOOTH_CASES})({json.dumps(name)})", timeout=_TIMEOUT_SECONDS))
    chrome, pixel = _CHROME_SMOOTH_CASES[scale][name], 1 / scale
    if page is None and sys.platform == "darwin":
        pytest.skip("this Mac kept missing frames that the case needs")
    assert page is not None, "frames were missing each time that the case ran"
    # Chrome recorded these without a window, where a frame takes 16,666 µs. A Page's takes 16,667 µs, as on a display
    # of 60 Hz, so an offset may round to the next pixel, and a scroll of a whole number of frames ends one earlier.
    at_most = pixel * 1.01

    def is_near(offset: list[float], expected: list[float]) -> bool:
        return all(abs(a - b) <= at_most for a, b in zip(offset, expected, strict=True))

    frames: list[tuple[int, list[float]]] = page["frames"]
    chrome_frames: list[list[float]] = chrome["frames"]
    for index, offset in frames:
        expected = chrome_frames[min(index, len(chrome_frames) - 1)]
        assert is_near(offset, expected), f"frame {index}: {offset}, not {expected}"

    def without_scrolls(heard: list[list[Any]]) -> list[str]:
        return [what for what, *_ in heard if what != "scroll"]

    assert without_scrolls(page["heard"]) == without_scrolls(chrome["heard"])
    # An event tells of the frame's own offset where the compositor scrolls, and of the last one's elsewhere, which is
    # another one than Chrome's if the frame before it is missing.
    page_scrolls, chrome_scrolls = (
        {index: rest[0] for what, index, *rest in heard if what == "scroll"}
        for heard in (page["heard"], chrome["heard"])
    )
    assert min(page_scrolls) == min(chrome_scrolls)
    shown = {index for index, _ in frames}
    for index in page_scrolls.keys() & chrome_scrolls.keys():
        if index and index - 1 not in shown:
            continue
        assert is_near(page_scrolls[index], chrome_scrolls[index]), f"the event of frame {index}"
    page_ends, chrome_ends = (
        [index for what, index, *_ in heard if what == "scrollend"] for heard in (page["heard"], chrome["heard"])
    )
    for page_end, chrome_end in zip(page_ends, chrome_ends, strict=True):
        missing = sum(index not in shown for index in range(page_end))
        assert chrome_end - 1 <= page_end <= chrome_end + missing


def test_every_smooth_scroll_that_the_script_has_is_compared() -> None:
    names, _ = _evaluate(f"({_SMOOTH_CASES})()")
    assert all(json.loads(names) == list(cases) for cases in _CHROME_SMOOTH_CASES.values())


_SCROLLER = "<div id=a style='overflow: hidden; height: 100px'><div style='height: 500px'></div></div>"
_FITTED_TEXT = _SCROLLER + "<div style='text-fit: grow; height: 9000px'>text</div>"
_FIELD = "<input id=b required style='position: absolute; top: 0'>"


@pytest.mark.parametrize(
    ("body", "script", "value", "known_gaps"),
    [
        (_SCROLLER, "a.scrollTo(0, 30); a.scrollTop", 30, ()),
        # A smooth scroll starts with the next frame, and the behavior of a call comes before the style's.
        (_SCROLLER, "a.scrollTo({top: 30, behavior: 'smooth'}); a.scrollTop", 0, ()),
        ("<style>#a { scroll-behavior: smooth }</style>" + _SCROLLER, "a.scrollTop = 30; a.scrollTop", 0, ()),
        (
            "<style>#a { scroll-behavior: smooth }</style>" + _SCROLLER,
            "a.scrollTo({top: 30, behavior: 'instant'}); a.scrollTop",
            30,
            (),
        ),
        # A text field scrolls its value, which has room here.
        ("<input id=a>", "a.scrollLeft = 5; a.scrollLeft", 0, ()),
        ("<input id=a value=text>", "a.scrollLeft = 5; a.scrollLeft", 0, ()),
        # Layout only stands in for that of text that is fitted, so the content may reach another end.
        (_FITTED_TEXT, "a.scrollTop = 30; a.scrollTop", 30, ("Element.prototype.scrollTop",)),
        (_FITTED_TEXT, "scrollTo(0, 30); scrollY", 30, ("Window.prototype.scrollTo",)),
        (_FITTED_TEXT, "scrollBy(0, 30); scrollY", 30, ("Window.prototype.scrollBy",)),
        (_FITTED_TEXT, "a.scrollIntoView(); scrollY", 0, ("Element.prototype.scrollIntoView",)),
        (_FITTED_TEXT, "a.scrollIntoViewIfNeeded(); scrollY", 0, ("Element.prototype.scrollIntoViewIfNeeded",)),
        # It scrolls the field as that does, which the script has not called.
        (_FITTED_TEXT + _FIELD, "b.reportValidity(); scrollY", 0, ()),
        # The start needs no layout.
        (_FITTED_TEXT, "scrollTo(0, 0); scrollY", 0, ()),
    ],
)
def test_what_a_scroll_cannot_do_yet_is_a_known_gap(
    body: str, script: str, value: int, known_gaps: tuple[str, ...]
) -> None:
    assert _evaluate(script, body=body) == (value, known_gaps)


def test_a_document_element_scrolls_into_view_in_the_process_around_its_own() -> None:
    # The values are Chrome's, which scrolls another process' frame a little after the call. No scroller is the nearest
    # container of a document element, so the scroll goes on to the end of the frames in its process, and from there to
    # the parent's, as in Blink's PerformBubblingScrollIntoViewWithResult().
    room = "<div style='height: 3000px'></div>"
    frame = (
        "<iframe {} style='display: block; width: 300px; height: 150px; border: 0'"
        " srcdoc=\"<!doctype html><body style='margin: 0; height: 1000px'>"
        "<script>onmessage = (e) => {{ scrollTo(0, 100); document[e.data].scrollIntoView({{ container: 'nearest' }});"
        " parent.postMessage(scrollY, '*') }}</script>\"></iframe>"
    )
    result, gaps = _evaluate(
        """(async () => {
          const places = [];
          for (const frame of document.querySelectorAll("iframe")) {
            for (const target of ["documentElement", "body"]) {
              scrollTo(0, 0);
              const said = new Promise((resolve) => addEventListener("message", resolve, { once: true }));
              frame.contentWindow.postMessage(target, "*");
              const { data } = await said;
              places.push([target, data, scrollY]);
            }
          }
          return JSON.stringify(places);
        })()""",
        body=room + frame.format("") + room + frame.format("sandbox=allow-scripts") + room,
    )
    assert gaps == ()
    assert json.loads(result) == [
        ["documentElement", 0, 0],
        ["body", 0, 0],
        # A frame of an opaque origin has a process of its own in Chrome.
        ["documentElement", 0, 6150],
        ["body", 0, 0],
    ]


def test_a_scroll_into_view_goes_by_the_direction_that_the_element_computes() -> None:
    # The value is Chrome's. The document element's box has the direction of the body, so its right edge is the
    # viewport's to start with, but `start` is the left one of its own direction.
    result, gaps = _evaluate(
        """(() => {
          document.documentElement.style.width = "3000px";
          document.body.style.direction = "rtl";
          const before = scrollX;
          document.documentElement.scrollIntoView({ inline: "start" });
          return JSON.stringify([before, scrollX - (innerWidth - 3000)]);
        })()"""
    )
    assert gaps == ()
    assert json.loads(result) == [0, 0]


@pytest.mark.parametrize("scale", [1, 1.25])
def test_the_text_of_an_svg_scrolls_into_view_by_its_characters(scale: float) -> None:
    # The values are Chrome's. A `tspan` and an `a` in a `text` go by the bounds of their characters, which
    # getBoundingClientRect() gives, and a `text` by those with the stroke's width on each side, 20 pixels here.
    result, gaps = _evaluate(
        """(() => {
          const box = document.createElement("div");
          box.style.cssText = "width: 200px; height: 200px; overflow: scroll";
          box.innerHTML = `<svg width="2000" height="6000" viewBox="0 0 1000 3000" style="display: block">
            <text id="text" x="100" y="500" font-size="20" stroke="black" stroke-width="10">one
              <tspan id="span" tabindex="0" x="300" y="1200">two</tspan>
              <tspan x="500" y="2000"><a id="link">three</a></tspan></text></svg>`;
          document.body.append(box);
          const bounds = (id) => document.getElementById(id).getBoundingClientRect();
          const values = {};
          for (const id of ["text", "span", "link"]) {
            document.getElementById(id).scrollIntoView({ block: "start", inline: "start" });
            const { left, top } = box.getBoundingClientRect();
            values[id] = [Math.round(bounds(id).left - left), Math.round(bounds(id).top - top)];
          }
          box.scrollTo(0, 0);
          document.getElementById("span").focus();
          const middle = ({ top, bottom }) => (top + bottom) / 2;
          const visible = box.getBoundingClientRect().top + box.clientHeight / 2;
          values.focused = document.activeElement.id;
          values.centered = Math.abs(middle(bounds("span")) - visible) <= 1;
          return JSON.stringify(values);
        })()""",
        scale=scale,
    )
    # The bounds of a text in a font of the Machine are a Known Gap. The differences here don't depend on them.
    assert gaps == ("Element.prototype.getBoundingClientRect",)
    assert json.loads(result) == {
        "text": [20, 20],
        "span": [0, 0],
        "link": [0, 0],
        "focused": "span",
        "centered": True,
    }


def test_a_fixed_box_two_frames_deep_scrolls_into_view_in_another_process() -> None:
    # The value is Chrome's: the scroll ends at the fixed box, and the outermost frame of its process asks the parent's to
    # show the box's rect, which counts from the inner frame.
    result, gaps = _evaluate(
        """(async () => {
          const inner = `<!doctype html>
            <div id=t style="position: fixed; left: 150px; top: 70px; width: 30px; height: 20px"></div>
            <script>onmessage = () => { t.scrollIntoView(); parent.postMessage("scrolled", "*") }</script>`;
          const middle = `<!doctype html><body style="margin: 0"><div style="height: 40px"></div>
            <iframe id=f></iframe><div style="height: 1000px"></div>
            <script>
              f.srcdoc = ${JSON.stringify(inner).replaceAll("<", "\\\\x3c")};
              onmessage = ({ data }) =>
                data === "scroll" ? f.contentWindow.postMessage("", "*") : parent.postMessage(scrollY, "*");
            </script>`;
          const outer = document.createElement("iframe");
          outer.setAttribute("sandbox", "allow-scripts");
          outer.style.cssText = "display: block; width: 300px; height: 150px; border: 0";
          outer.srcdoc = middle;
          const loaded = new Promise((resolve) => outer.addEventListener("load", resolve, { once: true }));
          a.after(outer);
          await loaded;
          const said = new Promise((resolve) => addEventListener("message", resolve, { once: true }));
          outer.contentWindow.postMessage("scroll", "*");
          const { data } = await said;
          return JSON.stringify([data, scrollY]);
        })()""",
        body="<div id=a style='height: 3000px'></div><div style='height: 3000px'></div>",
    )
    assert gaps == ()
    assert json.loads(result) == [0, 3070]


def test_a_scroll_through_a_frame_with_stand_in_layout_is_a_known_gap() -> None:
    result, gaps = _evaluate(
        """(async () => {
          const frame = document.createElement("iframe");
          frame.srcdoc = "<!doctype html><body style='margin: 0; height: 1000px'><div id=t></div>";
          const loaded = new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
          document.body.prepend(frame);
          await loaded;
          const target = frame.contentDocument.getElementById("t");
          // The nearest scroller is the frame's viewport, whose layout is Chrome's.
          target.scrollIntoView({ container: "nearest" });
          target.scrollIntoViewIfNeeded();
          return frame.contentWindow.scrollY;
        })()""",
        body=_FITTED_TEXT,
    )
    assert (result, gaps) == (0, ("Element.prototype.scrollIntoViewIfNeeded",))


def test_the_result_of_a_scroll_is_of_the_realm_of_its_receiver() -> None:
    result, _ = _evaluate(
        """(async () => {
          const frame = document.body.appendChild(document.createElement("iframe"));
          const w = frame.contentWindow;
          const promises = [
            Element.prototype.scrollTo.call(w.document.body, 0, 0),
            scrollTo.call(w, 0, 0),
            w.Element.prototype.scrollTo.call(document.body, 0, 0),
          ];
          const results = await Promise.all(promises);
          const realm = (object, name) => [window, w].findIndex((w) => object instanceof w[name]);
          return JSON.stringify(promises.map((p, i) => [realm(p, "Promise"), realm(results[i], "Object")]));
        })()"""
    )
    assert json.loads(result) == [[1, 1], [1, 1], [0, 0]]


def test_a_smooth_scroll_ends_as_its_scroller_goes() -> None:
    # What Chrome gives in web-platform-tests' css/cssom-view/element-scroll-promise-after-removal.html, which counts
    # as many frames: with its frame gone, a promise stays as it is.
    result, gaps = _evaluate(
        """(async () => {
          const a_scroller = (document) => {
            const scroller = document.body.appendChild(document.createElement("div"));
            scroller.style.cssText = "overflow: scroll; height: 100px";
            scroller.appendChild(document.createElement("div")).style.height = "2000px";
            return scroller;
          };
          const outcome = async (promise) => {
            const frames = async () => {
              for (let i = 0; i < 120; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
              return "waits";
            };
            return Promise.race([promise.then(() => "resolved"), frames()]);
          };
          const outcomes = [];
          for (const method of ["scrollTo", "scrollBy"]) {
            const scroller = a_scroller(document);
            const promise = scroller[method]({top: 1000, behavior: "smooth"});
            scroller.remove();
            outcomes.push(await outcome(promise));
          }
          const frame = document.body.appendChild(document.createElement("iframe"));
          const promise = a_scroller(frame.contentDocument).scrollBy({top: 1000, behavior: "smooth"});
          frame.remove();
          outcomes.push(await outcome(promise));
          return JSON.stringify(outcomes);
        })()"""
    )
    assert gaps == ()
    assert json.loads(result) == ["resolved", "resolved", "waits"]


@pytest.mark.usefixtures("exposed_gc")
def test_a_smooth_scroll_does_not_keep_the_document_of_a_frame_that_goes() -> None:
    # Document::Shutdown() in Blink takes the boxes away, whose scrolls end with them. The first frame, which scrolls
    # nothing, shows that its document goes to the collector anyway.
    result, gaps = _evaluate(
        """(async () => {
          const next_frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
          const document_of_a_frame_that_goes = async (scrolls) => {
            const frame = document.body.appendChild(document.createElement("iframe"));
            frame.contentDocument.body.style.height = "9000px";
            if (scrolls) frame.contentWindow.scrollTo({top: 5000, behavior: "smooth"});
            for (let i = 0; i < 5; ++i) await next_frame();
            const has_moved = frame.contentWindow.scrollY > 0;
            const reference = new WeakRef(frame.contentDocument);
            frame.remove();
            return [has_moved, reference];
          };
          const documents = [];
          for (const scrolls of [false, true]) documents.push(await document_of_a_frame_that_goes(scrolls));
          for (let i = 0; i < 5; ++i) {
            await new Promise((resolve) => setTimeout(resolve));
            gc();
          }
          return JSON.stringify(documents.map(([has_moved, document]) => [has_moved, document.deref() === undefined]));
        })()"""
    )
    assert gaps == ()
    assert json.loads(result) == [[False, True], [True, True]]


def test_a_scroll_to_the_start_ends_a_smooth_one_that_has_not_moved_yet() -> None:
    # In Blink, LocalDOMWindow::scrollTo() leaves out only the layout for (0, 0), and ScrollableArea cancels the
    # animation for a scroll that goes nowhere.
    result, gaps = _evaluate(
        """(async () => {
          document.body.style.height = "9000px";
          const promise = scrollTo({top: 500, behavior: "smooth"});
          scrollTo(0, 0);
          const {interrupted} = await promise;
          for (let i = 0; i < 10; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
          return JSON.stringify([interrupted, scrollY]);
        })()"""
    )
    assert gaps == ()
    assert json.loads(result) == [True, 0]


def test_a_smooth_scroll_waits_for_the_one_before_as_many_frames_at_120_hz() -> None:
    # Chrome's scrolls in tests/data/smooth_scroll_cases.json, at 60 Hz, start a frame later up to two frames after the
    # last move of the one before. The same is expected of a faster display, where no Chrome has been recorded. The
    # first scroll moves the box for sqrt(95) / 60 seconds, so for the last time in the 20th frame after its call. The
    # second one has gone 0.56 pixels by the frame after its start, on Chrome's curve, which rounds to one.
    result, gaps = _evaluate(
        """(async () => {
          const FRAME = 1000 / 120;
          const LAST_MOVE = 20;
          const next_frame = () => new Promise((resolve) => requestAnimationFrame(resolve));
          const box = document.body.appendChild(document.createElement("div"));
          box.style.cssText = "overflow: auto; width: 100px; height: 100px";
          box.appendChild(document.createElement("div")).style.height = "9000px";
          // How many frames after the second call the box is seen to move, or null if a frame that this depends on is
          // missing, as on a busy machine.
          const frames_to_move = async (after) => {
            box.scrollTo(0, 0);
            for (let i = 0; i < 10; ++i) await next_frame();
            const start = await next_frame();
            box.scrollTo({top: 95, behavior: "smooth"});
            const seen = new Set();
            for (let index = 0; index < after;) {
              index = Math.round((await next_frame() - start) / FRAME);
              seen.add(index);
            }
            if (!seen.has(LAST_MOVE) || !seen.has(after)) return null;
            box.scrollTo({top: 495, behavior: "smooth"});
            for (let i = 1; ; ++i) {
              if (Math.round((await next_frame() - start) / FRAME) !== after + i) return null;
              if (box.scrollTop > 95) return i;
            }
          };
          const record = [];
          for (const wait of [1, 2, 3, 5]) {
            let frames = null;
            for (let tries = 0; frames === null && tries < 40; ++tries) {
              frames = await frames_to_move(LAST_MOVE + wait);
            }
            record.push(frames);
          }
          return JSON.stringify(record);
        })()""",
        refresh_rate=120,
    )
    assert gaps == ()
    record = json.loads(result)
    if None in record and sys.platform == "darwin":
        pytest.skip("this Mac kept missing frames that the scrolls need")
    assert record == [2, 2, 1, 1]


# The values of the next three follow from Blink's code: DOMVisualViewport::width() and scale(), the size that
# LocalFrameView::UpdateStyleAndLayout() compares, and a frame's, which is 0 by 0 until it first shows. Chrome
# 157.0.8103.39 on Windows gives those of the first two.


def test_the_visual_viewport_of_a_frame_that_has_not_shown_yet_is_empty() -> None:
    result, _ = _evaluate(
        """(async () => {
          const frame = document.createElement("iframe");
          frame.style.display = "none";
          frame.srcdoc = "<p>";
          await new Promise((resolve) => {
            frame.onload = resolve;
            document.body.append(frame);
          });
          const viewport = frame.contentWindow.visualViewport;
          let resizes = 0;
          viewport.addEventListener("resize", () => ++resizes);
          const read = () => [viewport.width, viewport.height, viewport.scale];
          const before = read();
          // A style that a script reads there does not show the frame.
          getComputedStyle(frame.contentDocument.body).display;
          const styled = read();
          frame.style.display = "";
          const after = read();
          for (let i = 0; i < 4; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
          return JSON.stringify([before, styled, after, resizes]);
        })()"""
    )
    assert json.loads(result) == [[0, 0, 1], [0, 0, 1], [300, 150, 1], 1]


@pytest.mark.parametrize(
    ("style", "before", "after"),
    [
        # The first layout, which the listener brings, is one that Chrome has done long before.
        ("", "9000px", "0"),
        ("", "0", "9000px"),
        # The visual viewport goes by the scrollbars, whatever the space that the layout keeps for them.
        ("scrollbar-gutter: stable", "0", "9000px"),
    ],
)
def test_the_visual_viewport_is_resized_by_the_scrollbars_alone(style: str, before: str, after: str) -> None:
    result, _ = _evaluate(
        f"""(async () => {{
          let resizes = 0;
          const frames = async () => {{
            for (let i = 0; i < 4; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
            return resizes;
          }};
          visualViewport.addEventListener("resize", () => ++resizes);
          const first = await frames();
          const width = visualViewport.width;
          a.style.height = "{after}";
          return JSON.stringify([first, await frames(), Math.abs(visualViewport.width - width)]);
        }})()""",
        body=f"<style>html {{ {style} }}</style><div id=a style='height: {before}'></div>",
    )
    assert json.loads(result) == [0, 1, 15]


# The size that is left of a frame's viewport of 300 by 150 pixels with a document of 900 by 900 pixels in it.
_SIZES_BY_SCROLLING = """(async () => {
  const sizes = {};
  const told = new Map();
  addEventListener("message", ({ data: [name, width, height] }) => {
    told.get(name)(`${width}x${height}`);
  });
  const frame = async (tag, host, scrolling) => {
    const name = `${tag} ${host} ${scrolling}`;
    const e = document.createElement(tag);
    e.style.cssText = "border: 0; width: 300px; height: 150px";
    if (scrolling !== null) e.setAttribute("scrolling", scrolling);
    if (tag === "object") e.type = "text/html";
    e[tag === "object" ? "data" : "src"] = `http://${host}:${location.port}/tall#${encodeURIComponent(name)}`;
    const size = new Promise((resolve) => told.set(name, resolve));
    document.body.append(e);
    sizes[name] = await size;
    e.remove();
  };
  for (const host of ["127.0.0.1", "localhost"]) {
    for (const scrolling of [null, "auto", "no", "off", "noscroll", "NO"]) await frame("iframe", host, scrolling);
    await frame("object", host, "no");
  }
  return JSON.stringify(sizes);
})()"""
_TALL_PAGE = """<!doctype html><meta charset=utf-8><title>t</title>
<body style="margin: 0; width: 900px; height: 900px"><script>
  onload = async () => {
    // A frame in another process hears of its size after its load.
    while (innerWidth !== 300) await new Promise((resolve) => setTimeout(resolve, 10));
    const { clientWidth, clientHeight } = document.documentElement;
    parent.postMessage([decodeURIComponent(location.hash.slice(1)), clientWidth, clientHeight], "*");
  };
</script>"""


def test_a_frame_whose_element_forbids_it_has_no_scrollbars_whatever_its_origin() -> None:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"]) as session:
        url = server.page("/", _PAGE)
        server.page("/tall", _TALL_PAGE)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            sizes = json.loads(page.evaluate(_SIZES_BY_SCROLLING, timeout=_TIMEOUT_SECONDS))
    # Which have scrollbars is what Chrome for Testing 157.0.8103.79 on macOS gave, whose scrollbars were set to take room,
    # and how much they take is what tests/data/scroll_cases.json has of Windows. The page is at 127.0.0.1, so that
    # localhost is another origin.
    without = ["no", "off", "noscroll", "NO"]
    assert sizes == {
        f"iframe {host} {scrolling}": "300x150" if scrolling in without else "285x135"
        for host in ("127.0.0.1", "localhost")
        for scrolling in ("null", "auto", *without)
    } | {f"object {host} no": "285x135" for host in ("127.0.0.1", "localhost")}


def _heights_of_the_page_area(**display: Any) -> list[Any]:
    """Return innerHeight and the page area's other heights at a scale of 1.25, and whether a media query matches it."""
    script = """
      (() => {
        const box = document.body.appendChild(document.createElement("div"));
        box.style.height = "100vh";
        document.documentElement.style.height = "100%";
        const {height} = document.documentElement.getBoundingClientRect();
        const heights = [innerHeight, visualViewport.height, box.getBoundingClientRect().height, height];
        const pixels = Math.round(height * devicePixelRatio);
        const matches = (height) => matchMedia(`(height: ${height}px)`).matches;
        return JSON.stringify([...heights, matches(pixels / devicePixelRatio), matches(innerHeight)]);
      })()
    """
    result, gaps = _evaluate(script, scale=1.25, **display)
    assert gaps == ()
    return json.loads(result)


def test_a_maximised_window_at_125_percent_is_912_pixels_high() -> None:
    heights = _heights_of_the_page_area(display_width=1920, display_height=1080, window_state="maximised")
    assert heights == [730, *[pytest.approx(729.6, abs=0.01)] * 3, True, False]


def test_a_page_area_of_994_pixels_at_125_percent_has_an_inner_height_of_795() -> None:
    # What Chrome 157.0.8103.39 gave on Windows, headless in a window of 1200 by 900.
    heights = _heights_of_the_page_area(
        display_width=2560, display_height=1440, window_state="normal", viewport_width=1186, viewport_height=795
    )
    assert heights == [795, *[pytest.approx(795.2, abs=0.01)] * 3, True, False]


def test_the_page_program_alone_has_a_viewport_that_scrolls() -> None:
    program = os.environ.get("MITTO_PAGE_PROGRAM")
    if not program:
        pytest.skip("no Page program; set MITTO_PAGE_PROGRAM to run this test")
    script = """
      const {width, height, scale} = visualViewport;
      scrollTo(0, 30);
      JSON.stringify([width, height, scale, scrollY, visualViewport.pageTop]);
    """
    markup = "<!DOCTYPE html><body style='margin: 0'><div style='height: 9000px'></div>"
    result = subprocess.run(
        [program, f"--html={markup}", "--viewport=800x600", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == [785, 600, 1, 30, 30]
