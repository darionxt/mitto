"""Tests of a Page's back/forward cache: which documents it keeps as a navigation leaves them, what they hear as they go
in and come back, what runs while they are kept, and what makes them go, as Chrome 157 has it. Each expected value is
what Chrome for Testing 157.0.8103.79 gave for the same pages and scripts in a new tab.

A local server serves each page. Each test goes through both APIs, and needs a native library with the Page program
beside it, as CI's native job installs it on every Host.
"""

import base64
import hashlib
import threading
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page, PageNavigation
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route, without_favicon

pytestmark = pytest.mark.usefixtures("both_apis")

_NO_STORE = [("Cache-Control", "no-store")]
# A page that logs what it hears of its lifecycle, in order, and keeps the persisted flag of each pagehide in its
# sessionStorage, which outlives it.
_LOGGING = """<script>
window.log = [];
addEventListener('pagehide', e => {
  log.push('pagehide:' + e.persisted);
  sessionStorage.hide = (sessionStorage.hide || '') + e.persisted + ',';
});
addEventListener('pageshow', e => log.push('pageshow:' + e.persisted));
document.addEventListener('visibilitychange', () => log.push('visibilitychange:' + document.visibilityState));
document.addEventListener('freeze', () => log.push('freeze'));
document.addEventListener('resume', () => log.push('resume'));
</script>"""
# What a kept page hears as it goes into the cache and comes back, after the pageshow of its load.
_KEPT_AND_BACK = [
    "pageshow:false",
    "pagehide:true",
    "visibilitychange:hidden",
    "freeze",
    "resume",
    "visibilitychange:visible",
    "pageshow:true",
]


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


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


def _next_document(page: Page) -> PageNavigation:
    """Return the next navigation to another document, past those within the document before it."""
    while (navigation := page.wait_for_navigation(timeout=TIMEOUT_SECONDS)).same_document:
        pass
    return navigation


def _wait(page: Page, milliseconds: int) -> None:
    """Let the page's tasks run for `milliseconds`."""
    page.evaluate(f"new Promise(r => setTimeout(r, {milliseconds}))")


