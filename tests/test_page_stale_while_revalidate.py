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
import time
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

# The length and first character of what a fetch() of /f.txt reads.
_READ = """new Promise((r) => setTimeout(r, 50)).then(() => fetch('/f.txt')).then((r) => r.text())
  .then((text) => [text.length, text.slice(0, 1)])"""

# Adds a new element of `make` twice, the second once the first has loaded or failed.
_ADD_IN_TURN = """((make) => (async () => {
  for (let i = 0; i < 2; ++i) {
    await new Promise((resolve) => {
      const element = make();
      element.onload = element.onerror = resolve;
      document.body.append(element);
    });
  }
})())"""

# Reads `path` with fetch(), then preloads it as `as` and waits for the preload to load or fail.
_FETCH_THEN_PRELOAD = """((path, as) => fetch(path).then((r) => r.arrayBuffer()).then(() => new Promise((resolve) => {
  const link = Object.assign(document.createElement('link'), {rel: 'preload', as, href: path});
  if (as === 'fetch') link.crossOrigin = 'anonymous';
  link.onload = link.onerror = resolve;
  document.head.append(link);
})))"""

# Adds new scripts of /s.js: for each [time, count] of `adds`, `count` of them in one task `time` ms from now. Then
# waits 1500 ms more.
_ADD_SCRIPTS = """((adds) => new Promise((resolve) => {
  const add = () => document.head.append(Object.assign(document.createElement('script'), {src: '/s.js'}));
  for (const [time, count] of adds) setTimeout(() => { for (let i = 0; i < count; ++i) add(); }, time);
  setTimeout(resolve, Math.max(...adds.map(([time]) => time)) + 1500);
}))"""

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


def _add_while_held(page: Page, route: Route, first: str, second: str) -> None:
    """Run `first`, then `second` 300 ms after `route` has written the head and half the body of the response to it."""
    route.half_written = threading.Event()
    page.evaluate(f"void ({first})", timeout=TIMEOUT_SECONDS)
    assert route.half_written.wait(TIMEOUT_SECONDS)
    time.sleep(0.3)
    page.evaluate(f"void ({second})", timeout=TIMEOUT_SECONDS)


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
    route = Route(image, headers=[("Content-Type", PNG), *_STALE], etag='"p1"', body_hold=held)
    server.routes["/i.png"] = route
    url = _page(server, "")
    add = "document.body.append(Object.assign(new Image(), {src: '/i.png'}))"

    with _open_page(session, url) as page:
        _add_while_held(page, route, add, add)
        revalidated_while_held = _wait_for_count(server, "/i.png", 2)
        held.set()
        entries = _entries(page, 2)

    assert revalidated_while_held
    assert _if_none_match(server, "/i.png") == [None, '"p1"']
    assert entries == [
        ["/i.png", "img", _HEADER_BYTES + len(image), len(image), 200, ""],
        ["/i.png", "other", _HEADER_BYTES, len(image), 200, "cache"],
    ]


def test_an_image_that_no_decoder_takes_from_a_stale_response_sends_its_revalidation(
    session: mitto.Session, server: RecordingServer
) -> None:
    # Blink's ImageResource::DecodeError() fails the image at the start of its body and ends its load through
    # DidFinishLoading(), whose HandleLoaderFinish() schedules the revalidation that the network asked for. The image's
    # entry counts what had come as though the network brought it, as DecodeError() gives its length as the encoded
    # data's.
    text = b"not an image, just some text bytes"
    server.routes["/i.png"] = Route(text, headers=[("Content-Type", PNG), *_STALE])
    url = _page(server, "")

    with _open_page(session, url) as page:
        page.evaluate("fetch('/i.png').then((r) => r.arrayBuffer()).then(() => {})", timeout=TIMEOUT_SECONDS)
        width = page.evaluate(_ADD_IMAGE, timeout=TIMEOUT_SECONDS)
        revalidated = _wait_for_count(server, "/i.png", 2)
        entries = _entries(page, 3)

    assert (width, revalidated) == (-1, True)
    assert server.paths().count("/i.png") == 2
    assert entries == [
        ["/i.png", "fetch", _HEADER_BYTES + len(text), len(text), 200, ""],
        ["/i.png", "img", _HEADER_BYTES + len(text), len(text), 200, ""],
        ["/i.png", "other", _HEADER_BYTES + len(text), len(text), 200, ""],
    ]


