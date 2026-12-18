"""Tests of what reaches a Session's HTTP cache of a Page's request that the page lets go once its response has started,
through Session._open_page(), which stays private until M10.

Chrome's network service reads a response's body into the pipe to the renderer from the moment the response starts, so
when Blink lets the request go, URLLoader has read what had come of the body: a small body that had all come is in the
HTTP cache whole, and a later request of the URL takes it from there, while one that is still coming is cut off, and a
later request asks the server again. The Session's request, whose job reads what has come as the Page cancels it,
does the same (PageHost::OnCancel()).

Each case runs with an HTTP cache in memory, and a case whose body is held runs with one in a directory too. A Session's
cache in a directory is blockfile, as Chrome's is on Windows, and blockfile's writes never end at once. So whether a
body that has all come reaches that cache whole depends on whether its write has ended by the time the page lets the
request go, as it does in Chrome on Windows, and a case whose body has all come leaves that cache out. Chrome for
Testing recorded the cases on macOS, whose cache backend can end such a write at once, as the one in memory does.

The request that the page lets go has an entry of its own. fetch()'s abort, and XMLHttpRequest's abort and timeout, go
through Blink's ThreadableLoader::Cancel(), which makes the type of the request's response an error, so its entry shows
no status and no content type, and its resource cancels the loader only from a later task. So the entry waits for the
Session's end (PageRequests::FailAndCancel()): that of a body that had all come as the Page's cancel reached the
Session, whether the Session had read it to its end by then or does so as it hears of the cancel, gives the entry the
sizes of the whole body, and that of a body still coming gives it none. An XMLHttpRequest whose timeout runs out as its
response starts, while its body is still coming, ends as one that abort() ends.

A local server stands for the page's origin and records each request, and in some cases holds the second half of the
body until the test lets it go. Such a response says Connection: close, so that //net closes the connection of the
request that the page let go, which the server sees. tests/data/cancelled_requests_cases.json keeps what headless
Chrome for Testing 157.0.8103.79 gave for each case, each in a profile of its own, through the same server and scripts:
the status the page saw, how many of the requests the client cut off, the text of a later fetch() of the URL, the
resource entries of the request that the page let go and of the later fetch(), and how many requests reached the
server.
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

_PATH = "/r.json"
# A small body, of which a held response writes half first.
_BODY = b'"the body of a small response"'
# A type that Chrome's network service does not sniff, as it would text/plain, whose response URLLoader holds back
# until enough of the body has come to sniff it, so that an XMLHttpRequest reaches HEADERS_RECEIVED with the first half.
_TYPE = "application/json"
# Fresh for a minute, so that the HTTP cache may answer a later request with it.
_FRESH = ("Cache-Control", "max-age=60")

# What the page lets go: fetch() with an AbortController, aborted once its response has come, an XMLHttpRequest,
# aborted at readyState HEADERS_RECEIVED, and one whose timeout, set to 1 ms there, has run out, as it counts from the
# request's start. Each gives a promise of the status of the response, or 'load' if the XMLHttpRequest ended before
# its timeout.
_PAGE = """<!doctype html><link rel=icon href='data:,'><script>
window.fetchHead = (url) => {
  const controller = new AbortController();
  return fetch(url, {signal: controller.signal}).then((response) => {
    controller.abort();
    return response.status;
  });
};
window.xhrHead = (url) => new Promise((resolve) => {
  const request = new XMLHttpRequest();
  request.open('GET', url);
  request.onreadystatechange = () => {
    if (request.readyState === XMLHttpRequest.HEADERS_RECEIVED) {
      const status = request.status;
      request.abort();
      resolve(status);
    }
  };
  request.send();
});
window.timeoutHead = (url) => new Promise((resolve) => {
  const request = new XMLHttpRequest();
  request.open('GET', url);
  let status;
  request.onreadystatechange = () => {
    if (request.readyState === XMLHttpRequest.HEADERS_RECEIVED) {
      status = request.status;
      request.timeout = 1;
    }
  };
  request.ontimeout = () => resolve(status);
  request.onload = () => resolve('load');
  request.send();
});
</script>"""

# The resource entries of the URL, in the order of their start: that of the request that the page let go, and that of
# the later fetch(), which says whether the HTTP cache answered it. Each as its initiatorType, transferSize,
# encodedBodySize, decodedBodySize, responseStatus, contentType and deliveryType.
_ENTRIES = f"""new Promise((resolve) => setTimeout(resolve, 300)).then(() => performance.getEntriesByType('resource')
  .filter((e) => e.name.startsWith('http') && new URL(e.name).pathname === '{_PATH}')
  .map((e) => [e.initiatorType, e.transferSize, e.encodedBodySize, e.decodedBodySize, e.responseStatus, e.contentType,
               e.deliveryType]))"""


@dataclass(frozen=True)
class Case:
    """What lets the request go, and whether all of the body has come by then or its second half is held."""

    cancel: Literal["fetch", "xhr", "timeout"]
    timing: Literal["whole", "held"]

    @property
    def id(self) -> str:
        return f"{self.cancel}-{self.timing}"


# A timeout that runs out as the response starts races the end of a body that has all come, in Chrome too, whose
# XMLHttpRequest loaded first in each run, so only the case whose body is held is certain.
CASES = [
    Case(cancel, timing)
    for cancel in ("fetch", "xhr", "timeout")
    for timing in ("whole", "held")
    if (cancel, timing) != ("timeout", "whole")
]

# The HTTP caches that each case runs with. A body that has all come reaches a cache in a directory, which is blockfile,
# only when its write ends before the page lets the request go, as in Chrome on Windows, so such a case leaves it out.
_CACHES = {"whole": ("memory",), "held": ("memory", "directory")}
_RUNS = [(cache, case) for case in CASES for cache in _CACHES[case.timing]]


def run_case(
    case: Case, server: RecordingServer, evaluate: Callable[[str], Any], open_page: Callable[[str], None]
) -> dict[str, Any]:
    """Run `case` against `server` in a page that `open_page` opens and `evaluate` runs scripts in, and return what
    came of it.

    The page lets the request go once its response has come. When the server holds the rest of the body, the test
    waits for the client to close the connection, or for TIMEOUT_SECONDS, and lets the body go. Then the page fetches
    the URL again, and gives the entries of both requests.
    """
    hold = threading.Event()
    held = case.timing == "held"
    server.routes[_PATH] = Route(
        _BODY,
        200,
        headers=[("Content-Type", _TYPE), _FRESH, *([("Connection", "close")] if held else [])],
        body_hold=hold if held else None,
    )
    open_page(server.page("/", _PAGE))
    result: dict[str, Any] = {}
    try:
        result["status"] = evaluate(f"{case.cancel}Head('{_PATH}')")
        if held:
            with server.requested:
                server.requested.wait_for(lambda: _PATH in server.cut_off, TIMEOUT_SECONDS)
            result["cut_off"] = server.cut_off.count(_PATH)
    finally:
        hold.set()
    result["text"] = evaluate(f"fetch('{_PATH}').then((response) => response.text())")
    result["entries"] = evaluate(_ENTRIES)
    result["requests"] = sum(requested == _PATH for requested, _ in server.requests)
    return result


_RECORDED = Path(__file__).parent / "data" / "cancelled_requests_cases.json"


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


@pytest.fixture
def session(native_library: Any, request: pytest.FixtureRequest, tmp_path: Path) -> Iterator[mitto.Session]:
    """Return a Session with an HTTP cache in memory or, as Chrome's is, in a directory, as the test's parameter says,
    or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session(cache="memory" if request.param == "memory" else tmp_path / "cache") as session:
        yield session


@pytest.mark.parametrize(
    ("session", "case"), _RUNS, ids=[f"{cache}-{case.id}" for cache, case in _RUNS], indirect=["session"]
)
def test_a_request_that_the_page_lets_go_leaves_its_entry_and_the_cache_as_chrome_does(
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
