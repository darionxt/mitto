"""Tests of the navigations that a Page's document starts: location, links, a navigation within the document, what the
old document goes through, and the responses that leave it in place, as Chrome 157 has them.

A local server serves each page and records what each request carried. Each test goes through both APIs, and needs a
native library with the Page program beside it, as CI's native job installs it on every Host.
"""

import http.server
import threading
import time
from collections.abc import Iterator
from dataclasses import dataclass, field
from typing import Any
from urllib.parse import unquote

import pytest

import mitto
from mitto import _native
from mitto._errors import ScriptError
from mitto._page import Page, PageNavigation
from tests.local_server import QuietServer, refused_port
from tests.page_server import without_favicon

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 30.0

_HTML = "text/html; charset=utf-8"

# What the old document's listeners record, in the cookie that the Session keeps across documents.
_RECORD_EVENTS = """
<script>
  window.record = (name) => {
    const seen = (document.cookie.match(/events=([^;]*)/) || [, ''])[1];
    document.cookie = 'events=' + (seen ? seen + ',' : '') + name;
  };
  addEventListener('beforeunload', () => record('beforeunload'));
  addEventListener('pagehide', (e) =>
    record(['pagehide', e.persisted, e.bubbles, e.cancelable, e.target.nodeName].join(' ')));
  document.addEventListener('visibilitychange', () => record('visibilitychange ' + document.visibilityState));
  addEventListener('unload', () => record('unload'));
</script>
"""


@dataclass
class _Route:
    """What the server answers for one path: a status, header lines and a body. With `hold`, it answers once it is set,
    with `hold_body`, it sends the body once that is set, and it sets `written` once it has written the body."""

    body: bytes = b""
    status: int = 200
    headers: list[tuple[str, str]] = field(default_factory=list[tuple[str, str]])
    hold: threading.Event | None = None
    hold_body: threading.Event | None = None
    written: threading.Event | None = None


class _Server:
    """A local server for pages, which records the path and header lines of each request it gets, in order."""

    def __init__(self) -> None:
        self.routes: dict[str, _Route] = {}
        self.requests: list[tuple[str, list[tuple[str, str]]]] = []
        self.requested = threading.Condition()
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def do_GET(self) -> None:
                with server.requested:
                    server.requests.append((self.path, list(self.headers.items())))
                    server.requested.notify_all()
                route = server.routes.get(self.path, _Route(b"not here", 404, [("Content-Type", "text/plain")]))
                if route.hold is not None:
                    route.hold.wait(_TIMEOUT_SECONDS)
                self.send_response(route.status)
                for name, value in route.headers:
                    self.send_header(name, value)
                if route.status not in (204, 205):
                    self.send_header("Content-Length", str(len(route.body)))
                self.end_headers()
                if route.hold_body is not None:
                    self.wfile.flush()
                    route.hold_body.wait(_TIMEOUT_SECONDS)
                if route.status not in (204, 205):
                    self.wfile.write(route.body)
                if route.written is not None:
                    route.written.set()

            def log_message(self, format: str, *args: Any) -> None:
                pass

        self._server = QuietServer(("127.0.0.1", 0), Handler)
        self._thread = threading.Thread(target=self._server.serve_forever, daemon=True)

    def url(self, path: str = "/") -> str:
        return f"http://127.0.0.1:{self._server.server_port}{path}"

    def page(self, path: str, markup: str, headers: list[tuple[str, str]] | None = None) -> str:
        self.routes[path] = _Route(markup.encode(), headers=[("Content-Type", _HTML), *(headers or [])])
        return self.url(path)

    def paths(self) -> list[str]:
        """Return the path of each request, in the order they came, but for the favicon after a document's load."""
        with self.requested:
            return without_favicon(path for path, _ in self.requests)

    def headers_of(self, path: str) -> list[list[tuple[str, str]]]:
        """Return the header lines of each request for `path`, in the order they came."""
        with self.requested:
            return [headers for requested, headers in self.requests if requested == path]

    def wait_for(self, path: str, count: int = 1) -> bool:
        """Return whether `count` requests for `path` have come, waiting for them up to the timeout."""
        with self.requested:
            return self.requested.wait_for(
                lambda: sum(requested == path for requested, _ in self.requests) >= count, _TIMEOUT_SECONDS
            )

    def __enter__(self) -> "_Server":
        self._thread.start()
        return self

    def __exit__(self, *exc_info: object) -> None:
        for route in self.routes.values():
            if route.hold is not None:
                route.hold.set()
        self._server.shutdown()
        self._server.server_close()


@pytest.fixture
def server() -> Iterator[_Server]:
    with _Server() as page_server:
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
    return session._open_page(url, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _next(page: Page) -> PageNavigation:
    return page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)


def _events(session: mitto.Session) -> list[str]:
    """Return what the old documents recorded in the Session's cookie, in order."""
    for cookie in session.cookies:
        if cookie.name == "events":
            return unquote(cookie.value).split(",")
    return []


def _without(lines: list[tuple[str, str]], *names: str) -> list[tuple[str, str]]:
    return [(name, value) for name, value in lines if name.lower() not in {n.lower() for n in names}]


def test_a_document_navigates_through_location_as_a_navigation_that_it_started(
    session: mitto.Session, server: _Server
) -> None:
    second = server.page("/second", "<title>Second</title><p>second")
    first = server.page("/first", "<title>First</title><p>first")

    with _open_page(session, first) as page:
        assert page.evaluate("location.href = '/second'; 'set'") == "set"
        assert _next(page) == PageNavigation(url=second, status=200)
        assert page.url == second
        assert page.evaluate("[document.URL, document.title, location.href, document.referrer]") == [
            second,
            "Second",
            second,
            first,
        ]
    session.get(second, kind="navigation", initiator=first)

    # The document is its Initiator, as for a caller's navigation from it, with no Sec-Fetch-User: no user activated
    # the page.
    page_lines, caller_lines = server.headers_of("/second")
    assert ("Sec-Fetch-Site", "same-origin") in page_lines
    assert ("Referer", first) in page_lines
    assert "Sec-Fetch-User" not in dict(page_lines)
    assert page_lines == _without(caller_lines, "Sec-Fetch-User")


def test_assign_and_replace_navigate_and_reload_validates_the_cache(session: mitto.Session, server: _Server) -> None:
    server.page("/a", "<title>A</title>")
    server.page("/b", "<title>B</title>")
    start = server.page("/", "<title>Start</title>")

    with _open_page(session, start) as page:
        page.evaluate("location.assign('/a')")
        assert _next(page).url == server.url("/a")
        page.evaluate("location.replace('b')")
        assert _next(page).url == server.url("/b")
        page.evaluate("location.reload()")
        assert _next(page).url == server.url("/b")
        assert page.evaluate("document.title") == "B"

    # A reload asks the server again, which //net says with Cache-Control: max-age=0, and comes from the document it
    # reloads, as a client redirect does.
    first, reloaded = server.headers_of("/b")
    assert "Cache-Control" not in dict(first)
    assert dict(reloaded)["Cache-Control"] == "max-age=0"
    assert (dict(first)["Referer"], dict(reloaded)["Referer"]) == (server.url("/a"), server.url("/b"))
    assert _without(reloaded, "Cache-Control", "Referer") == _without(first, "Referer")