@pytest.mark.parametrize("content_type", ["text/javascript", "text/javascript; charset=iso-8859-1"])
def test_a_script_that_the_document_takes_while_it_loads_is_not_revalidated(
    session: mitto.Session, server: RecordingServer, content_type: str
) -> None:
    # Blink has no response of a script that still loads, which the script streamer keeps until all of its body has
    # come, as it streams one of UTF-8 or windows-1252, which ISO-8859-1 names too. So the second script, which takes
    # the first's resource, asks for no revalidation.
    held = threading.Event()
    route = Route(_SCRIPT, headers=[("Content-Type", content_type), *_STALE], etag='"v1"', body_hold=held)
    server.routes["/s.js"] = route
    url = _page(server, "")
    add = "document.body.append(Object.assign(document.createElement('script'), {src: '/s.js'}))"

    with _open_page(session, url) as page:
        _add_while_held(page, route, add, add)
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 300))", timeout=TIMEOUT_SECONDS)
        held.set()
        entries = _entries(page, 1)

    assert _if_none_match(server, "/s.js") == [None]
    assert entries == [["/s.js", "script", _HEADER_BYTES + len(_SCRIPT), len(_SCRIPT), 200, ""]]


@pytest.mark.parametrize(
    ("content_type", "document_head", "script_charset"),
    [
        pytest.param("text/javascript; charset=shift_jis", "", "", id="response-charset"),
        pytest.param("text/javascript", "<meta charset=shift_jis>", "", id="document-encoding"),
        pytest.param("text/javascript", "", "shift_jis", id="charset-attribute"),
        pytest.param("text/javascript; charset=utf-16le", "", "", id="utf-16le"),
    ],
)
def test_a_script_that_still_loads_in_an_encoding_that_v8_does_not_stream_is_revalidated_then(
    session: mitto.Session, server: RecordingServer, content_type: str, document_head: str, script_charset: str
) -> None:
    # The script streamer gives up on an encoding that V8 does not stream, which the response's charset, the
    # document's encoding or the charset attribute names, and lets the response go to Blink as it comes. So the second
    # script, which takes the first's resource while its body is held, sends its revalidation then.
    held = threading.Event()
    route = Route(_SCRIPT, headers=[("Content-Type", content_type), *_STALE], etag='"v1"', body_hold=held)
    server.routes["/s.js"] = route
    server.routes["/"] = Route(
        f"<!doctype html>{document_head}<link rel=icon href='data:,'>".encode(), headers=[("Content-Type", "text/html")]
    )
    charset = f", charset: '{script_charset}'" if script_charset else ""
    add = f"document.body.append(Object.assign(document.createElement('script'), {{src: '/s.js'{charset}}}))"

    with _open_page(session, server.url("/")) as page:
        _add_while_held(page, route, add, add)
        revalidated_while_held = _wait_for_count(server, "/s.js", 2)
        held.set()
        entries = _entries(page, 2)

    assert revalidated_while_held
    assert _if_none_match(server, "/s.js") == [None, '"v1"']
    assert entries == [
        ["/s.js", "script", _HEADER_BYTES + len(_SCRIPT), len(_SCRIPT), 200, ""],
        ["/s.js", "other", _HEADER_BYTES, len(_SCRIPT), 200, "cache"],
    ]


