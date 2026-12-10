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
_VTT = "text/vtt"
_WEBVTT = b"WEBVTT\n"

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


def _preload_tracks(links: list[tuple[str, dict[str, str]]]) -> str:
    """Return a script that adds a link with rel="preload" and as="track" for each href and attributes of `links` and
    resolves to the event that each fires at its link, or to "none" for one that fires nothing for a second."""
    return f"""Promise.all({json.dumps(links)}.map(([href, attributes]) => new Promise(resolve => {{
      const link = Object.assign(document.createElement('link'), {{rel: 'preload', as: 'track'}});
      for (const [name, value] of Object.entries(attributes)) link.setAttribute(name, value);
      link.onload = () => resolve('load');
      link.onerror = () => resolve('error');
      setTimeout(() => resolve('none'), 1000);
      link.href = href;
      document.head.append(link);
    }})))"""


# The path, initiator type and status of each Resource Timing entry of a text track.
_TRACK_TIMING = """performance.getEntriesByType('resource').filter(entry => entry.name.endsWith('.vtt'))
  .map(entry => [new URL(entry.name).pathname, entry.initiatorType, entry.responseStatus])"""


def _vtt_paths(server: RecordingServer) -> list[str]:
    return [path for path in server.paths() if path.endswith(".vtt")]


