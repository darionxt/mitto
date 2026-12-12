"""Tests of a Page's script, style sheet and font preload loads that a status of 400 or more fails, through
Session._open_page(), which stays private until M10.

Blink's ResourceLoader::DidReceiveResponse() fails such a load as its response reaches it, and cancels its request
before the body, so the entry counts none of the body and a later request of the URL asks the server again. A font's
response, which BackgroundFontProcessor holds until all of the body has come, reaches it only then, and so does a
script's whose head BackgroundResourceScriptStreamer holds, one of an http: or https: URL in UTF-8 or windows-1252, and
of a JavaScript MIME type for a module, or for a preload of a .mjs URL whose load waited for the scheduler, which Blink
streams as one, while V8 streams the body; a later request takes such a load meanwhile. A script in another encoding,
which its response or its byte order mark names, reaches it once its first 4 bytes have come.

A local server stands for the page's origin and records each request, and in some cases holds the second half of each
body until the test lets it go. Such a response says Connection: close, so that //net closes the connection of a request
cancelled while the body is held, which the server sees, where it would otherwise drain the rest of the body to keep the
connection (HttpNetworkTransaction's destructor). tests/data/error_status_loads_cases.json keeps what headless Chrome
for Testing 157.0.8103.79 gave for each case, each in a profile of its own, through the same server and scripts: the end
of each element's load, the requests that reached the server and those that the client cut off, and the resource
entries.
"""

import json
import threading
from collections.abc import Callable, Iterator
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Literal

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route

# The text of a body, of which a held response writes half first, enough for the streamer to tell the encoding.
_TEXT = "console.log('script 1');"
# Fresh for a minute, so that the HTTP cache may answer a later request with it.
_FRESH = ("Cache-Control", "max-age=60")

# What the page runs a case with: add() appends an element and gives a promise of the type of the event that ends its
# load, which ends[] keeps in the order the elements came, and loads[] keeps each promise.
_PAGE = """<!doctype html><link rel=icon href='data:,'><script>
window.ends = [];
window.loads = [];
window.add = (element) => {
  const index = ends.push(null) - 1;
  const load = new Promise((resolve) => {
    element.onload = element.onerror = (event) => resolve(ends[index] = event.type);
  });
  loads.push(load);
  (element.localName === 'script' ? document.body : document.head).append(element);
  return load;
};
</script>"""

# The page's resource entries, 300 ms after the last element's load has ended: of each, its path, initiatorType,
# transferSize, encodedBodySize, decodedBodySize, responseStatus and deliveryType.
_ENTRIES = """Promise.all(loads).then(() => new Promise((resolve) => setTimeout(resolve, 300))).then(() =>
  performance.getEntriesByType('resource').filter((e) => e.name.startsWith('http')).map((e) =>
    [new URL(e.name).pathname, e.initiatorType, e.transferSize, e.encodedBodySize, e.decodedBodySize,
     e.responseStatus, e.deliveryType]))"""


@dataclass(frozen=True)
class Load:
    """One kind of load: what the server answers at `path`, and the script that adds an element of it to the page."""

    name: str
    path: str
    content_type: str
    # The element, as an expression of `url`.
    element: str
    # How the body is encoded, after a byte order mark if any.
    codec: str = "utf-8"
    bom: bytes = b""
    # Whether its URL is of another origin than the page's, localhost, whose response of mode no-cors Opaque Response
    # Blocking sniffs too.
    cross_origin: bool = False

    @property
    def body(self) -> bytes:
        return self.bom + _TEXT.encode(self.codec)