def test_a_script_whose_404_still_loads_in_an_encoding_that_v8_does_not_stream_sends_no_revalidation(
    session: mitto.Session, server: RecordingServer
) -> None:
    # Chrome fails a script's load as its 404 comes, so the second script, added once the first has failed while its
    # body is held, takes nothing stale and sends no revalidation, but asks the server again. Neither request has an
    # If-None-Match, as the HTTP cache conditionalizes only a 200 or a 206, and neither entry counts the body.
    held = threading.Event()
    route = Route(
        _SCRIPT,
        404,
        headers=[("Content-Type", "text/javascript; charset=shift_jis"), *_STALE],
        etag='"v1"',
        body_hold=held,
        half_written=threading.Event(),
    )
    server.routes["/s.js"] = route
    url = _page(server, "")
    add = "document.body.append(Object.assign(document.createElement('script'), {src: '/s.js'}))"
    add_first = """window.failed = new Promise((resolve) => {
  const script = Object.assign(document.createElement('script'), {src: '/s.js'});
  script.onerror = resolve;
  document.body.append(script);
}).then(() => {})"""

    with _open_page(session, url) as page:
        page.evaluate(f"void ({add_first})", timeout=TIMEOUT_SECONDS)
        assert route.half_written is not None
        assert route.half_written.wait(TIMEOUT_SECONDS)
        page.evaluate("failed", timeout=TIMEOUT_SECONDS)
        page.evaluate(f"void ({add})", timeout=TIMEOUT_SECONDS)
        requested_while_held = _wait_for_count(server, "/s.js", 2)
        held.set()
        entries = _entries(page, 2)

    assert requested_while_held
    assert _if_none_match(server, "/s.js") == [None, None]
    assert entries == [
        ["/s.js", "script", _HEADER_BYTES, 0, 404, ""],
        ["/s.js", "script", _HEADER_BYTES, 0, 404, ""],
    ]


@pytest.mark.parametrize("held", [False, True], ids=["after-it-failed", "while-it-loads"])
def test_a_style_sheet_that_takes_a_stale_preload_whose_404_failed_it_sends_a_revalidation(
    session: mitto.Session, server: RecordingServer, held: bool
) -> None:
    # A preload that a status failed stays one that a request takes, as Blink's HandleLoaderError() keeps it, so the
    # style sheet takes its stale 404 and sends a revalidation, both once the preload has failed and once its head has
    # come while its body is held. The preload's entry counts none of the body, where the revalidation, which ignores
    # the status as Blink's RawResource does, reads all of it, and sends no If-None-Match, as the HTTP cache
    # conditionalizes only a 200 or a 206.
    hold = threading.Event()
    route = Route(
        b"p {}", 404, headers=[("Content-Type", "text/css"), *_STALE], etag='"c1"', body_hold=hold if held else None
    )
    server.routes["/c.css"] = route
    url = _page(server, "")
    preload = "Object.assign(document.createElement('link'), {rel: 'preload', as: 'style', href: '/c.css'})"
    sheet = "Object.assign(document.createElement('link'), {rel: 'stylesheet', href: '/c.css'})"
    add_in_turn = f"""new Promise((resolve) => {{
  const link = {preload};
  link.onload = link.onerror = resolve;
  document.head.append(link);
}}).then(() => document.head.append({sheet}))"""

    with _open_page(session, url) as page:
        if held:
            _add_while_held(page, route, f"document.head.append({preload})", f"document.head.append({sheet})")
        else:
            page.evaluate(add_in_turn, timeout=TIMEOUT_SECONDS)
        revalidated = _wait_for_count(server, "/c.css", 2)
        hold.set()
        entries = _entries(page, 2)

    assert revalidated
    assert _if_none_match(server, "/c.css") == [None, None]
    assert entries == [
        ["/c.css", "link", _HEADER_BYTES, 0, 404, ""],
        ["/c.css", "other", _HEADER_BYTES + len(b"p {}"), len(b"p {}"), 404, ""],
    ]


