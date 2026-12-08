"""Tests of what a Page's link elements preload, what reuses a resource of the same URL, and the document's referrer
policy, through Session._open_page() and AsyncSession._open_page(), which stay private until M10.

A local server stands for the page's origin and records each request, and a second one, on the same host, for another
origin. Where a caller can ask for the same request, the lines that the Page sent are checked against the caller's, as
the Session's Request Kinds make both. Each test needs a native library with the Page program beside it.
"""

import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route, png

pytestmark = pytest.mark.usefixtures("both_apis")

_CSS = "text/css"
_JS = "text/javascript"
_WOFF2 = "font/woff2"

# What Chrome for Testing 157 did with the prefetches of _PREFETCHES, from a page of a server.
_PREFETCH_RECORD = Path(__file__).parent / "data" / "prefetch_cases.json"
# Each prefetch by path: whether it goes to the other server's origin, and its link's crossorigin.
_PREFETCHES = {"/cross.txt": (True, "anonymous"), "/same.txt": (False, "anonymous"), "/no-cors.txt": (True, None)}
# The lines of a prefetch that its mode changes, or that say what it is.
_PREFETCH_LINES = ("Accept", "Origin", "Referer", "Sec-Fetch-Dest", "Sec-Fetch-Mode", "Sec-Fetch-Site", "Sec-Purpose")


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


@pytest.fixture
def other() -> Iterator[RecordingServer]:
    with RecordingServer() as other_server:
        yield other_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session through each API in turn, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _value(lines: list[tuple[str, str]], name: str) -> str | None:
    return next((value for line_name, value in lines if line_name.lower() == name.lower()), None)


def serve_prefetches(server: RecordingServer, other: RecordingServer) -> str:
    """Route each of _PREFETCHES, open to every origin, and return a script that adds their links to a page of `server`
    and resolves to the event that each fires at its link."""
    links: list[tuple[str, str | None]] = []
    for path, (cross, cross_origin) in _PREFETCHES.items():
        target = other if cross else server
        links.append(
            (target.route(path, b"prefetched", "text/plain", [("Access-Control-Allow-Origin", "*")]), cross_origin)
        )
    return f"""Promise.all({json.dumps(links)}.map(([href, crossOrigin]) => new Promise(resolve => {{
      const link = Object.assign(document.createElement('link'), {{rel: 'prefetch', href}});
      if (crossOrigin !== null) link.crossOrigin = crossOrigin;
      link.onload = () => resolve('load');
      link.onerror = () => resolve('error');
      document.head.append(link);
    }})))"""


def prefetch_record(server: RecordingServer, other: RecordingServer, events: list[str]) -> dict[str, Any]:
    """Return what each of _PREFETCHES did, by path: the event at its link, its preflights, and the names of its
    requests' lines in order, with the values of _PREFETCH_LINES, the origins written {A} and {B}."""

    def clean(value: str | None) -> str | None:
        return value and value.replace(server.origin, "{A}").replace(other.origin, "{B}")

    record: dict[str, Any] = {}
    for (path, (cross, _)), event in zip(_PREFETCHES.items(), events, strict=True):
        target = other if cross else server
        record[path] = {
            "event": event,
            "preflights": target.preflights.count(path),
            "requests": [
                {
                    "names": [name.lower() for name, _ in lines],
                    "lines": {name: clean(_value(lines, name)) for name in _PREFETCH_LINES},
                }
                for lines in target.headers_of(path)
            ],
        }
    return record