def test_the_old_document_hears_that_it_leaves_before_the_new_one_takes_its_place(
    session: mitto.Session, server: _Server
) -> None:
    second = server.page(
        "/second",
        "<script>window.seen = [];"
        "addEventListener('load', () => seen.push('load'));"
        "addEventListener('pageshow', (e) => seen.push("
        "['pageshow', e.persisted, e.bubbles, e.cancelable, e.target.nodeName].join(' ')));"
        "</script>",
    )
    first = server.page("/first", f"<body>{_RECORD_EVENTS}")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/second'")
        assert _next(page).url == second
        # Blink makes both page transition events bubble and cancelable.
        assert page.evaluate("seen") == ["load", "pageshow false true true #document"]
        # The seed of the Session's Persona deprecates unload on every page of HTTP or HTTPS, so the listener was
        # refused, as Chrome refuses it, with the console's word.
        assert page.console_messages[0] == _native.ConsoleMessage(
            level="error", text="Permissions policy violation: unload is not allowed in this document."
        )
    # The back/forward cache keeps the document, as Chrome's does with the seed's unload deprecated: persisted, and
    # never an unload.
    assert _events(session) == ["beforeunload", "pagehide true true true #document", "visibilitychange hidden"]


def test_a_navigation_within_the_document_changes_its_url_with_popstate_then_hashchange(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page(
        "/",
        "<script>window.seen = [];"
        "addEventListener('popstate', (e) => seen.push('popstate ' + e.state));"
        "addEventListener('hashchange', (e) => seen.push('hashchange ' + e.oldURL + ' ' + e.newURL));"
        "</script>",
    )

    with _open_page(session, url) as page:
        # The URL changes at once, popstate fires at once, and hashchange from a later task.
        assert page.evaluate("location.hash = 'part'; [location.href, seen.slice()]") == [
            url + "#part",
            ["popstate null"],
        ]
        assert _next(page) == PageNavigation(url=url + "#part", status=0, same_document=True)
        assert page.url == url + "#part"
        assert page.evaluate("new Promise(r => setTimeout(() => r(seen), 0))") == [
            "popstate null",
            f"hashchange {url} {url}#part",
        ]
        # The same fragment again navigates nowhere.
        assert page.evaluate("location.hash = '#part'; seen.length") == 2
    assert server.paths() == ["/"]


def test_a_link_navigates_when_click_activates_it_but_a_new_window_does_not_open(
    session: mitto.Session, server: _Server
) -> None:
    second = server.page("/second", "<title>Second</title>")
    first = server.page(
        "/first",
        "<a id=link href=/second>next</a><a id=blank href=/other target=_blank>other</a>"
        "<a id=download href=/file download>file</a>",
    )

    with _open_page(session, first) as page:
        # A window that only the user's activation opens does not open, and a download that the document can read
        # starts no navigation.
        page.evaluate("document.getElementById('blank').click(); document.getElementById('download').click()")
        page.evaluate("document.getElementById('link').click()")
        assert _next(page).url == second
    assert server.paths() == ["/first", "/second"]
    (lines,) = server.headers_of("/second")
    assert ("Sec-Fetch-Site", "same-origin") in lines
    assert "Sec-Fetch-User" not in dict(lines)


def test_a_204_and_a_download_keep_the_document(session: mitto.Session, server: _Server) -> None:
    server.routes["/nothing"] = _Route(status=204)
    server.routes["/file"] = _Route(
        b"x" * 200_000, headers=[("Content-Type", "text/html"), ("Content-Disposition", "attachment; name=file.txt")]
    )
    server.routes["/zip"] = _Route(b"PK", headers=[("Content-Type", "application/zip")])
    server.routes["/unsniffed-file"] = _Route(
        b"<p>no type", headers=[("Content-Disposition", "attachment"), ("X-Content-Type-Options", "nosniff")]
    )
    url = server.page("/", "<body>still here")

    with _open_page(session, url) as page:
        page.evaluate("window.marker = 1; location.href = '/nothing'")
        assert _next(page) == PageNavigation(url=server.url("/nothing"), status=204, kept_document=True)
        page.evaluate("location.href = '/file'")
        assert _next(page) == PageNavigation(url=server.url("/file"), status=200, kept_document=True)
        page.evaluate("location.href = '/zip'")
        assert _next(page) == PageNavigation(url=server.url("/zip"), status=200, kept_document=True)
        # An attachment of no type that nosniff keeps from being sniffed is a download too.
        page.evaluate("location.href = '/unsniffed-file'")
        assert _next(page) == PageNavigation(url=server.url("/unsniffed-file"), status=200, kept_document=True)
        assert page.url == url
        assert page.evaluate("[window.marker, document.body.textContent]") == [1, "still here"]


def test_a_download_whose_status_is_not_a_success_fails_and_keeps_the_document(
    session: mitto.Session, server: _Server
) -> None:
    attachment = [("Content-Type", "text/html"), ("Content-Disposition", "attachment")]
    server.routes["/missing-file"] = _Route(b"x" * 200_000, status=404, headers=attachment)
    server.routes["/broken-binary"] = _Route(b"text\x00more", status=500, headers=[("Content-Type", "text/plain")])
    server.routes["/missing-unsniffed"] = _Route(
        b"<p>no type",
        status=404,
        headers=[("Content-Disposition", "attachment"), ("X-Content-Type-Options", "nosniff")],
    )
    server.routes["/missing-mhtml"] = _Route(
        b"MIME-Version: 1.0\r\n\r\n", status=404, headers=[("Content-Type", "multipart/related")]
    )
    url = server.page("/", "<body>still here")

    with _open_page(session, url) as page:
        # NavigationRequest::OnResponseStarted(): a download whose status is not a success fails with
        # ERR_INVALID_RESPONSE, where Chrome shows its error page, and the document stays, as for any navigation that
        # fails.
        page.evaluate("window.marker = 1")
        for path in ("/missing-file", "/broken-binary", "/missing-unsniffed", "/missing-mhtml"):
            page.evaluate(f"location.href = '{path}'")
            with pytest.raises(mitto.RequestError, match="ERR_INVALID_RESPONSE"):
                _next(page)
        assert page.url == url
        assert page.evaluate("[window.marker, document.body.textContent]") == [1, "still here"]


def test_a_304_aborts_the_navigation_and_keeps_the_document(session: mitto.Session, server: _Server) -> None:
    server.routes["/not-modified"] = _Route(status=304, headers=[("Content-Type", "text/html")])
    server.routes["/not-modified-file"] = _Route(
        status=304, headers=[("Content-Type", "text/html"), ("Content-Disposition", "attachment")]
    )
    url = server.page("/", "<body>still here")

    with _open_page(session, url) as page:
        # NavigationURLLoaderImpl::OnReceiveResponse(): a 304 aborts the navigation before anything decides whether it
        # is a download, so that an attachment's fails no more than another's.
        for path in ("/not-modified", "/not-modified-file"):
            page.evaluate(f"location.href = '{path}'")
            assert _next(page) == PageNavigation(url=server.url(path), status=304, kept_document=True)
        assert page.url == url
        assert page.evaluate("document.body.textContent") == "still here"


def test_a_response_that_chrome_sniffs_as_binary_is_a_download(session: mitto.Session, server: _Server) -> None:
    plain = [("Content-Type", "text/plain")]
    server.routes["/binary"] = _Route(b"text\x00more", headers=plain)
    server.routes["/untyped"] = _Route(b"\x00\x01\x02 binary")
    server.routes["/nosniff"] = _Route(b"a\x00b", headers=[*plain, ("X-Content-Type-Options", "nosniff")])
    server.routes["/late"] = _Route(b"a" * 1024 + b"\x00", headers=plain)
    server.routes["/png"] = _Route(b"\x89PNG\r\n\x1a\n" + bytes(32), headers=plain)
    url = server.page("/", "<body>still here")

    with _open_page(session, url) as page:
        # Chrome's network service sniffs text/plain, and a response with no type, from the first 1024 bytes of the
        # body, and a binary byte makes application/octet-stream of it, which Chrome downloads.
        for path in ("/binary", "/untyped"):
            page.evaluate(f"location.href = '{path}'")
            assert _next(page) == PageNavigation(url=server.url(path), status=200, kept_document=True)
        assert page.url == url
        # nosniff, a binary byte past the first 1024 and an image's magic number leave a document.
        for path in ("/nosniff", "/late", "/png"):
            page.evaluate(f"location.href = '{path}'")
            assert _next(page).url == server.url(path)
            assert page.url == server.url(path)


def test_mhtml_is_a_download_and_a_document_of_any_type_takes_the_type_that_chrome_sniffs(
    session: mitto.Session, server: _Server
) -> None:
    server.routes["/mhtml"] = _Route(b"MIME-Version: 1.0\r\n\r\n", headers=[("Content-Type", "multipart/related")])
    server.routes["/rfc822"] = _Route(b"From: a\r\n\r\nb", headers=[("Content-Type", "message/rfc822")])
    server.routes["/star"] = _Route(b"Hello World!", headers=[("Content-Type", "*/*")])
    server.routes["/star-utf-8"] = _Route(b"Hello again!", headers=[("Content-Type", "*/*; charset=utf-8")])
    url = server.page("/", "<body>still here")

    with _open_page(session, url) as page:
        # download_utils::MustDownload(): MHTML over HTTP is a download, as Chrome renders it nowhere.
        for path in ("/mhtml", "/rfc822"):
            page.evaluate(f"location.href = '{path}'")
            assert _next(page) == PageNavigation(url=server.url(path), status=200, kept_document=True)
        assert page.url == url
        # The network service sniffs */*, with a charset too, and the document takes the type that it sniffed,
        # text/plain for text.
        for path, text in (("/star", "Hello World!"), ("/star-utf-8", "Hello again!")):
            page.evaluate(f"location.href = '{path}'")
            assert _next(page).url == server.url(path)
            assert page.evaluate("[document.contentType, document.body.textContent]") == ["text/plain", text]


def test_a_navigation_whose_response_is_held_to_be_sniffed_ends_when_another_takes_its_place(
    session: mitto.Session, server: _Server
) -> None:
    held = threading.Event()
    server.routes["/plain"] = _Route(b"plain text", headers=[("Content-Type", "text/plain")], hold_body=held)
    fast = server.page("/fast", "<title>Fast</title>")
    url = server.page("/", "<body>")

    with _open_page(session, url) as page:
        # The headers have come, and the library waits for the body to sniff its type when the next navigation starts.
        page.evaluate("location.href = '/plain'")
        assert server.wait_for("/plain")
        time.sleep(0.5)
        page.evaluate("location.href = '/fast'")
        with pytest.raises(mitto.RequestError, match="ERR_ABORTED"):
            _next(page)
        assert _next(page).url == fast
        held.set()


def test_window_stop_ends_the_navigation_that_waits_and_keeps_the_document(
    session: mitto.Session, server: _Server
) -> None:
    held = threading.Event()
    server.routes["/held"] = _Route(b"<title>Held</title>", headers=[("Content-Type", "text/html")], hold=held)
    url = server.page("/", "<title>First</title>")

    with _open_page(session, url) as page:
        # The server holds the response when window.stop() ends the navigation, as Blink's
        # FrameLoader::StopAllLoaders() cancels the browser's, and the caller hears it as aborted.
        page.evaluate("location.href = '/held'")
        assert server.wait_for("/held")
        page.evaluate("window.stop()")
        with pytest.raises(mitto.RequestError, match="ERR_ABORTED"):
            _next(page)
        held.set()
        assert page.evaluate("[document.title, history.length]") == ["First", 1]
        assert page.url == url


def test_a_page_that_stops_its_own_load_opens_with_no_load_event_and_no_favicon(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page("/", "<p>before</p><script>window.stop()</script><p>after</p>")

    # The page's load event never runs, and the Page opens all the same, as Chrome's browser hears that the page
    # stopped loading, which asks for no favicon.
    with _open_page(session, url) as page:
        assert page.evaluate("[document.readyState, document.querySelectorAll('p').length]") == ["complete", 1]
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 300))")
    assert [path for path, _ in server.requests] == ["/"]


