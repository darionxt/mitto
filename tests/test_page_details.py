"""The boxes of details elements and the symbols of list markers in the Page program, as in Chrome 157.

tests/details_cases.js runs on tests/data/details_page.html, which a local server serves at 127.0.0.1 to a Page that a
Session opened, and each case's value is compared with what Chrome for Testing 157.0.8103.79 on macOS gave for the same
script on the same page, in tests/data/details_cases.json. The page's font, which the server makes, gives each
character one width.
docs/runtime.md, "Layout", says what a Page does.
"""

import http.server
import json
import string
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer
from tests.page_fonts import font

# The recording's display has a scale of 1. At another, borders and the sizes of frames are whole pixels of the display
# and no whole CSS pixels.
_MACHINE = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "details_cases.js").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "details_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
_FONT = font(
    dict.fromkeys(string.digits + string.ascii_letters + string.punctuation + " ", 600), ascent=600, descent=400
)
_FILES = {
    "/page": ("text/html; charset=utf-8", (_TESTS / "data" / "details_page.html").read_bytes()),
    "/even.ttf": ("font/ttf", _FONT),
}
# What a Page does otherwise than Chrome, each a Known Gap that docs/runtime.md names.
_KNOWN_GAPS = {
    "an animation of the content": "an effect that a script has on a part of an element's own tree changes no style",
}


class _FileHandler(http.server.BaseHTTPRequestHandler):
    """Serves the page and its font."""

    def do_GET(self) -> None:
        content_type, body = _FILES.get(self.path, ("text/plain", b""))
        self.send_response(200 if body else 404)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in a Session's Page, or skip if no Page program lies beside the native library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    server = QuietServer(("127.0.0.1", 0), _FileHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session(machine=_MACHINE) as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize(
    "name",
    [
        pytest.param(name, marks=pytest.mark.xfail(reason=_KNOWN_GAPS[name], raises=AssertionError, strict=True))
        if name in _KNOWN_GAPS
        else name
        for name in _CHROME_CASES
    ],
)
def test_details_and_symbols_are_those_of_chrome(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
