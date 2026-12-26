"""Where a navigation leaves the viewport of a Page that a Session opened, as Chrome 157 gives it.

tests/navigation_scroll_cases.js runs in a Page at an empty page that a local server gives, and each case's value is
compared with what Chrome 157.0.8103.39 on Windows gave for the same script and the same documents, in
tests/data/navigation_scroll_cases.json. Each case has a frame at tests/data/navigation_scroll_page.html.
docs/runtime.md, "Scrolling", says what a Page does.
"""

import json
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import HTML, RecordingServer, Route

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_DOCUMENT = (_TESTS / "data" / "navigation_scroll_page.html").read_bytes()
_CASES = (_TESTS / "navigation_scroll_cases.js").read_text(encoding="utf-8")
_RECORDED: dict[str, Any] = json.loads((_TESTS / "data" / "navigation_scroll_cases.json").read_text(encoding="utf-8"))
# What Chrome gave at a scale of 1, and the cases that another scale gives another value.
_CHROME: dict[float, dict[str, Any]] = {1: _RECORDED["cases"]} | {
    float(scale): _RECORDED["cases"] | changed for scale, changed in _RECORDED["scales"].items()
}
# The scripts that hold back a document's load event, each for the navigations of one case, and for how long.
_HELD_SCRIPTS = (
    *(f"/held.js?{case}-navigate" for case in range(1, 9)),
    *(f"/held.js?{case}-back_forward" for case in (5, 6)),
    *(f"/held.js?{case}-reload" for case in (7, 8)),
)
_HELD_SECONDS = 1.0


def _serve(server: RecordingServer) -> str:
    """Give `server` the documents of the cases, and return the URL of the page that runs them."""
    server.route("/document", _DOCUMENT, HTML)
    for path, location in (("/redirect-to-target", "/document#target"), ("/redirect", "/document")):
        server.routes[path] = Route(status=302, headers=[("Location", location)])
    for path in _HELD_SCRIPTS:
        hold = threading.Event()
        server.routes[path] = Route(headers=[("Content-Type", "text/javascript")], hold=hold)
        threading.Thread(target=_release, args=(server, path, hold), daemon=True).start()
    return server.page("/", _PAGE)


def _release(server: RecordingServer, path: str, hold: threading.Event) -> None:
    if server.wait_for_path(path, _TIMEOUT_SECONDS):
        threading.Event().wait(_HELD_SECONDS)
    hold.set()


@pytest.fixture(scope="module", params=list(_CHROME), ids=lambda scale: f"scale {scale:g}")
def compared(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what each case gives in a Page, and what it gave in Chrome, at a scale."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=0, scale=request.param)
    with (
        RecordingServer() as server,
        mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session,
        session._open_page(_serve(server), timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        return json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)), _CHROME[request.param]


@pytest.mark.parametrize("name", list(_CHROME[1]))
def test_a_navigation_scrolls_as_in_chrome(compared: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_that_chrome_ran(compared: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared
    assert list(page) == list(chrome)