def test_a_page_that_document_open_opens_as_it_loads_opens_once_its_new_document_has_loaded(
    session: mitto.Session, server: _Server
) -> None:
    held = threading.Event()
    server.routes["/held.png"] = _Route(b"", headers=[("Content-Type", "image/png")], hold=held)
    # A refresh of no delay is due and an image holds the load back when a timer opens the document, which stops its
    # loading and loads it anew until close().
    url = server.page(
        "/",
        '<meta http-equiv=refresh content="0; url=/next"><img src=/held.png><script>setTimeout(() => {'
        ' document.open(); document.write("<p>reopened</p>"); setTimeout(() => document.close(), 300); }, 100);</script>',
    )

    with _open_page(session, url) as page:
        assert page.evaluate("[document.readyState, document.body.innerHTML]") == ["complete", "<p>reopened</p>"]
    held.set()


def test_window_stop_rejects_a_keepalive_fetch_whose_request_reads_its_body_to_its_end(
    session: mitto.Session, server: _Server
) -> None:
    held = threading.Event()
    written = threading.Event()
    server.routes["/big"] = _Route(
        b"x" * (32 * 1024 * 1024),
        headers=[("Content-Type", "application/octet-stream")],
        hold_body=held,
        written=written,
    )
    url = server.page("/", "<title>First</title>")

    with _open_page(session, url) as page:
        page.evaluate(
            "window.result = fetch('/big', {keepalive: true}).then((r) => r.arrayBuffer()).then(() => 'read', (e) => e.name); 0"
        )
        assert server.wait_for("/big")
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 200))")
        # The fetch rejects, as Blink's loader of it fails, while its request goes on in the Session, which reads its
        # body to its end, as Chrome's browser keeps a keepalive request.
        page.evaluate("window.stop()")
        assert page.evaluate("window.result") == "TypeError"
        held.set()
        assert written.wait(20)


def test_window_stop_lets_a_keepalive_fetch_follow_the_redirect_that_comes_after_it(
    session: mitto.Session, server: _Server
) -> None:
    held = threading.Event()
    written = threading.Event()
    server.routes["/keep"] = _Route(status=302, headers=[("Location", "/big")], hold=held)
    server.routes["/big"] = _Route(
        b"x" * (32 * 1024 * 1024), headers=[("Content-Type", "application/octet-stream")], written=written
    )
    url = server.page("/", "<title>First</title>")

    with _open_page(session, url) as page:
        page.evaluate("window.result = fetch('/keep', {keepalive: true}).then(() => 'ok', (e) => e.name); 0")
        assert server.wait_for("/keep")
        page.evaluate("window.stop()")
        assert page.evaluate("window.result") == "TypeError"
        # The redirect comes once the fetch has rejected: the request goes on without its client, as Chrome's browser
        # takes it over, follows it and reads the body it leads to to its end.
        held.set()
        assert server.wait_for("/big")
        assert written.wait(20)


