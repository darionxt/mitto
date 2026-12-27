"""ResizeObserver, its loop, and the change events of media queries in a Page that a Session opened, as Chrome 157 gives
them.

tests/resize_observer_cases.js runs in a Page at an empty page that a local server gives, and each case's value is
compared with what Chrome for Testing 157 gave for the same script on the same page, headless on macOS, in
tests/data/resize_observer_cases.json, at each scale of the display that Chrome was started with. docs/runtime.md, "When
boxes and layout are brought up to date", says what a frame does for them.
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
_CASES = (_TESTS / "resize_observer_cases.js").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_RECORDED: dict[str, Any] = json.loads((_TESTS / "data" / "resize_observer_cases.json").read_text(encoding="utf-8"))
_CHROME: dict[float, dict[str, Any]] = {float(scale): cases for scale, cases in _RECORDED["scales"].items()}


@pytest.fixture(scope="module", params=list(_CHROME), ids=lambda scale: f"scale {scale:g}")
def compared(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what each case gave in a Page, and in Chrome, at a scale."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=0, scale=request.param)
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS))
            assert page.known_gaps == []
            return result, _CHROME[request.param]


@pytest.mark.parametrize("name", list(_CHROME[1]))
def test_a_case_gives_what_chrome_gives(compared: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_that_chrome_ran(compared: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared
    assert list(page) == list(chrome)
