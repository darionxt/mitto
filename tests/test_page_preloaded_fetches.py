"""Tests of when a Page's fetch() that takes what a `<link rel=preload as=fetch>` preloaded resolves, through
Session._open_page(), which stays private until M10.

Blink starts a link's preload as fetch with request context SUBRESOURCE (PreloadHelper), and its ResourceLoader asks the
network service not to sniff the response's type only for request context FETCH, a fetch()'s own. So Chrome's network
service holds back the head of a preload's response that it sniffs, such as one of text/plain, until net::SniffMimeType()
has decided from the start of the body, its first 1,024 bytes have come, or it has ended, and a fetch() that takes the
preload waits with it. A fetch() of its own is not sniffed, nor is a response of application/json.

A local server stands for the page's origin, records each request, and holds the second half of the body until the test
lets it go. tests/data/preloaded_fetches_cases.json keeps what headless Chrome for Testing 157.0.8103.79 gave for each
case, each in a profile of its own, through the same server and scripts: the fetch()'s status if it had resolved while
the body was held, its status once the body came, and how many requests reached the server.
"""

import json
import threading
from collections.abc import Callable, Iterator
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route

# A text of 55 bytes, whose type the sniffer can decide only once it is whole.
_BODY = b"a text that the sniffer can tell only once it is whole."
_PATH = "/f"

# What the page runs a case with: preload() adds a link that preloads a URL as fetch, in mode cors with credentials of
# the same origin, as fetch() asks by default, and start() fetches the URL, keeping the response's status in resolved
# once the fetch() has resolved, and a promise of it in done.
_PAGE = """<!doctype html><link rel=icon href='data:,'><script>
window.resolved = null;
window.preload = (url) => {
  const link = document.createElement('link');
  link.rel = 'preload';
  link.as = 'fetch';
  link.crossOrigin = 'anonymous';
  link.href = url;
  document.head.append(link);
};
window.start = (url) => {
  window.done = fetch(url).then((response) => window.resolved = response.status);
};
</script>"""


@dataclass(frozen=True)
class Case:
    """A fetch() of a response of `content_type` whose second half the server holds, after a link has preloaded it as
    fetch if `preloaded`."""

    id: str
    preloaded: bool
    content_type: str


CASES = [
    Case("preload-text-plain", preloaded=True, content_type="text/plain"),
    Case("fetch-text-plain", preloaded=False, content_type="text/plain"),
    Case("preload-application-json", preloaded=True, content_type="application/json"),
]


def run_case(
    case: Case, server: RecordingServer, evaluate: Callable[[str], Any], open_page: Callable[[str], None]
) -> dict[str, Any]:
    """Run `case` against `server` in a page that `open_page` opens and `evaluate` runs scripts in, and return what
    came of it.

    The page preloads the URL if the case asks, and once the server has written the first half of that body, fetches
    the URL; otherwise it fetches it at once. While the server holds the rest of the body, the test waits until the
    fetch() has resolved, or for two seconds, then lets the body go. It returns the fetch()'s status while the body was
    held, None if it had not resolved, its status once it has, and how many requests reached the server.
    """
    hold = threading.Event()
    half_written = threading.Event()
    server.routes[_PATH] = Route(
        _BODY,
        headers=[("Content-Type", case.content_type), ("Connection", "close")],
        body_hold=hold,
        half_written=half_written,
    )
    open_page(server.page("/", _PAGE))
    result: dict[str, Any] = {}
    try:
        if case.preloaded:
            evaluate(f"preload('{_PATH}')")
            assert half_written.wait(TIMEOUT_SECONDS)
        evaluate(f"start('{_PATH}')")
        assert half_written.wait(TIMEOUT_SECONDS)
        evaluate("Promise.race([done, new Promise((resolve) => setTimeout(resolve, 2000))]).then(() => {})")
        result["status_while_held"] = evaluate("resolved")
    finally:
        hold.set()
    result["status"] = evaluate("done")
    result["requests"] = sum(requested == _PATH for requested, _ in server.requests)
    return result


_RECORDED = Path(__file__).parent / "data" / "preloaded_fetches_cases.json"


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


# The two seconds that the page waits while the body is held are the wall clock's, which other tests beside it would
# hold up.
@pytest.mark.alone
@pytest.mark.parametrize("case", [pytest.param(case, id=case.id) for case in CASES])
def test_a_fetch_that_takes_a_preload_resolves_when_chrome_lets_it(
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
