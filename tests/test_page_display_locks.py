"""What a script reads in content that `content-visibility: hidden` hides, in a Page that a Session opened, as Chrome 157.

tests/display_lock_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared
with what Chrome for Testing 157 gave for the same script on the same page, headless on macOS, in
tests/data/display_lock_cases.json, at two scales of the display. docs/runtime.md, "Geometry", says how a Page lays out
what nothing shows.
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
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "display_lock_cases.js").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_RECORDED: dict[str, Any] = json.loads((_TESTS / "data" / "display_lock_cases.json").read_text(encoding="utf-8"))
_CHROME: dict[str, dict[str, Any]] = _RECORDED["scales"]

# How much an element that hides its content has to scroll, after a read of something in there.
_KNOWN_GAPS = {
    ("own", "after_a_change_inside"): "Chrome counts what the read laid out until it lays the element itself out again",
    ("own", "after_a_change_beside"): "Chrome counts what the read laid out until it lays the element itself out again",
    ("svg_hits", "after_a_change_inside"): "Chrome finds the shapes where the last read laid them out",
    ("scrolling", "own_size_with_an_offset"): "Chrome counts none of it in an element that had scrolled before",
    ("scrolling", "own_offset_with_a_read_inside"): "Chrome counts none of it in an element that had scrolled before",
}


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
            result = json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS))
            return result | {"known_gaps": page.known_gaps}


def _given(of_a_page: dict[str, dict[str, Any]], scale: str) -> dict[str, Any]:
    if scale not in of_a_page:
        of_a_page[scale] = _run(scale)
    return of_a_page[scale]


@pytest.mark.parametrize(("scale", "part"), [(scale, part) for scale, parts in _CHROME.items() for part in parts])
def test_the_cases_give_what_chrome_gives(of_a_page: dict[str, dict[str, Any]], scale: str, part: str) -> None:
    given, chrome = _given(of_a_page, scale)[part], _CHROME[scale][part]
    assert given.keys() == chrome.keys()
    known = {name for of_part, name in _KNOWN_GAPS if of_part == part}
    assert {name: value for name, value in given.items() if name not in known} == {
        name: value for name, value in chrome.items() if name not in known
    }


@pytest.mark.parametrize("scale", _CHROME)
def test_no_read_counts_as_a_known_gap(of_a_page: dict[str, dict[str, Any]], scale: str) -> None:
    assert _given(of_a_page, scale)["known_gaps"] == []


@pytest.mark.parametrize("scale", _CHROME)
@pytest.mark.parametrize(
    ("part", "name"),
    [pytest.param(*case, marks=pytest.mark.xfail(reason=why, strict=True)) for case, why in _KNOWN_GAPS.items()],
)
def test_a_known_gap_is_still_one(of_a_page: dict[str, dict[str, Any]], scale: str, part: str, name: str) -> None:
    given = _given(of_a_page, scale)[part][name]
    assert given == _CHROME[scale][part][name]
