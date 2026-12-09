"""NavigateEvent's constructor in a Page, as Chrome 157 gives it.

tests/navigate_event_constructor_cases.js runs in a Page that a Session opened at an empty page from a local server,
since a NavigationDestination comes only from a navigate event that the window fires, which a Page's initial
about:blank does not. Each case's value is compared with what Chrome for Testing 157.0.8103.79 gave for the same script
on the same page, in tests/data/navigate_event_constructor_cases.json: the constructor's arguments and the required
members of its dictionary, each member as the event gives it back, intercept() and scroll() of an event that no
navigation fired, such an event dispatched at the window's navigation, and the constructor of a frame's window before
and after the frame goes. docs/runtime.md, "Navigations a page starts", says what a Page does.
"""

import http.server
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "navigate_event_constructor_cases.js").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "navigate_event_constructor_cases.json").read_text(encoding="utf-8")
)["cases"]
_EMPTY_PAGE = b"<!DOCTYPE html><body>"


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the empty page at any path."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_EMPTY_PAGE)))
        self.end_headers()
        self.wfile.write(_EMPTY_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture(scope="module")
def page() -> Iterator[Page]:
    """Return a Page that a Session opened at the empty page, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    server = QuietServer(("127.0.0.1", 0), _PageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as opened:  # pyright: ignore[reportPrivateUsage]
            yield opened
    finally:
        server.shutdown()
        server.server_close()


@pytest.fixture(scope="module")
def cases(page: Page) -> dict[str, str]:
    """Return what each case gave in the Page."""
    page_cases: dict[str, str] = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_navigate_event_constructor_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_the_constructor_is_no_known_gap(page: Page, cases: dict[str, str]) -> None:
    assert cases  # The cases have run, and constructed events, by now.
    assert "new NavigateEvent" not in page.known_gaps
