"""Tests of Chrome's pop-up blocker in a Page: a window that it refuses keeps the page out of the back/forward cache when
the top-level frame next commits another document, and a window asked for while a document of the page is being left
is refused with a message in the console, as Chrome 157 has it. Each expected value is what Chrome for Testing
157.0.8103.79 gave for the same pages and scripts in a new tab, with its pop-up blocker on.

A local server serves each page. Each test goes through both APIs, and needs a native library with the Page program
beside it, as CI's native job installs it on every Host.
"""

from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page, PageNavigation
from tests.page_server import HTML, TIMEOUT_SECONDS, RecordingServer, Route, without_favicon

pytestmark = pytest.mark.usefixtures("both_apis")

# A page that logs what it hears of its lifecycle, in order, in its sessionStorage, which outlives it.
_LOGGING = """<script>
const log = (entry) => { sessionStorage.log = JSON.stringify([...JSON.parse(sessionStorage.log || '[]'), entry]); };
addEventListener('pagehide', e => log('pagehide:' + e.persisted));
addEventListener('pageshow', e => log('pageshow:' + e.persisted));
document.addEventListener('visibilitychange', () => log('visibilitychange:' + document.visibilityState));
document.addEventListener('freeze', () => log('freeze'));
document.addEventListener('resume', () => log('resume'));
</script>"""
_LEFT = ["pagehide:true", "visibilitychange:hidden", "freeze"]
_KEPT = [*_LEFT, "resume", "visibilitychange:visible", "pageshow:true"]
# The cache let it go once it had it, with no more events, so with no unload events, which would log
# "pagehide:false", and the traversal loaded it again.
_NOT_KEPT = [*_LEFT, "pageshow:false"]
_SANDBOX = [("Content-Security-Policy", "sandbox allow-scripts allow-same-origin")]
# A response that the HTTP cache does not serve again, so that a traversal back to a page that the cache let go asks
# for it again, where the back/forward cache asks nothing.
_NO_STORE = [("Cache-Control", "no-store")]
# What a frame does once it has loaded, and then it goes.
_IN_FRAME = (
    "const f = await new Promise(r => { const f = document.createElement('iframe'); f.src = '/child';"
    " f.onload = () => r(f); document.body.append(f); }); {act} f.remove();"
)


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


def _log_once_loaded(page: Page) -> list[str]:
    """Return the page's log once its load has ended and its pageshow has run."""
    return page.evaluate(
        "new Promise(r => document.readyState === 'complete' ? setTimeout(r) :"
        " addEventListener('load', () => setTimeout(r))).then(() => JSON.parse(sessionStorage.log))"
    )


_OPENED = "log('open:' + (open('/popup'{features}) === null));"


