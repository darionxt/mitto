"""What a <use> of an element in another file asks servers for and shows, against Chrome 157.

tests/data/svg_sprite_cases.json holds the SVG files of two servers, a page for each case, and what Chrome asked the
servers for as it showed the page: the file, the images of the file's own style rules that match in the copy, and the
images in it, but neither an import, a font or a script of the file nor an image outside of the element. :target matches
the element that the <use> names, and the media queries of the file ask a page of no size.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "SVG", says what such a <use> shows.
"""

import json
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, png, without_favicon

_RECORDING = json.loads(
    (Path(__file__).resolve().parent / "data" / "svg_sprite_cases.json").read_text(encoding="utf-8")
)
_FILES: dict[str, str] = _RECORDING["files"]
_CASES: dict[str, Any] = _RECORDING["cases"]
_SVG = "image/svg+xml"

# Once the page has an entry for as many loads as Chrome's had, and nothing more came for a while: what the page heard,
# its entries, the left, right and bottom edges of its <use> elements, in the svg and on the page, and what three points
# hit. The top edge hangs on the page's default font.
_ASK = """async (count) => {
  const entries = () => performance.getEntriesByType("resource").filter((entry) => !entry.name.endsWith("/favicon.ico"));
  while (entries().length < count) await new Promise((resolve) => setTimeout(resolve, 20));
  await new Promise((resolve) => setTimeout(resolve, 300));
  const edges = (id) => {
    const element = document.getElementById(id);
    if (!element) return null;
    return [element.getBBox(), element.getBoundingClientRect()].flatMap((box) => [box.x, box.x + box.width, box.y + box.height]);
  };
  const at = (x, y) => {
    const element = document.elementFromPoint(x, y);
    return element && `${element.localName}#${element.id}`;
  };
  return {
    happened: happened.sort(),
    timings: entries().map((entry) => [entry.name, entry.initiatorType]),
    u: edges("u"),
    v: edges("v"),
    at: [at(5, 5), at(25, 45), at(300, 300)],
  };
}"""


@contextmanager
def _open_page(url: str) -> Generator[Page]:
    # A Page of a display of a scale of 1, or a skip without a Page program.
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with (
        mitto.Session(machine=machine) as session,
        session._open_page(url, timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        yield page


@pytest.fixture
def servers() -> Generator[dict[str, RecordingServer]]:
    """Return the two servers, "A" with the pages too, each of which has all files."""
    with RecordingServer() as first, RecordingServer() as second:
        servers = {"A": first, "B": second}
        for server in servers.values():
            for path, text in _FILES.items():
                server.route(path, _with_origins(text, servers).encode(), _SVG)
            for name in ("bg", "deep", "in-icon", "mask", "outside", "whole"):
                folder = "/assets/deep" if name == "deep" else "/assets/img"
                server.image(f"{folder}/{name}.png", png(20, 10))
            server.image("/cross.png", png(20, 10))
        yield servers


def _with_origins(text: str, servers: dict[str, RecordingServer]) -> str:
    for name, server in servers.items():
        text = text.replace(f"{{{name}}}", server.origin)
    return text


def _requests(servers: dict[str, RecordingServer]) -> list[list[str | None]]:
    """Return each request but the page's and the favicon's, as the recording has them: which server got it, its path,
    and the lines that say what asks for it."""
    requests: list[list[str | None]] = []
    for name, server in servers.items():
        with server.requested:
            for path, lines in server.requests:
                if path.startswith("/case/") or path not in without_favicon([path]):
                    continue
                values = {line.lower(): value for line, value in lines}
                wanted = ("sec-fetch-dest", "sec-fetch-mode", "sec-fetch-site", "referer", "origin")
                requests.append([name, path, *(values.get(line) for line in wanted)])
    return requests


@pytest.mark.parametrize("name", list(_CASES))
def test_a_use_of_another_file_asks_for_and_shows_what_chrome_does(
    servers: dict[str, RecordingServer], name: str
) -> None:
    markup, chrome = _CASES[name]["markup"], json.loads(_with_origins(json.dumps(_CASES[name]["answer"]), servers))
    url = servers["A"].page(f"/case/{name}", _with_origins(markup, servers))

    with _open_page(url) as page:
        answer = page.evaluate(f"({_ASK})({len(chrome['timings'])})", timeout=TIMEOUT_SECONDS)

    # They come on several connections, in any order.
    assert sorted(_requests(servers), key=json.dumps) == sorted(chrome.pop("requests"), key=json.dumps)
    answer["timings"].sort()
    chrome["timings"].sort()
    assert answer == chrome


def test_a_file_that_shows_itself_ends(servers: dict[str, RecordingServer]) -> None:
    circle = (
        '<svg xmlns="http://www.w3.org/2000/svg" width="50" height="50"><use href="circle.svg"/>'
        '<g id="a"><rect width="9" height="9"/><use href="#a" x="20"/><use href="circle.svg#a" x="30"/></g></svg>'
    )
    server = servers["A"]
    server.route("/circle.svg", circle.encode(), _SVG)
    url = server.page(
        "/", '<svg width="400" height="400"><use id="u" href="circle.svg#a"/><use id="v" href="circle.svg"/></svg>'
    )

    with _open_page(url) as page:
        ask = "[document.getElementById('u').getBBox().width, document.getElementById('v').getBBox().width]"
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 500))", timeout=TIMEOUT_SECONDS)
        before = server.paths().count("/circle.svg")
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 300))", timeout=TIMEOUT_SECONDS)
        widths = page.evaluate(ask, timeout=TIMEOUT_SECONDS)

    # Each shows the file's elements once, and none asks for the file again and again.
    assert widths == [9, 9]
    assert server.paths().count("/circle.svg") == before
