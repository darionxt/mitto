"""The sizes of images, canvases, videos, frames, objects and image buttons in the Page program, as in Chrome 157.

tests/replaced_size_cases.js runs on tests/data/replaced_size_page.html, which a local server serves at 127.0.0.1 to a
Page that a Session opened, and each case's value is compared with what Chrome for Testing 157.0.8103.79 on macOS gave
twice for the same script on the same page, in tests/data/replaced_size_cases.json. Chrome 157.0.8103.39 on Windows gave
the same for all but those of a video's `content`, of a gradient as the whole `content` of an element or with another
color, of a button that is hidden, of `object-view-box` and of the groups "cross-fade" and "animation", which it did not
run. The cases are the sizes of the boxes with and without a size of their style's, of their attributes' and of what
they show, also after a change of that and in an animation, the images that styles give, and what a point on an image
with a map or on a video with controls hits. No value depends on a font.
native/test/dom/replaced_sizes_test.cc and native/test/dom/image_map_test.cc look at the boxes and the areas
themselves. docs/runtime.md, "Layout", says what a Page does.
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

# The recording's display has a scale of 1. At another, borders and the sizes of frames are whole pixels of the display
# and no whole CSS pixels.
_MACHINE = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
# Longer than the page's load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "replaced_size_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "replaced_size_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "replaced_size_cases.json").read_text(encoding="utf-8"))[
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
        with mitto.Session(machine=_MACHINE) as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_replaced_box_has_the_size_that_chrome_gives_it(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
