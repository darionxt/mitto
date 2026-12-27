"""Styles that go by more than a rule and its element, as Chrome 157 has them.

tests/style_detail_cases.js has the case of the attributes that a selector compares, sibling-index() by the tree of its
sheet, what the children of a control inherit, the layers of a sheet that comes twice, attr() in a container query, the
units of a font in media queries, the buttons of ::scroll-button(), and what a frame's document has: the color of a
table in quirks mode as the body changes, and, of the element that holds it, the margins of its body and the color
scheme that it prefers.
It runs in the Page program, and on a Session for its cases with a frame, which the program has none of. The Session's
Machine prefers the color scheme that the recording's Chrome did, on a display of the same scale. What it gives is
compared with what Chrome gave for the same script, which tests/data/style_detail_cases.json holds.

tests/frame_color_scheme_cases.js changes the color scheme of an <iframe> while its frame is open, one of another site
and one of the page's own origin, and hears the `change` events of a MediaQueryList in the frame.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
"""

import json
import os
import subprocess
import threading
from itertools import pairwise
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT = (_TESTS / "style_detail_cases.js").read_text(encoding="utf-8")
_RECORD: dict[str, Any] = json.loads((_TESTS / "data" / "style_detail_cases.json").read_text(encoding="utf-8"))
_CASES: dict[str, Any] = _RECORD["cases"]
_FRAME_SCRIPT = (_TESTS / "frame_color_scheme_cases.js").read_text(encoding="utf-8")
_FRAME_CHILD = (_TESTS / "frame_color_scheme_child.html").read_text(encoding="utf-8")
_PREFERRED = "the color scheme that the page prefers"
_FRAME_CASES = (
    _PREFERRED,
    "a frame's margins",
    "a frame's margins that change",
    "a frame's color scheme by its element",
    "a frame's color scheme by what is around its element",
    "a frame's color scheme after a style, without a layout",
    "a hidden frame's color scheme as it shows, with boxes but no layout",
    "the color scheme of a frame in a dark frame",
    "a frame's rules of a color scheme",
    "a table in quirks mode as the first body changes",
    "tables in quirks mode by the style that is asked for first",
    "::scroll-button() of a body without a box in a flexbox",
    "an object's margins",
)
_QUERIES = "attr() in style() after its attribute changed"
# What renews a style in a Page with the attribute's new value, where Chrome keeps the old answer of the container
# (docs/runtime.md, the Known Gaps of the cascade).
_KEPT_ANSWERS = {
    "the target's font",
    "the target's own variable",
    "the container's font",
    "a new target",
    "a sheet",
}
_SLOTS = "contenteditable through a slot as the host changes"
_OTHER_SITE = "another site"
_SAME_ORIGIN = "the same origin"
# Chrome draws a frame of another site in its own process, and none of its frames while it is hidden, so that the event
# of the first style waits until the second shows it. A Page's frames are all of one process (docs/runtime.md).
_HIDDEN_AND_SHOWN = ("color-scheme: light; display: none", "color-scheme: dark")
# Asks for /drawn once the page has drawn a frame with a new <iframe>. Until then the element has no style and its frame
# prefers light, so a list that a quick answer's script makes would hear of the first style, as in Chrome. The
# recording's Chrome took longer to load each frame.
_DRAWN = """
new MutationObserver((records) => {
  for (const { src } of records.flatMap(({ addedNodes }) => [...addedNodes])) {
    if (src) requestAnimationFrame(() => requestAnimationFrame(() => fetch(`/drawn${new URL(src).search}`)));
  }
}).observe(document.body, { childList: true });
"""


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.fixture(scope="module")
def page_program() -> None:
    """Skip without a Page program beside the library."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


def _session() -> mitto.Session:
    """Return a Session on a Machine whose color scheme and scale are those of the Chrome that was recorded."""
    machine = mitto.Machine.draw(seed=1, color_scheme=_CASES[_PREFERRED], scale=1)
    return mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine)


@pytest.fixture(scope="module")
def session_cases(page_program: None) -> dict[str, Any]:
    """Return what the cases gave in a Page of a Session."""
    with RecordingServer() as server, _session() as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(page.evaluate(_SCRIPT, timeout=TIMEOUT_SECONDS))
            return record


@pytest.mark.parametrize("name", [name for name in _CASES if name not in _FRAME_CASES])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    given, expected = cases[name], _CASES[name]
    if name == _QUERIES:
        given, expected = (
            {after: colors for after, colors in case.items() if after not in _KEPT_ANSWERS}
            for case in (given, expected)
        )
    elif name == _SLOTS:
        # Where the slot is a child of the shadow root, Chrome keeps the answer to the first change, that of the host's
        # own -webkit-user-modify (docs/runtime.md, the Known Gaps of the cascade).
        given, expected = ([direct[:1] + direct[2:], wrapped] for direct, wrapped in (given, expected))
    assert given == expected


@pytest.mark.parametrize("name", _FRAME_CASES)
def test_a_case_with_a_frame_gives_what_chrome_gives(session_cases: dict[str, Any], name: str) -> None:
    assert session_cases[name] == _CASES[name]


def _answer_once_drawn(server: RecordingServer, held: dict[str, threading.Event]) -> None:
    """Let the server answer for each frame, in their order, once the page has drawn its element."""
    for query, answer in held.items():
        server.wait_for_path(f"/drawn?{query}")
        answer.set()


@pytest.mark.usefixtures("page_program")
def test_an_open_frame_follows_the_color_scheme_of_its_element() -> None:
    with RecordingServer() as server, _session() as session:
        url = server.page("/frames", "<!doctype html><meta charset=utf-8><body>")
        held = {name.replace(" ", "-"): threading.Event() for name in (_OTHER_SITE, _SAME_ORIGIN)}
        for query, answer in held.items():
            server.page(f"/child?{query}", _FRAME_CHILD)
            server.routes[f"/child?{query}"].hold = answer
        threading.Thread(target=_answer_once_drawn, args=(server, held), daemon=True).start()
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            page.evaluate(_DRAWN, timeout=TIMEOUT_SECONDS)
            record: dict[str, Any] = json.loads(page.evaluate(_FRAME_SCRIPT, timeout=TIMEOUT_SECONDS))

    assert list(record) == list(_RECORD["frames"])
    for name, steps in _RECORD["frames"].items():
        given = record[name]
        if name == _OTHER_SITE:
            hidden = list(pairwise(style for style, _ in steps)).index(_HIDDEN_AND_SHOWN)
            shown = hidden + 1
            assert given[hidden][1]["events"] == steps[shown][1]["events"]
            assert given[shown][1]["events"] == []
            given[hidden][1]["events"], given[shown][1]["events"] = [], given[hidden][1]["events"]
        assert given == steps, name


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)
