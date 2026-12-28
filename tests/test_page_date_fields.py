"""The sizes of date and time inputs in the Page program, as in Chrome 157.

tests/date_field_cases.js runs on tests/data/date_field_page.html, which a local server serves at 127.0.0.1 to a Page
that a Session opened, and each case's value is compared with what Chrome 157.0.8103.39 on Windows gave for the same
script on the same page, in tests/data/date_field_cases.json. Chrome for Testing 157.0.8103.79 on macOS gave the same
but for the inputs of a time, whose format is the system's. The server makes the page's fonts, one whose characters all
have one width and one whose digits all differ. native/test/dom/date_fields_test.cc looks at the text and the places of
the parts, which no script reaches. docs/runtime.md, "Layout", says what a Page does.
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
_CASES = (_TESTS / "date_field_cases.js").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "date_field_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
_ADVANCES = dict.fromkeys(string.digits + string.ascii_letters + string.punctuation + " ", 600)
_DIGITS = {"0": 500, "1": 300, "2": 400, "3": 700, "4": 450, "5": 800, "6": 350, "7": 650, "8": 900, "9": 550}
_EVEN_FONT = font(_ADVANCES, ascent=600, descent=400)
_FILES = {
    "/page": ("text/html; charset=utf-8", (_TESTS / "data" / "date_field_page.html").read_bytes()),
    "/even.ttf": ("font/ttf", _EVEN_FONT),
    "/late.ttf": ("font/ttf", _EVEN_FONT),
    "/digits.ttf": ("font/ttf", font(_ADVANCES | _DIGITS, ascent=600, descent=400)),
}


class _FileHandler(http.server.BaseHTTPRequestHandler):
    """Serves the page and its fonts."""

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


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_date_field_is_as_large_as_in_chrome(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
