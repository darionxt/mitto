"""Scrolling in a Page that a Session opened, as Chrome 157 gives it.

tests/scroll_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared with
what Chrome 157.0.8103.39 on Windows gave for the same script on the same page, in tests/data/scroll_cases.json: how
far a script scrolls a box and the viewport, the scroll and scrollend events and the frames that they fire in, the
promises, what keeps an offset, sticky boxes, the scrollbars' sizes and visualViewport. The recording is Windows'
because the Persona's scrollbars are, and holds each scale of a display that Chrome was started with. docs/runtime.md,
"Scrolling", says what a Page does.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import RecordingServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "scroll_cases.js").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_CHROME: dict[str, Any] = json.loads((_TESTS / "data" / "scroll_cases.json").read_text(encoding="utf-8"))
# What Chrome gave at each scale: at a scale of 1, and the cases that another scale gives another value.
_AT_ONE: dict[str, Any] = _CHROME["cases"]
_CHROME_CASES: dict[float, dict[str, Any]] = {1: _AT_ONE} | {
    float(scale): _AT_ONE | changed for scale, changed in _CHROME["scales"].items()
}


def _evaluate(script: str, *, scale: float = 1, body: str = "") -> tuple[Any, tuple[str, ...]]:
    """Return what `script` gives in a Page of a display at `scale`, and the known gaps that the Page reports."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=0, scale=scale)
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE + body)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(script, timeout=_TIMEOUT_SECONDS)
            return result, tuple(page.known_gaps)


@pytest.fixture(scope="module", params=list(_CHROME_CASES), ids=lambda scale: f"scale {scale:g}")
def compared(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what each case gave in a Page, and in Chrome, at a scale."""
    result, _ = _evaluate(_CASES, scale=request.param)
    return json.loads(result), _CHROME_CASES[request.param]


@pytest.mark.parametrize("name", list(_AT_ONE))
def test_a_case_gives_what_chrome_gives(compared: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_that_chrome_ran(compared: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared
    assert list(page) == list(chrome)


_SCROLLER = "<div id=a style='overflow: hidden; height: 100px'><div style='height: 500px'></div></div>"
_TRANSFORMED_ANCHOR = (
    _SCROLLER
    + "<div style='height: 9000px'></div><i style='position: absolute; anchor-name: --a; scale: 2'></i>"
    + "<div style='position: absolute; top: anchor(--a bottom)'></div>"
)


@pytest.mark.parametrize(
    ("body", "script", "value", "known_gaps"),
    [
        (_SCROLLER, "a.scrollTo(0, 30); a.scrollTop", 30, ()),
        # A smooth scroll is at its end at once.
        (_SCROLLER, "a.scrollTo({top: 30, behavior: 'smooth'}); a.scrollTop", 30, ("scroll-behavior: smooth",)),
        (
            "<style>#a { scroll-behavior: smooth }</style>" + _SCROLLER,
            "a.scrollTop = 30; a.scrollTop",
            30,
            ("scroll-behavior: smooth",),
        ),
        # One that goes nowhere is none.
        (_SCROLLER, "a.scrollTo({top: -30, behavior: 'smooth'}); a.scrollTop", 0, ()),
        # A text field's value scrolls in a box that a Page does not build.
        ("<input id=a>", "a.scrollLeft = 5; a.scrollLeft", 0, ()),
        ("<input id=a value=text>", "a.scrollLeft = 5; a.scrollLeft", 0, ("Element.prototype.scrollLeft",)),
        # Layout does not place a box by a transformed anchor as Chrome does, so the content may reach another end.
        (_TRANSFORMED_ANCHOR, "a.scrollTop = 30; a.scrollTop", 30, ("Element.prototype.scrollTop",)),
        (_TRANSFORMED_ANCHOR, "scrollTo(0, 30); scrollY", 30, ("Window.prototype.scrollTo",)),
        (_TRANSFORMED_ANCHOR, "scrollBy(0, 30); scrollY", 30, ("Window.prototype.scrollBy",)),
        # The start needs no layout.
        (_TRANSFORMED_ANCHOR, "scrollTo(0, 0); scrollY", 0, ()),
    ],
)
def test_what_a_scroll_cannot_do_yet_is_a_known_gap(
    body: str, script: str, value: int, known_gaps: tuple[str, ...]
) -> None:
    assert _evaluate(script, body=body) == (value, known_gaps)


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


# The values of the next three follow from Blink's code: DOMVisualViewport::width() and scale(), the size that
# LocalFrameView::UpdateStyleAndLayout() compares, and a frame's, which is 0 by 0 until it first shows.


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
