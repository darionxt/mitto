"""What `startViewTransition()` does and when its promises settle, in a Page that a Session opened, as Chrome 157.

tests/view_transition_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared
with what Chrome for Testing 157 gave for the same script on the same page, headless on macOS, in
tests/data/view_transition_cases.json. docs/runtime.md, "View transitions", says how a Page goes through one without
painting anything.
"""

import json
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.script_pages import Case, Route, ScriptServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 180.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "view_transition_cases.js").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_HTML = "text/html; charset=utf-8"
_SITE = Case(
    {"/": Route(_PAGE, _HTML)} | {f"/{name}": Route(_PAGE, _HTML, hold=name) for name in ("first", "second", "third")}
)
_CHROME: dict[str, dict[str, Any]] = json.loads(
    (_TESTS / "data" / "view_transition_cases.json").read_text(encoding="utf-8")
)["scales"]
_KNOWN_GAPS = {
    ("end", "animated_by_a_script"): "a pseudo-element of a transition has no animation of a script's here",
    ("end_after_a_change", "a_css_transition"): "a pseudo-element of a transition has no CSS transitions here",
    ("members", "animations"): "a script finds no animations of the pseudo-elements of a transition here",
    ("members", "blending"): "the styles of the pseudo-elements of a transition are without their animations here",
    ("members", "hit_tests"): "the pseudo-elements of a transition have no boxes to hit here",
    ("members", "hit_tests_that_go_through"): "a hit test finds an element that a transition shows elsewhere here",
    ("members", "styles"): "the pseudo-elements of a transition have no sizes here",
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
    with ScriptServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        server.case = _SITE
        with session._open_page(server.url(), timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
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
def test_a_transition_counts_as_no_known_gap(of_a_page: dict[str, dict[str, Any]], scale: str) -> None:
    assert _given(of_a_page, scale)["known_gaps"] == []


@pytest.mark.parametrize("scale", _CHROME)
@pytest.mark.parametrize(
    ("part", "name"),
    [pytest.param(*case, marks=pytest.mark.xfail(reason=why, strict=True)) for case, why in _KNOWN_GAPS.items()],
)
def test_a_known_gap_is_still_one(of_a_page: dict[str, dict[str, Any]], scale: str, part: str, name: str) -> None:
    assert _given(of_a_page, scale)[part][name] == _CHROME[scale][part][name]