def test_a_page_that_a_traversal_leaves_comes_back_as_it_was(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    server.route("/after", b"", "text/plain")
    state = (
        "[log, window.marker, performance.getEntriesByType('navigation')[0].type,"
        " navigation.activation.navigationType, history.length, document.visibilityState,"
        " navigation.entries().length, new URL(navigation.activation.from.url).pathname,"
        " navigation.activation.entry === navigation.currentEntry]"
    )

    with _open_page(session, first) as page:
        page.evaluate("setTimeout(() => log.push('timeout'), 500); window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page) == PageNavigation(url=second, status=200)
        # The timer's time comes while the cache keeps the page, frozen.
        _wait(page, 900)
        page.evaluate("history.back()")
        # The document comes back with no request, as it was, and thaws: its timer runs once it shows again. Its
        # navigation's entry is the one of its load, and the Navigation API says a traversal activated it.
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        assert page.evaluate(state) == [
            [*_KEPT_AND_BACK, "timeout"],
            1,
            "navigate",
            "traverse",
            2,
            "visible",
            2,
            "/b",
            True,
        ]
        # The Session knows it as the top-level document again.
        page.evaluate("fetch('/after').then(r => r.text())")
    assert without_favicon(server.paths()) == ["/a", "/b", "/after"]
    (after,) = server.headers_of("/after")
    assert ("Referer", first) in after


def test_a_no_store_page_comes_back_unless_a_cookie_of_its_url_changed(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/ns", "<title>NS</title>" + _LOGGING, _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate("window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("[window.marker, log]") == [1, _KEPT_AND_BACK]
        page.evaluate("location.href = '/c'; 0")
        assert _next_document(page).url == third
        # The cache keeps it again, but a cookie of its URL that changes keeps it from coming back, as at Chrome's
        # default level, restore-unless-cookie-change: the traversal asks the server again.
        page.evaluate("document.cookie = 'c=1; path=/'; history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("[window.marker ?? null, sessionStorage.hide, log]") == [
            None,
            "true,true,",
            ["pageshow:false"],
        ]
    assert len(server.headers_of("/ns")) == 2


def test_a_no_store_page_whose_script_had_a_no_store_response_is_not_kept(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/ns", "<title>NS</title>" + _LOGGING, _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    server.route("/fetched", b"", "text/plain", _NO_STORE)

    with _open_page(session, first) as page:
        page.evaluate(
            "fetch('/fetched').then(r => r.text()).then(() => { window.marker = 1; location.href = '/b'; return 0; })"
        )
        assert _next_document(page).url == second
        # It unloads, as a page that the cache does not keep does.
        assert page.evaluate("sessionStorage.hide") == "false,"
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("[window.marker ?? null, log]") == [None, ["pageshow:false"]]
    assert len(server.headers_of("/ns")) == 2


def test_a_no_store_page_whose_script_checked_a_storable_responses_integrity_is_kept(
    session: mitto.Session, server: RecordingServer
) -> None:
    # Blink's ThreadableLoader::ResponseReceived() keeps a page out for a no-store response alone, whatever the
    # integrity check that reads it.
    first = server.page("/ns", "<title>NS</title>" + _LOGGING, _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    server.route("/fetched", b"x", "text/plain")
    integrity = "sha256-" + base64.b64encode(hashlib.sha256(b"x").digest()).decode()

    with _open_page(session, first) as page:
        page.evaluate(
            f"fetch('/fetched', {{integrity: '{integrity}'}}).then(r => r.text())"
            ".then(() => { window.marker = 1; location.href = '/b'; return 0; })"
        )
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("[window.marker, log]") == [1, _KEPT_AND_BACK]
    assert len(server.headers_of("/ns")) == 1


@pytest.mark.parametrize(("location", "kept"), [(True, True), (False, False)], ids=["redirect", "no-location"])
def test_a_no_store_redirect_that_a_manual_fetch_stops_at_keeps_a_no_store_page_in(
    session: mitto.Session, server: RecordingServer, location: bool, kept: bool
) -> None:
    # Blink's FetchManager::Loader::WillFollowRedirect() makes the response of a redirect that mode manual stops at, so
    # ThreadableLoader::ResponseReceived(), which keeps a page out for no-store, never sees it. A 302 without a Location
    # is no redirect to //net, and comes to ResponseReceived() as any response does.
    first = server.page("/ns", "<title>NS</title>" + _LOGGING, _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    server.routes["/redirect"] = Route(b"", 302, [*_NO_STORE, *([("Location", "/b")] if location else [])])

    with _open_page(session, first) as page:
        page.evaluate(
            "fetch('/redirect', {redirect: 'manual'})"
            ".then(r => { window.marker = r.type; location.href = '/b'; return 0; })"
        )
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=kept)
        assert page.evaluate("window.marker ?? null") == ("opaqueredirect" if kept else None)
    assert len(server.headers_of("/ns")) == (1 if kept else 2)


def test_a_traversal_into_the_browsing_instance_of_the_page_it_leaves_does_not_keep_that_page(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/ns", "<title>NS</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>" + _LOGGING)
    third = server.page("/c", "<title>C</title>" + _LOGGING)
    server.route("/fetched", b"", "text/plain", _NO_STORE)

    with _open_page(session, first) as page:
        # The cache keeps no such first page, so the second shares its browsing instance.
        page.evaluate("fetch('/fetched').then(r => r.text()).then(() => { location.href = '/b'; return 0; })")
        assert _next_document(page).url == second
        page.evaluate("window.marker = 1; history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        # The traversal's document went into the browsing instance of its entry, the second page's, which unloaded,
        # as Chrome does for kBrowsingInstanceNotSwapped.
        assert page.evaluate("sessionStorage.hide") == "false,"
        page.evaluate("history.forward()")
        assert _next_document(page) == PageNavigation(url=second, status=200)
        assert page.evaluate("[window.marker ?? null, log]") == [None, ["pageshow:false"]]
        # A navigation of its own gives the next page a browsing instance of its own, and the cache keeps the second.
        page.evaluate("location.href = '/c'; 0")
        assert _next_document(page).url == third
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=True)
        assert page.evaluate("[log, sessionStorage.hide]") == [_KEPT_AND_BACK, "false,true,true,"]


_READY = "parent.postMessage('ready', '*');"
_NO_STORE_ANSWER = "fetch('/kept-out').then(r => r.text()).then(() => { " + _READY + " });"


@pytest.mark.parametrize(
    ("page_headers", "frame_script", "frame_headers", "allow", "of_another_origin", "swapped"),
    [
        pytest.param([], _READY, [], "", False, True, id="nothing"),
        # The seed deprecates unload, which a page may allow to a frame that allows it too.
        pytest.param(
            [("Permissions-Policy", "unload=*")],
            "addEventListener('unload', () => {});" + _READY,
            [("Permissions-Policy", "unload=(self)")],
            "unload",
            False,
            False,
            id="unload-listener",
        ),
        pytest.param(
            [("Permissions-Policy", "unload=*")],
            "const f = () => {}; addEventListener('unload', f); removeEventListener('unload', f);" + _READY,
            [("Permissions-Policy", "unload=(self)")],
            "unload",
            False,
            True,
            id="removed-unload-listener",
        ),
        pytest.param([], "window.stop();" + _READY, [], "", False, False, id="stopped-parser"),
        pytest.param(
            [],
            "navigator.credentials.get({otp: {transport: ['sms']}}).catch(() => {});" + _READY,
            [],
            "",
            False,
            False,
            id="web-otp",
        ),
        # A no-store answer counts only in a no-store page, and only in a frame of the page's origin.
        pytest.param(_NO_STORE, _NO_STORE_ANSWER, [], "", False, False, id="no-store-answer"),
        pytest.param(_NO_STORE, _NO_STORE_ANSWER, [], "", True, True, id="no-store-answer-of-another-origin"),
        pytest.param([], _NO_STORE_ANSWER, [], "", False, True, id="no-store-answer-in-a-page-of-another-response"),
    ],
)
def test_a_frame_s_sticky_reason_keeps_the_next_page_in_the_browsing_instance(
    session: mitto.Session,
    server: RecordingServer,
    page_headers: list[tuple[str, str]],
    frame_script: str,
    frame_headers: list[tuple[str, str]],
    allow: str,
    of_another_origin: bool,
    swapped: bool,
) -> None:
    first = server.page("/a", "<title>A</title>", page_headers)
    second = server.page("/b", "<title>B</title>" + _LOGGING)

    with RecordingServer() as other:
        frame_server = other if of_another_origin else server
        frame = frame_server.page("/frame", f"<script>{frame_script}</script><p>after</p>", frame_headers)
        frame_server.route("/kept-out", b"x", "text/plain", _NO_STORE)
        with _open_page(session, first) as page:
            page.evaluate(
                "new Promise(r => { addEventListener('message', () => r());"
                f" const f = document.createElement('iframe'); f.allow = '{allow}'; f.src = '{frame}';"
                " document.body.append(f); }).then(() => { location.href = '/b'; return 0; })"
            )
            assert _next_document(page).url == second
            page.evaluate("window.marker = 1; history.back()")
            assert _next_document(page).url == first
            # Chrome's browser gives the second page a browsing instance of its own only where every document of the
            # first page's frame tree lets the cache keep it, so only then does the cache keep the second page as the
            # traversal goes back into the first page's browsing instance.
            assert page.evaluate("sessionStorage.hide") == ("true," if swapped else "false,")
            page.evaluate("history.forward()")
            assert _next_document(page) == PageNavigation(url=second, status=200, restored=swapped)
            assert page.evaluate("window.marker ?? null") == (1 if swapped else None)


_NO_STORE_FETCH = "w.fetch('/kept-out').then(r => r.text())"
_WEB_OTP = (
    "(w.navigator.credentials.get({otp: {transport: ['sms']}}).catch(() => {}), new Promise(r => setTimeout(r, 100)))"
)


@pytest.mark.parametrize(
    ("ask", "commits", "swapped"),
    [
        # A frame with no src keeps the about:blank that it commits at once.
        pytest.param(_NO_STORE_FETCH, False, False, id="no-store-answer"),
        pytest.param(_WEB_OTP, False, False, id="web-otp"),
        # A frame's first document of the page's origin takes the window of its initial about:blank, as Blink's does,
        # but not the features that the old document used, as Blink's frame scheduler resets them as it commits.
        pytest.param(_NO_STORE_FETCH, True, True, id="no-store-answer-then-a-document"),
        pytest.param(_WEB_OTP, True, True, id="web-otp-then-a-document"),
    ],
)
def test_what_a_frame_s_initial_about_blank_asked_counts_no_more_once_its_first_document_commits(
    session: mitto.Session, server: RecordingServer, ask: str, commits: bool, swapped: bool
) -> None:
    first = server.page("/a", "<title>A</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>" + _LOGGING)
    held = threading.Event()
    server.routes["/frame"] = Route(
        f"<script>{_READY}</script><p>after</p>".encode(), headers=[("Content-Type", "text/html")], hold=held
    )
    server.route("/kept-out", b"x", "text/plain", _NO_STORE)

    with _open_page(session, first) as page:
        source = " f.src = '/frame';" if commits else ""
        page.evaluate(
            "(async () => { window.ready = new Promise(r => addEventListener('message', () => r()));"
            f" const f = document.createElement('iframe');{source} document.body.append(f);"
            f" const w = f.contentWindow; await ({ask}); return 0; }})()"
        )
        if commits:
            held.set()
            page.evaluate("window.ready.then(() => 0)", timeout=TIMEOUT_SECONDS)
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("window.marker = 1; history.back()")
        assert _next_document(page).url == first
        assert page.evaluate("sessionStorage.hide") == ("true," if swapped else "false,")
        page.evaluate("history.forward()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=swapped)
        assert page.evaluate("window.marker ?? null") == (1 if swapped else None)


@pytest.mark.parametrize(
    ("then", "swapped"),
    [
        pytest.param("", False, id="nothing"),
        pytest.param(" f.src = 'about:blank';", True, id="about-blank"),
    ],
)
def test_what_a_lazy_frame_s_initial_about_blank_asked_counts_no_more_once_about_blank_commits_at_once(
    session: mitto.Session, server: RecordingServer, then: str, swapped: bool
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>" + _LOGGING)
    held = threading.Event()
    server.routes["/frame"] = Route(b"<p>after</p>", headers=[("Content-Type", "text/html")], hold=held)

    with _open_page(session, first) as page:
        # The lazy frame waits with its navigation until the next rendering opportunity, so about:blank, in the same
        # task, is its first, which commits at once in the window of its initial about:blank, as Blink's does, where
        # Blink's frame scheduler resets the features that the old document used.
        page.evaluate(
            "(() => { const f = window.f = document.createElement('iframe'); f.loading = 'lazy'; f.src = '/frame';"
            " document.body.append(f); const w = f.contentWindow; w.expando = 1;"
            f" w.navigator.credentials.get({{otp: {{transport: ['sms']}}}}).catch(() => {{}});{then} return 0; }})()"
        )
        assert page.evaluate("f.contentWindow.expando ?? null") == 1
        page.evaluate("location.href = '/b'")
        assert _next_document(page).url == second
        held.set()
        page.evaluate("window.marker = 1; history.back()")
        assert _next_document(page).url == first
        assert page.evaluate("sessionStorage.hide") == ("true," if swapped else "false,")
        page.evaluate("history.forward()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=swapped)
        assert page.evaluate("window.marker ?? null") == (1 if swapped else None)


def test_a_page_of_another_status_is_not_kept(session: mitto.Session, server: RecordingServer) -> None:
    start = server.page("/start", "<title>Start</title>")
    server.routes["/missing"] = Route(
        ("<title>Missing</title>" + _LOGGING).encode(), 404, [("Content-Type", "text/html")]
    )
    missing = server.url("/missing")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, start) as page:
        page.evaluate("location.href = '/missing'; 0")
        assert _next_document(page).url == missing
        page.evaluate("window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        # It unloads, as a page that the cache does not keep does.
        assert page.evaluate("sessionStorage.hide") == "false,"
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=missing, status=404)
        assert page.evaluate("[window.marker ?? null, log]") == [None, ["pageshow:false"]]


def test_the_back_forward_cache_keeps_six_pages(session: mitto.Session, server: RecordingServer) -> None:
    urls = [server.page(f"/p{number}", f"<title>P{number}</title>") for number in range(8)]
    marker = "[location.pathname, window.marker ?? null]"

    with _open_page(session, urls[0]) as page:
        for number in range(1, 8):
            page.evaluate(f"window.marker = 1; location.href = '/p{number}'; 0")
            assert _next_document(page).url == urls[number]
        # The seventh page that it keeps makes it let the oldest go, the first page, which loads anew.
        page.evaluate("history.go(-7)")
        assert _next_document(page) == PageNavigation(url=urls[0], status=200)
        assert page.evaluate(marker) == ["/p0", None]
        # Keeping the last page let the second go, but the third comes back.
        page.evaluate("history.go(2)")
        assert _next_document(page) == PageNavigation(url=urls[2], status=200, restored=True)
        assert page.evaluate(marker) == ["/p2", 1]
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=urls[1], status=200)
        assert page.evaluate(marker) == ["/p1", None]


def test_a_script_that_would_run_in_a_kept_page_evicts_it(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "window.bc = new BroadcastChannel('x'); bc.onmessage = () => log.push('message');"
            " window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        # A message of its channel would run its listener, which a frozen page cannot, so the cache lets it go
        # with no event, as Chrome evicts a page for a BroadcastChannel message.
        page.evaluate("new BroadcastChannel('x').postMessage(1); new Promise(r => setTimeout(r, 500))")
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("[window.marker ?? null, sessionStorage.hide, log]") == [None, "true,", ["pageshow:false"]]


def test_a_kept_page_hears_of_its_request_once_it_comes_back(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()
    server.routes["/held"] = Route(b"late", headers=[("Content-Type", "text/plain")], hold=held)

    with _open_page(session, first) as page:
        page.evaluate(
            "fetch('/held').then(r => r.text()).then(t => log.push('fetched:' + t)); window.marker = 1;"
            " setTimeout(() => { location.href = '/b'; }, 200); 0"
        )
        assert _next_document(page).url == second
        # The response comes while the cache keeps the page, which hears of it once it shows again, as Chrome's
        # loaders hold what comes for a frozen page.
        assert server.wait_for_path("/held")
        held.set()
        _wait(page, 500)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "fetched:late"]]


def test_a_freeze_listener_can_use_its_document_before_the_page_is_kept(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "document.cookie = 'k=1; path=/';"
            " document.addEventListener('freeze', () => log.push('cookie:' + document.cookie));"
            " window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("[window.marker, log]") == [
            1,
            [
                "pageshow:false",
                "pagehide:true",
                "visibilitychange:hidden",
                "freeze",
                "cookie:k=1",
                "resume",
                "visibilitychange:visible",
                "pageshow:true",
            ],
        ]


def test_a_restored_page_uses_its_storage_and_has_pagereveal_before_its_frames(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page(
        "/a",
        "<title>A</title>"
        + _LOGGING
        + """<script>
addEventListener('pagereveal', () => log.push('pagereveal'));
addEventListener('pageshow', e => {
  if (!e.persisted) return;
  requestAnimationFrame(() => log.push('raf'));
  caches.keys().then(keys => log.push('caches:' + keys.length));
});
</script>""",
    )
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        # The page's own first pagereveal comes with its first frame, which may come after the page has opened.
        page.evaluate(
            "new Promise(resolve => {"
            " if (log.includes('pagereveal')) { resolve(0); }"
            " else { addEventListener('pagereveal', () => resolve(0), {once: true}); } })",
            timeout=TIMEOUT_SECONDS,
        )
        page.evaluate("log.length = 0; window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        # What the page's frame and its cache storage say of themselves, whenever they do.
        page.evaluate(
            "new Promise(resolve => { const look = () =>"
            " log.includes('raf') && log.some(entry => entry.startsWith('caches:'))"
            " ? resolve(0) : setTimeout(look, 10); look(); })",
            timeout=TIMEOUT_SECONDS,
        )
        # The page's cache storage is its own again, and pagereveal comes in its first frame, before the frame's
        # callbacks, as Chrome enqueues it once the page shows.
        assert page.evaluate("[window.marker, log.filter(entry => entry != 'caches:0'), log.includes('caches:0')]") == [
            1,
            [
                "pagehide:true",
                "visibilitychange:hidden",
                "freeze",
                "resume",
                "visibilitychange:visible",
                "pageshow:true",
                "pagereveal",
                "raf",
            ],
            True,
        ]


def test_a_signal_that_times_out_while_its_page_is_kept_aborts_once_it_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "AbortSignal.timeout(300).addEventListener('abort', () => log.push('signal'));"
            " window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        # Its time comes while the cache keeps the page, frozen.
        _wait(page, 900)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "signal"]]


def test_a_keepalive_request_outlives_the_eviction_of_its_page(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()
    server.routes["/keep"] = Route(b"", 302, [("Location", "/kept-after")], hold=held)
    server.route("/kept-after", b"kept", "text/plain")

    with _open_page(session, first) as page:
        page.evaluate(
            "window.bc = new BroadcastChannel('x'); bc.onmessage = () => 0;"
            " fetch('/keep', {keepalive: true}).catch(() => 0); window.marker = 1;"
            " setTimeout(() => { location.href = '/b'; }, 200); 0"
        )
        assert _next_document(page).url == second
        # A message of the channel evicts the page, whose keepalive request goes on, as at an unload.
        page.evaluate("new BroadcastChannel('x').postMessage(1); new Promise(r => setTimeout(r, 400))")
        held.set()
        assert server.wait_for_path("/kept-after")
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("window.marker ?? null") is None


def test_a_keepalive_redirect_that_waits_in_a_kept_page_goes_on_as_the_page_is_evicted(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()
    redirected = threading.Event()
    written = threading.Event()
    server.routes["/keep"] = Route(b"", 302, [("Location", "/big")], hold=held, written=redirected)
    server.routes["/big"] = Route(
        b"x" * (32 * 1024 * 1024), headers=[("Content-Type", "application/octet-stream")], written=written
    )

    with _open_page(session, first) as page:
        page.evaluate(
            "window.bc = new BroadcastChannel('x'); bc.onmessage = () => 0;"
            " fetch('/keep', {keepalive: true}).catch(() => 0);"
            " setTimeout(() => { location.href = '/b'; }, 200); 0"
        )
        assert _next_document(page).url == second
        # The redirect comes while the page is in the cache, whose frozen window holds it, as Blink's loaders buffer
        # what comes while their frame is frozen: the Session has had it for some time once the server has written it.
        held.set()
        assert redirected.wait(TIMEOUT_SECONDS)
        _wait(page, 400)
        assert not server.wait_for_path("/big", timeout=0)
        # Evicted, the page lets the request go without an answer, and the Session follows the redirect itself and
        # reads the body that it leads to to its end, as Chrome's browser finishes a keepalive request without its
        # renderer.
        page.evaluate("new BroadcastChannel('x').postMessage(1); 0")
        assert server.wait_for_path("/big")
        assert written.wait(TIMEOUT_SECONDS)


def test_a_kept_page_sends_its_deferred_requests_as_it_goes_in(session: mitto.Session, server: RecordingServer) -> None:
    # Chrome 157's FetchLaterManager sends each as its context enters the cache, once the next page has been asked for,
    # where send_on_enter_bfcache is on by default, and the page that comes back says it was activated.
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    server.route("/soon", b"", "text/plain")
    server.route("/later", b"", "text/plain")

    with _open_page(session, first) as page:
        page.evaluate(
            "window.later = fetchLater('/later', {activateAfter: 600000});"
            " window.soon = fetchLater('/soon', {activateAfter: 0}); 0"
        )
        assert server.wait_for_path("/soon")
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        assert server.wait_for_path("/later")
        assert [path for path in server.paths() if path in ("/soon", "/b", "/later")] == ["/soon", "/b", "/later"]
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("[log.at(-1), later.activated, soon.activated]") == ["pageshow:true", True, True]


def test_a_traversal_lets_the_kept_pages_of_the_browsing_instance_it_goes_into_go(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/ns", "<title>NS</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>" + _LOGGING)
    third = server.page("/c", "<title>C</title>")
    server.route("/fetched", b"", "text/plain", _NO_STORE)

    with _open_page(session, first) as page:
        # The first page is none that the cache keeps, so the second shares its browsing instance, and is kept in
        # it, as the third page gets one of its own.
        page.evaluate("fetch('/fetched').then(r => r.text()).then(() => { location.href = '/b'; return 0; })")
        assert _next_document(page).url == second
        page.evaluate("window.marker = 1; location.href = '/c'; 0")
        assert _next_document(page).url == third
        # A traversal past the second page to the first puts a new document in the browsing instance that the
        # second shares, which goes, as Chrome evicts a page for kConflictingBrowsingInstance.
        page.evaluate("history.go(-2)")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        page.evaluate("history.forward()")
        assert _next_document(page) == PageNavigation(url=second, status=200)
        assert page.evaluate("[window.marker ?? null, log]") == [None, ["pageshow:false"]]


def test_a_restored_page_s_activation_comes_from_the_entry_of_the_page_it_left(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        # The entry that it came from is the very object that entries() gives for it.
        assert page.evaluate(
            "[navigation.activation.from === navigation.entries()[1], navigation.activation.from.index,"
            " navigation.entries().length]"
        ) == [True, 1, 2]


def test_a_restore_goes_on_though_a_listener_prunes_its_entry(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")
    state = (
        "[location.pathname + location.search, window.marker ?? null,"
        " navigation.entries().map(entry => new URL(entry.url).pathname + new URL(entry.url).search),"
        " navigation.currentEntry.index]"
    )
    push = (
        "navigation.addEventListener('navigate', event => {"
        " if (event.navigationType == 'traverse') history.pushState(null, '', '?pushed'); }); history.forward(); 0"
    )

    with _open_page(session, first) as page:
        page.evaluate("window.marker = 'A'; location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("window.marker = 'B'; history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        # The forward traversal's navigate listener makes an entry, which pruned the kept page's, and the page comes
        # back all the same.
        page.evaluate(push)
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=True)
        assert page.evaluate("window.marker") == "B"
        # The entry it made stays before it, and its document comes back from the cache, as in Chrome.
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first + "?pushed", status=200, restored=True)
        assert page.evaluate(state) == ["/a?pushed", "A", ["/a", "/a?pushed", "/b"], 1]


def test_a_restore_goes_on_after_a_javascript_url_result_that_commits_first(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate("window.marker = 'A'; location.href = '/b'; 0")
        assert _next_document(page).url == second
        # The javascript: URL's result takes the page's place before the traversal's restore comes, as Chrome 157
        # commits it, and its script runs, and the kept page comes back after it all the same.
        page.evaluate(
            "history.back(); location.href = 'javascript:\"<script>sessionStorage.setItem(`result`, `ran`)</script>\"'; 0"
        )
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("[document.title, window.marker, sessionStorage.getItem('result')]") == ["A", "A", "ran"]


def test_a_message_of_another_page_evicts_a_kept_page_whose_origin_the_current_page_left(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    tab = server.page("/tab", "<title>Tab</title>")
    other = server.page("/other", "<title>Other</title>").replace("127.0.0.1", "localhost")

    with _open_page(session, first) as page, _open_page(session, tab) as sender:
        page.evaluate(
            "window.bc = new BroadcastChannel('x'); bc.onmessage = () => log.push('message');"
            f" window.marker = 1; location.href = '{other}'; 0"
        )
        assert _next_document(page).url == other
        # The Page's current document is of another origin, but the kept page of the channel's is let go all the same.
        sender.evaluate("new BroadcastChannel('x').postMessage(1); new Promise(r => setTimeout(r, 400))")
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("window.marker ?? null") is None


def test_a_scheduled_task_of_a_kept_page_runs_once_it_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "scheduler.postTask(() => log.push('task'), {delay: 300}); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 900)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "task"]]


@pytest.mark.parametrize(
    ("change", "expected"),
    [
        ("pushState", ["/a?ph", 3, ["/a", "/a?ph", "/b"]]),
        ("replaceState", ["/a?ph", 2, ["/a?ph", "/b"]]),
    ],
)
def test_what_a_pagehide_listener_of_a_kept_page_does_to_the_history_stays(
    session: mitto.Session, server: RecordingServer, change: str, expected: list[Any]
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            f"addEventListener('pagehide', () => history.{change}({{x: 1}}, '', '?ph'));"
            " window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first + "?ph", status=200, restored=True)
        # The listener's entry is the one that the page is kept at, with its state.
        assert page.evaluate(
            "[window.marker, location.pathname + location.search, history.length,"
            " navigation.entries().map(entry => new URL(entry.url).pathname + new URL(entry.url).search),"
            " history.state]"
        ) == [1, *expected, {"x": 1}]


@pytest.mark.parametrize(
    ("consume", "restored"),
    [
        # A preload that no script's fetch takes.
        (False, True),
        # One that a fetch takes, whose response a script then has.
        (True, False),
    ],
    ids=["unused", "consumed"],
)
def test_a_preload_keeps_a_no_store_page_out_only_once_a_fetch_takes_it(
    session: mitto.Session, server: RecordingServer, consume: bool, restored: bool
) -> None:
    first = server.page("/ns", "<title>NS</title>" + _LOGGING, _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    server.route("/preloaded", b"", "text/plain", _NO_STORE)
    take = "fetch('/preloaded').then(r => r.text())" if consume else "Promise.resolve()"

    with _open_page(session, first) as page:
        page.evaluate(
            "const link = document.createElement('link'); link.rel = 'preload'; link.as = 'fetch';"
            " link.href = '/preloaded'; link.crossOrigin = 'anonymous'; document.head.append(link);"
            f" new Promise(r => setTimeout(r, 300)).then(() => {take}).then(() => {{"
            " window.marker = 1; location.href = '/b'; return 0; })"
        )
        assert _next_document(page).url == second
        assert page.evaluate("sessionStorage.hide") == ("true," if restored else "false,")
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=restored)
        assert page.evaluate("window.marker ?? null") == (1 if restored else None)


def test_scheduled_tasks_of_a_kept_page_run_by_priority_once_it_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "addEventListener('pagehide', () => {"
            # The background task is due first, while the cache keeps the page.
            " scheduler.postTask(() => log.push('background'), {priority: 'background', delay: 10});"
            " scheduler.postTask(() => log.push('user-blocking'), {priority: 'user-blocking', delay: 300});"
            " const controller = new AbortController();"
            " scheduler.postTask(() => log.push('aborted'), {signal: controller.signal}).catch(() => {});"
            " controller.abort(); }); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 900)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "user-blocking", "background"]]


def test_what_a_freeze_listener_asks_is_answered_once_its_page_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    ask = (
        "addEventListener('unhandledrejection', event => { log.push('unhandled'); event.preventDefault(); });"
        "document.addEventListener('freeze', () => {"
        " cookieStore.getAll().then(() => log.push('getAll'));"
        " cookieStore.set('x', '1').then(() => log.push('set'));"
        " navigator.locks.query().then(() => log.push('query'));"
        " navigator.permissions.query({name: 'geolocation'}).then(() => log.push('permission'));"
        " chrome.app.installState(() => log.push('installState'));"
        " Promise.reject('no'); });"
    )

    with _open_page(session, first) as page:
        # An answer that came before leaves nothing that keeps the page out.
        page.evaluate("navigator.storage.estimate().then(() => 0)")
        page.evaluate(f"{ask} window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        _wait(page, 400)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 400)
        marker, log = page.evaluate("[window.marker, log]")
        assert marker == 1
        assert log[: len(_KEPT_AND_BACK)] == _KEPT_AND_BACK
        # The answers come in the order in which the browser gives them, which differs by the API.
        assert sorted(log[len(_KEPT_AND_BACK) :]) == [
            "getAll",
            "installState",
            "permission",
            "query",
            "set",
            "unhandled",
        ]


def test_a_restored_page_has_its_window_name_again(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>").replace("127.0.0.1", "localhost")

    with _open_page(session, first) as page:
        page.evaluate(
            "window.name = 'A'; addEventListener('pageshow', () => { window.shown = name; });"
            f" location.href = '{second}'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("window.name = 'B'; history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("[window.shown, window.name]") == ["A", "A"]


def test_a_page_kept_at_an_entry_that_an_earlier_document_made_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    within = server.url("/a2")
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate("history.pushState(1, '', '/a2'); location.href = '/b'; 0")
        assert _next_document(page).url == second
        # A new document takes the first entry, as the cache kept the one before it at the second, and goes there.
        page.evaluate("history.go(-2)")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        page.evaluate("window.marker = 3; history.forward(); new Promise(r => { onpopstate = r; }).then(() => 0)")
        assert page.evaluate("[location.pathname, window.marker]") == ["/a2", 3]
        page.evaluate("location.href = '/c'; 0")
        assert _next_document(page).url == third
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=within, status=200, restored=True)
        assert page.evaluate("[location.pathname, window.marker, history.state, log]") == [
            "/a2",
            3,
            1,
            _KEPT_AND_BACK,
        ]


_ENTRIES = (
    "[location.pathname + location.search + location.hash, window.marker ?? null, history.length,"
    " navigation.entries().map(entry => entry.url.slice(new URL(entry.url).origin.length)),"
    " navigation.currentEntry.index]"
)


@pytest.mark.parametrize(
    ("ask", "kept"),
    [
        ("history.pushState(1, '', '?asked')", False),
        ("history.replaceState(1, '', '?asked')", False),
        ("location.hash = 'asked'", False),
        ("location.href = '/asked'", False),
        ("navigation.updateCurrentEntry({state: 5})", True),
        # Nothing lies before its entry, so the browser hears nothing of it.
        ("history.back()", True),
    ],
)
def test_what_a_freeze_listener_asks_of_the_history_lets_its_page_go(
    session: mitto.Session, server: RecordingServer, ask: str, kept: bool
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            f"document.addEventListener('freeze', () => {{ {ask}; }}); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        # Chrome's browser has the page in its cache as it freezes, ignores what it asks, and evicts it.
        assert page.evaluate(_ENTRIES) == ["/b", None, 2, ["/a", "/b"], 1]
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=kept)
        assert page.evaluate(_ENTRIES) == ["/a", 1 if kept else None, 2, ["/a", "/b"], 0]


@pytest.mark.parametrize(
    ("ask", "kept"),
    [
        ("history.pushState(1, '', '?asked')", False),
        ("history.replaceState(1, '', '?asked')", False),
        ("location.hash = 'asked'", False),
        ("location.href = '/asked'", False),
        ("history.back()", False),
        ("navigation.updateCurrentEntry({state: 5})", True),
    ],
)
def test_what_a_page_asks_of_the_history_as_a_restore_takes_its_place_lets_it_go(
    session: mitto.Session, server: RecordingServer, ask: str, kept: bool
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate("window.marker = 'A'; location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate(f"window.marker = 'B'; addEventListener('pagehide', () => {{ {ask}; }}); history.back(); 0")
        # Chrome's browser has committed the restore already, and the page that leaves is in its cache.
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate(_ENTRIES) == ["/a", "A", 2, ["/a", "/b"], 0]
        page.evaluate("history.forward()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=kept)
        assert page.evaluate(_ENTRIES) == ["/b", "B" if kept else None, 2, ["/a", "/b"], 1]


def test_a_fragment_that_a_pagehide_listener_of_a_kept_page_goes_to_stays(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "addEventListener('pagehide', () => { location.hash = 'x'; }); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first + "#x", status=200, restored=True)
        assert page.evaluate(_ENTRIES) == ["/a#x", 1, 3, ["/a", "/a#x", "/b"], 1]


def test_a_freeze_listener_sends_keepalive_requests_only(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    server.route("/kept", b"k", "text/plain")
    ask = (
        "document.addEventListener('freeze', () => {"
        " fetch('/fetched').then(() => log.push('fetched'), error => log.push(error.message));"
        " fetch('data:text/plain,x').then(() => log.push('data'), error => log.push('data: ' + error.name));"
        " const script = document.createElement('script'); script.onerror = () => log.push('script');"
        " script.src = '/script'; document.head.append(script);"
        " fetch('/kept', {keepalive: true}).then(() => log.push('kept')); });"
    )

    with _open_page(session, first) as page:
        page.evaluate(f"{ask} window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        assert server.wait_for_path("/kept")
        _wait(page, 200)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 200)
        marker, log = page.evaluate("[window.marker, log]")
        assert marker == 1
        assert log[: len(_KEPT_AND_BACK)] == _KEPT_AND_BACK
        assert sorted(log[len(_KEPT_AND_BACK) :]) == ["Failed to fetch", "data: TypeError", "kept", "script"]
        refused = [message.text for message in page.console_messages if "onfreeze" in message.text]
        assert refused == [
            f"Only fetch keepalive is allowed during onfreeze: {url}"
            for url in (server.url("/fetched"), "data:text/plain,x", server.url("/script"))
        ]
    assert without_favicon(server.paths()) == ["/a", "/b", "/kept"]


@pytest.mark.parametrize(
    ("script", "kept"),
    [
        ("const x = new XMLHttpRequest(); x.open('GET', '/no-store'); x.onloadend = go; x.send();", False),
        ("const x = new XMLHttpRequest(); x.open('GET', '/no-store', false); x.send(); go();", False),
        (
            "const link = document.createElement('link'); link.rel = 'preload'; link.as = 'fetch';"
            " link.href = '/no-store'; link.crossOrigin = 'anonymous'; document.head.append(link);"
            " setTimeout(() => { const x = new XMLHttpRequest(); x.open('GET', '/no-store'); x.onloadend = go;"
            " x.send(); }, 300);",
            False,
        ),
        # Its progress events end just before the navigation, which leaves nothing that runs in the kept page.
        ("const x = new XMLHttpRequest(); x.open('GET', '/storable'); x.onloadend = go; x.send();", True),
    ],
    ids=["asynchronous", "synchronous", "preloaded", "storable"],
)
def test_an_xml_http_request_s_no_store_response_keeps_a_no_store_page_out(
    session: mitto.Session, server: RecordingServer, script: str, kept: bool
) -> None:
    # Blink's ThreadableLoader::ResponseReceived() keeps a page out for an XMLHttpRequest's response as for a fetch()'s.
    first = server.page("/ns", "<title>NS</title>" + _LOGGING, _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    server.route("/no-store", b"", "text/plain", _NO_STORE)
    server.route("/storable", b"abc", "text/plain")

    with _open_page(session, first) as page:
        page.evaluate(f"const go = () => {{ window.marker = 1; location.href = '/b'; }}; {script} 0")
        assert _next_document(page).url == second
        assert page.evaluate("sessionStorage.hide") == ("true," if kept else "false,")
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=kept)
        assert page.evaluate("window.marker ?? null") == (1 if kept else None)


def test_a_freeze_listener_s_xml_http_requests_fail_once_its_page_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    ask = (
        "const watch = (x, tag) => { for (const type of ['readystatechange', 'loadstart', 'error', 'load', 'loadend'])"
        " x.addEventListener(type, () => log.push(`${tag} ${type} ${x.readyState}`)); return x; };"
        "document.addEventListener('freeze', () => {"
        " const x = watch(new XMLHttpRequest(), 'async'); x.open('POST', '/async'); x.send('a');"
        " const y = watch(new XMLHttpRequest(), 'sync'); y.open('GET', '/sync', false);"
        " try { y.send(); } catch (e) { log.push(`sync threw ${e.name}: ${e.message}`); } });"
    )

    with _open_page(session, first) as page:
        page.evaluate(f"{ask} window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        _wait(page, 200)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 200)
        # The asynchronous one fails from a task that waits for its page to come back, and the synchronous one at
        # once, as ResourceFetcher refuses both.
        assert page.evaluate("[window.marker, log]") == [
            1,
            [
                *_KEPT_AND_BACK[:4],
                "async readystatechange 1",
                "async loadstart 1",
                "sync readystatechange 1",
                "sync threw NetworkError: Failed to execute 'send' on 'XMLHttpRequest': Failed to load"
                f" '{server.url('/sync')}'.",
                *_KEPT_AND_BACK[4:],
                "async readystatechange 4",
                "async error 4",
                "async loadend 4",
            ],
        ]
        refused = [message.text for message in page.console_messages if "onfreeze" in message.text]
        assert refused == [
            f"Only fetch keepalive is allowed during onfreeze: {server.url(path)}" for path in ("/async", "/sync")
        ]
    assert without_favicon(server.paths()) == ["/a", "/b"]


# What sets the timeout of the request `x` as its page freezes, which falls due 300 ms later, as the timeout counts from
# send(), so that how long the navigation takes before decides nothing.
_TIMEOUT_AS_IT_FREEZES = (
    "const sent = performance.now();"
    " document.addEventListener('freeze', () => { x.timeout = Math.ceil(performance.now() - sent) + 300; });"
)


def test_an_xml_http_request_s_timeout_waits_while_its_page_is_kept(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()
    server.routes["/held"] = Route(b"late", headers=[("Content-Type", "text/plain")], hold=held)

    try:
        with _open_page(session, first) as page:
            page.evaluate(
                "const x = new XMLHttpRequest(); for (const type of ['readystatechange', 'timeout', 'loadend'])"
                " x.addEventListener(type, () => log.push(`${type} ${x.readyState}`)); x.open('GET', '/held');"
                f" x.send(); {_TIMEOUT_AS_IT_FREEZES} window.marker = 1; location.href = '/b'; 0"
            )
            assert _next_document(page).url == second
            # Its time comes while the cache keeps the page, and it fires once the page shows again.
            _wait(page, 700)
            page.evaluate("history.back()")
            assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
            _wait(page, 100)
            assert page.evaluate("[window.marker, log]") == [
                1,
                [
                    "pageshow:false",
                    "readystatechange 1",
                    *_KEPT_AND_BACK[1:],
                    "readystatechange 4",
                    "timeout 4",
                    "loadend 4",
                ],
            ]
    finally:
        held.set()


@pytest.mark.parametrize(
    ("timeout", "ending"),
    [
        # Due after the response has come: the response ends the request.
        (_TIMEOUT_AS_IT_FREEZES, ["readystatechange 2", "readystatechange 3", "readystatechange 4", "load 4"]),
        # Due already as the page freezes, which a task of no delay waits for: the timeout ends it. The page
        # navigates 50 ms after send(), as the Chrome probe did, since a local navigation may take less than 1 ms.
        (
            "const due = performance.now() + 50; while (performance.now() < due);"
            " document.addEventListener('freeze', () => { x.timeout = 1; });",
            ["readystatechange 4", "timeout 4"],
        ),
    ],
    ids=["due-after-the-response", "due-as-the-page-freezes"],
)
def test_what_ends_a_request_whose_response_came_while_its_page_was_kept(
    session: mitto.Session, server: RecordingServer, timeout: str, ending: list[str]
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()
    server.routes["/held"] = Route(b"late", headers=[("Content-Type", "text/plain")], hold=held)

    try:
        with _open_page(session, first) as page:
            page.evaluate(
                "const x = new XMLHttpRequest();"
                " for (const type of ['readystatechange', 'load', 'timeout', 'loadend'])"
                " x.addEventListener(type, () => log.push(`${type} ${x.readyState}`)); x.open('GET', '/held');"
                f" x.send(); {timeout} window.marker = 1; location.href = '/b'; 0"
            )
            assert _next_document(page).url == second
            # The response comes while the cache keeps the page.
            assert server.wait_for_path("/held")
            held.set()
            _wait(page, 900)
            page.evaluate("history.back()")
            assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
            _wait(page, 100)
            assert page.evaluate("[window.marker, log]") == [
                1,
                ["pageshow:false", "readystatechange 1", *_KEPT_AND_BACK[1:], *ending, "loadend 4"],
            ]
    finally:
        held.set()


def test_an_upload_s_progress_waits_while_its_page_is_kept(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    # The server takes the rest of the body only once the cache keeps the page, so the progress of all that it takes,
    # and the response, come while the page is kept.
    reading = threading.Event()
    server.routes["/upload"] = Route(b"ok", headers=[("Content-Type", "text/plain")], read_hold=reading)

    try:
        with _open_page(session, first) as page:
            page.evaluate(
                "const x = new XMLHttpRequest(); window.done = new Promise(r => x.addEventListener('loadend', r));"
                " x.upload.addEventListener('progress', () => log.push('upload progress'));"
                " x.upload.addEventListener('loadend', () => log.push('upload loadend'));"
                " x.addEventListener('loadend', () => log.push('loadend ' + x.status)); x.open('POST', '/upload');"
                " x.send(new Uint8Array(8000000)); setTimeout(() => { window.marker = 1; location.href = '/b'; }, 100);"
                " 0"
            )
            assert _next_document(page).url == second
            reading.set()
            assert server.wait_for_path("/upload")
            _wait(page, 300)
            page.evaluate("history.back()")
            assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
            page.evaluate("done.then(() => 0)")
            marker, log = page.evaluate("[window.marker, log]")
    finally:
        reading.set()
    # What came of the upload while the page was kept comes once it shows again, as in Chrome.
    after = log[log.index("pageshow:true") + 1 :]
    assert marker == 1
    assert "upload progress" in after
    assert after[-2:] == ["upload loadend", "loadend 200"]
    assert set(after[:-2]) == {"upload progress"}


def test_the_performance_timeline_has_the_visibility_of_a_kept_page(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    names = "performance.getEntriesByType('visibility-state').map(entry => entry.name).join()"

    with _open_page(session, first) as page:
        page.evaluate(
            f"window.states = []; addEventListener('pagehide', () => states.push({names}));"
            f" document.addEventListener('visibilitychange', () => states.push({names})); location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate(
            "[states, performance.getEntriesByType('visibility-state').map(entry => [entry.startTime > 0,"
            " entry.duration])]"
        ) == [["visible", "visible,hidden", "visible,hidden,visible"], [[False, 0], [True, 0], [True, 0]]]


def test_a_page_whose_scripts_never_read_its_timeline_has_its_visibility_too(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate(
            "performance.getEntriesByType('visibility-state').map(entry => [entry.name, entry.startTime > 0])"
        ) == [["visible", False], ["hidden", True], ["visible", True]]


def test_a_watch_that_a_resume_listener_clears_hears_no_timeout_that_waited(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        # Headless Chrome denies the permission before any timeout, so the values here are those of Blink's
        # Geolocation::clearWatch().
        page.evaluate(
            "const watch = () => navigator.geolocation.watchPosition(() => {}, () => log.push('timeout'),"
            " {timeout: 300}); const cleared = watch(); watch();"
            " document.addEventListener('resume', () => navigator.geolocation.clearWatch(cleared));"
            " location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 600)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        assert page.evaluate("log") == [*_KEPT_AND_BACK, "timeout"]


def test_the_first_of_a_kept_page_s_responses_can_cancel_the_next(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()
    for path in ("/1", "/2"):
        server.routes[path] = Route(b"x", headers=[("Content-Type", "text/plain")], hold=held)

    with _open_page(session, first) as page:
        page.evaluate(
            "const controller = new AbortController();"
            " fetch('/1').then(() => { log.push('first'); controller.abort(); });"
            " fetch('/2', {signal: controller.signal}).then(() => log.push('second'), error => log.push(error.name));"
            " window.marker = 1; setTimeout(() => { location.href = '/b'; }, 200); 0"
        )
        assert _next_document(page).url == second
        assert server.wait_for_path("/1")
        assert server.wait_for_path("/2")
        held.set()
        _wait(page, 500)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 200)
        # Chrome's loaders go in no order, so it may be the other way round there, but each flushes its response in a
        # task of its own.
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "first", "AbortError"]]


@pytest.mark.parametrize(
    ("size", "kept"),
    [
        # More than the Session sends without credit.
        (300_000, True),
        # More than BackForwardCacheBufferLimitTracker lets a process buffer.
        (1_100_000, False),
    ],
)
def test_a_body_that_comes_while_its_page_is_kept_waits_up_to_a_limit(
    session: mitto.Session, server: RecordingServer, size: int, kept: bool
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()
    server.routes["/big"] = Route(b"x" * size, headers=[("Content-Type", "text/plain")], hold=held)

    with _open_page(session, first) as page:
        page.evaluate(
            "fetch('/big').then(r => r.text()).then(text => log.push(text.length)); window.marker = 1;"
            " setTimeout(() => { location.href = '/b'; }, 200); 0"
        )
        assert _next_document(page).url == second
        assert server.wait_for_path("/big")
        held.set()
        _wait(page, 1000)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=kept)
        _wait(page, 300)
        assert page.evaluate("[window.marker ?? null, log]") == (
            [1, [*_KEPT_AND_BACK, size]] if kept else [None, ["pageshow:false"]]
        )


@pytest.mark.parametrize(
    ("ask", "persisted", "kept"),
    [
        # A request that its signal refuses reaches no service.
        ("navigator.credentials.get({otp: {transport: ['sms']}, signal: AbortSignal.abort()})", True, True),
        # WebOTP and the password store keep a page out for good.
        ("navigator.credentials.get({otp: {transport: ['sms']}})", False, False),
        ("navigator.credentials.get({password: true})", False, False),
        # A WebAuthn request keeps it out while the browser has it, as it asks once the page has frozen.
        ("navigator.credentials.get({publicKey: {challenge: new Uint8Array(16)}})", True, False),
        (
            "{ const controller = new AbortController(); addEventListener('pagehide', () => controller.abort());"
            " navigator.credentials.get({signal: controller.signal, publicKey: {challenge: new Uint8Array(16)}})"
            ".catch(() => {}); } Promise.resolve()",
            True,
            True,
        ),
    ],
    ids=["aborted-otp", "otp", "password", "public-key", "aborted-public-key"],
)
def test_a_credential_request_keeps_a_page_out(
    session: mitto.Session, server: RecordingServer, ask: str, persisted: bool, kept: bool
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING).replace("127.0.0.1", "localhost")
    second = server.page("/b", "<title>B</title>").replace("127.0.0.1", "localhost")

    with _open_page(session, first) as page:
        page.evaluate(f"{ask}.catch(() => {{}}); new Promise(r => setTimeout(r, 100)).then(() => 0)")
        page.evaluate("window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        assert page.evaluate("sessionStorage.hide") == ("true," if persisted else "false,")
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=kept)
        assert page.evaluate("window.marker ?? null") == (1 if kept else None)


_CELL = "const cell = new Int32Array(new WebAssembly.Memory({initial: 1, maximum: 1, shared: true}).buffer);"


def test_a_promise_that_v8_settles_while_its_page_is_kept_has_its_reactions_as_it_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        # V8 settles the promise itself once the wait's time is up, on the page's own thread.
        page.evaluate(
            f"{_CELL} document.addEventListener('freeze', () => {{"
            " Atomics.waitAsync(cell, 0, 0, 100).value.then(value => { log.push(value); localStorage.settled = 'yes'; });"
            " }); document.addEventListener('resume', () => Promise.resolve().then(() => log.push('resumed')));"
            " localStorage.clear(); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 500)
        # The page's agent runs no microtask while it is frozen.
        assert page.evaluate("localStorage.settled ?? null") is None
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("[window.marker, log]") == [
            1,
            [
                "pageshow:false",
                "pagehide:true",
                "visibilitychange:hidden",
                "freeze",
                "timed-out",
                "resume",
                "resumed",
                "visibilitychange:visible",
                "pageshow:true",
            ],
        ]
        # Its microtasks go on as before.
        assert page.evaluate("Promise.resolve(1).then(x => x + 1)") == 2
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("Promise.resolve(log.at(-1)).then(x => x)") == "pageshow:true"


def test_the_reactions_of_a_kept_page_run_in_order_past_what_they_queue(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title><script>window.log = [];</script>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            f"{_CELL} addEventListener('x', () => {{ Promise.resolve().then(() => log.push('inner')); }});"
            " document.addEventListener('freeze', () => {"
            " Atomics.waitAsync(cell, 0, 0, 100).value.then(() => {"
            " log.push('first'); dispatchEvent(new Event('x')); log.push('after the event'); });"
            " Atomics.waitAsync(cell, 0, 0, 120).value.then(() => log.push('second')); });"
            " location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 500)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("log") == ["first", "after the event", "second", "inner"]


def test_a_page_that_goes_takes_the_reactions_that_waited_with_it(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            f"{_CELL} document.addEventListener('freeze', () => {{"
            " Atomics.waitAsync(cell, 0, 0, 50).value.then(() => { localStorage.settled = 'yes'; }); });"
            " localStorage.clear(); window.bc = new BroadcastChannel('x'); bc.onmessage = () => {};"
            " location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 300)
        # The message evicts the page, and its reactions never run.
        page.evaluate("new BroadcastChannel('x').postMessage(1); new Promise(r => setTimeout(r, 300))")
        assert page.evaluate("localStorage.settled ?? null") is None
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("localStorage.settled ?? null") is None


@pytest.mark.parametrize(
    ("before", "after", "expected"),
    [
        # What waited in a queue comes before what a pageshow listener posts, and what was delayed after it.
        ("scheduler.postTask(() => log.push('old'))", "scheduler.postTask(() => log.push('new'))", ["old", "new"]),
        (
            "scheduler.yield().then(() => log.push('old'))",
            "scheduler.yield().then(() => log.push('new'))",
            ["old", "new"],
        ),
        ("setTimeout(() => log.push('old'), 0)", "setTimeout(() => log.push('new'), 0)", ["old", "new"]),
        ("channel.port2.postMessage('old')", "channel.port2.postMessage('new')", ["old", "new"]),
        (
            "AbortSignal.timeout(0).onabort = () => log.push('old')",
            "setTimeout(() => log.push('new'), 0)",
            ["old", "new"],
        ),
        (
            "AbortSignal.timeout(50).onabort = () => log.push('old')",
            "setTimeout(() => log.push('new'), 0)",
            ["new", "old"],
        ),
        (
            "scheduler.postTask(() => log.push('old'), {delay: 100})",
            "scheduler.postTask(() => log.push('new'))",
            ["new", "old"],
        ),
        ("setTimeout(() => log.push('old'), 100)", "setTimeout(() => log.push('new'), 0)", ["new", "old"]),
        (
            "requestIdleCallback(deadline => log.push('old:' + deadline.didTimeout), {timeout: 50})",
            "setTimeout(() => log.push('new'), 0)",
            ["new", "old:true"],
        ),
    ],
    ids=["task", "yield", "timeout", "message", "signal", "delayed-signal", "delayed-task", "delayed-timeout", "idle"],
)
def test_what_waited_comes_before_what_a_pageshow_listener_posts_but_for_what_was_delayed(
    session: mitto.Session, server: RecordingServer, before: str, after: str, expected: list[str]
) -> None:
    first = server.page("/a", "<title>A</title><script>window.log = [];</script>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "const channel = new MessageChannel(); channel.port1.onmessage = event => log.push(event.data);"
            f" document.addEventListener('freeze', () => {{ {before}; }});"
            f" addEventListener('pageshow', event => {{ if (event.persisted) {{ {after}; }} }});"
            " location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 400)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        assert page.evaluate("log") == expected


def test_a_page_has_opened_once_a_document_that_had_not_loaded_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    held = threading.Event()
    server.routes["/held"] = Route(b"x", headers=[("Content-Type", "text/plain")], hold=held)
    first = server.page(
        "/a",
        "<title>A</title>" + _LOGGING + "<script>"
        "addEventListener('load', () => log.push('load'));"
        "document.addEventListener('DOMContentLoaded', () => {"
        "  setTimeout(() => { window.marker = 1; navigation.navigate('/b', {history: 'push'}); }, 50);"
        "});"
        "</script><img src='/held'>",
    )
    server.page("/b", "<title>B</title><script>setTimeout(() => history.back(), 0)</script><img src='/held'>")

    try:
        # No document loads: the first stopped as it left, and the second as the cache gave the first its place again.
        with _open_page(session, first) as page:
            assert page.evaluate("[location.pathname, window.marker, log.at(-1), document.readyState]") == [
                "/a",
                1,
                "pageshow:true",
                "complete",
            ]
            held.set()
            _wait(page, 200)
            assert page.evaluate("log.includes('load')") is False
    finally:
        held.set()


def test_a_kept_page_whose_pagehide_listener_traversed_can_traverse_once_it_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title><script>window.log = [];</script>")
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        # A Known Gap: the traversal of the listener goes on in Chrome, to the first page.
        page.evaluate(
            "addEventListener('pagehide', () => {"
            "  window.first = navigation.back().finished;"
            "  first.then(() => log.push('finished'), error => log.push(error.name));"
            "}, {once: true});"
            "addEventListener('pageshow', () => log.push(navigation.back().finished === first), {once: true});"
            " location.href = '/c'; 0"
        )
        assert _next_document(page).url == third
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=True)
        assert _next_document(page).url == first
        page.evaluate("history.forward()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=True)
        # The promises of the one before it never settle.
        _wait(page, 100)
        assert page.evaluate("log") == [False]


def _poll(page: Page, condition: str) -> None:
    """Let the page's tasks run until `condition` holds."""
    page.evaluate(
        f"new Promise(resolve => {{ const look = () => {condition} ? resolve(0) : setTimeout(look, 10); look(); }})",
        timeout=TIMEOUT_SECONDS,
    )


def _open_database(version: int = 1, opened: str = "0") -> str:
    """Return a script that opens the database `d` as `db`, with the stores `s` and `t`, and runs `opened` then."""
    return (
        f"new Promise((resolve, reject) => {{ const request = indexedDB.open('d', {version});"
        " request.onupgradeneeded = event => { if (event.oldVersion === 0) {"
        " request.result.createObjectStore('s'); request.result.createObjectStore('t'); } };"
        f" request.onsuccess = () => {{ window.db = request.result; {opened}; resolve(0); }};"
        " request.onblocked = () => log.push('blocked'); request.onerror = () => reject(request.error); })"
    )


def _transaction(store: str, mode: str) -> str:
    """Return a script that ends once a transaction of `mode` on `store` of `db` is complete."""
    request = "put(2, 'k')" if mode == "readwrite" else "get('k')"
    return (
        f"new Promise(resolve => {{ const t = db.transaction('{store}', '{mode}');"
        f" t.objectStore('{store}').{request}; t.oncomplete = () => resolve('complete'); }})"
    )


def test_a_kept_page_hears_of_cookie_changes_once_it_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>" + _LOGGING)

    with _open_page(session, first) as page:
        page.evaluate(
            "cookieStore.addEventListener('change', event =>"
            " log.push('change:' + event.changed.map(cookie => cookie.name + '=' + cookie.value)));"
            " window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("document.cookie = 'k=1'; document.cookie = 'k=2'; document.cookie = 'j=3'; 0")
        _wait(page, 300)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _poll(page, "log.length >= 10")
        assert page.evaluate("[window.marker, log]") == [
            1,
            [*_KEPT_AND_BACK, "change:k=1", "change:k=2", "change:j=3"],
        ]


def test_a_kept_page_s_listener_that_goes_as_it_comes_back_hears_no_cookie_change_that_waited(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>" + _LOGGING)

    with _open_page(session, first) as page:
        page.evaluate(
            "const first = event => log.push('first'); cookieStore.addEventListener('change', first);"
            " addEventListener('pageshow', () => { cookieStore.removeEventListener('change', first);"
            " cookieStore.addEventListener('change', event => log.push('second:' + event.changed[0].name)); },"
            " {once: true}); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("document.cookie = 'k=1'; 0")
        _wait(page, 300)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        # The new listener is another subscription, which hears what comes from then.
        page.evaluate("document.cookie = 'j=1'; 0")
        _poll(page, "log.length > 7")
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "second:j"]]


def test_a_page_that_used_its_storage_is_kept_and_uses_it_again(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>" + _LOGGING)

    with _open_page(session, first) as page:
        page.evaluate(
            "caches.open('c').then(c => { window.cache = c; return c.put('/x', new Response('x')); })"
            ".then(() => navigator.storageBuckets.open('b')).then(b => { window.bucket = b; return 0; })"
        )
        page.evaluate(_open_database())
        page.evaluate(
            "document.addEventListener('freeze', () => {"
            " navigator.storage.estimate().then(() => log.push('estimated'));"
            " caches.open('d').then(() => log.push('opened'));"
            " navigator.storageBuckets.open('e').then(() => log.push('bucket'));"
            " cache.put('/y', new Response('y')).then(() => log.push('put')); });"
            " window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        # The put goes on while the page is kept, body and all, and only its promise waits.
        page.evaluate(
            "(async () => { while ((await (await caches.open('c')).keys()).length < 2) {"
            " await new Promise(r => setTimeout(r, 10)); } return 0; })()",
            timeout=TIMEOUT_SECONDS,
        )
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _poll(page, "log.length >= 11")
        marker, log = page.evaluate("[window.marker, log]")
        assert marker == 1
        assert log[: len(_KEPT_AND_BACK)] == _KEPT_AND_BACK
        # A bucket's open goes from a task that waits for the page to come back, as the task waits in Chrome.
        assert sorted(log[len(_KEPT_AND_BACK) :]) == ["bucket", "estimated", "opened", "put"]
        assert page.evaluate("cache.match('/y').then(response => response.text())") == "y"
        assert page.evaluate("bucket.estimate().then(estimate => typeof estimate.usage)") == "number"
        assert page.evaluate(_transaction("s", "readwrite")) == "complete"


_WRITES = "const t = db.transaction('s', 'readwrite'); t.objectStore('s').put(1, 'k');"
_READS = "const t = db.transaction('s'); t.objectStore('s').get('k');"


@pytest.mark.parametrize(
    ("freezing", "next_page", "restored"),
    [
        # An upgrade or a deletion of the database, whose versionchange the kept page does not hear.
        pytest.param("", [_open_database(2)], False, id="upgrade"),
        pytest.param(
            "",
            [
                "new Promise(resolve => { const request = indexedDB.deleteDatabase('d');"
                " request.onblocked = () => log.push('blocked'); request.onsuccess = () => resolve(0); })"
            ],
            False,
            id="deletion",
        ),
        # A transaction that waits for one of the kept page's, which ends only once the page comes back.
        pytest.param(_WRITES, [_open_database(), _transaction("s", "readwrite")], False, id="write"),
        pytest.param(_WRITES, [_open_database(), _transaction("s", "readonly")], False, id="read"),
        # What waits for nothing of the kept page's.
        pytest.param(_WRITES, [_open_database()], True, id="open"),
        pytest.param(_WRITES, [_open_database(), _transaction("t", "readonly")], True, id="read-another-store"),
        pytest.param(_READS, [_open_database(), _transaction("s", "readonly")], True, id="read-beside-a-read"),
    ],
)
def test_a_kept_page_goes_once_the_next_page_waits_for_its_database(
    session: mitto.Session, server: RecordingServer, freezing: str, next_page: list[str], *, restored: bool
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>" + _LOGGING)

    with _open_page(session, first) as page:
        page.evaluate(_open_database())
        page.evaluate(
            f"document.addEventListener('freeze', () => {{ {freezing} }}); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        for script in next_page:
            page.evaluate(script, timeout=TIMEOUT_SECONDS)
        assert page.evaluate("log.includes('blocked')") is False
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=restored)
        assert page.evaluate("window.marker ?? null") == (1 if restored else None)
        if restored:
            # What its freeze listener started goes on, and its connection is open still.
            assert page.evaluate(_transaction("s", "readwrite"), timeout=TIMEOUT_SECONDS) == "complete"


def test_what_a_freeze_listener_asks_of_its_database_is_answered_once_its_page_comes_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>" + _LOGGING)

    with _open_page(session, first) as page:
        page.evaluate(_open_database())
        page.evaluate(
            "document.addEventListener('freeze', () => { const t = db.transaction('s');"
            " const get = t.objectStore('s').get('k');"
            " get.onerror = event => { log.push('get:' + get.error.name); event.preventDefault(); };"
            " t.onabort = () => log.push('abort'); t.abort();"
            " const open = indexedDB.open('n', 1);"
            " open.onupgradeneeded = () => { open.result.createObjectStore('s'); log.push('upgrade'); };"
            " open.onsuccess = () => log.push('opened'); }); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        # The kept page's upgrade waits for it, and so does an open behind it, as in Chrome.
        assert (
            page.evaluate(
                "new Promise(resolve => { const open = indexedDB.open('n', 1);"
                " open.onsuccess = () => resolve('opened'); setTimeout(() => resolve('waits'), 1500); })",
                timeout=TIMEOUT_SECONDS,
            )
            == "waits"
        )
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _poll(page, "log.includes('opened')")
        assert page.evaluate("[window.marker, log]") == [
            1,
            [*_KEPT_AND_BACK, "get:AbortError", "abort", "upgrade", "opened"],
        ]


def test_a_kept_page_goes_once_another_page_of_the_session_upgrades_its_database(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>" + _LOGGING)

    with _open_page(session, first) as page, _open_page(session, third) as other:
        page.evaluate(_open_database())
        page.evaluate("window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        other.evaluate("log.length = 0; 0")
        other.evaluate(_open_database(2, "log.push('upgraded')"), timeout=TIMEOUT_SECONDS)
        assert other.evaluate("log") == ["upgraded"]
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("window.marker ?? null") is None


def test_a_page_that_heard_of_an_upgrade_and_kept_its_connection_is_not_kept(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>" + _LOGGING)

    with _open_page(session, first) as page, _open_page(session, third) as other:
        page.evaluate(_open_database(1, "db.onversionchange = () => log.push('versionchange')"))
        other.evaluate("log.length = 0; 0")
        other.evaluate(f"{_open_database(2, "log.push('upgraded')")}; 0")
        # The connection that stays open blocks the upgrade, until its page goes.
        _poll(page, "log.includes('versionchange')")
        _poll(other, "log.includes('blocked')")
        page.evaluate("window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        _poll(other, "log.includes('upgraded')")
        assert other.evaluate("log") == ["blocked", "upgraded"]
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("window.marker ?? null") is None


def test_a_page_that_heard_of_an_upgrade_and_then_ended_a_transaction_is_kept(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>" + _LOGGING)

    with _open_page(session, first) as page, _open_page(session, third) as other:
        page.evaluate(_open_database(1, "db.onversionchange = () => log.push('versionchange')"))
        other.evaluate("log.length = 0; 0")
        other.evaluate(f"{_open_database(2, "log.push('upgraded')")}; 0")
        _poll(page, "log.includes('versionchange')")
        # A transaction that ends lets go of what kept the page out, as in Chrome, whose upgrade then waits.
        assert page.evaluate(_transaction("s", "readwrite"), timeout=TIMEOUT_SECONDS) == "complete"
        page.evaluate("window.marker = 1; location.href = '/b'; 0")
        assert _next_document(page).url == second
        _wait(page, 300)
        assert other.evaluate("log") == ["blocked"]
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        assert page.evaluate("window.marker") == 1


# A transaction that the page aborts ends outside the engine's run of its queue, which drops it a task later.
@pytest.mark.parametrize("ending", ["complete", "abort"])
def test_a_page_that_heard_of_an_upgrade_stays_out_while_another_of_its_transactions_blocks_another_page(
    session: mitto.Session, server: RecordingServer, ending: str
) -> None:
    kept = [server.page(f"/k{number}", f"<title>K{number}</title>") for number in range(6)]
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>" + _LOGGING)

    with _open_page(session, kept[0]) as page, _open_page(session, third) as other:
        # Six kept pages fill the cache.
        for number in range(1, 7):
            page.evaluate(f"window.marker = 1; location.href = '{'/a' if number == 6 else f'/k{number}'}'; 0")
            assert _next_document(page).url == (first if number == 6 else kept[number])
        page.evaluate(_open_database(1, "db.onversionchange = () => log.push('versionchange')"))
        other.evaluate(f"log.length = 0; {_open_database(1, 'db.onversionchange = () => db.close()')}")
        # A transaction of the page's that goes on, which another page's waits for.
        page.evaluate(
            "const t = db.transaction('t', 'readwrite');"
            " const go = () => { t.objectStore('t').get('k').onsuccess = go; }; go(); 0"
        )
        other.evaluate(f"{_transaction('t', 'readwrite')}.then(() => log.push('complete')); 0")
        other.evaluate(
            "const request = indexedDB.open('d', 2); request.onblocked = () => log.push('blocked');"
            " request.onsuccess = () => log.push('upgraded'); 0"
        )
        _poll(page, "log.includes('versionchange')")
        _poll(other, "log.includes('blocked')")
        # Another transaction that ends keeps the page out all the same, as Chrome keeps its handle while one
        # of the connection's transactions blocks another client.
        ends = (
            _transaction("s", "readonly")
            if ending == "complete"
            else "new Promise(resolve => { const t = db.transaction('s');"
            " t.onabort = () => resolve('abort'); t.abort(); })"
        )
        assert page.evaluate(ends, timeout=TIMEOUT_SECONDS) == ending
        assert other.evaluate("log") == ["blocked"]
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        # The page unloads once it has frozen rather than going into the cache, so no kept page goes for it.
        _poll(other, "log.includes('upgraded')")
        assert other.evaluate("log") == ["blocked", "complete", "upgraded"]
        page.evaluate("history.go(-7)")
        assert _next_document(page) == PageNavigation(url=kept[0], status=200, restored=True)
        assert page.evaluate("window.marker") == 1
        page.evaluate("history.go(6)")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("window.marker ?? null") is None


def test_a_page_left_with_a_transaction_that_another_page_waits_for_is_not_kept(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>" + _LOGGING)

    with _open_page(session, first) as page, _open_page(session, third) as other:
        page.evaluate(_open_database())
        other.evaluate(f"log.length = 0; {_open_database()}")
        page.evaluate(
            "window.marker = 1; const t = db.transaction('s', 'readwrite');"
            " const go = () => { t.objectStore('s').get('k').onsuccess = go; }; go(); 0"
        )
        other.evaluate(f"{_transaction('s', 'readwrite')}.then(() => log.push('complete')); 0")
        _wait(other, 200)
        assert other.evaluate("log") == []
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        _poll(other, "log.includes('complete')")
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("window.marker ?? null") is None


def test_a_kept_page_goes_once_its_transaction_starts_as_another_waits_for_it(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>" + _LOGGING)

    with _open_page(session, first) as page, _open_page(session, third) as other:
        page.evaluate(_open_database())
        other.evaluate(f"log.length = 0; {_open_database()}")
        # The other page's transaction comes first, the kept page's waits for it, and another for that one.
        other.evaluate(
            "const t = db.transaction('s', 'readwrite'); window.stop = false;"
            " const go = () => { if (!stop) { t.objectStore('s').get('k').onsuccess = go; } }; go();"
            " t.oncomplete = () => log.push('first'); 0"
        )
        page.evaluate(
            "window.marker = 1; const u = db.transaction('s', 'readwrite'); u.objectStore('s').put(1, 'k');"
            " location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        other.evaluate(f"{_transaction('s', 'readwrite')}.then(() => log.push('third')); stop = true; 0")
        _poll(other, "log.includes('third')")
        assert other.evaluate("log") == ["first", "third"]
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200)
        assert page.evaluate("window.marker ?? null") is None


def test_a_kept_page_holds_what_its_cache_gives_to_its_own_embedder_policy(
    session: mitto.Session, server: RecordingServer
) -> None:
    # A match that waits behind the page's put of a large body is answered while the page is kept, under the page's
    # own require-corp, as Chrome's pipe of the page's context keeps its policy (Chrome for Testing 157): an opaque
    # response without a Cross-Origin-Resource-Policy fails it.
    first = server.page("/a", "<title>A</title>" + _LOGGING, [("Cross-Origin-Embedder-Policy", "require-corp")])
    second = server.page("/b", "<title>B</title>")
    plain = server.page("/plain", "<title>P</title>")

    with RecordingServer() as other:
        none = other.route("/none", b"none", "text/plain")
        # One Session keeps the caches of its Pages, as a profile keeps its tabs'.
        with _open_page(session, plain) as page:
            stored = f"caches.open('c').then(async c => c.put('/none', await fetch('{none}', {{mode: 'no-cors'}})))"
            page.evaluate(stored + ".then(() => 0)", timeout=TIMEOUT_SECONDS)
        with _open_page(session, first) as page:
            page.evaluate(
                "caches.open('c').then(c => { c.put('/big', new Response(new Uint8Array(32 << 20)));"
                " window.matched = c.match('/none').then(r => r.type, e => [e.name, e.message]);"
                " window.marker = 1; location.href = '/b'; return 0; })"
            )
            assert _next_document(page).url == second
            page.evaluate(
                "(async () => { while ((await (await caches.open('c')).keys()).length < 2) {"
                " await new Promise(r => setTimeout(r, 10)); } return 0; })()",
                timeout=TIMEOUT_SECONDS,
            )
            page.evaluate("history.back()")
            assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
            assert page.evaluate("window.matched") == ["TypeError", "Failed to execute 'match' on 'Cache'"]
            assert page.evaluate("window.marker") == 1


_HOLDS = "navigator.locks.request('x', () => new Promise(() => {}))"
_SHARES = "navigator.locks.request('x', {mode: 'shared'}, () => new Promise(() => {}))"


@pytest.mark.parametrize(
    ("held", "ask", "answer", "kept_log"),
    [
        pytest.param(_HOLDS, "navigator.locks.request('x', lock => lock.name)", "x", None, id="request"),
        pytest.param(
            _HOLDS,
            "navigator.locks.request('x', {ifAvailable: true}, lock => lock?.name)",
            "x",
            None,
            id="if-available",
        ),
        # query() shows the lock still.
        pytest.param(_HOLDS, "navigator.locks.query().then(state => state.held[0].name)", "x", None, id="query"),
        pytest.param(_SHARES, "navigator.locks.request('x', lock => lock.mode)", "exclusive", None, id="shared"),
        pytest.param(_HOLDS, "navigator.locks.request('y', lock => lock.name)", "y", [], id="another-name"),
        pytest.param(
            _SHARES,
            "navigator.locks.request('x', {mode: 'shared'}, lock => lock.mode)",
            "shared",
            [],
            id="shared-twice",
        ),
        # A request that steals the lock breaks it, which the kept page hears of.
        pytest.param(
            f"{_HOLDS}.catch(error => log.push(error.name))",
            "navigator.locks.request('x', {steal: true}, lock => lock.name)",
            "x",
            ["AbortError"],
            id="steal",
        ),
    ],
)
def test_a_kept_page_goes_once_the_next_page_asks_for_its_lock(
    session: mitto.Session, server: RecordingServer, held: str, ask: str, answer: str, kept_log: list[str] | None
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(f"{held}; window.marker = 1; navigator.locks.query().then(() => 0)")
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        assert page.evaluate(ask, timeout=TIMEOUT_SECONDS) == answer
        page.evaluate("history.back()")
        restored = kept_log is not None
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=restored)
        assert page.evaluate("window.marker ?? null") == (1 if restored else None)
        if restored:
            assert kept_log is not None
            _poll(page, f"log.length >= {len(_KEPT_AND_BACK) + len(kept_log)}")
            assert page.evaluate("log") == [*_KEPT_AND_BACK, *kept_log]


@pytest.mark.parametrize(
    ("event", "next_page", "restored"),
    [
        # What a page asks before Chrome's browser has it in the cache waits for its own lock as ever.
        pytest.param("pagehide", "same-origin", True, id="pagehide"),
        pytest.param("visibilitychange", "same-origin", True, id="visibilitychange"),
        # So in a page of its site at another port, which Chrome commits in its process.
        pytest.param("pagehide", "other-origin", True, id="pagehide-for-another-origin"),
        # The browser has a page in the cache first where another process takes its place, as another site's, an
        # origin's own or a sandboxed document's takes it, and any page that freezes.
        pytest.param("pagehide", "other-site", False, id="pagehide-for-another-site"),
        pytest.param("pagehide", "origin-keyed", False, id="pagehide-for-an-origin-keyed-page"),
        pytest.param("pagehide", "sandboxed", False, id="pagehide-for-a-sandboxed-page"),
        pytest.param("freeze", "same-origin", False, id="freeze"),
    ],
)
def test_a_page_that_asks_for_its_own_lock_as_it_leaves(
    session: mitto.Session, server: RecordingServer, event: str, next_page: str, *, restored: bool
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    sandbox = [("Content-Security-Policy", "sandbox allow-scripts")] if next_page == "sandboxed" else []
    second = server.page("/b", "<title>B</title>", sandbox)
    if next_page == "other-site":
        second = second.replace("127.0.0.1", "localhost")

    with RecordingServer() as other, _open_page(session, first) as page:
        if next_page in ("other-origin", "origin-keyed"):
            headers = [("Origin-Agent-Cluster", "?1")] if next_page == "origin-keyed" else []
            second = other.page("/b", "<title>B</title>", headers)
        page.evaluate(
            "navigator.locks.request('x', () => new Promise(resolve => { window.letGo = resolve; }));"
            f" {'window' if event == 'pagehide' else 'document'}.addEventListener('{event}', () => {{"
            " navigator.locks.request('x', () => log.push('second')); }, {once: true});"
            " window.marker = 1; navigator.locks.query().then(() => 0)"
        )
        page.evaluate(f"location.href = {second!r}; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=restored)
        assert page.evaluate("window.marker ?? null") == (1 if restored else None)
        if restored:
            page.evaluate("letGo(); 0")
            _poll(page, "log.includes('second')")


def test_a_message_of_a_port_that_closes_as_its_page_freezes_is_lost(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "const open = new MessageChannel(), closed = new MessageChannel();"
            " open.port1.onmessage = closed.port1.onmessage = event => log.push(event.data);"
            " document.addEventListener('freeze', () => { closed.port2.postMessage('closed'); closed.port2.close();"
            " open.port2.postMessage('open'); }); window.marker = 1; location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        _wait(page, 100)
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        # The port reads both while its page is kept, the message, whose event waits, and the end of its pipe, which
        # drops what waits, as Blink's does.
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "open"]]


def test_a_kept_page_waits_for_its_own_lock(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "navigator.locks.request('x', () => new Promise(resolve => { window.letGo = resolve; }));"
            " navigator.locks.request('x', () => log.push('second')); window.marker = 1; 0"
        )
        # A page that left at once might be granted its lock only once it is back, in Chrome too.
        _poll(page, "window.letGo")
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        page.evaluate("letGo(); 0")
        _poll(page, "log.includes('second')")
        assert page.evaluate("[window.marker, log]") == [1, [*_KEPT_AND_BACK, "second"]]


def test_what_waited_comes_in_the_order_it_was_posted_and_before_the_first_frame(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page(
        "/b",
        """<title>B</title><script>
window.log = [];
const one = new MessageChannel(), two = new MessageChannel();
one.port1.onmessage = event => log.push('one ' + event.data);
two.port1.onmessage = event => log.push('two ' + event.data);
onmessage = event => log.push('message ' + event.data);
function post(when) {
  postMessage(when, '*');
  one.port2.postMessage(when);
  two.port2.postMessage(when);
  setTimeout(() => log.push('timer ' + when), 0);
  scheduler.postTask(() => log.push('task ' + when));
  requestAnimationFrame(() => log.push('frame ' + when));
}
addEventListener('pagehide', () => { log.length = 0; post('hide'); });
document.addEventListener('freeze', () => post('freeze'));
document.addEventListener('resume', () => post('resume'));
addEventListener('pageshow', event => { if (event.persisted) { post('show'); } });
addEventListener('pagereveal', () => log.push('pagereveal'));
</script>""",
    )

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        _poll(page, "log.includes('pagereveal')")
        # A restore takes the page's place, so that it hides and freezes in one step.
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
        _wait(page, 100)
        page.evaluate("history.forward()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=True)
        _poll(page, "log.filter(entry => entry.startsWith('frame')).length === 4 && log.includes('two show')")
        log = page.evaluate("log")
        waited = [
            "message hide",
            "timer hide",
            "task hide",
            "message freeze",
            "timer freeze",
            "task freeze",
            # A port reads on while its page is kept, and a message that it read waits from then.
            "one hide",
            "two hide",
            "one freeze",
            "two freeze",
        ]
        assert log[: len(waited)] == waited
        frames = ["pagereveal", "frame hide", "frame freeze", "frame resume", "frame show"]
        assert [entry for entry in log if entry in frames] == frames
        # Where the frame comes among what the resume and pageshow listeners posted differs from run to run in Chrome.
        assert [entry for entry in log[len(waited) :] if entry not in frames] == [
            "message resume",
            "one resume",
            "two resume",
            "timer resume",
            "task resume",
            "message show",
            "timer show",
            "task show",
            "one show",
            "two show",
        ]
