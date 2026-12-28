"""What layout shifts a Page that a Session opened tells of, as Chrome 157 does.

A Page paints nothing, and docs/runtime.md, "Layout shifts", says how it knows. The cases of tests/layout_shift_cases.js
run in a Page at an empty page that a local server gives, at two scales of the display, and the pages of
tests/layout_shift_pages.py each in a Page of their own, with what their user does. Their values are compared with what
Chrome for Testing 157 gave for the same, headless on macOS, in tests/data/layout_shift_cases.json and
tests/data/layout_shift_pages.json.
"""

import base64
import json
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.layout_shift_pages import PAGES
from tests.page_fonts import font
from tests.page_server import RecordingServer
from tests.script_pages import ScriptServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_CASES: dict[str, dict[str, Any]] = json.loads(
    (_TESTS / "data" / "layout_shift_cases.json").read_text(encoding="utf-8")
)["scales"]
_PAGES: dict[str, Any] = json.loads((_TESTS / "data" / "layout_shift_pages.json").read_text(encoding="utf-8"))["pages"]
_KNOWN_GAPS = dict.fromkeys(
    ("asked_just_after", "asked_late"), "a Page looks for shifts from the first script on that asks for them"
)


@pytest.fixture(scope="module")
def of_a_page() -> dict[str, dict[str, Any]]:
    """Return what the cases gave in a Page, by the scale, once a test has asked for it."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    return {}


def _run(scale: str) -> dict[str, Any]:
    letters = base64.b64encode(font({"A": 1000}, side_bearing=100)).decode()
    script = (_TESTS / "layout_shift_cases.js").read_text(encoding="utf-8").replace("$FONT", letters)
    machine = mitto.Machine.draw(seed=0, scale=float(scale))
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(script, timeout=_TIMEOUT_SECONDS))
            return result | {"known_gaps": page.known_gaps}


def _given(of_a_page: dict[str, dict[str, Any]], scale: str) -> dict[str, Any]:
    if scale not in of_a_page:
        of_a_page[scale] = _run(scale)
    return of_a_page[scale]


@pytest.mark.parametrize(
    ("scale", "name"), [(scale, name) for scale, parts in _CASES.items() for name in parts["shifts"]]
)
def test_the_shifts_are_chromes(of_a_page: dict[str, dict[str, Any]], scale: str, name: str) -> None:
    assert _given(of_a_page, scale)["shifts"][name] == _CASES[scale]["shifts"][name]


@pytest.mark.parametrize("scale", _CASES)
def test_an_entry_has_chromes_members(of_a_page: dict[str, dict[str, Any]], scale: str) -> None:
    given = _given(of_a_page, scale)
    assert given["entry"] == _CASES[scale]["entry"]
    assert given["known_gaps"] == []


def _do(page: Any, step: str) -> None:
    kind, *rest = step.split(" ")
    if kind in ("move", "click"):
        page.mouse.move([(int(rest[0]), int(rest[1]), 0)], timeout=_TIMEOUT_SECONDS)
    if kind in ("down", "click"):
        page.mouse.down(timeout=_TIMEOUT_SECONDS)
    if kind in ("up", "click"):
        page.mouse.up(timeout=_TIMEOUT_SECONDS)
    elif kind == "press":
        page.press(rest[0], hold=0, timeout=_TIMEOUT_SECONDS)
    elif kind == "drag":
        x, y, to_x, to_y = map(int, rest)
        page.mouse.move([(x, y, 0)], timeout=_TIMEOUT_SECONDS)
        page.mouse.down(timeout=_TIMEOUT_SECONDS)
        for place in (*((x + 4 * i, y) for i in range(1, 6)), (to_x, to_y)):
            page.mouse.move([(*place, 0)], timeout=_TIMEOUT_SECONDS)
        page.mouse.up(timeout=_TIMEOUT_SECONDS)
    elif kind not in ("move", "down"):
        page.evaluate(f"(async () => {{ await ({step}); return 0; }})()", timeout=_TIMEOUT_SECONDS)


@pytest.mark.usefixtures("of_a_page")
@pytest.mark.parametrize(
    "name",
    [
        pytest.param(name, marks=pytest.mark.xfail(reason=_KNOWN_GAPS[name], strict=True))
        if name in _KNOWN_GAPS
        else name
        for name in PAGES
    ],
)
def test_a_page_tells_of_its_shifts_as_in_chrome(name: str) -> None:
    shifted = PAGES[name]
    machine = mitto.Machine.draw(seed=0, scale=1.0)
    with ScriptServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        server.case = shifted.case
        with session._open_page(server.url(), timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            for step in shifted.steps:
                page.evaluate("settled()", timeout=_TIMEOUT_SECONDS)
                _do(page, step)
            given = page.evaluate(f"(async () => {{ {shifted.tells} }})()", timeout=_TIMEOUT_SECONDS)
    assert given == _PAGES[name]