LOADS = [
    # A classic script in UTF-8, which the streamer holds.
    Load("script", "/s.js", "text/javascript", "Object.assign(document.createElement('script'), {src: url})"),
    # One in Shift_JIS, which V8 does not stream, so its head goes to Blink once the first 4 bytes have come.
    Load(
        "script-shift-jis",
        "/s.js",
        "text/javascript; charset=shift_jis",
        "Object.assign(document.createElement('script'), {src: url})",
    ),
    # One whose byte order mark names UTF-16LE, which V8 does not stream either.
    Load(
        "script-utf-16le-bom",
        "/s.js",
        "text/javascript",
        "Object.assign(document.createElement('script'), {src: url})",
        codec="utf-16-le",
        bom=b"\xff\xfe",
    ),
    # A module script of a JavaScript MIME type, which the streamer holds, and one of HTML, which it does not.
    Load(
        "module",
        "/m.js",
        "text/javascript",
        "Object.assign(document.createElement('script'), {type: 'module', src: url})",
    ),
    Load(
        "module-html",
        "/m.js",
        "text/html",
        "Object.assign(document.createElement('script'), {type: 'module', src: url})",
    ),
    # A script preload of HTML, of a .mjs URL and of another. The streamer would take the first as a module, which it
    # does not hold, if the scheduler had queued its load, as Blink marks a preload only once its load has started;
    # here neither waits, so it holds both as classic scripts.
    Load(
        "preload-mjs-html",
        "/p.mjs",
        "text/html",
        "Object.assign(document.createElement('link'), {rel: 'preload', as: 'script', href: url})",
    ),
    Load(
        "preload-js-html",
        "/p.js",
        "text/html",
        "Object.assign(document.createElement('link'), {rel: 'preload', as: 'script', href: url})",
    ),
    Load(
        "style", "/c.css", "text/css", "Object.assign(document.createElement('link'), {rel: 'stylesheet', href: url})"
    ),
    # A font's preload, whose head BackgroundFontProcessor holds until all of the body has come.
    Load(
        "font-preload",
        "/f.woff2",
        "font/woff2",
        "Object.assign(document.createElement('link'), "
        "{rel: 'preload', as: 'font', href: url, crossOrigin: 'anonymous'})",
    ),
    Load(
        "import",
        "/i.css",
        "text/css",
        "Object.assign(document.createElement('style'), {textContent: `@import url(${url});`})",
    ),
    # A style sheet, a module and an import of text/plain, whose head the network service holds back until it has
    # sniffed the type, here once the body has ended.
    Load(
        "style-plain",
        "/c.css",
        "text/plain",
        "Object.assign(document.createElement('link'), {rel: 'stylesheet', href: url})",
    ),
    Load(
        "module-plain",
        "/m.js",
        "text/plain",
        "Object.assign(document.createElement('script'), {type: 'module', src: url})",
    ),
    Load(
        "import-plain",
        "/i.css",
        "text/plain",
        "Object.assign(document.createElement('style'), {textContent: `@import url(${url});`})",
    ),
    # A style sheet of another origin, of no type and of text/plain, which ORB may allow before the type's sniffing ends.
    Load(
        "style-cross",
        "/c.css",
        "",
        "Object.assign(document.createElement('link'), {rel: 'stylesheet', href: url})",
        cross_origin=True,
    ),
    Load(
        "style-plain-cross",
        "/c.css",
        "text/plain",
        "Object.assign(document.createElement('link'), {rel: 'stylesheet', href: url})",
        cross_origin=True,
    ),
]


@dataclass(frozen=True)
class Case:
    """A load of `status`, whose body comes whole with its head, or `held`: its second half comes only once the test
    lets it go."""

    load: Load
    status: int
    timing: Literal["whole", "held"]

    @property
    def id(self) -> str:
        return f"{self.load.name}-{self.status}-{self.timing}"


CASES = [Case(load, status, timing) for load in LOADS for status in (404, 500) for timing in ("whole", "held")]


def _add(case: Case, index: int, origin: str = "") -> str:
    """The script that adds the case's `index`th element, of a URL at `origin`, whose URL has a fragment of its own for a
    module, which the module map would otherwise answer from the first."""
    url = origin + (f"{case.load.path}#{index}" if case.load.name.startswith("module") else case.load.path)
    return f"add((() => {{ const url = {json.dumps(url)}; return {case.load.element}; }})())"