def test_each_preload_goes_as_a_callers_request_of_its_kind(session: mitto.Session, server: RecordingServer) -> None:
    style = server.route("/style.css", b"p {}", _CSS)
    script = server.route("/script.js", b"window.preloaded = 1;", _JS)
    image = server.image("/image.png", png(1, 1))
    font = server.route("/font.woff2", b"wOF2", _WOFF2)
    url = server.page(
        "/",
        f'<link rel="preload" href="{style}" as="style">'
        f'<link rel="preload" href="{script}" as="script">'
        f'<link rel="preload" href="{image}" as="image">'
        f'<link rel="preload" href="{font}" as="font" type="font/woff2" crossorigin>'
        '<link rel="preload" href="/nothing" as="unknown">',
    )

    with _open_page(session, url) as page:
        # A preload holds the window's load event back no more than Chrome's does, so the Page stays open until each
        # has come.
        for path in ("/style.css", "/script.js", "/image.png", "/font.woff2"):
            assert server.wait_for_path(path), path
        warnings = [message.text for message in page.console_messages if message.level == "warning"]

    for path, kind in (("/style.css", "style"), ("/script.js", "script"), ("/image.png", "image")):
        session.get(server.url(path), kind=kind, initiator=url)
        page_lines, caller_lines = server.headers_of(path)
        assert page_lines == caller_lines, path
    # A preloaded font is High, where @font-face's is VeryHigh, which HTTP/1.1 does not show.
    (font_lines,) = server.headers_of("/font.woff2")
    assert _value(font_lines, "Sec-Fetch-Mode") == "cors"
    assert _value(font_lines, "Sec-Fetch-Dest") == "font"
    assert _value(font_lines, "Origin") == server.origin
    assert server.headers_of("/nothing") == []
    assert warnings == ["<link rel=preload> must have a valid `as` value"]


