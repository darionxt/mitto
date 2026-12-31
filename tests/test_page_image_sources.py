"""The sources that images pick again by size in the Page program, as in Chrome 157.

tests/image_source_cases.js runs on a page that a local server serves at 127.0.0.1 to a Page that a Session opened, and
each case's value is compared with what Chrome for Testing 157.0.8103.79 on macOS gave twice for the same script, which
tests/data/image_source_cases.json has. The cases are the images of a frame that grows or shrinks: by the widths of a
`srcset`, the media queries of `sizes` and of a `picture`, in and out of the document, with other modes, priorities and
referrer policies, and lazy images whose `sizes` is `auto`, which go by the width of their own box. A case has the
order of `resize`, the `change` of a media query and a frame's callback, what `currentSrc` says at each while the server
holds its answers back and once they have come, the images' `load` by then, and the files that the server was asked for,
in order, with the headers of the image's first request. The last case has the source that a `picture` picks as a script
makes it at the load of its frame. No value depends on a font or on when an image arrives.
docs/runtime.md, "Images", says what a Page does.
"""

import base64
import http.server
import json
import threading
from pathlib import Path
from typing import Any, ClassVar

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

# The recording's display has a scale of 1, by which an image picks its source.
_MACHINE = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
# Longer than the page's load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "image_source_cases.js").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "image_source_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
_PAGE = b"<!DOCTYPE html><title>Images</title><style>body { margin: 0 }</style><body></body>"
# One pixel.
_IMAGE = base64.b64decode(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNkYPhfDwAChwGA60e6kgAAAABJRU5ErkJggg=="
)
# The case whose image takes the request for the larger file back in the frame after the one that asked for it, a few
# milliseconds later. On a busy machine that is now and then before the request has reached the server: beside busy
# loops in 22 of 6,000 runs of a Page, and in 1 of 7,494 of Chrome's. What the page sees is the same.
_TAKEN_BACK = "a width, grows and shrinks before a frame"
# What each connection has of its own.
_OTHER_HEADERS = ("host", "user-agent", "connection")


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves `_PAGE` at "/page" and an image at any path with a key in its name, such as "/w-100-k1x.png".

    One whose name starts with "broken" is no image.

    "/asked/<key>" lists the images with that key that were asked for, in order, each with its request's headers.
    "/hold/<key>/<count>" has those that come after it answered only once `count` of that key were asked for, or
    another such request asks for fewer.
    """

    _lock = threading.Condition()
    _asked: ClassVar[list[tuple[str, list[str]]]] = []
    _held: ClassVar[dict[str, int]] = {}

    def do_GET(self) -> None:
        _, name, *rest = self.path.split("/")
        content_type, body = "application/json", b"{}"
        if name == "page":
            content_type, body = "text/html; charset=utf-8", _PAGE
        elif name == "asked":
            with self._lock:
                body = json.dumps(self._images_of(rest[0])).encode()
        elif name == "hold":
            with self._lock:
                self._held[rest[0]] = int(rest[1])
                self._lock.notify_all()
        else:
            content_type, body = "image/png", b"-" if name.startswith("broken") else _IMAGE
            self._note_image(name)
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "max-age=600" if content_type == "image/png" else "no-store")
        self.end_headers()
        self.wfile.write(body)

    @classmethod
    def start_again(cls) -> None:
        """Forget what earlier runs asked for."""
        with cls._lock:
            cls._asked.clear()
            cls._held.clear()

    def _note_image(self, name: str) -> None:
        key = name.removesuffix(".png").rpartition("-")[2]
        headers = [
            f"{header}: {value}" for header, value in self.headers.items() if header.lower() not in _OTHER_HEADERS
        ]
        with self._lock:
            self._asked.append((name, headers))
            self._lock.notify_all()
            self._lock.wait_for(lambda: len(self._images_of(key)) >= self._held.get(key, 0), _TIMEOUT_SECONDS)

    def _images_of(self, key: str) -> list[tuple[str, list[str]]]:
        return [image for image in self._asked if image[0].endswith(f"-{key}.png")]

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in the Page, or skip if no Page program lies beside the native library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    # A worker that comes back to these tests runs the cases again.
    _PageHandler.start_again()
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


@pytest.mark.parametrize("name", _CHROME_CASES)
def test_an_image_picks_the_source_that_chrome_picks(cases: dict[str, str], name: str) -> None:
    expected = {_CHROME_CASES[name]}
    if name == _TAKEN_BACK:
        expected.add(_CHROME_CASES[name].removesuffix(", w-300"))
    assert cases.get(name) in expected


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