def test_a_track_preload_goes_as_a_callers_request_of_the_kind_track_and_loads_whatever_its_status(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.route("/found.vtt", _WEBVTT, _VTT)
    server.routes["/failed.vtt"] = Route(b"failed", 500, [("Content-Type", "text/plain")])
    url = server.page("/", "<p>tracks</p>")

    with _open_page(session, url) as page:
        events = page.evaluate(
            _preload_tracks([("found.vtt", {}), ("missing.vtt", {}), ("failed.vtt", {})]), timeout=TIMEOUT_SECONDS
        )
        timing = page.evaluate(_TRACK_TIMING)

    # A text track takes any status, as Blink's RawResource::FetchTextTrack() asks with
    # ShouldIgnoreHTTPStatusCodeErrors(), so Chrome for Testing 157 fired load at each link.
    assert events == ["load", "load", "load"]
    assert sorted(timing) == [["/failed.vtt", "link", 500], ["/found.vtt", "link", 200], ["/missing.vtt", "link", 404]]
    session.get(server.url("/found.vtt"), kind="track", initiator=url)
    page_lines, caller_lines = server.headers_of("/found.vtt")
    assert page_lines == caller_lines
    assert _value(page_lines, "Accept") == "*/*"
    assert _value(page_lines, "Sec-Fetch-Mode") == "no-cors"
    assert _value(page_lines, "Sec-Fetch-Dest") == "track"


def test_a_track_preload_with_crossorigin_goes_in_cors_mode_and_fails_without_the_servers_leave(
    session: mitto.Session, server: RecordingServer, other: RecordingServer
) -> None:
    other.route("/open.vtt", _WEBVTT, _VTT, [("Access-Control-Allow-Origin", "*")])
    other.route("/closed.vtt", _WEBVTT, _VTT)
    other.route("/opaque.vtt", _WEBVTT, _VTT)
    url = server.page("/", "<p>tracks</p>")

    with _open_page(session, url) as page:
        events = page.evaluate(
            _preload_tracks(
                [
                    (other.url("/open.vtt"), {"crossorigin": "anonymous"}),
                    (other.url("/closed.vtt"), {"crossorigin": "anonymous"}),
                    (other.url("/opaque.vtt"), {}),
                ]
            ),
            timeout=TIMEOUT_SECONDS,
        )
        timing = page.evaluate(_TRACK_TIMING)

    # As in Chrome for Testing 157, whose entries show no status of an opaque response or of one that CORS refused.
    assert events == ["load", "error", "load"]
    assert sorted(timing) == [["/closed.vtt", "link", 0], ["/opaque.vtt", "link", 0], ["/open.vtt", "link", 200]]
    session.get(other.url("/open.vtt"), kind="track", mode="cors", credentials="same-origin", initiator=url)
    page_lines, caller_lines = other.headers_of("/open.vtt")
    assert page_lines == caller_lines
    assert _value(page_lines, "Origin") == server.origin
    (closed_lines,) = other.headers_of("/closed.vtt")
    assert _value(closed_lines, "Sec-Fetch-Mode") == "cors"
    (opaque_lines,) = other.headers_of("/opaque.vtt")
    assert _value(opaque_lines, "Origin") is None
    assert _value(opaque_lines, "Sec-Fetch-Mode") == "no-cors"
    assert other.preflights == []


def test_a_track_preload_goes_only_for_webvtts_type_and_a_matching_media(
    session: mitto.Session, server: RecordingServer
) -> None:
    for path in ("/plain.vtt", "/upper.vtt", "/parameter.vtt", "/empty.vtt", "/print.vtt"):
        server.route(path, _WEBVTT, _VTT)
    url = server.page("/", "<p>tracks</p>")

    with _open_page(session, url) as page:
        events = page.evaluate(
            _preload_tracks(
                [
                    ("plain.vtt", {"type": "text/plain"}),
                    ("upper.vtt", {"type": "TEXT/VTT"}),
                    ("parameter.vtt", {"type": "text/vtt; charset=utf-8"}),
                    ("empty.vtt", {"type": ""}),
                    ("print.vtt", {"media": "print"}),
                ]
            ),
            timeout=TIMEOUT_SECONDS,
        )
        warnings = [message.text for message in page.console_messages if message.level == "warning"]

    # MIMETypeRegistry::IsSupportedTextTrackMIMEType() takes text/vtt in any case and nothing else, not even with a
    # parameter, as Chrome for Testing 157 showed, which warned of each type that it did not take.
    assert events == ["none", "load", "none", "load", "none"]
    assert sorted(_vtt_paths(server)) == ["/empty.vtt", "/upper.vtt"]
    assert warnings == ["<link rel=preload> has an unsupported `type` value"] * 2


@pytest.mark.parametrize(
    ("header", "event", "level", "outcome"),
    [
        ("Content-Security-Policy", "error", "error", "The action has been blocked."),
        (
            "Content-Security-Policy-Report-Only",
            "load",
            "info",
            "The policy is report-only, so the violation has been logged but no further action has been taken.",
        ),
    ],
)
def test_media_src_holds_a_track_preload(
    session: mitto.Session, server: RecordingServer, header: str, event: str, level: str, outcome: str
) -> None:
    server.route("/held.vtt", _WEBVTT, _VTT)
    url = server.page(
        "/",
        "<script>window.violations = [];"
        "document.addEventListener('securitypolicyviolation',"
        " e => violations.push([e.effectiveDirective, e.blockedURI, e.disposition]));</script>",
        [(header, "media-src 'none'")],
    )

    with _open_page(session, url) as page:
        events = page.evaluate(_preload_tracks([("held.vtt", {})]), timeout=TIMEOUT_SECONDS)
        violations = page.evaluate("violations")
        console = [[message.level, message.text] for message in page.console_messages]

    # As Blink's CSP checks a text track's request context, TRACK, against media-src, which Chrome for Testing 157 did.
    held = server.url("/held.vtt")
    assert events == [event]
    assert violations == [["media-src", held, "enforce" if event == "error" else "report"]]
    assert console == [
        [
            level,
            f"Loading media from  '{held}' violates the following Content Security Policy directive: "
            f"\"media-src 'none'\". {outcome}",
        ]
    ]
    assert _vtt_paths(server) == ([] if event == "error" else ["/held.vtt"])


def test_the_scanner_fetches_a_track_preload_of_the_markup_whatever_its_type_and_a_later_link_takes_it(
    session: mitto.Session, server: RecordingServer
) -> None:
    for path in ("/track.vtt", "/plain.vtt"):
        server.route(path, _WEBVTT, _VTT, [("Cache-Control", "no-store")])
    url = server.page(
        "/",
        '<link rel="preload" as="track" href="track.vtt">'
        '<link rel="preload" as="track" href="plain.vtt" type="text/plain"'
        " onload=\"window.plain = 'load'\" onerror=\"window.plain = 'error'\">",
    )

    with _open_page(session, url) as page:
        assert server.wait_for_path("/plain.vtt")
        events = page.evaluate(_preload_tracks([("track.vtt", {})]), timeout=TIMEOUT_SECONDS)
        plain = page.evaluate("window.plain ?? 'none'")
        warnings = [message.text for message in page.console_messages if message.level == "warning"]

    # The later link takes the preload of the URL, and Blink's scanner checks no type of a text track, so it fetches the
    # one that the link then refuses, which fires nothing, as Chrome for Testing 157 did.
    assert events == ["load"]
    assert plain == "none"
    assert sorted(_vtt_paths(server)) == ["/plain.vtt", "/track.vtt"]
    assert warnings == ["<link rel=preload> has an unsupported `type` value"]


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