def test_a_prefetch_goes_as_a_callers_request_of_the_kind_prefetch_and_fires_load_at_its_link(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.route("/next.html", b"<p>next</p>", "text/html")
    url = server.page("/", "<p>prefetch</p>")

    with _open_page(session, url) as page:
        event = page.evaluate(
            """new Promise(resolve => {
              const link = Object.assign(document.createElement('link'), {rel: 'prefetch', href: 'next.html'});
              link.onload = () => resolve('load');
              link.onerror = () => resolve('error');
              document.head.append(link);
            })""",
            timeout=TIMEOUT_SECONDS,
        )

    assert event == "load"
    session.get(server.url("/next.html"), kind="prefetch", initiator=url)
    page_lines, caller_lines = server.headers_of("/next.html")
    assert page_lines == caller_lines
    assert _value(page_lines, "Sec-Purpose") == "prefetch"


def test_a_prefetch_in_cors_mode_sends_an_origin_and_chromes_shorter_accept_and_needs_no_preflight(
    session: mitto.Session, server: RecordingServer, other: RecordingServer
) -> None:
    # Blink gives a link's prefetch in cors mode an Origin first, of any origin, as any element's. The navigation's Accept
    # of the kind is longer than CORS safelists, so PrefetchURLLoader gives it a shorter one, and Chrome sends no OPTIONS
    # before it.
    script = serve_prefetches(server, other)
    url = server.page("/", "<p>prefetch</p>")

    with _open_page(session, url) as page:
        events = page.evaluate(script, timeout=TIMEOUT_SECONDS)

    assert prefetch_record(server, other, events) == json.loads(_PREFETCH_RECORD.read_text())["record"]
    session.get(other.url("/cross.txt"), kind="prefetch", mode="cors", credentials="same-origin", initiator=url)
    page_lines, caller_lines = other.headers_of("/cross.txt")
    assert page_lines == caller_lines


def test_a_preload_fires_load_or_error_at_its_link(session: mitto.Session, server: RecordingServer) -> None:
    server.route("/found.css", b"p {}", _CSS)
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        events = page.evaluate(
            """Promise.all(['found.css', 'missing.css'].map(href => new Promise(resolve => {
              const link = Object.assign(document.createElement('link'), {rel: 'preload', as: 'style', href});
              link.onload = () => resolve('load');
              link.onerror = () => resolve('error');
              document.head.append(link);
            })))""",
            timeout=TIMEOUT_SECONDS,
        )

    # A style sheet fails on an error status, as Blink's CSSStyleSheetResource does.
    assert events == ["load", "error"]


def test_a_fetch_keeps_a_loading_preload_whose_link_goes_in_the_same_task(
    session: mitto.Session, server: RecordingServer
) -> None:
    hold = threading.Event()
    server.routes["/slow"] = Route(
        b"slow", headers=[("Content-Type", "text/plain"), ("Cache-Control", "no-store")], hold=hold
    )
    url = server.page("/", '<link id="slow" rel="preload" href="/slow" as="fetch" crossorigin>')

    with _open_page(session, url) as page:
        assert server.wait_for_path("/slow")
        page.evaluate("document.getElementById('slow').remove(); window.slow = fetch('/slow'); true")
        hold.set()
        text = page.evaluate("window.slow.then(response => response.text())", timeout=TIMEOUT_SECONDS)

    # fetch() is the resource's client at once, as ThreadableLoader is, so the load that the link let go goes on.
    assert text == "slow"
    assert server.paths().count("/slow") == 1


def test_a_navigation_lets_go_of_a_fetch_that_took_a_loading_preload(
    session: mitto.Session, server: RecordingServer
) -> None:
    hold = threading.Event()
    server.routes["/slow"] = Route(
        b"slow", headers=[("Content-Type", "text/plain"), ("Cache-Control", "no-store")], hold=hold
    )
    second = server.page("/second", "<p>second</p>")
    url = server.page("/", '<link rel="preload" href="/slow" as="fetch" crossorigin>')

    with _open_page(session, url) as page:
        assert server.wait_for_path("/slow")
        assert page.evaluate("window.slow = fetch('/slow'); location.href = '/second'; 'set'") == "set"
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        hold.set()
        text = page.evaluate("document.querySelector('p').textContent", timeout=TIMEOUT_SECONDS)
        assert page.url == second

    # The old window's fetch goes with its context, as Blink's FetchManager disposes its loaders, and nothing of it
    # reaches the new document.
    assert text == "second"
    assert server.paths().count("/slow") == 1


def test_a_preload_of_another_type_of_the_same_url_hides_no_preload(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.route("/both.js", b"window.count = (window.count || 0) + 1;", _JS, [("Cache-Control", "no-store")])
    url = server.page(
        "/",
        '<link rel="preload" href="both.js" as="script">'
        '<link rel="preload" href="both.js" as="fetch" crossorigin>'
        '<script src="both.js"></script>',
    )

    with _open_page(session, url) as page:
        result = page.evaluate(
            "fetch('both.js').then(response => response.text()).then(text => [window.count, text.length > 0])",
            timeout=TIMEOUT_SECONDS,
        )

    # The script and fetch() each take their own preload, as Blink keys its preloads by URL and type.
    assert result == [1, True]
    assert server.paths().count("/both.js") == 2


def test_a_fetch_takes_a_preload_as_fetch_of_its_mode_and_credentials_mode(
    session: mitto.Session, server: RecordingServer
) -> None:
    no_store = [("Cache-Control", "no-store")]
    for path in ("/data", "/plain", "/conditional"):
        server.route(path, path[1:].encode(), "text/plain", no_store)
    url = server.page(
        "/",
        '<link rel="preload" href="/data" as="fetch" crossorigin>'
        '<link rel="preload" href="/plain" as="fetch">'
        '<link rel="preload" href="/conditional" as="fetch" crossorigin>'
        '<link rel="preload" href="/missing" as="fetch" crossorigin'
        " onload=\"window.missing = 'load'\" onerror=\"window.missing = 'error'\">",
    )

    with _open_page(session, url) as page:
        for path in ("/data", "/plain", "/conditional", "/missing"):
            assert server.wait_for_path(path), path
        responses = page.evaluate(
            """Promise.all([
              fetch('/data'), fetch('/plain'), fetch('/conditional', {headers: {'If-None-Match': '"x"'}}),
              fetch('/missing'),
            ].map(async fetched => {
              const response = await fetched;
              return [response.status, await response.text()];
            })).then(responses => [...responses, window.missing])""",
            timeout=TIMEOUT_SECONDS,
        )

    # A raw resource ignores an error status, as Blink's RawResource does, so the link loads.
    assert responses == [[200, "data"], [200, "plain"], [200, "conditional"], [404, "not here"], "load"]
    assert server.paths().count("/data") == 1
    assert server.paths().count("/missing") == 1
    # A preload without crossorigin goes in mode no-cors with credentials, unlike fetch()'s own, and a conditional
    # request takes no preload, as Resource::CanReuse() has it.
    assert server.paths().count("/plain") == 2
    assert server.paths().count("/conditional") == 2


def test_a_link_processed_again_or_removed_drops_the_event_of_a_preload_that_had_ended(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        events = page.evaluate(
            """new Promise(resolve => {
              const events = [];
              const preload = (name, onload) => {
                const link = Object.assign(document.createElement('link'),
                                           {rel: 'preload', as: 'style', href: `data:text/css,${name}{}`});
                link.onload = onload || (() => events.push(name));
                document.head.append(link);
                return link;
              };
              // A data: URL's resource has ended at once, so each link's event waits for a task.
              preload('a').href = 'data:text/css,b{}';
              preload('c').remove();
              preload('d', () => resolve([...events, 'd']));
            })""",
            timeout=TIMEOUT_SECONDS,
        )

    # LinkLoader::Abort() disposes the finish observer whose task was posted, so it fires nothing.
    assert events == ["a", "d"]


def test_a_script_takes_its_preload_and_two_scripts_of_one_url_take_one_request(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.route("/preloaded.js", b"window.count = (window.count || 0) + 1;", _JS)
    server.route("/twice.js", b"window.twice = (window.twice || 0) + 1;", _JS)
    url = server.page(
        "/",
        '<link rel="preload" href="preloaded.js" as="script">'
        '<script src="preloaded.js"></script>'
        '<script src="twice.js"></script><script src="twice.js"></script>',
    )

    with _open_page(session, url) as page:
        counts = page.evaluate("[window.count, window.twice]", timeout=TIMEOUT_SECONDS)

    assert counts == [1, 2]
    assert server.paths().count("/preloaded.js") == 1
    assert server.paths().count("/twice.js") == 1


def test_a_meta_element_sets_the_documents_referrer_policy(
    session: mitto.Session, server: RecordingServer, other: RecordingServer
) -> None:
    other.image("/image.png", png(1, 1))
    other.route("/fetched", b"fetched", "text/plain", [("Access-Control-Allow-Origin", "*")])
    url = server.page(
        "/page?query",
        f'<meta name="referrer" content="origin"><img src="{other.url("/image.png")}">'
        '<meta name="referrer" content="nonsense">',
    )

    with _open_page(session, url) as page:
        page.evaluate(f"fetch('{other.url('/fetched')}').then(response => response.text())", timeout=TIMEOUT_SECONDS)
        errors = [message.text for message in page.console_messages if message.level == "error"]

    (image_lines,) = other.headers_of("/image.png")
    assert _value(image_lines, "Referer") == server.origin + "/"
    (fetch_lines,) = other.headers_of("/fetched")
    assert _value(fetch_lines, "Referer") == server.origin + "/"
    assert errors == [
        "Failed to set referrer policy: The value 'nonsense' is not one of 'always', 'default', 'never', "
        "'origin-when-crossorigin', 'no-referrer', 'no-referrer-when-downgrade', 'origin', 'origin-when-cross-origin', "
        "'same-origin', 'strict-origin', 'strict-origin-when-cross-origin', or 'unsafe-url'. The referrer policy has been "
        "left unchanged."
    ]


def test_the_referrer_policy_header_sets_the_documents_policy(session: mitto.Session, server: RecordingServer) -> None:
    server.image("/image.png", png(1, 1))
    url = server.page("/", '<img src="image.png">', headers=[("Referrer-Policy", "unknown-token, no-referrer")])

    with _open_page(session, url):
        pass

    (lines,) = server.headers_of("/image.png")
    assert _value(lines, "Referer") is None
