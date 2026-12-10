"""Tests of stale-while-revalidate in a Page, through Session._open_page(), which stays private until M10: a stale
response that the HTTP cache may answer a request with, as its stale-while-revalidate lets it, and the stale
revalidation that the Page sends then, as Blink's ResourceFetcher schedules it.

A local server stands for the page's origin and records each request. Its responses say `max-age=0,
stale-while-revalidate=60`, so they are stale at once, and a response with an ETag is revalidated with a 304. Each test
needs a native library with the Page program beside it. What they expect is what headless Chrome for Testing
157.0.8103.79 gave for the same pages, each in a profile of its own: the requests that reached the server, and the
resource entries, whose transfer size is Blink's 300 bytes for the header lines and the body that came.
"""

import threading
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import PNG, TIMEOUT_SECONDS, RecordingServer, Route, png

_STALE = [("Cache-Control", "max-age=0, stale-while-revalidate=60")]
_HEADER_BYTES = 300
_SCRIPT = b"console.log('script 1');"
_TEXT = b"fetch 1"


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


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _page(server: RecordingServer, markup: str) -> str:
    """Serve the page at / with `markup` after an icon link that asks for nothing."""
    return server.page("/", f"<!doctype html><link rel=icon href='data:,'>{markup}")


# The page's resource entries but its icon's, once `count` have come, and any that come in the next 300 ms: of each,
# its path, initiatorType, transferSize, encodedBodySize, responseStatus and deliveryType.
_ENTRIES = """(async (count) => {
  const entries = () => performance.getEntriesByType('resource').filter((e) => e.name.startsWith('http'));
  for (let i = 0; i < 200 && entries().length < count; ++i) await new Promise((r) => setTimeout(r, 25));
  await new Promise((r) => setTimeout(r, 300));
  return entries().map((e) => [new URL(e.name).pathname, e.initiatorType, e.transferSize, e.encodedBodySize,
                               e.responseStatus, e.deliveryType]);
})"""

# Adds a new element of `make` twice, the second 300 ms after the first, once the first's response has come, though
# its body is held back.
_ADD_TWICE = """((make) => new Promise((resolve) => {
  const add = () => document.body.append(make());
  add();
  setTimeout(() => { add(); resolve(); }, 300);
}))"""

# The length and first character of what a fetch() of /f.txt reads.
_READ = """new Promise((r) => setTimeout(r, 50)).then(() => fetch('/f.txt')).then((r) => r.text())
  .then((text) => [text.length, text.slice(0, 1)])"""

# The width of a new image of /i.png that the document holds, once it has loaded, or -1 if it fails.
_ADD_IMAGE = """new Promise((resolve) => setTimeout(() => {
  const image = new Image();
  image.onload = () => resolve(image.width);
  image.onerror = () => resolve(-1);
  image.src = '/i.png';
  document.body.append(image);
}, 50))"""


def _entries(page: Page, count: int) -> list[list[Any]]:
    return page.evaluate(f"{_ENTRIES}({count})", timeout=TIMEOUT_SECONDS)


def _wait_for_count(server: RecordingServer, path: str, count: int) -> bool:
    """Return whether `count` requests for `path` have come, waiting for them."""
    with server.requested:
        return server.requested.wait_for(
            lambda: sum(requested == path for requested, _ in server.requests) >= count, TIMEOUT_SECONDS
        )


def _if_none_match(server: RecordingServer, path: str) -> list[str | None]:
    """Return the If-None-Match of each request for `path`, in the order they came."""
    return [{name.lower(): value for name, value in lines}.get("if-none-match") for lines in server.headers_of(path)]


