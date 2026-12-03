"""A textarea's value, the selection of text controls and OpaqueRange in the Page program, as Chrome 157 has them.

tests/text_control_cases.js runs on tests/data/text_control_page.html, which a local server serves at 127.0.0.1 to a
Page that a Session opened, and each case's value is compared with what Chrome 157 on Windows gave for the same script
on the same page, in tests/data/text_control_cases.json: a textarea's value and default value, the selection of a
textarea and of each input type, setRangeText(), select(), the select and selectionchange events with their order and
timing, and how an OpaqueRange follows the edits of a value. The events of a task and an animation frame need a frame
of a Page, which a Session's page has.

The recording comes from the installed Chrome 157.0.8103.39 on Windows, the Persona's platform, since a selection of no
direction in a document of a frame is forward there and none on macOS (Blink's
EditingBehavior::ShouldConsiderSelectionAsDirectional()). Chrome for Testing 157.0.8103.79 on macOS gave the same values
for the same script but that direction. docs/runtime.md, "Forms", says what a Page does.
"""

import http.server
import json
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "text_control_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "text_control_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "text_control_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the page at any path, as the recording's server did."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_PAGE)))
        self.end_headers()
        self.wfile.write(_PAGE)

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
    server = QuietServer(("127.0.0.1", 0), _PageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_text_control_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
