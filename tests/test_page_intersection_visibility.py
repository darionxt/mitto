"""What an IntersectionObserver with trackVisibility tells in a Page that a Session opened, as Chrome 157 does.

tests/intersection_visibility_cases.js runs in a Page at an empty page that a local server gives, and each case's value is
compared with what Chrome for Testing 157 gave for the same script on the same page, headless on macOS, in
tests/data/intersection_visibility_cases.json, at two scales of the display. Its last cases show what an observer hears in
a frame of another site, which Chrome renders in another process. docs/runtime.md, "Geometry", says how a Page finds out.
"""

import json
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import RecordingServer

# Longer than any local load and the cases' waits take, even on a busy runner.
_TIMEOUT_SECONDS = 240.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "intersection_visibility_cases.js").read_text(encoding="utf-8")
_FRAME = (_TESTS / "intersection_visibility_frame.html").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_RECORDED: dict[str, Any] = json.loads(
    (_TESTS / "data" / "intersection_visibility_cases.json").read_text(encoding="utf-8")
)
_CHROME: dict[str, dict[str, Any]] = _RECORDED["scales"]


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
        server.page("/frame", _FRAME)
        server.page("/frame?nested", _FRAME)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            page.evaluate(f"globalThis.onlyByScale = {json.dumps('first' not in _CHROME[scale])}")
            result = json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS))
            assert page.known_gaps == []
            return result


@pytest.mark.parametrize(("scale", "part"), [(scale, part) for scale, parts in _CHROME.items() for part in parts])
def test_the_cases_give_what_chrome_gives(of_a_page: dict[str, dict[str, Any]], scale: str, part: str) -> None:
    if scale not in of_a_page:
        of_a_page[scale] = _run(scale)
    assert of_a_page[scale][part] == _CHROME[scale][part]
