"""Scrolling in a Page that a Session opened, as Chrome 157 gives it.

tests/scroll_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared with
what Chrome 157.0.8103.39 on Windows gave for the same script on the same page, in tests/data/scroll_cases.json: how
far a script scrolls a box and the viewport, the scroll and scrollend events and the frames that they fire in, the
promises, what keeps an offset, sticky boxes, the scrollbars' sizes and visualViewport. The recording is Windows'
because the Persona's scrollbars are, and holds each scale of a display that Chrome was started with. docs/runtime.md,
"Scrolling", says what a Page does.
"""

import json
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
    ],
)
def test_what_a_scroll_cannot_do_yet_is_a_known_gap(
    body: str, script: str, value: int, known_gaps: tuple[str, ...]
) -> None:
    assert _evaluate(script, body=body) == (value, known_gaps)
