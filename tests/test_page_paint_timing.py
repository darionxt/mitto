"""When a page first painted and what the largest of it was, in a Page that a Session opened, as Chrome 157 says.

A Page paints nothing, and docs/runtime.md, "Paint timing", says how it knows. The cases of tests/paint_timing_cases.js run
in a Page at an empty page that a local server gives, at two scales of the display, and the pages of
tests/paint_timing_pages.py each in a Page of their own, with what their user does. Their values are compared with what
Chrome for Testing 157 gave for the same, headless on macOS, in tests/data/paint_timing_cases.json and
tests/data/paint_timing_pages.json.
"""

import base64
import json
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_fonts import font
from tests.page_server import RecordingServer, png
from tests.paint_timing_pages import PAGES
from tests.script_pages import ScriptServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_CASES: dict[str, dict[str, Any]] = json.loads(
    (_TESTS / "data" / "paint_timing_cases.json").read_text(encoding="utf-8")
)["scales"]
_PAGES: dict[str, Any] = json.loads((_TESTS / "data" / "paint_timing_pages.json").read_text(encoding="utf-8"))["pages"]
_KNOWN_GAPS = {
    "gone_before_the_load": "a Page looks at what shows once it has painted something and once it has loaded"
}


def _script() -> str:
    script = (_TESTS / "paint_timing_cases.js").read_text(encoding="utf-8")
    parts = {"$FONT": font({"A": 1000}, side_bearing=100), "$PNG100": png(100, 100), "$PNG10": png(10, 10)}
    for name, part in parts.items():
        script = script.replace(name, base64.b64encode(part).decode())
    return script


@pytest.fixture(scope="module")
def of_a_page() -> dict[str, dict[str, Any]]:
    """Return what the cases gave in a Page, by the scale, once a test has asked for it."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    return {}


def _run(scale: str) -> dict[str, Any]:
    machine = mitto.Machine.draw(seed=0, scale=float(scale))
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(_script(), timeout=_TIMEOUT_SECONDS))
            return result | {"known_gaps": page.known_gaps}


def _given(of_a_page: dict[str, dict[str, Any]], scale: str) -> dict[str, Any]:
    if scale not in of_a_page:
        of_a_page[scale] = _run(scale)
    return of_a_page[scale]


@pytest.mark.parametrize(("scale", "part"), [(scale, part) for scale, parts in _CASES.items() for part in parts])
def test_the_entries_are_chromes(of_a_page: dict[str, dict[str, Any]], scale: str, part: str) -> None:
    given = _given(of_a_page, scale)[part]
    assert given == _CASES[scale][part]


@pytest.mark.parametrize("scale", _CASES)
def test_no_entry_counts_as_a_known_gap(of_a_page: dict[str, dict[str, Any]], scale: str) -> None:
    assert _given(of_a_page, scale)["known_gaps"] == []


def _do(page: Any, step: str) -> None:
    kind, *rest = step.split(" ")
    if kind in ("move", "click"):
        page.mouse.move([(int(rest[0]), int(rest[1]), 0)], timeout=_TIMEOUT_SECONDS)
        if kind == "click":
            page.mouse.down(timeout=_TIMEOUT_SECONDS)
            page.mouse.up(timeout=_TIMEOUT_SECONDS)
    elif kind == "press":
        page.press(rest[0], hold=0, timeout=_TIMEOUT_SECONDS)
    else:
        page.evaluate(f"{{ {step} }} 0", timeout=_TIMEOUT_SECONDS)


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
def test_a_page_tells_of_its_paints_as_in_chrome(name: str) -> None:
    painted = PAGES[name]
    machine = mitto.Machine.draw(seed=0, scale=1.0)
    with ScriptServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        server.case = painted.case
        with session._open_page(server.url(), timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            for step in painted.steps:
                page.evaluate("settled()", timeout=_TIMEOUT_SECONDS)
                _do(page, step)
            given = page.evaluate(f"(async () => {{ {painted.tells} }})()", timeout=_TIMEOUT_SECONDS)
    assert given == _PAGES[name]
