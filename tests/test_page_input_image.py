"""An <input type=image>'s image in a Page that a Session opened, as Chrome 157 gives it.

tests/input_image_cases.js runs on tests/data/input_image_page.html, and each case's value is compared with what Chrome
for Testing 157.0.8103.79 gave for the same script on the same markup, in tests/data/input_image_cases.json: the
markup's inputs and the window's load, a src set before and after insertion, a type that becomes image or stops being
one, the width and height that a script reads, a src that changes or goes, failed, missing and non-image responses, alt
changes, the lines of the request beside an img's, a copy, a move to another document, the Resource Timing entry, empty
alternative text, a shadow host's child that no slot takes, a type that a DOMContentLoaded listener makes image and an
object that falls back. serve() answers each path as the recording's server did, which was serve() too, and logs each
request's lines, which the cases read at /log. docs/runtime.md, "Images", says what a Page does.
"""

import contextlib
import http.server
import json
import re
import threading
import time
import urllib.parse
from collections.abc import Generator
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer
from tests.page_server import TIMEOUT_SECONDS as _PAGE_TIMEOUT_SECONDS
from tests.page_server import RecordingServer as _Server
from tests.page_server import png

# The recording's display has a scale of 1. At another, a script reads the size of an image button from whole pixels of
# the display, as ImageInputType::Width() has it, so 3 pixels at a scale of 1.25 read as 2.
_MACHINE = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
_TIMEOUT_SECONDS = 300
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "input_image_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "input_image_page.html").read_bytes()
_CHROME_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "input_image_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
_SIZE = re.compile(r"-(\d+)x(\d+)(?:-404)?\.png")
# The lines that the log keeps of each request, by the name that the cases read.
_LOGGED = {
    "accept": "Accept",
    "dest": "Sec-Fetch-Dest",
    "mode": "Sec-Fetch-Mode",
    "site": "Sec-Fetch-Site",
    "referer": "Referer",
    "origin": "Origin",
}
# The events of an image button that loads again once its image shows, by case and key, which Chrome recorded as two
# loads. The second load cancels the first one's event while that still waits for its task, as Blink's
# ImageLoader::DoUpdateFromElement() does, and the frame that gives the button the box of its image outruns that task
# once a task ends 100 milliseconds or more after the last frame, as BeginFrameSource keeps rendering from starving as
# Chrome's scheduler does. So on a busy machine Chrome sees one load too, which passes here as well.
_LOADS_THAT_MAY_MERGE = {
    "src_set_after_insertion_and_a_frame": "events",
    "empty_alt_text_and_src_set_after_insertion_and_a_frame": "title",
}


def answer(path: str) -> tuple[int, str, bytes]:
    """Return the status, Content-Type and body that the server gives for `path`.

    /page gives the page; /img/NAME-WxH.png a PNG of W by H, with a 404 for -WxH-404.png; /html/ a document; anything
    else a 404 of text.
    """
    if path.startswith("/page"):
        return 200, "text/html; charset=utf-8", _PAGE
    size = _SIZE.search(path)
    if path.startswith("/img/") and size:
        return (404 if "-404." in path else 200), "image/png", png(int(size[1]), int(size[2]))
    if path.startswith("/html/"):
        return 200, "text/html; charset=utf-8", b"<title>not an image</title>"
    return 404, "text/plain", b"not here"


@contextlib.contextmanager
def serve() -> Generator[tuple[str, list[dict[str, str | None]]]]:
    """Serve the page and its images at 127.0.0.1, and give the page's URL and the log of each request but /log's.

    A path whose query has "waiting" is answered a second late, and one whose query has "held" once /release?PART has
    named a part of it, or after 10 seconds, so that a case acts while the server holds a request that it has logged.
    """
    log: list[dict[str, str | None]] = []
    released: list[str] = []
    release = threading.Condition()

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            if self.path == "/log":
                self.give(200, "application/json", json.dumps(log).encode())
                return
            if self.path.startswith("/release?"):
                with release:
                    released.append(urllib.parse.unquote(self.path.removeprefix("/release?")))
                    release.notify_all()
                self.give(200, "text/plain", b"")
                return
            if self.path != "/favicon.ico":
                log.append({"path": self.path, **{name: self.headers.get(line) for name, line in _LOGGED.items()}})
            if "held" in self.path:
                with release:
                    release.wait_for(lambda: any(part in self.path for part in released), timeout=10)
            elif "waiting" in self.path:
                time.sleep(1)
            self.give(*answer(self.path))

        def give(self, status: int, content_type: str, body: bytes) -> None:
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}/page", log
    finally:
        server.shutdown()
        server.server_close()


def _library_with_page() -> None:
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Run the cases in a Page that a Session opened, or skip without a Page program."""
    _library_with_page()
    with (
        serve() as (url, _),
        mitto.Session(machine=_MACHINE) as session,
        session._open_page(url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    page_cases: dict[str, Any] = json.loads(result)
    return page_cases


def _with_merged_loads(name: str, value: Any) -> Any:
    """Return a case's `value` with the one load that two may merge into given as Chrome's two, and as it is else."""
    key = _LOADS_THAT_MAY_MERGE.get(name)
    if key is None or _CHROME_CASES[name][key] != ["load", "load"] or not isinstance(value, dict):
        return value
    loads = cast(dict[str, Any], value)
    if loads.get(key) != ["load"]:
        return loads
    return {**loads, key: ["load", "load"]}


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_an_input_image_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert _with_merged_loads(name, cases.get(name)) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_an_input_image_is_fetched_as_a_callers_image_request() -> None:
    _library_with_page()
    with _Server() as server, mitto.Session(machine=_MACHINE) as session:
        image_url = server.image("/go.png", png(2, 2))
        url = server.page("/", '<input type="image" id="go" src="go.png">')
        with session._open_page(url, timeout=_PAGE_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            width = page.evaluate("document.getElementById('go').width", timeout=_PAGE_TIMEOUT_SECONDS)
        session.get(image_url, kind="image", initiator=url)
        page_lines, caller_lines = server.headers_of("/go.png")

    assert width == 2
    assert page_lines == caller_lines
