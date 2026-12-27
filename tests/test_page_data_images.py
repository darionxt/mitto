"""Images of data: URLs that several documents of a Page have, as in Chrome 157.

Blink's memory cache holds one image for all documents of a renderer, so an `img` in a frame is complete at once if the
frame's page, another frame or a window of the page's has loaded the same data: URL before, and one that waits for its
place gets its size as another document loads the URL. tests/data_image_cases.js runs on a page that a local server
serves at 127.0.0.1 to a Page that a Session opened, with frames of a second server at another port, and each case's
value is compared with what Chrome for Testing 157.0.8103.79 on macOS gave for the same script, in
tests/data/data_image_cases.json. No value depends on a font. docs/runtime.md, "Images", says what a Page does.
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

_MACHINE = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
# Longer than the page's load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "data_image_cases.js").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "data_image_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
_PAGE = """<!DOCTYPE html><title>Images</title><body><div id=work data-other="http://127.0.0.1:OTHER/"></div><script>
// In a frame: loads an image of the URL with each of the attributes and says what it was at first and after its load.
onmessage = async ({ data: [src, attributes], source }) => {
  if (parent === window) return;
  const look = (image) => `${image.complete} ${image.naturalWidth}`;
  const said = [];
  for (const each of attributes) {
    const image = document.createElement("img");
    for (const name in each) image.setAttribute(name, each[name]);
    image.src = src;
    document.body.append(image);
    const first = look(image);
    await new Promise((resolve) => { image.onload = resolve; });
    said.push(`${first} then ${look(image)}`);
  }
  source.postMessage(said.join("; "), "*");
};
</script></body>"""


class _PageServer(QuietServer):
    """Serves `_PAGE` at any path, with the port that it is told of."""

    other_port = 0


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Answers for a `_PageServer`."""

    def do_GET(self) -> None:
        assert isinstance(self.server, _PageServer)
        body = _PAGE.replace("OTHER", str(self.server.other_port)).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        """Print nothing."""


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in a Session's Page, or skip if no Page program lies beside the native library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    server, other = (_PageServer(("127.0.0.1", 0), _PageHandler) for _ in range(2))
    server.other_port = other.server_port
    for each in (server, other):
        threading.Thread(target=each.serve_forever, daemon=True).start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/"
        with (
            mitto.Session(machine=_MACHINE, _allow_popups=True) as session,
            session._open_page(url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    finally:
        for each in (server, other):
            each.shutdown()
            each.server_close()
    assert isinstance(result, str)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_images_of_data_urls_are_there_as_in_chrome(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