def test_window_stop_cancels_the_loads_that_wait_for_their_turn(session: mitto.Session, server: _Server) -> None:
    held = threading.Event()
    for i in range(6):
        server.routes[f"/image-{i}"] = _Route(b"", headers=[("Content-Type", "image/png")], hold=held)
    server.routes["/blocker.js"] = _Route(b"", headers=[("Content-Type", "text/javascript")], hold=held)
    # A frame's document with images before its body, some of which wait for their turn while the scheduler is tight,
    # and a script that holds its parser in the head.
    server.page(
        "/loading",
        "<script>for (let i = 0; i < 6; i++) new Image().src = `/image-${i}`;</script><script src=/blocker.js></script>",
    )
    url = server.page("/", "<title>First</title>")

    with _open_page(session, url) as page:
        page.evaluate(
            "const frame = document.createElement('iframe'); frame.src = '/loading'; document.body.append(frame)"
        )
        assert server.wait_for("/blocker.js")
        assert server.wait_for("/image-0")
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 200))")
        running = [path for path in server.paths() if path.startswith("/image-")]
        assert len(running) < 6
        page.evaluate("frames[0].stop()")
        # The loads that waited were cancelled with the others, as Blink's ResourceFetcher::StopFetching() cancels
        # every loader, so none starts as the cancelled ones end.
        held.set()
        page.evaluate("new Promise((resolve) => setTimeout(resolve, 500))")
        assert [path for path in server.paths() if path.startswith("/image-")] == running


def test_a_navigation_that_starts_while_the_document_loads_stops_its_parser(
    session: mitto.Session, server: _Server
) -> None:
    second = server.page("/second", "<title>Second</title>")
    first = server.page(
        "/first",
        "<script>location.href = '/second';</script><script>document.cookie = 'parsed=on';</script>",
    )

    with _open_page(session, first) as page:
        assert page.url == second
        assert page.evaluate("document.title") == "Second"
    assert all(cookie.name != "parsed" for cookie in session.cookies)


def test_a_page_opens_when_its_document_stops_loading_for_a_navigation_that_keeps_it(
    session: mitto.Session, server: _Server
) -> None:
    server.routes["/nothing"] = _Route(status=204)
    url = server.page("/", "<script>location.href = '/nothing';</script><p id=after>after")

    # The navigation stopped the parser, so the load event never fires, and the page opens once the navigation ends.
    with _open_page(session, url) as page:
        assert page.url == url
        assert _next(page) == PageNavigation(url=server.url("/nothing"), status=204, kept_document=True)
        assert page.evaluate("[document.readyState, document.getElementById('after')]") == ["complete", None]


def test_a_navigation_ends_once_its_own_document_has_loaded_and_not_the_one_it_left(
    session: mitto.Session, server: _Server
) -> None:
    # The second document's script waits on the server, so its load comes well after the first document's.
    hold = threading.Event()
    server.routes["/slow.js"] = _Route(b"window.slow = 1;", headers=[("Content-Type", "text/javascript")], hold=hold)
    second = server.page("/second", "<title>Second</title><script src=/slow.js></script>")
    # The load listener runs on until the navigation's response has come, so the first document's load ends after it.
    first = server.page(
        "/first",
        "<script>addEventListener('load', () => {"
        "  location.href = '/second'; const end = Date.now() + 1000; while (Date.now() < end);"
        "});</script>",
    )

    # The script is held a little after it is asked for, so that a navigation that ended too soon would find it pending.
    def release_once_asked_for() -> None:
        server.wait_for("/slow.js")
        time.sleep(0.5)
        hold.set()

    release = threading.Thread(target=release_once_asked_for, daemon=True)
    release.start()

    with _open_page(session, first) as page:
        assert _next(page).url == second
        assert page.evaluate("[document.title, document.readyState, window.slow]") == ["Second", "complete", 1]
    release.join()


def test_a_javascript_url_runs_from_a_task_and_navigates_nowhere(session: mitto.Session, server: _Server) -> None:
    url = server.page("/", "<body>")

    with _open_page(session, url) as page:
        assert page.evaluate("location.href = 'javascript:window.ran = 1%2B1'; typeof window.ran") == "undefined"
        assert page.evaluate("new Promise(r => setTimeout(() => r(window.ran), 0))") == 2
        assert page.url == url
    assert server.paths() == ["/"]


def test_an_error_in_a_javascript_url_reaches_the_window_from_a_task(session: mitto.Session, server: _Server) -> None:
    url = server.page("/", "<body>")

    with _open_page(session, url) as page:
        # The script's errors are not muted, as a script of another origin's are.
        assert page.evaluate(
            "new Promise((resolve) => {"
            "  let reported = false;"
            "  addEventListener('error', (e) => resolve([e.error instanceof SyntaxError, reported]), {once: true});"
            "  location.href = 'javascript:%+#@?'; reported = true;"
            "})"
        ) == [True, True]


def test_target_matches_the_element_that_the_fragment_indicates(session: mitto.Session, server: _Server) -> None:
    url = server.page("/", "<div id=one>1</div><a name=two>2</a><div id='\u00e9'>3</div><div id=moved>4</div>")
    target = "document.querySelector(':target')?.textContent ?? null"

    # Once the document has parsed, and after each navigation within it: an ID, a link's name, the fragment
    # percent-decoded as UTF-8, and nothing for a fragment that indicates nothing.
    with _open_page(session, url + "#one") as page:
        assert page.evaluate(target) == "1"
        assert page.evaluate(f"location.hash = 'two'; {target}") == "2"
        assert page.evaluate(f"location.hash = '%C3%A9'; {target}") == "3"
        assert page.evaluate(f"location.hash = 'nothing'; {target}") is None
        # The target changes after popstate, from the URL that each navigation committed, so one that a listener
        # starts meanwhile is overwritten by the one it interrupted, as in Chrome.
        assert page.evaluate(
            f"let seen; addEventListener('popstate', () => {{ seen = {target}; }}, {{once: true}});"
            f"location.hash = 'one'; [seen, {target}]"
        ) == [None, "1"]
        assert page.evaluate(
            "navigation.addEventListener('currententrychange', () => { location.hash = 'two'; }, {once: true});"
            f"location.hash = 'nothing'; [location.hash, {target}]"
        ) == ["#two", None]
        # The target stays with its element as it moves, and in another document it is none of that one's.
        assert page.evaluate(
            "location.hash = 'moved'; const moved = document.getElementById('moved');"
            "const other = document.implementation.createHTMLDocument();"
            "other.body.append(other.adoptNode(moved)); const away = moved.matches(':target');"
            "document.body.append(document.adoptNode(moved)); [away, moved.matches(':target')]"
        ) == [False, True]