def test_an_image_that_the_document_uses_again_once_stale_is_revalidated(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The document's image answers a new image of its URL, as Blink's memory cache does, and is revalidated, which
    # takes it out of the memory cache: the next image takes the HTTP cache's stale response, the revalidation's.
    small, large = png(16, 16), png(256, 256)
    server.routes["/i.png"] = Route(large, headers=[("Content-Type", PNG), *_STALE], bodies=[small])
    url = _page(server, "<img src=/i.png>")

    with _open_page(session, url) as page:
        first = page.evaluate(_ADD_IMAGE, timeout=TIMEOUT_SECONDS)
        assert _wait_for_count(server, "/i.png", 2)
        assert len(_entries(page, 2)) == 2
        second = page.evaluate(_ADD_IMAGE, timeout=TIMEOUT_SECONDS)
        entries = _entries(page, 4)

    assert (first, second) == (16, 256)
    assert server.paths().count("/i.png") == 3
    assert entries == [
        ["/i.png", "img", _HEADER_BYTES + len(small), len(small), 200, ""],
        ["/i.png", "other", _HEADER_BYTES + len(large), len(large), 200, ""],
        ["/i.png", "img", 0, len(large), 200, "cache"],
        ["/i.png", "other", _HEADER_BYTES + len(large), len(large), 200, ""],
    ]


def test_a_revalidation_that_the_policy_now_blocks_is_an_entry_and_no_violation(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The second image takes the first's resource and asks for its revalidation, which the policy that a meta element
    # adds before it goes blocks, with no report: an entry of a blocked request.
    server.image("/i.png", png(16, 16), headers=_STALE)
    url = _page(
        server,
        "<script>window.violations = [];"
        " document.addEventListener('securitypolicyviolation', (e) => violations.push(e.blockedURI));</script>",
    )

    with _open_page(session, url) as page:
        widths = page.evaluate(
            """(async () => {
              const load = () => new Promise((resolve) => {
                const image = document.createElement('img');
                image.onload = () => resolve(image.width);
                image.onerror = () => resolve(-1);
                image.src = '/i.png';
                document.body.append(image);
              });
              const first = await load();
              await new Promise((r) => setTimeout(r, 50));
              const second = load();
              const meta = document.createElement('meta');
              meta.httpEquiv = 'Content-Security-Policy';
              meta.content = "img-src 'none'";
              document.head.append(meta);
              return [first, await second];
            })()""",
            timeout=TIMEOUT_SECONDS,
        )
        entries = _entries(page, 2)
        violations = page.evaluate("violations", timeout=TIMEOUT_SECONDS)

    assert widths == [16, 16]
    assert server.paths().count("/i.png") == 1
    assert entries == [
        ["/i.png", "img", _HEADER_BYTES + len(png(16, 16)), len(png(16, 16)), 200, ""],
        ["/i.png", "other", 0, 0, 0, ""],
    ]
    assert violations == []


def test_a_synchronous_request_that_takes_a_stale_response_sends_its_revalidation(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.routes["/f.txt"] = Route(_TEXT, headers=[("Content-Type", "text/plain"), *_STALE], etag='"f1"')
    url = _page(
        server,
        "<script>window.get = () => { const x = new XMLHttpRequest(); x.open('GET', '/f.txt', false); x.send();"
        " return x.responseText; };</script>",
    )

    with _open_page(session, url) as page:
        first = page.evaluate("get()", timeout=TIMEOUT_SECONDS)
        second = page.evaluate("new Promise((r) => setTimeout(() => r(get()), 50))", timeout=TIMEOUT_SECONDS)
        entries = _entries(page, 3)

    assert (first, second) == ("fetch 1", "fetch 1")
    assert _if_none_match(server, "/f.txt") == [None, '"f1"']
    assert entries == [
        ["/f.txt", "xmlhttprequest", _HEADER_BYTES + len(_TEXT), len(_TEXT), 200, ""],
        ["/f.txt", "xmlhttprequest", 0, len(_TEXT), 200, "cache"],
        ["/f.txt", "other", _HEADER_BYTES, len(_TEXT), 200, "cache"],
    ]


def test_a_fetchs_revalidation_goes_but_is_no_entry(session: mitto.Session, server: RecordingServer) -> None:
    # fetch() streams its response, and the revalidation's copy of it is never read, so it never ends: Chrome gives it
    # no entry.
    server.routes["/f.txt"] = Route(_TEXT, headers=[("Content-Type", "text/plain"), *_STALE], etag='"f1"')
    url = _page(server, "")
    read = "new Promise((r) => setTimeout(r, 50)).then(() => fetch('/f.txt')).then((r) => r.text())"

    with _open_page(session, url) as page:
        texts = [page.evaluate(read, timeout=TIMEOUT_SECONDS)]
        for count in (2, 3):
            texts.append(page.evaluate(read, timeout=TIMEOUT_SECONDS))
            assert _wait_for_count(server, "/f.txt", count)
        entries = _entries(page, 3)

    assert texts == ["fetch 1"] * 3
    assert _if_none_match(server, "/f.txt") == [None, '"f1"', '"f1"']
    assert entries == [
        ["/f.txt", "fetch", _HEADER_BYTES + len(_TEXT), len(_TEXT), 200, ""],
        ["/f.txt", "fetch", 0, len(_TEXT), 200, "cache"],
        ["/f.txt", "fetch", 0, len(_TEXT), 200, "cache"],
    ]


def test_a_fetchs_revalidation_that_fails_is_an_entry(session: mitto.Session, server: RecordingServer) -> None:
    # Blink never sees the revalidation's copy of fetch()'s request finish, but sees it fail, here before any answer,
    # and gives it an entry then.
    server.routes["/f.txt"] = Route(
        _TEXT, headers=[("Content-Type", "text/plain"), *_STALE], etag='"f1"', revalidation_fails="at once"
    )
    url = _page(server, "")

    with _open_page(session, url) as page:
        reads = [page.evaluate(_READ, timeout=TIMEOUT_SECONDS) for _ in range(2)]
        entries = _entries(page, 3)

    assert reads == [[len(_TEXT), "f"]] * 2
    assert _if_none_match(server, "/f.txt")[:2] == [None, '"f1"']
    assert entries == [
        ["/f.txt", "fetch", _HEADER_BYTES + len(_TEXT), len(_TEXT), 200, ""],
        ["/f.txt", "fetch", 0, len(_TEXT), 200, "cache"],
        ["/f.txt", "other", 0, 0, 0, ""],
    ]


def test_a_fetchs_revalidation_that_fails_mid_body_is_an_entry_of_what_came(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The revalidation's new response stops halfway through its body: the entry has the response, and the half that
    # came.
    half = 128 * 1024
    server.routes["/f.txt"] = Route(
        b"b" * (2 * half),
        headers=[("Content-Type", "text/plain"), *_STALE],
        bodies=[_TEXT],
        etag='"f1"',
        revalidation_fails="mid-body",
    )
    url = _page(server, "")

    with _open_page(session, url) as page:
        reads = [page.evaluate(_READ, timeout=TIMEOUT_SECONDS) for _ in range(2)]
        entries = _entries(page, 3)

    assert reads == [[len(_TEXT), "f"]] * 2
    assert entries == [
        ["/f.txt", "fetch", _HEADER_BYTES + len(_TEXT), len(_TEXT), 200, ""],
        ["/f.txt", "fetch", 0, len(_TEXT), 200, "cache"],
        ["/f.txt", "other", _HEADER_BYTES + half, half, 200, ""],
    ]


def test_a_fetchs_revalidation_brings_the_http_cache_all_of_a_new_body(
    session: mitto.Session, server: RecordingServer
) -> None:
    # No one reads the body of the revalidation's copy of fetch()'s request, but the HTTP cache still takes all of it,
    # 3 MiB here, more than Chrome's network service holds for a reader, and answers the next fetch() with it.
    new = b"b" * (3 * 1024 * 1024)
    route = Route(new, headers=[("Content-Type", "text/plain"), *_STALE], bodies=[b"a"])
    server.routes["/f.txt"] = route
    url = _page(server, "")

    with _open_page(session, url) as page:
        reads = [page.evaluate(_READ, timeout=TIMEOUT_SECONDS)]
        route.written = threading.Event()
        reads.append(page.evaluate(_READ, timeout=TIMEOUT_SECONDS))
        assert route.written.wait(TIMEOUT_SECONDS)
        reads.append(page.evaluate(_READ, timeout=TIMEOUT_SECONDS))
        entries = _entries(page, 3)

    assert reads == [[1, "a"], [1, "a"], [len(new), "b"]]
    assert entries == [
        ["/f.txt", "fetch", _HEADER_BYTES + 1, 1, 200, ""],
        ["/f.txt", "fetch", 0, 1, 200, "cache"],
        ["/f.txt", "fetch", 0, len(new), 200, "cache"],
    ]


def test_an_image_that_the_document_takes_while_it_loads_is_revalidated_then(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The second image takes the first, whose response has come stale though its body has not, and sends its
    # revalidation before the first has loaded, as Blink's kUse does.
    held = threading.Event()
    image = png(64, 64)
    server.routes["/i.png"] = Route(image, headers=[("Content-Type", PNG), *_STALE], etag='"p1"', body_hold=held)
    url = _page(server, "")

    with _open_page(session, url) as page:
        page.evaluate(f"{_ADD_TWICE}(() => Object.assign(new Image(), {{src: '/i.png'}}))", timeout=TIMEOUT_SECONDS)
        revalidated_while_held = _wait_for_count(server, "/i.png", 2)
        held.set()
        entries = _entries(page, 2)

    assert revalidated_while_held
    assert _if_none_match(server, "/i.png") == [None, '"p1"']
    assert entries == [
        ["/i.png", "img", _HEADER_BYTES + len(image), len(image), 200, ""],
        ["/i.png", "other", _HEADER_BYTES, len(image), 200, "cache"],
    ]


def test_a_script_that_the_document_takes_while_it_loads_is_not_revalidated(
    session: mitto.Session, server: RecordingServer
) -> None:
    # Blink has no response of a script that still loads, which the script streamer keeps until all of its body has
    # come, so the second script, which takes the first's resource, asks for no revalidation.
    held = threading.Event()
    server.routes["/s.js"] = Route(
        _SCRIPT, headers=[("Content-Type", "text/javascript"), *_STALE], etag='"v1"', body_hold=held
    )
    url = _page(server, "")

    with _open_page(session, url) as page:
        page.evaluate(
            f"{_ADD_TWICE}(() => Object.assign(document.createElement('script'), {{src: '/s.js'}}))",
            timeout=TIMEOUT_SECONDS,
        )
        held.set()
        entries = _entries(page, 1)

    assert _if_none_match(server, "/s.js") == [None]
    assert entries == [["/s.js", "script", _HEADER_BYTES + len(_SCRIPT), len(_SCRIPT), 200, ""]]


def test_a_preloaded_script_that_the_parser_takes_once_stale_is_revalidated_once(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The preload scanner's request answers both scripts, and the first that takes it asks for its revalidation.
    server.routes["/s.js"] = Route(_SCRIPT, headers=[("Content-Type", "text/javascript"), *_STALE], etag='"v1"')
    url = _page(server, "<script src=/s.js></script><script src=/s.js></script>")

    with _open_page(session, url) as page:
        entries = _entries(page, 2)

    assert _if_none_match(server, "/s.js") == [None, '"v1"']
    assert entries == [
        ["/s.js", "script", _HEADER_BYTES + len(_SCRIPT), len(_SCRIPT), 200, ""],
        ["/s.js", "other", _HEADER_BYTES, len(_SCRIPT), 200, "cache"],
    ]


def test_a_workers_imported_script_that_takes_a_stale_response_sends_its_revalidation(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.routes["/s.js"] = Route(_SCRIPT, headers=[("Content-Type", "text/javascript"), *_STALE], etag='"v1"')
    server.route(
        "/w.js",
        f"importScripts('/s.js'); setTimeout(() => {{ importScripts('/s.js'); ({_ENTRIES})(3).then(postMessage); }}, 50);".encode(),
        "text/javascript",
    )
    url = _page(server, "")

    with _open_page(session, url) as page:
        entries = page.evaluate(
            "new Promise((resolve) => { new Worker('/w.js').onmessage = (e) => resolve(e.data); })",
            timeout=TIMEOUT_SECONDS,
        )

    assert _if_none_match(server, "/s.js") == [None, '"v1"']
    assert entries == [
        ["/s.js", "other", _HEADER_BYTES + len(_SCRIPT), len(_SCRIPT), 200, ""],
        ["/s.js", "other", 0, len(_SCRIPT), 200, "cache"],
        ["/s.js", "other", _HEADER_BYTES, len(_SCRIPT), 200, "cache"],
    ]