def run_case(
    case: Case, server: RecordingServer, evaluate: Callable[[str], Any], open_page: Callable[[str], None]
) -> dict[str, Any]:
    """Run `case` against `server` in a page that `open_page` opens and `evaluate` runs scripts in, and return what
    came of it.

    The page adds an element of the load, and a second one once the first has ended. Or, while the server holds the rest
    of each body once it has written half: once the first has ended, or a second after its half, as a load whose head a
    background processor holds never ends while the body is held; then the second, and once it has ended, or a second
    later, it waits for the server to see the connection of each request whose element has ended closed. Then, once all
    have ended, a third. It returns the end of each element's load, those of the first two also as they were while the
    body was held, how many requests reached the server and how many of those the client cut off while the body was
    held, and the entries.
    """
    hold = threading.Event()
    half_written = threading.Event()
    held = case.timing == "held"
    route = Route(
        case.load.body,
        case.status,
        headers=[
            *([("Content-Type", case.load.content_type)] if case.load.content_type else []),
            _FRESH,
            *([("Connection", "close")] if held else []),
        ],
        body_hold=hold if held else None,
        half_written=half_written,
    )
    server.routes[case.load.path] = route
    # localhost is another origin than 127.0.0.1, and resolves to it.
    origin = server.origin.replace("127.0.0.1", "localhost") if case.load.cross_origin else ""
    open_page(server.page("/", _PAGE))
    result: dict[str, Any] = {}
    try:
        if not held:
            evaluate(f"{_add(case, 1, origin)}.then(() => {_add(case, 2, origin)})")
        else:
            evaluate(f"void {_add(case, 1, origin)}")
            assert half_written.wait(TIMEOUT_SECONDS)
            evaluate(_ended_or_a_second(0))
            evaluate(f"void {_add(case, 2, origin)}")
            evaluate(_ended_or_a_second(1))
            ended = sum(end is not None for end in evaluate("ends.slice()"))
            with server.requested:
                server.requested.wait_for(lambda: server.cut_off.count(case.load.path) >= ended, TIMEOUT_SECONDS)
            result["ends_while_held"] = evaluate("ends.slice()")
            result["requests_while_held"] = _requests(server, case.load.path)
    finally:
        hold.set()
    evaluate(f"Promise.all(loads).then(() => {_add(case, 3, origin)})")
    result["entries"] = evaluate(_ENTRIES)
    result["ends"] = evaluate("ends.slice()")
    result["requests"] = _requests(server, case.load.path)
    if held:
        result["cut_off"] = server.cut_off.count(case.load.path)
    return result


def _ended_or_a_second(index: int) -> str:
    """The script that waits until the `index`th element's load has ended, or for a second."""
    return f"Promise.race([loads[{index}], new Promise((resolve) => setTimeout(resolve, 1000))]).then(() => {{}})"


def _requests(server: RecordingServer, path: str) -> int:
    return sum(requested == path for requested, _ in server.requests)


_RECORDED = Path(__file__).parent / "data" / "error_status_loads_cases.json"


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session with an HTTP cache, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session(cache="memory") as session:
        yield session


@pytest.mark.parametrize("case", CASES, ids=[case.id for case in CASES])
def test_a_load_that_a_status_fails_ends_as_chrome_ends_it(
    session: mitto.Session, server: RecordingServer, case: Case
) -> None:
    pages: list[Any] = []

    def open_page(url: str) -> None:
        pages.append(session._open_page(url, timeout=TIMEOUT_SECONDS))  # pyright: ignore[reportPrivateUsage]

    def evaluate(script: str) -> Any:
        return pages[0].evaluate(script, timeout=TIMEOUT_SECONDS)

    try:
        result = run_case(case, server, evaluate, open_page)
    finally:
        for page in pages:
            page.close()

    assert result == json.loads(_RECORDED.read_text(encoding="utf-8"))["cases"][case.id]
