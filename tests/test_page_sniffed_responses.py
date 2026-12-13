"""Tests of when a Page's response of a type that Chrome's network service sniffs reaches the page, through
Session._open_page(), which stays private until M10.

Blink's URLLoader asks the network service to sniff the response's type for every request but a fetch()'s, and the
browser's WorkerScriptFetcher asks it for no dedicated worker's script. URLLoader holds back the head of a response that
it sniffs, such as one of text/plain, until net::SniffMimeType() has decided from the start of the body, its first
1,024 bytes have come, or it has ended. The Session does the same (PageHost's ShouldSniffContent()).

A local server stands for the page's origin and records each request, and in some cases holds the second half of the
body until the test lets it go. tests/data/sniffed_responses_cases.json keeps what headless Chrome for Testing
157.0.8103.79 gave for each case, each in a profile of its own, through the same server and scripts: how each load
ended, also while the body was held, with the interface of the event that ended it and whether it was cancelable, an
image's naturalWidth while the body was held, how many requests reached the server, and how many of those the client
cut off while the body was held. An image of image/png, which is not sniffed, a dedicated worker's own script, which is
not either, and a module worker's import of a JavaScript type show what comes of a load whose head reaches the page at
once: Blink fails a worker's script or module of 404 then, and an image as soon as enough of its body has come to show
that no decoder takes it, and lets its request go, so that the rest of the body never comes.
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

# A PNG of one pixel, whose magic number the sniffer may decide from, and a text that it can decide from only at its end.
_PNG = bytes.fromhex(
    "89504e470d0a1a0a0000000d49484452000000010000000108060000001f15c4890000000b49444154789c636000020000050001"
    "7a5eab3f0000000049454e44ae426082"
)
_TEXT = b"a text that is no image, of no more than a few bytes"
# An ISO BMFF File Type Box of a 64-bit size whose major brand is AVIF's and whose compatible brands run past the first
# half of the body, which crabbyavif reads while the box has come only in part, then a box of nothing: no image.
_AVIF_LARGE_FTYP = (
    (1).to_bytes(4, "big")
    + b"ftyp"
    + (16 + 8 + 4 * 40).to_bytes(8, "big")
    + b"avif"
    + bytes(4)
    + b"mif1" * 40
    + (100).to_bytes(4, "big")
    + b"free"
    + bytes(92)
)


def _box(kind: bytes, content: bytes) -> bytes:
    """An ISO BMFF box of `kind` that holds `content`."""
    return (8 + len(content)).to_bytes(4, "big") + kind + content


# An AVIF's File Type Box longer than the 144 bytes that its signature reads, whose brands end in half of one, which
# crabbyavif's parse of the whole file fails, then a MetaBox whose primary item's ispe gives a size of 4 by 3.
_AVIF_PARTIAL_BRAND = _box(b"ftyp", b"avif" + bytes(4) + b"mif1" * 40 + b"av") + _box(
    b"meta",
    bytes(4)
    + _box(b"pitm", bytes(4) + (1).to_bytes(2, "big"))
    + _box(
        b"iprp",
        _box(b"ipco", _box(b"ispe", bytes(4) + (4).to_bytes(4, "big") + (3).to_bytes(4, "big")))
        + _box(b"ipma", bytes(4) + (1).to_bytes(4, "big") + (1).to_bytes(2, "big") + bytes([1, 0x81])),
    ),
)
# A multipart/x-mixed-replace stream of two parts of a PNG, as its boundary "b" splits it.
_MULTIPART = (
    b"--b\r\nContent-Type: image/png\r\n\r\n"
    + _PNG
    + b"\r\n--b\r\nContent-Type: image/png\r\n\r\n"
    + _PNG
    + b"\r\n--b--\r\n"
)
# A worker's script, which says that it ran.
_WORKER = b"postMessage('ran');"
# A module worker's own script, which imports the one that the case loads, at the path that _PAGE makes it of.
_MODULE_WORKER_PATH = "/mw.js"

# What the page runs a case with: add() makes an image, a dedicated worker or a module worker that imports a URL, and
# keeps a promise of how its load ended, `load` or `error` for an image, `message` once a worker's script ran, or
# `error`, in ends[] and loads[], and the interface of the event that ended it and whether it was cancelable in events[].
_PAGE = """<!doctype html><link rel=icon href='data:,'><script>
window.ends = [];
window.events = [];
window.loads = [];
window.images = [];
window.add = (kind, url) => {
  const index = ends.push(null) - 1;
  events.push(null);
  const end = (event) => {
    events[index] = [event.constructor.name, event.cancelable];
    return ends[index] = event.type;
  };
  if (kind !== 'image') {
    const worker = kind === 'worker' ? new Worker(url) : new Worker('/mw.js', {type: 'module'});
    loads.push(new Promise((resolve) => {
      worker.onmessage = worker.onerror = (event) => resolve(end(event));
    }));
  } else {
    const image = new Image();
    images[index] = image;
    loads.push(new Promise((resolve) => {
      image.onload = image.onerror = (event) => resolve(end(event));
    }));
    image.src = url;
  }
};
</script>"""


@dataclass(frozen=True)
class Load:
    """What the server answers at `path`, and what the page makes of it."""

    name: str
    path: str
    kind: Literal["image", "worker", "module-worker"]
    body: bytes
    status: int = 200
    content_type: str = "text/plain"


LOADS = [
    Load("image-png", "/i.png", "image", _PNG),
    Load("image-text", "/t.png", "image", _TEXT),
    Load("image-text-typed", "/t.png", "image", _TEXT, content_type="image/png"),
    Load("image-avif-large-ftyp", "/a.avif", "image", _AVIF_LARGE_FTYP, content_type="image/avif"),
    Load("image-avif-partial-brand", "/a.avif", "image", _AVIF_PARTIAL_BRAND, content_type="image/avif"),
    # A stream without a boundary, which Blink does not split, so that its start fails it as any image's would.
    Load("image-multipart-no-boundary", "/m.png", "image", _MULTIPART, content_type="multipart/x-mixed-replace"),
    Load("worker", "/w.js", "worker", _WORKER),
    # One of 404, which fails the worker as soon as its response comes, as the browser does not hold it back, where a
    # module of text/plain that a module worker's graph imports is held, as the worker's own loader asks for it.
    Load("worker-404", "/w.js", "worker", _WORKER, 404),
    Load("module-worker-import-404", "/w.js", "module-worker", _WORKER, 404),
    Load("module-worker-import-404-typed", "/w.js", "module-worker", _WORKER, 404, content_type="text/javascript"),
]


# The stream with its boundary, which Blink's MultipartImageResourceParser splits, handing the decoders only the parts,
# so that the start of the body, which no decoder takes, fails nothing.
MULTIPART_IMAGE = Load(
    "image-multipart", "/m.png", "image", _MULTIPART, content_type="multipart/x-mixed-replace; boundary=b"
)


@dataclass(frozen=True)
class Case:
    """A load whose body comes whole with its head, or `held`: its second half comes only once the test lets it go."""

    load: Load
    timing: Literal["whole", "held"]

    @property
    def id(self) -> str:
        return f"{self.load.name}-{self.timing}"


CASES = [Case(load, timing) for load in LOADS for timing in ("whole", "held")]


def run_case(
    case: Case, server: RecordingServer, evaluate: Callable[[str], Any], open_page: Callable[[str], None]
) -> dict[str, Any]:
    """Run `case` against `server` in a page that `open_page` opens and `evaluate` runs scripts in, and return what
    came of it.

    The page makes the image or worker. While the server holds the rest of the body, the test waits until the load has
    ended, or for two seconds, then, for a load that has ended, until the server sees the client close the connection,
    and lets the body go. It returns how the load ended, also while the body was held, with the interface of the event
    that ended it and whether it was cancelable, an image's naturalWidth while it was held, which is 1 once the first
    half has reached Blink, how many requests reached the server, and how many of those the client cut off while the
    body was held.
    """
    hold = threading.Event()
    half_written = threading.Event()
    held = case.timing == "held"
    server.routes[case.load.path] = Route(
        case.load.body,
        case.load.status,
        # So that a client that lets the request go closes the connection, where it might read the rest to reuse it.
        headers=[("Content-Type", case.load.content_type), *([("Connection", "close")] if held else [])],
        body_hold=hold if held else None,
        half_written=half_written,
    )
    if case.load.kind == "module-worker":
        server.routes[_MODULE_WORKER_PATH] = Route(
            f"import '{case.load.path}';".encode(), 200, headers=[("Content-Type", "text/javascript")]
        )
    open_page(server.page("/", _PAGE))
    result: dict[str, Any] = {}
    try:
        evaluate(f"add('{case.load.kind}', '{case.load.path}')")
        if held:
            assert half_written.wait(TIMEOUT_SECONDS)
            evaluate("Promise.race([loads[0], new Promise((resolve) => setTimeout(resolve, 2000))]).then(() => {})")
            result["ends_while_held"] = evaluate("ends.slice()")
            if case.load.kind == "image":
                result["width_while_held"] = evaluate("images[0].naturalWidth")
            ended = sum(end is not None for end in result["ends_while_held"])
            with server.requested:
                server.requested.wait_for(lambda: server.cut_off.count(case.load.path) >= ended, TIMEOUT_SECONDS)
    finally:
        hold.set()
    evaluate("Promise.all(loads).then(() => {})")
    result["ends"] = evaluate("ends.slice()")
    result["events"] = evaluate("events.slice()")
    result["entries"] = evaluate(_ENTRIES % json.dumps(case.load.path))
    result["requests"] = sum(requested == case.load.path for requested, _ in server.requests)
    if held:
        result["cut_off"] = server.cut_off.count(case.load.path)
    return result


# The entries of the load's path in the page's Performance Timeline, a little after the loads have ended, as a worker
# posts those of what it fetches through its creator's settings to its creator.
_ENTRIES = """new Promise((resolve) => setTimeout(resolve, 300)).then(() =>
  performance.getEntriesByType('resource').filter((e) => new URL(e.name).pathname === %s).map((e) =>
    [e.initiatorType, e.transferSize, e.encodedBodySize, e.decodedBodySize, e.responseStatus]))"""

_RECORDED = Path(__file__).parent / "data" / "sniffed_responses_cases.json"


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


def _run_in_page(session: mitto.Session, server: RecordingServer, case: Case) -> dict[str, Any]:
    """Run `case` against `server` in a Page of `session`, and return what came of it, as run_case() gives it."""
    pages: list[Any] = []

    def open_page(url: str) -> None:
        pages.append(session._open_page(url, timeout=TIMEOUT_SECONDS))  # pyright: ignore[reportPrivateUsage]

    def evaluate(script: str) -> Any:
        return pages[0].evaluate(script, timeout=TIMEOUT_SECONDS)

    try:
        return run_case(case, server, evaluate, open_page)
    finally:
        for page in pages:
            page.close()


@pytest.mark.parametrize("case", [pytest.param(case, id=case.id) for case in CASES])
def test_a_sniffed_response_reaches_the_page_when_chrome_lets_it(
    session: mitto.Session, server: RecordingServer, case: Case
) -> None:
    result = _run_in_page(session, server, case)

    assert result == json.loads(_RECORDED.read_text(encoding="utf-8"))["cases"][case.id]


def test_a_multipart_image_is_not_failed_while_its_stream_still_comes(
    session: mitto.Session, server: RecordingServer
) -> None:
    # As Chrome for Testing 157.0.8103.79 gave on the same page: the image has not ended while the rest of the stream is
    # held, and its request goes on. Chrome then loads it with the last part, where a Page, which does not split the
    # stream, breaks it once it has all come (docs/runtime.md, Images).
    result = _run_in_page(session, server, Case(MULTIPART_IMAGE, "held"))

    assert (result["ends_while_held"], result["width_while_held"], result["cut_off"], result["requests"]) == (
        [None],
        0,
        0,
        1,
    )
