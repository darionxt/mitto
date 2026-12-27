"""Which lazy images and frames of a Page load, as Chrome 157 loads them.

tests/lazy_loading_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared
with what Chrome for Testing 157 gave for the same script on the same page, headless on macOS, in
tests/data/lazy_loading_cases.json, on each effective connection type that a Machine can have, which Chrome was started
with. docs/runtime.md, "Images" and "Frames", says when an image and a frame wait.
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
_CASES = (_TESTS / "lazy_loading_cases.js").read_text(encoding="utf-8")
_FRAME = (_TESTS / "lazy_loading_frame.html").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_CHROME: dict[str, dict[str, Any]] = json.loads(
    (_TESTS / "data" / "lazy_loading_cases.json").read_text(encoding="utf-8")
)["types"]
# A round trip that Chrome's network quality estimator gives each type.
_ROUND_TRIPS_MS = {"slow-2g": 2500, "2g": 1600, "3g": 400, "4g": 50}


@pytest.fixture(scope="module", params=list(_CHROME))
def compared(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what each case gave in a Page, and in Chrome, on a type of connection."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    # The type goes by the round trip alone, but the two values of a network are given together.
    machine = mitto.Machine.draw(seed=0, scale=1, round_trip_ms=_ROUND_TRIPS_MS[request.param], throughput_kbps=1000)
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE)
        server.page("/images", _FRAME)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            assert page.evaluate("navigator.connection.effectiveType", timeout=_TIMEOUT_SECONDS) == request.param
            result = json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS))
            assert page.known_gaps == []
            return result, _CHROME[request.param]


@pytest.mark.parametrize("name", list(_CHROME["4g"]))
def test_a_case_gives_what_chrome_gives(compared: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared
    # Those that go by no margin's size run on one connection alone.
    assert page.get(name) == chrome.get(name)


def test_the_page_runs_every_case_that_chrome_ran(compared: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared
    assert list(page) == list(chrome)