@pytest.mark.parametrize(
    ("path", "content_type", "make", "initiator"),
    [
        pytest.param(
            "/s.js",
            "text/javascript",
            "() => Object.assign(document.createElement('script'), {src: '/s.js'})",
            "script",
            id="script",
        ),
        pytest.param(
            "/c.css",
            "text/css",
            "() => Object.assign(document.createElement('link'), {rel: 'stylesheet', href: '/c.css'})",
            "link",
            id="style-sheet",
        ),
    ],
)
def test_a_stale_response_of_a_status_that_fails_the_load_sends_no_revalidation(
    session: mitto.Session, server: RecordingServer, path: str, content_type: str, make: str, initiator: str
) -> None:
    # The HTTP cache answers the second element with the first's 404, stale, but a script or a style sheet fails at a
    # status of 400 or more, and a load that fails sends no revalidation. Neither entry counts the body, as the load
    # stops at the response.
    server.routes[path] = Route(_SCRIPT, 404, headers=[("Content-Type", content_type), *_STALE], etag='"v1"')
    url = _page(server, "")

    with _open_page(session, url) as page:
        page.evaluate(f"{_ADD_IN_TURN}({make})", timeout=TIMEOUT_SECONDS)
        entries = _entries(page, 2)

    assert _if_none_match(server, path) == [None]
    assert entries == [
        [path, initiator, _HEADER_BYTES, 0, 404, ""],
        [path, initiator, 0, 0, 404, "cache"],
    ]


@pytest.mark.parametrize(
    ("as_", "path", "body", "content_type", "revalidation_has_entry"),
    [
        pytest.param("fetch", "/f.txt", _TEXT, "text/plain", False, id="fetch"),
        pytest.param("track", "/t.vtt", b"WEBVTT\n", "text/vtt", False, id="track"),
        pytest.param("image", "/i.png", png(16, 16), PNG, True, id="image"),
    ],
)
def test_a_preload_that_takes_a_stale_response_sends_its_revalidation(
    session: mitto.Session,
    server: RecordingServer,
    as_: str,
    path: str,
    body: bytes,
    content_type: str,
    revalidation_has_entry: bool,
) -> None:
    # The preload takes the stale response that fetch() left in the HTTP cache and sends its revalidation. A fetch's or
    # a text track's preload streams its body, and so does the revalidation's copy of its request, which no one reads:
    # Blink never sees it finish, and gives it no entry, as for fetch().
    server.routes[path] = Route(body, headers=[("Content-Type", content_type), *_STALE], etag='"r1"')
    url = _page(server, "")

    with _open_page(session, url) as page:
        page.evaluate(f"{_FETCH_THEN_PRELOAD}('{path}', '{as_}')", timeout=TIMEOUT_SECONDS)
        assert _wait_for_count(server, path, 2)
        entries = _entries(page, 3 if revalidation_has_entry else 2)

    assert _if_none_match(server, path) == [None, '"r1"']
    assert entries == [
        [path, "fetch", _HEADER_BYTES + len(body), len(body), 200, ""],
        [path, "link", 0, len(body), 200, "cache"],
        *([[path, "other", _HEADER_BYTES, len(body), 200, "cache"]] if revalidation_has_entry else []),
    ]


@pytest.mark.parametrize(
    ("adds", "revalidations"),
    [pytest.param([[1000, 3]], 1, id="three-in-one-task"), pytest.param([[1000, 1], [2500, 1]], 2, id="apart")],
)
def test_a_stale_script_that_a_page_adds_again_after_its_load_is_revalidated_as_in_chrome(
    session: mitto.Session, server: RecordingServer, adds: list[list[int]], revalidations: int
) -> None:
    # Three new scripts in one task send one revalidation, as the later two take the first while it loads, and two
    # scripts 1.5 s apart send one each, as a revalidation takes its resource out of the memory cache. Chrome's memory
    # cache answers the first new script with the document's, where a Page's HTTP cache does, with an entry that
    # Chrome gives none, a Known Gap, so only the revalidations' entries are checked.
    server.routes["/s.js"] = Route(_SCRIPT, headers=[("Content-Type", "text/javascript"), *_STALE], etag='"v1"')
    url = _page(server, "<script src=/s.js></script>")

    with _open_page(session, url) as page:
        page.wait_for_load(TIMEOUT_SECONDS)
        page.evaluate(f"{_ADD_SCRIPTS}({adds})", timeout=TIMEOUT_SECONDS)
        entries = _entries(page, 0)

    assert _if_none_match(server, "/s.js") == [None] + ['"v1"'] * revalidations
    assert [entry for entry in entries if entry[1] == "other"] == [
        ["/s.js", "other", _HEADER_BYTES, len(_SCRIPT), 200, "cache"]
    ] * revalidations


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