def test_the_fragment_reveals_closed_details_and_hidden_until_found_ancestors(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page(
        "/",
        "<details id=outer><details id=inner><summary>s</summary><div id=deep>1</div></details></details>"
        "<details id=sum><summary id=title>s</summary><p id=text>2</p></details>"
        "<div id=found hidden=until-found><span id=hid>3</span></div>"
        "<details id=kept><div id=held hidden=until-found><b id=last>4</b></div></details>"
        "<script>window.seen = [];"
        "document.addEventListener('beforematch', (e) => seen.push([e.target.id, e.bubbles, e.isTrusted]));"
        "</script>",
    )
    opened = "['outer', 'inner', 'sum', 'kept'].map((id) => document.getElementById(id).open)"

    # Once the document has parsed, every closed details element around the target opens.
    with _open_page(session, url + "#deep") as page:
        assert page.evaluate(opened) == [True, True, False, False]
        # A navigation within the document reveals too, but not through a details element's summary, which shows.
        assert page.evaluate(f"location.hash = 'title'; {opened}") == [True, True, False, False]
        assert page.evaluate(f"location.hash = 'text'; {opened}") == [True, True, True, False]
        # An ancestor hidden until found gets beforematch, which bubbles, then shows.
        assert page.evaluate("location.hash = 'hid'; [seen.splice(0), found.hidden]") == [
            [["found", True, True]],
            False,
        ]
        # Innermost first, and a listener that hides it for good stops the rest, as in Chrome.
        assert page.evaluate(
            "held.addEventListener('beforematch', () => { held.hidden = true; });"
            f"location.hash = 'last'; [seen.splice(0), held.hidden, {opened}[3]]"
        ) == [[["held", True, True]], True, False]


def test_lang_takes_the_content_language_header_and_a_meta_whose_removal_leaves_it(
    session: mitto.Session, server: _Server
) -> None:
    header = server.page("/header", "<title>Header</title>", [("Content-Language", " fr-CA , en")])
    meta = server.page("/meta", "<meta http-equiv=content-language content=de-DE>", [("Content-Language", "fr-CA")])
    lang = "document.documentElement.matches(':lang({})')"

    with _open_page(session, header) as page:
        assert page.evaluate(lang.format("fr-CA")) is True
    with _open_page(session, meta) as page:
        assert page.evaluate(f"document.querySelector('meta').remove(); {lang.format('de-DE')}") is True


def test_a_new_document_gets_pagereveal_before_its_first_animation_frame(
    session: mitto.Session, server: _Server
) -> None:
    # A frame asked for in the head waits for the body, while a script holds up the parser, so the listener that comes
    # after that script hears pagereveal.
    hold = threading.Event()
    server.routes["/slow.js"] = _Route(b"", headers=[("Content-Type", "text/javascript")], hold=hold)
    url = server.page(
        "/",
        "<script>window.seen = []; requestAnimationFrame(() => seen.push('rAF'));</script>"
        "<script src=/slow.js></script>"
        "<script>addEventListener('pagereveal',"
        " (e) => seen.push([e.constructor.name, e.bubbles, e.cancelable, e.isTrusted]));</script><body>",
    )
    release = threading.Timer(0.5, hold.set)
    release.start()

    with _open_page(session, url) as page:
        assert page.evaluate("new Promise((resolve) => requestAnimationFrame(() => resolve(seen)))") == [
            ["PageRevealEvent", False, False, True],
            "rAF",
        ]
    release.cancel()


def test_a_frame_s_document_of_no_response_gets_pagereveal(session: mitto.Session, server: _Server) -> None:
    # A srcdoc, the synchronous about:blank of a new frame, an about:blank that a navigation commits and one that a
    # traversal makes again each hear pagereveal, as Blink's loader enqueues it for each document that it installs,
    # and a srcdoc that takes the place of a new frame's synchronous about:blank in its window hears one.
    server.page("/next", "<p>next")
    url = server.page("/", "<body>")
    script = """(async () => {
      const seen = [];
      const waiting = [];
      const note = (what) => {
        seen.push(what);
        waiting.splice(0).forEach((check) => check());
      };
      // Resolves once `what` has been seen, at once if it has.
      const heard = (what) => new Promise((resolve) => {
        const check = () => (seen.includes(what) ? resolve() : waiting.push(check));
        check();
      });
      const loaded = (frame) => new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}));
      onmessage = (event) => note(event.data);
      const listen = (frame, name) => frame.contentWindow.addEventListener('pagereveal', () => note(name));
      const counting = (name) =>
        '<script>let n = 0; onpagereveal = () => parent.postMessage("' + name + ' " + (++n), "*");<\\/script>';
      const s = document.createElement('iframe');
      s.srcdoc = counting('srcdoc');
      document.body.appendChild(s);
      await heard('srcdoc 1');
      const b = document.createElement('iframe');
      b.src = 'about:blank';
      document.body.appendChild(b);
      listen(b, 'synchronous about:blank');
      await heard('synchronous about:blank');
      const replaced = document.createElement('iframe');
      document.body.appendChild(replaced);
      replaced.srcdoc = counting('srcdoc in its place');
      await heard('srcdoc in its place 1');
      const a = document.createElement('iframe');
      a.src = '/next';
      document.body.appendChild(a);
      await loaded(a);
      a.onload = () => listen(a, 'about:blank');
      a.src = 'about:blank';
      await heard('about:blank');
      a.onload = null;
      a.src = '/next';
      await loaded(a);
      a.onload = () => listen(a, 'about:blank again');
      history.back();
      await heard('about:blank again');
      // Two more frames of the page, in which a second pagereveal of any of them would come.
      for (let i = 0; i < 2; i++) await new Promise((resolve) => requestAnimationFrame(resolve));
      return seen;
    })()"""

    with _open_page(session, url) as page:
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == [
            "srcdoc 1",
            "synchronous about:blank",
            "srcdoc in its place 1",
            "about:blank",
            "about:blank again",
        ]


def test_location_refuses_a_url_that_does_not_resolve(session: mitto.Session, server: _Server) -> None:
    url = server.page("/", "<body>")

    with _open_page(session, url) as page:
        with pytest.raises(ScriptError) as raised:
            page.evaluate("location.href = 'http://['")
        assert str(raised.value) == (
            "Uncaught SyntaxError: Failed to set the 'href' property on 'Location': 'http://[/' is not a valid URL."
        )
        with pytest.raises(ScriptError) as raised:
            page.evaluate("location.protocol = 'a b'")
        assert str(raised.value).endswith(": 'a b' is an invalid protocol.")


def test_a_navigation_to_a_url_longer_than_chrome_carries_starts_nothing(
    session: mitto.Session, server: _Server
) -> None:
    # Chrome's browser gets no URL of more than 2 MiB and goes to about:blank#blocked, which a Page does not, so the
    # document goes on loading, as no navigation started.
    url = server.page("/", "<script>location.href = '/' + 'x'.repeat(2 * 1024 * 1024);</script><title>Here</title>")

    with _open_page(session, url) as page:
        assert page.evaluate("location.href = '/' + 'y'.repeat(2 * 1024 * 1024); document.title") == "Here"
        assert page.evaluate("new Promise(r => setTimeout(r, 100)).then(() => document.URL)") == url
    assert server.paths() == ["/"]


def test_a_documents_referrer_is_the_referer_that_its_navigation_sent_last(
    session: mitto.Session, server: _Server
) -> None:
    done = server.page("/done", "<title>Done</title>")
    server.routes["/bounce"] = _Route(status=302, headers=[("Location", done)])
    first = server.page("/deep/path?token=1", "<title>First</title>")
    bounce = server.url("/bounce").replace("127.0.0.1", "localhost")

    with _open_page(session, first) as page:
        page.evaluate(f"location.href = '{bounce}'")
        assert _next(page).url == done
        # The hop to another origin cut the Referer to the document's origin, and the hop back does not give the path
        # back, as in Chrome.
        assert page.evaluate("document.referrer") == server.url("/")
    ((bounce_lines,), (done_lines,)) = server.headers_of("/bounce"), server.headers_of("/done")
    assert dict(bounce_lines)["Referer"] == dict(done_lines)["Referer"] == server.url("/")


def test_a_navigation_that_fails_raises_its_error_and_keeps_the_document(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page("/", "<body>kept")
    refused = f"http://127.0.0.1:{refused_port()}/"
    with _open_page(session, url) as page:
        page.evaluate(f"location.href = '{refused}'")
        with pytest.raises(mitto.ConnectionFailedError):
            _next(page)
        assert page.url == url
        assert page.evaluate("document.body.textContent") == "kept"


def test_a_new_navigation_takes_the_place_of_one_that_waits_and_the_same_one_is_dropped(
    session: mitto.Session, server: _Server
) -> None:
    hold = threading.Event()
    server.routes["/slow"] = _Route(b"<title>Slow</title>", headers=[("Content-Type", _HTML)], hold=hold)
    fast = server.page("/fast", "<title>Fast</title>")
    url = server.page("/", "<body>")

    with _open_page(session, url) as page:
        # The same navigation again, within three seconds, is dropped.
        page.evaluate("location.href = '/slow'; location.href = '/slow'")
        assert server.wait_for("/slow")
        page.evaluate("location.href = '/fast'")
        with pytest.raises(mitto.RequestError, match="ERR_ABORTED"):
            _next(page)
        assert _next(page).url == fast
        hold.set()
    assert server.paths().count("/slow") == 1


def test_a_navigation_whose_response_came_ends_when_another_takes_its_place_before_its_document(
    session: mitto.Session, server: _Server
) -> None:
    server.page("/a", "<title>A</title>")
    server.routes["/nothing"] = _Route(status=204)
    url = server.page("/", "<title>Start</title>")

    with _open_page(session, url) as page:
        # The script runs on until the first navigation's response has come, then starts one that keeps the document.
        page.evaluate(
            "location.href = '/a'; const end = Date.now() + 1000; while (Date.now() < end); location.href = '/nothing'"
        )
        with pytest.raises(mitto.RequestError, match="ERR_ABORTED"):
            _next(page)
        assert _next(page) == PageNavigation(url=server.url("/nothing"), status=204, kept_document=True)
        assert page.url == url
        assert page.evaluate("[document.title, location.href]") == ["Start", url]


def test_an_opening_navigation_to_a_204_leaves_the_page_at_about_blank(session: mitto.Session, server: _Server) -> None:
    server.routes["/nothing"] = _Route(status=204)

    with _open_page(session, server.url("/nothing")) as page:
        assert page.url == "about:blank"
        assert page.evaluate("document.URL") == "about:blank"


def test_a_meta_refresh_navigates_once_the_document_has_loaded(session: mitto.Session, server: _Server) -> None:
    second = server.page("/second", "<title>Second</title>")
    first = server.page("/first", "<meta http-equiv=refresh content=\"0; URL='/second'\"><title>First</title>")

    with _open_page(session, first) as page:
        assert _next(page).url == second
        assert page.evaluate("document.title") == "Second"
    (lines,) = server.headers_of("/second")
    assert ("Sec-Fetch-Site", "same-origin") in lines
    assert ("Referer", first) in lines
    assert "Sec-Fetch-User" not in dict(lines)


def test_a_refresh_header_navigates_and_one_to_the_documents_own_url_reloads(
    session: mitto.Session, server: _Server
) -> None:
    # The second page asks for a refresh to its own URL once, through a meta element that its script inserts.
    second = server.page(
        "/second",
        "<script>if (!document.cookie.includes('again=1')) { document.cookie = 'again=1';"
        "const meta = document.createElement('meta'); meta.httpEquiv = 'refresh'; meta.content = '0';"
        "document.head.append(meta); }</script>",
    )
    first = server.page("/first", "<title>First</title>", headers=[("Refresh", "0;url=/second")])

    with _open_page(session, first) as page:
        assert _next(page).url == second
        # A refresh to its own URL reloads it, which validates the cache.
        assert _next(page).url == second
    first_load, reload = server.headers_of("/second")
    assert "Cache-Control" not in dict(first_load)
    assert dict(reload)["Cache-Control"] == "max-age=0"


def test_a_refresh_waits_for_its_delay_and_the_shortest_wins(session: mitto.Session, server: _Server) -> None:
    server.page("/late", "<title>Late</title>")
    server.page("/soon", "<title>Soon</title>")
    first = server.page(
        "/first",
        "<meta http-equiv=refresh content='5; url=/late'><meta http-equiv=refresh content='1.9;/soon'>",
    )

    with _open_page(session, first) as page:
        loaded = time.monotonic()
        assert _next(page).url == server.url("/soon")
        assert time.monotonic() - loaded >= 0.9
    assert "/late" not in server.paths()


def test_a_refresh_to_a_javascript_url_is_refused(session: mitto.Session, server: _Server) -> None:
    url = server.page("/", "<meta http-equiv=refresh content='0; url=javascript:alert(1)'>")

    with _open_page(session, url) as page:
        assert page.evaluate("new Promise(r => setTimeout(r, 100)).then(() => document.URL)") == url
        assert _native.ConsoleMessage(level="error", text=f"Refused to refresh {url} to a javascript: URL") in (
            page.console_messages
        )


def test_window_open_navigates_this_window_for_self_and_opens_no_new_one(
    session: mitto.Session, server: _Server
) -> None:
    second = server.page("/second", "<title>Second</title>")
    first = server.page("/first", "<title>First</title>")

    with _open_page(session, first) as page:
        # No user activated the page, so the pop-up blocker refuses a new window.
        assert page.evaluate("[window.open('/never'), window.open('/never', 'name'), window.open()]") == [
            None,
            None,
            None,
        ]
        with pytest.raises(ScriptError) as raised:
            page.evaluate("window.open('http://[')")
        assert str(raised.value) == (
            "Uncaught SyntaxError: Failed to execute 'open' on 'Window': Unable to open a window with invalid URL"
            " 'http://[/'.\n"
        )
        assert page.evaluate("window.open('/second', '_self', 'noopener') === window") is True
        assert _next(page).url == second
    assert "/never" not in server.paths()


def test_navigation_timing_says_a_reload_and_gives_the_unload_times_of_a_document_of_its_origin(
    session: mitto.Session, server: _Server
) -> None:
    server.page("/second", "<title>Second</title>")
    # A page of no-store whose script's request gets a response of no-store is not kept in the back/forward cache, so it
    # unloads, as in Chrome; a page that the cache keeps has no unload times to give the next one.
    no_store = [("Cache-Control", "no-store")]
    first = server.page("/first", "<title>First</title>", no_store)
    server.routes["/not-stored"] = _Route(headers=[("Content-Type", "text/plain"), *no_store])
    server.routes["/bounce"] = _Route(status=302, headers=[("Location", first)])
    bounce = server.url("/bounce").replace("127.0.0.1", "localhost")
    timing = (
        "(() => { const entry = performance.getEntriesByType('navigation')[0];"
        "return [performance.navigation.type, entry.type, entry.unloadEventStart > 0,"
        "entry.unloadEventStart <= entry.unloadEventEnd, performance.timing.unloadEventStart > 0]; })()"
    )

    with _open_page(session, first) as page:
        # The first document comes from no document, so it has no unload times.
        assert page.evaluate(timing) == [0, "navigate", False, True, False]
        page.evaluate("fetch('/not-stored').then(r => r.text()).then(() => { location.href = '/second'; return 0; })")
        _next(page)
        assert page.evaluate(timing) == [0, "navigate", True, True, True]
        page.evaluate("location.reload()")
        _next(page)
        assert page.evaluate(timing) == [1, "reload", True, True, True]
        # A redirect through another origin hides them, though the navigation comes back to the old document's origin.
        page.evaluate(f"location.href = '{bounce}'")
        assert _next(page).url == first
        assert page.evaluate(timing) == [0, "navigate", False, True, False]


# What the Navigation API's events say, as each fires, and the outcome of a navigate() or reload().
_NAVIGATION_EVENTS = """
<script>
  window.seen = [];
  const entry = (e) => e && [e.url, e.index, e.sameDocument];
  navigation.addEventListener('navigate', (e) => seen.push([
    'navigate', e.navigationType, e.destination.url, e.destination.sameDocument, e.canIntercept, e.hashChange,
    e.cancelable, e.userInitiated, e.info ?? null, e.sourceElement && e.sourceElement.id,
  ]));
  navigation.addEventListener('currententrychange', (e) => seen.push(['currententrychange', entry(e.from)]));
  navigation.addEventListener('navigatesuccess', () => seen.push(['navigatesuccess']));
  navigation.addEventListener('navigateerror', (e) => seen.push([
    'navigateerror', e.error.name + ': ' + e.error.message, e.message,
  ]));
  addEventListener('popstate', () => seen.push(['popstate']));
  addEventListener('hashchange', () => seen.push(['hashchange']));
  window.later = () => new Promise((resolve) => setTimeout(resolve, 0)).then(() => seen.splice(0));
  window.settled = (result) => Promise.allSettled([result.committed, result.finished]).then((outcomes) =>
    outcomes.map((o) => o.status === 'fulfilled' ? 'fulfilled' : o.reason.name + ': ' + o.reason.message));
</script>
"""

_ABORTED = "AbortError: Navigation was aborted"


def test_the_navigate_event_comes_first_and_canceling_it_stops_the_navigation(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page("/", f"<a id=link href=/elsewhere>elsewhere</a>{_NAVIGATION_EVENTS}")

    with _open_page(session, url) as page:
        # A navigation within the document fires navigate, then changes the current entry, then fires popstate; it
        # succeeds later, before hashchange.
        assert page.evaluate("location.hash = 'part'; seen.splice(0)") == [
            ["navigate", "push", url + "#part", True, True, True, True, False, None, None],
            ["currententrychange", [url, 0, True]],
            ["popstate"],
        ]
        assert page.evaluate("later()") == [["navigatesuccess"], ["hashchange"]]
        assert page.evaluate("navigation.entries().map((e) => e.url)") == [url, url + "#part"]
        assert _next(page).url == url + "#part"

        # Canceling navigate stops a navigation to another document before it asks the server, and aborts it, as
        # navigateerror and the promises of navigate() say.
        page.evaluate("navigation.addEventListener('navigate', (e) => e.preventDefault())")
        assert page.evaluate("location.href = '/never'; seen.splice(0)") == [
            ["navigate", "push", server.url("/never"), False, True, False, True, False, None, None],
            ["navigateerror", _ABORTED, "Uncaught "],
        ]
        assert page.evaluate("settled(navigation.navigate('/never', {info: 'given'}))") == [_ABORTED, _ABORTED]
        assert page.evaluate("seen[0][8]") == "given"
        page.evaluate("seen.length = 0; document.getElementById('link').click()")
        assert page.evaluate("seen.splice(0)") == [
            ["navigate", "push", server.url("/elsewhere"), False, True, False, True, False, None, "link"],
            ["navigateerror", _ABORTED, "Uncaught "],
        ]
        assert page.evaluate("location.href") == url + "#part"
    assert server.paths() == ["/"]


def test_intercept_makes_a_navigation_within_the_document_that_ends_with_its_handlers(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page("/", _NAVIGATION_EVENTS)
    app = server.url("/app?view=1")

    with _open_page(session, url) as page:
        page.evaluate(
            "window.release = null;"
            "navigation.addEventListener('navigate', (e) => e.intercept({handler: () => {"
            "  seen.push(['handler', location.href, navigation.transition.navigationType, navigation.transition.from.url]);"
            "  return new Promise((resolve) => { release = resolve; });"
            "}}), {once: true});"
            "window.result = navigation.navigate('/app?view=1', {state: {view: 1}, info: 'from the page'}); 0"
        )
        # It commits at once, with no request, and the handlers run once it has.
        assert _next(page) == PageNavigation(url=app, status=0, same_document=True)
        assert page.url == app
        assert page.evaluate("seen.splice(0)") == [
            ["navigate", "push", app, False, True, False, True, False, "from the page", None],
            ["currententrychange", [url, 0, True]],
            ["handler", app, "push", url],
        ]
        assert page.evaluate(
            "result.committed.then((entry) => [entry === navigation.currentEntry, entry.index, entry.getState()])"
        ) == [True, 1, {"view": 1}]
        # It ends once the handler's promise has settled.
        assert page.evaluate("later().then((events) => [events, navigation.transition !== null])") == [[], True]
        assert page.evaluate("release(); result.finished.then(() => [seen.splice(0), navigation.transition])") == [
            [["navigatesuccess"]],
            None,
        ]

        # A handler's rejection fails the navigation once it has committed: here one that replaces the current entry.
        page.evaluate(
            "navigation.addEventListener('navigate', (e) => e.intercept({"
            "  handler: () => Promise.reject(new TypeError('no view')),"
            "}), {once: true}); 0"
        )
        assert page.evaluate("settled(navigation.navigate('/app?view=2', {history: 'replace'}))") == [
            "fulfilled",
            "TypeError: no view",
        ]
        assert page.evaluate("seen.splice(0)") == [
            ["navigate", "replace", server.url("/app?view=2"), False, True, False, True, False, None, None],
            ["currententrychange", [app, -1, True]],
            ["navigateerror", "TypeError: no view", "Uncaught TypeError: no view"],
        ]
        assert page.evaluate("navigation.entries().map((e) => e.url)") == [url, server.url("/app?view=2")]
        assert _next(page) == PageNavigation(url=server.url("/app?view=2"), status=0, same_document=True)

        # A navigation that starts before an intercepted one has ended aborts it.
        assert page.evaluate(
            "navigation.addEventListener('navigate', (e) => {"
            "  window.signal = e.signal; e.intercept({handler: () => new Promise(() => {})});"
            "}, {once: true});"
            "window.outcome = settled(navigation.navigate('/app?view=3')); location.hash = 'other';"
            "[seen.splice(0), signal.aborted, signal.reason.message]"
        ) == [
            [
                ["navigate", "push", server.url("/app?view=3"), False, True, False, True, False, None, None],
                ["currententrychange", [server.url("/app?view=2"), 1, True]],
                ["navigateerror", _ABORTED, "Uncaught "],
                ["navigate", "push", server.url("/app?view=3#other"), True, True, True, True, False, None, None],
                ["currententrychange", [server.url("/app?view=3"), 2, True]],
                ["popstate"],
            ],
            True,
            "Navigation was aborted",
        ]
        assert page.evaluate("outcome.then((s) => later().then((events) => [s, events]))") == [
            ["fulfilled", _ABORTED],
            [["navigatesuccess"], ["hashchange"]],
        ]
    assert server.paths() == ["/"]


def test_a_second_intercept_handler_runs_after_the_first_has_filled_the_heap(
    session: mitto.Session, server: _Server
) -> None:
    url = server.page("/", "<body>")

    with _open_page(session, url) as page:
        ran = page.evaluate(
            "(async () => {"
            "  const ran = [];"
            "  navigation.addEventListener('navigate', (e) => {"
            "    e.intercept({handler: () => {"
            "      ran.push('first');"
            "      globalThis.kept = [];"
            "      for (let i = 0; i < 3000000; ++i) kept.push({i});"
            "    }});"
            "    e.intercept({handler: () => { ran.push('second'); }});"
            "  }, {once: true});"
            "  await navigation.navigate('/app').finished;"
            "  return ran;"
            "})()",
            timeout=_TIMEOUT_SECONDS,
        )

    assert ran == ["first", "second"]


def test_a_navigate_that_keeps_the_document_stays_pending_until_another_starts(
    session: mitto.Session, server: _Server
) -> None:
    server.routes["/nothing"] = _Route(status=204)
    url = server.page("/", _NAVIGATION_EVENTS)

    with _open_page(session, url) as page:
        page.evaluate(
            "window.outcome = []; const result = navigation.navigate('/nothing');"
            "result.committed.then(() => outcome.push('committed'), (e) => outcome.push('committed ' + e.name));"
            "result.finished.then(() => outcome.push('finished'), (e) => outcome.push('finished ' + e.name)); 0"
        )
        assert _next(page) == PageNavigation(url=server.url("/nothing"), status=204, kept_document=True)
        # Chrome drops such a navigation and leaves its navigate event ongoing, so its promises wait, until the next
        # navigation aborts it.
        assert page.evaluate("later().then(() => outcome)") == []
        assert page.evaluate(
            "location.hash = 'later'; later().then((events) => [outcome,"
            "events.map((e) => e[0] === 'navigateerror' ? e.slice(0, 2) : e[0])])"
        ) == [
            ["committed AbortError", "finished AbortError"],
            [
                ["navigateerror", _ABORTED],
                "navigate",
                "currententrychange",
                "popstate",
                "navigatesuccess",
                "hashchange",
            ],
        ]


def test_navigate_refuses_what_chrome_refuses(session: mitto.Session, server: _Server) -> None:
    url = server.page("/", _NAVIGATION_EVENTS)
    other_origin = url.replace("127.0.0.1", "localhost")

    with _open_page(session, url) as page:
        assert page.evaluate(
            "Promise.all([navigation.navigate('http://['), navigation.navigate('javascript:void 0'),"
            "navigation.navigate('/never', {state: () => 1})].map(settled))"
        ) == [
            ["SyntaxError: Invalid URL 'http://[/'."] * 2,
            ["NotSupportedError: The javascript: protocol is not supported"] * 2,
            ["DataCloneError: Failed to execute 'navigate' on 'Navigation': () => 1 could not be cloned."] * 2,
        ]
        assert page.evaluate("seen.length") == 0

        # A document may not intercept a navigation to another origin.
        assert page.evaluate(
            "navigation.addEventListener('navigate', (e) => {"
            "  try { e.intercept(); } catch (error) { seen.push([error.name, error.message]); }"
            "  e.preventDefault();"
            "}, {once: true});"
            f"location.href = '{other_origin}'; seen.splice(0)"
        ) == [
            ["navigate", "push", other_origin, False, False, False, True, False, None, None],
            [
                "SecurityError",
                f"Failed to execute 'intercept' on 'NavigateEvent': A navigation with URL '{other_origin}' cannot be"
                f" intercepted by in a window with origin '{url.rstrip('/')}' and URL '{url}'.",
            ],
            ["navigateerror", _ABORTED, "Uncaught "],
        ]
    assert server.paths() == ["/"]


def test_a_new_document_keeps_the_entries_of_its_origin_with_how_it_came(
    session: mitto.Session, server: _Server
) -> None:
    second = server.page("/second", "<title>Second</title>")
    third = server.page("/third", "<title>Third</title>")
    first = server.page("/first", "<a id=link href=/third>third</a>")
    other_origin = second.replace("127.0.0.1", "localhost")
    activation = (
        "(() => { const a = navigation.activation;"
        "return [a.navigationType, a.entry === navigation.currentEntry, a.from && [a.from.url, a.from.index,"
        "a.from.sameDocument], a.from === a.entry, navigation.entries().map((e) => [e.url, e.sameDocument]),"
        "navigation.currentEntry.getState() ?? null]; })()"
    )

    with _open_page(session, first) as page:
        # The first document takes the place of the initial about:blank one.
        assert page.evaluate(activation) == ["replace", True, None, False, [[first, True]], None]
        page.evaluate("navigation.navigate('/second', {state: {kept: false}}); 0")
        assert _next(page).url == second
        # Chrome 157 gives no state of a navigate() to the entry of the document that it loads.
        assert page.evaluate(activation) == [
            "push",
            True,
            [first, 0, False],
            False,
            [[first, False], [second, True]],
            None,
        ]
        page.evaluate("navigation.reload(); 0")
        assert _next(page).url == second
        assert page.evaluate(activation) == [
            "reload",
            True,
            [second, 1, True],
            True,
            [[first, False], [second, True]],
            None,
        ]
        page.evaluate("location.replace('/first')")
        assert _next(page).url == first
        assert page.evaluate(activation) == [
            "replace",
            True,
            [second, -1, False],
            False,
            [[first, False], [first, True]],
            None,
        ]
        page.evaluate("document.getElementById('link').click()")
        assert _next(page).url == third
        assert page.evaluate(activation) == [
            "push",
            True,
            [first, 1, False],
            False,
            [[first, False], [first, False], [third, True]],
            None,
        ]
        # A document of another origin sees its own entry alone.
        page.evaluate(f"location.href = '{other_origin}'")
        assert _next(page).url == other_origin
        assert page.evaluate(activation) == ["push", True, None, False, [[other_origin, True]], None]


def test_a_nonce_hides_in_a_document_whose_response_delivered_a_policy(session: mitto.Session, server: _Server) -> None:
    # As Chrome 157 gave: with a Content-Security-Policy header, enforced or report-only, the nonce content attribute of
    # an HTML, SVG or MathML element that goes into the document becomes "" while the element keeps its nonce, but not
    # for moveBefore(), an element of another document or one that a script sets; an empty header or a meta delivers no
    # policy.
    markup = "<div id=parsed nonce=p></div>"
    script = """
        const out = [];
        const parsed = document.getElementById('parsed');
        out.push(JSON.stringify(parsed.getAttribute('nonce')), parsed.nonce);
        const div = document.createElement('div');
        div.setAttribute('nonce', 'a');
        document.body.append(div);
        out.push(JSON.stringify(div.getAttribute('nonce')), div.nonce);
        const moved = document.createElement('div');
        document.body.append(moved);
        moved.setAttribute('nonce', 'm');
        const section = document.body.appendChild(document.createElement('section'));
        section.moveBefore(moved, null);
        out.push(moved.getAttribute('nonce'));
        section.insertBefore(moved, null);
        out.push(JSON.stringify(moved.getAttribute('nonce')));
        const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
        svg.setAttribute('nonce', 's');
        document.body.append(svg);
        const math = document.createElementNS('http://www.w3.org/1998/Math/MathML', 'math');
        math.setAttribute('nonce', 'x');
        document.body.append(math);
        out.push(JSON.stringify(svg.getAttribute('nonce')), JSON.stringify(math.getAttribute('nonce')));
        const other = document.implementation.createHTMLDocument('');
        const inOther = other.createElement('div');
        inOther.setAttribute('nonce', 'o');
        other.body.append(inOther);
        out.push(JSON.stringify(inOther.getAttribute('nonce')));
        out.join(' ')
    """
    enforced = server.page("/enforced", markup, [("Content-Security-Policy", "img-src 'self'")])
    report_only = server.page("/report-only", markup, [("Content-Security-Policy-Report-Only", "img-src 'self'")])
    empty = server.page("/empty", markup, [("Content-Security-Policy", "")])
    meta = server.page("/meta", "<meta http-equiv=Content-Security-Policy content=\"img-src 'self'\">" + markup)

    for url in (enforced, report_only):
        with _open_page(session, url) as page:
            assert page.evaluate(script) == '"" p "" a m "" "" "" "o"'
    for url in (empty, meta):
        with _open_page(session, url) as page:
            assert page.evaluate(script) == '"p" p "a" a m "m" "s" "x" "o"'