@pytest.mark.parametrize(
    ("act", "markup", "headers", "cross_site", "kept"),
    [
        ("", "", [], False, True),
        (_OPENED.format(features=""), "", [], False, False),
        ("", "", _NO_STORE, False, True),
        (_OPENED.format(features=""), "", _NO_STORE, False, False),
        (_OPENED.format(features=", 'nosuchframe'"), "", [], False, False),
        (_OPENED.format(features=", '_blank', 'noopener'"), "", [], False, False),
        # A background window is Chrome's for no page, whatever the feature's value, unless it is persistent too.
        (_OPENED.format(features=", '_blank', 'background'"), "", [], False, True),
        (_OPENED.format(features=", '_blank', 'background=no'"), "", [], False, True),
        (_OPENED.format(features=", '_blank', 'background,persistent'"), "", [], False, False),
        (_OPENED.format(features=", '_blank', 'persistent'"), "", [], False, False),
        ("document.getElementById('l').click();", '<a id=l href="/popup" target="_blank">l</a>', [], False, False),
        (
            "document.getElementById('f').submit();",
            '<form id=f action="/popup" target="_blank"><input name=q value=1></form>',
            [],
            False,
            False,
        ),
        # A sandbox that withholds pop-ups refuses the window before the blocker hears of it.
        (_OPENED.format(features=""), "", _SANDBOX, False, True),
        ("", "", _SANDBOX, False, True),
        # A frame's window counts for its page, which the cache keeps once the frame has gone.
        (_IN_FRAME.replace("{act}", "log('open:' + (f.contentWindow.open('/popup') === null));"), "", [], False, False),
        (_IN_FRAME.replace("{act}", ""), "", [], False, True),
        # A navigation within the document lets nothing go.
        (_OPENED.format(features="") + " location.hash = '#x';", "", [], False, False),
        # Once the page freezes, Chrome's browser has it in the cache, and asks nothing of it.
        (
            "document.addEventListener('freeze', () => log('freeze-open:' + (open('/popup') === null)));",
            "",
            [],
            False,
            True,
        ),
        # Its pagehide and visibilitychange run before the browser hears of a next document of its process, and after
        # it has the page in the cache for one of another site's.
        (
            "addEventListener('pagehide', () => log('pagehide-open:' + (open('/popup') === null)));",
            "",
            [],
            False,
            False,
        ),
        ("addEventListener('pagehide', () => log('pagehide-open:' + (open('/popup') === null)));", "", [], True, True),
        (
            "document.addEventListener('visibilitychange', () => log('visibility-open:' + (open('/popup') === null)));",
            "",
            [],
            False,
            False,
        ),
    ],
    ids=[
        "nothing",
        "open",
        "no-store-nothing",
        "no-store",
        "named",
        "noopener",
        "background",
        "background-no",
        "background-persistent",
        "persistent",
        "link",
        "form",
        "sandboxed",
        "sandboxed-nothing",
        "frame",
        "frame-nothing",
        "fragment",
        "freeze",
        "pagehide",
        "pagehide-other-site",
        "visibilitychange",
    ],
)
def test_a_window_that_the_pop_up_blocker_refuses_keeps_the_page_out_of_the_cache(
    session: mitto.Session,
    server: RecordingServer,
    act: str,
    markup: str,
    headers: list[tuple[str, str]],
    cross_site: bool,
    kept: bool,
) -> None:
    first = server.page("/a", "<title>A</title>" + markup + _LOGGING, headers)
    second = server.page("/b", "<title>B</title>")
    server.page("/child", "<title>child</title>")
    if cross_site:
        second = second.replace("127.0.0.1", "localhost")

    with _open_page(session, first) as page:
        assert _log_once_loaded(page) == ["pageshow:false"]
        page.evaluate(f"(async () => {{ {act} }})().then(() => 0)")
        page.evaluate(f"location.href = {second!r}; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        # Back to the entry that a fragment made, if any.
        entry = first + ("#x" if "location.hash" in act else "")
        assert _next_document(page) == PageNavigation(url=entry, status=200, restored=kept)
        log = _log_once_loaded(page)
        messages = [message.text for message in page.console_messages]
    # The window opens nothing, and the blocker says nothing of it.
    asked = [entry for entry in log if entry.endswith("open:true")]
    rest = [entry for entry in log if entry not in asked][1:]
    assert len(asked) == act.count("=== null")
    assert rest == (_KEPT if kept else _NOT_KEPT)
    paths = without_favicon(server.paths())
    loaded = ["/a", *(["/child"] if "/child" in act else []), "/b"]
    if kept:
        assert paths == loaded
    elif headers == _NO_STORE:
        # The traversal asks for the page again, where the back/forward cache would have asked nothing.
        assert paths == [*loaded, "/a"]
    else:
        # Chrome's HTTP cache answers the traversal of a response that it stored, which a Session with no cache, the
        # default, asks the server for again, whatever kept the page out.
        assert paths[: len(loaded)] == loaded
        assert "/popup" not in paths
    blocked = [text for text in messages if text.startswith("Blocked ")]
    assert blocked == (
        [
            f"Blocked opening '{server.url('/popup')}' in a new window because the request was made in a sandboxed"
            " frame whose 'allow-popups' permission is not set."
        ]
        if headers == _SANDBOX and act
        else []
    )


def test_a_frame_that_a_policy_removes_as_it_asks_for_a_window_marks_nothing(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>")
    server.page(
        "/child",
        "<title>child</title><script>trustedTypes.createPolicy('default', {createScript: (s) => {"
        " frameElement.remove(); return s; }}); window.go = () => open('javascript:1');</script>",
        [("Content-Security-Policy", "require-trusted-types-for 'script'")],
    )

    with _open_page(session, first) as page:
        # Chrome 157's renderer crashes as its CreateNewWindow() reaches the page of the frame that the policy took
        # away. The Page opens nothing, and the page that the frame was in keeps its place in the cache.
        assert page.evaluate(
            "new Promise(r => { const f = document.createElement('iframe'); f.src = '/child';"
            " f.onload = () => r(f); document.body.append(f); })"
            ".then(f => { const opened = f.contentWindow.go(); return [opened === null, f.isConnected]; })"
        ) == [True, False]
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=first, status=200, restored=True)
    assert without_favicon(server.paths()) == ["/a", "/child", "/b"]


def test_a_page_that_the_blocker_kept_out_lets_the_refusal_go_with_its_next_document(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>" + _LOGGING)
    second = server.page("/b", "<title>B</title>" + _LOGGING)
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate("open('/popup'); location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("location.href = '/c'; 0")
        assert _next_document(page).url == third
        # The refusal went as B committed, so the cache kept B.
        page.evaluate("history.back()")
        assert _next_document(page) == PageNavigation(url=second, status=200, restored=True)
        assert _log_once_loaded(page) == [
            "pageshow:false",
            *_LEFT,
            "pageshow:false",
            *_KEPT,
        ]
    assert without_favicon(server.paths()) == ["/a", "/b", "/c"]


@pytest.mark.parametrize(
    ("listener", "opener", "message", "log"),
    [
        (
            "addEventListener('beforeunload'",
            "frames[0]",
            "Blocked popup during beforeunload.",
            ["open:true", "pagehide:false", "visibilitychange:hidden"],
        ),
        (
            "addEventListener('pagehide'",
            "frames[0]",
            "Blocked popup during pagehide.",
            ["pagehide:false", "open:true", "visibilitychange:hidden"],
        ),
        (
            "document.addEventListener('visibilitychange'",
            "frames[0]",
            "Blocked popup during visibilitychange.",
            ["pagehide:false", "visibilitychange:hidden", "open:true"],
        ),
        # A document that is being left opens nothing itself, and nothing says so.
        ("addEventListener('pagehide'", "window", None, ["pagehide:false", "open:true", "visibilitychange:hidden"]),
        ("addEventListener('beforeunload'", "window", None, ["open:true", "pagehide:false", "visibilitychange:hidden"]),
    ],
    ids=["beforeunload", "pagehide", "visibilitychange", "own-pagehide", "own-beforeunload"],
)
def test_a_window_asked_for_as_the_page_is_left_is_refused(
    session: mitto.Session, server: RecordingServer, listener: str, opener: str, message: str | None, log: list[str]
) -> None:
    # Its status keeps it out of the cache, so that it unloads.
    markup = f"<title>A</title><iframe src='/child'></iframe>{_LOGGING}"
    server.routes["/a"] = Route(markup.encode(), status=203, headers=[("Content-Type", HTML)])
    first = server.url("/a")
    second = server.page("/b", "<title>B</title>")
    server.page("/child", "<title>child</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "new Promise(r => document.readyState === 'complete' ? r() : addEventListener('load', () => r()))"
            f".then(() => {{ {listener}, () => log('open:' + ({opener}.open('/popup') === null))); return 0; }})"
        )
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        assert page.evaluate("JSON.parse(sessionStorage.log)") == ["pageshow:false", *log]
        errors = [(item.level, item.text) for item in page.console_messages if item.text.startswith("Blocked ")]
    assert errors == ([("error", message)] if message else [])
    assert without_favicon(server.paths()) == ["/a", "/child", "/b"]
