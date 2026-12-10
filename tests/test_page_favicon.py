"""Tests of the icon that a Page asks for once its document has loaded, and again as its icon links change, as Chrome's
favicon driver does, through Session._open_page() and AsyncSession._open_page(), which stay private until M10.

A local server stands for the page's origin and records each request. Each test needs a native library with the Page
program beside it. What the tests of icon links that change expect is what headless Chrome for Testing 157.0.8103.79
asked for on the same pages, each in a profile of its own, with icons of 16 and 32 pixels, which it takes as the best
it can have.
"""

import threading
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import PNG, TIMEOUT_SECONDS, RecordingServer, Route, png

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than a Page takes to ask for an icon after its load event, on a busy runner too.
_ICON_SECONDS = 5.0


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


# What the page's script uses to add an icon link to its head.
_ADD = (
    "window.add = (href, rel = 'icon', media = '') => {"
    " const link = document.createElement('link'); link.rel = rel; link.href = href;"
    " if (media) link.media = media; document.head.append(link); return link; };"
)


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _run(page: Page, script: str) -> None:
    """Run `script` in the page, after _ADD."""
    page.evaluate(f"{_ADD} {{ {script} }} null", timeout=TIMEOUT_SECONDS)


def _settle(page: Page, seconds: float = 1.0) -> None:
    """Let `seconds` pass in the page, longer than a Page takes to ask for an icon after a change."""
    page.evaluate(f"new Promise(resolve => setTimeout(resolve, {seconds * 1000}))", timeout=TIMEOUT_SECONDS)


def _wait_for_count(server: RecordingServer, path: str, count: int) -> bool:
    """Return whether `count` requests for `path` have come, waiting for them up to _ICON_SECONDS."""
    with server.requested:
        return server.requested.wait_for(
            lambda: sum(requested == path for requested, _ in server.requests) >= count, _ICON_SECONDS
        )


def _icons(server: RecordingServer) -> list[str]:
    """Return the path of each request for an icon, in the order they came."""
    return [path for path in server.paths() if path.startswith("/icons/") or path == "/favicon.ico"]


def _held_icon(server: RecordingServer, path: str) -> threading.Event:
    """Serve an icon at `path` that the server answers only once the returned event is set."""
    held = threading.Event()
    server.routes[path] = Route(png(16, 16), headers=[("Content-Type", PNG)], hold=held)
    return held


def test_a_document_with_no_icon_asks_for_its_origins_favicon(session: mitto.Session, server: RecordingServer) -> None:
    server.image("/favicon.ico", png(16, 16))
    url = server.page("/dir/page?query", "<p>no icon</p>")

    with _open_page(session, url):
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)

    # It goes as a caller's request of the kind favicon from the page.
    session.get(server.url("/favicon.ico"), kind="favicon", initiator=url)
    page_lines, caller_lines = server.headers_of("/favicon.ico")
    assert page_lines == caller_lines


def test_a_frame_of_another_origin_that_loads_last_leaves_the_icon_to_the_top_level_document(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The frame's load, at localhost, is the page's last, and fires the top-level document's: the icon that the
    # top-level document's load asks for still goes from the top-level document.
    server.image("/favicon.ico", png(16, 16))
    child = server.page("/child", "<p>child</p>").replace("127.0.0.1", "localhost")
    url = server.page("/framed", f'<iframe src="{child}"></iframe>')

    with _open_page(session, url):
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)

    session.get(server.url("/favicon.ico"), kind="favicon", initiator=url)
    page_lines, caller_lines = server.headers_of("/favicon.ico")
    assert page_lines == caller_lines


def test_the_last_icon_link_wins_and_the_next_is_tried_if_no_image_comes(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/first.png", png(16, 16))
    server.route("/last.png", b"not an image", "text/plain")
    url = server.page(
        "/",
        "<head><link rel=icon href=first.png><link rel='shortcut icon' href=last.png>"
        "<link rel=icon href=print.png media=print></head><p>icons</p>",
    )

    with _open_page(session, url):
        assert server.wait_for_path("/first.png", _ICON_SECONDS)

    # Icons seen later take precedence, one for other media aside; what gives no image leads to the one before it.
    assert [path for path in server.paths() if path.endswith(".png") or path == "/favicon.ico"] == [
        "/last.png",
        "/first.png",
    ]


def test_a_data_icon_asks_for_nothing_and_an_icon_is_asked_for_once(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/icon.png", png(16, 16))
    second = server.page("/second", "<head><link rel=icon href=icon.png></head><p>second</p>")
    url = server.page("/", f"<head><link rel=icon href='data:,'></head><a href='{second}' id=next>next</a>")

    with _open_page(session, url) as page:
        # From a timer, so that the navigation does not end the context of the script that starts it before it returns.
        page.evaluate("setTimeout(() => document.getElementById('next').click()); null", timeout=TIMEOUT_SECONDS)
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        assert server.wait_for_path("/icon.png", _ICON_SECONDS)
        # The download ends before the reload, which would cancel it, as a navigation cancels Chrome's, and the
        # favicon service keeps only an icon whose download ended.
        page.evaluate("new Promise(resolve => setTimeout(resolve, 500))", timeout=TIMEOUT_SECONDS)
        page.evaluate("setTimeout(() => location.reload()); null", timeout=TIMEOUT_SECONDS)
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        page.evaluate("new Promise(resolve => setTimeout(resolve, 1000))", timeout=TIMEOUT_SECONDS)

    # The favicon service keeps what it fetched, so the second load of the page asks for it no more.
    assert "/favicon.ico" not in server.paths()
    assert server.paths().count("/icon.png") == 1


def test_an_icon_link_added_after_load_is_asked_for(session: mitto.Session, server: RecordingServer) -> None:
    server.image("/favicon.ico", png(16, 16))
    server.image("/icons/a.png", png(16, 16))
    url = server.page("/", "<p>no icon yet</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)
        _run(page, "add('/icons/a.png')")
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)

    assert _icons(server) == ["/favicon.ico", "/icons/a.png"]


def test_the_last_of_two_icon_links_added_in_one_task_is_asked_for_alone(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/favicon.ico", png(16, 16))
    server.image("/icons/a.png", png(16, 16))
    server.image("/icons/b.png", png(16, 16))
    url = server.page("/", "<p>no icon yet</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)
        # The favicon service answers from another thread, so the search of the first list never starts.
        _run(page, "add('/icons/a.png'); add('/icons/b.png')")
        assert server.wait_for_path("/icons/b.png", _ICON_SECONDS)
        _settle(page)

    assert _icons(server) == ["/favicon.ico", "/icons/b.png"]


def test_a_changed_href_asks_for_the_new_icon_and_the_same_icons_again_for_nothing(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/icons/a.png", png(16, 16))
    server.image("/icons/b.png", png(16, 16))
    url = server.page("/", "<head><link id=icon rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        _settle(page)
        # The same list asks for nothing, and one whose first icon the favicon service has, nothing either.
        _run(page, "document.getElementById('icon').remove(); add('/icons/a.png').id = 'icon'")
        _run(page, "window.extra = add('/icons/a.png')")
        _settle(page)
        _run(page, "extra.remove()")
        assert _icons(server) == ["/icons/a.png"]
        _run(page, "document.getElementById('icon').href = '/icons/b.png'")
        assert server.wait_for_path("/icons/b.png", _ICON_SECONDS)

    assert _icons(server) == ["/icons/a.png", "/icons/b.png"]


def test_a_touch_icon_and_an_icon_for_other_media_ask_for_nothing(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/icons/a.png", png(16, 16))
    server.image("/icons/b.png", png(16, 16))
    server.image("/icons/t.png", png(16, 16))
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        # Once its download has ended, which a new list would otherwise drop.
        _settle(page, 0.5)
        _run(page, "add('/icons/t.png', 'apple-touch-icon'); add('/icons/b.png', 'icon', 'print')")
        _settle(page)

    # A desktop Chrome takes favicons alone.
    assert _icons(server) == ["/icons/a.png"]


def test_the_next_icon_link_after_the_last_favicon_link_went_asks_for_the_origins_favicon(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/favicon.ico", png(16, 16))
    server.image("/icons/a.png", png(16, 16))
    server.image("/icons/b.png", png(16, 16))
    url = server.page("/", "<head><link id=icon rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        # A link that goes tells the browser of nothing.
        _run(page, "document.getElementById('icon').remove()")
        _settle(page)
        assert _icons(server) == ["/icons/a.png"]
        # One that comes does, though its own media leaves it out of the list.
        _run(page, "add('/icons/b.png', 'icon', 'print')")
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)
        _settle(page)

    assert _icons(server) == ["/icons/a.png", "/favicon.ico"]


def test_an_icon_whose_list_changed_while_it_loaded_is_asked_for_again(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/favicon.ico", png(16, 16))
    server.image("/icons/b.png", png(16, 16))
    held = _held_icon(server, "/icons/a.png")
    url = server.page("/", "<p>no icon yet</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)
        _run(page, "add('/icons/a.png')")
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        _run(page, "window.b = add('/icons/b.png')")
        assert server.wait_for_path("/icons/b.png", _ICON_SECONDS)
        # The favicon service heard nothing of the first download, whose answer comes after a new list.
        held.set()
        _settle(page)
        _run(page, "b.remove(); add('/icons/a.png')")
        assert _wait_for_count(server, "/icons/a.png", 2)
        _settle(page)

    assert _icons(server) == ["/favicon.ico", "/icons/a.png", "/icons/b.png", "/icons/a.png"]


@pytest.mark.parametrize(
    ("path", "count"),
    [
        # An answer of no image is tried again, as each of the two links with its URL.
        pytest.param("/icons/text", 3, id="no-image"),
        # One of 404 the favicon service is unable to download from then on.
        pytest.param("/icons/missing.png", 1, id="not-found"),
    ],
)
def test_an_icon_that_gives_no_image_is_asked_for_again_unless_it_was_not_found(
    session: mitto.Session, server: RecordingServer, path: str, count: int
) -> None:
    server.route("/icons/text", b"not an image", "text/plain")
    server.image("/icons/b.png", png(16, 16))
    url = server.page("/", "<p>no icon yet</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)
        _run(page, f"add('{path}')")
        assert server.wait_for_path(path, _ICON_SECONDS)
        _settle(page, 0.5)
        _run(page, "window.b = add('/icons/b.png')")
        assert server.wait_for_path("/icons/b.png", _ICON_SECONDS)
        _settle(page, 0.5)
        _run(page, f"b.remove(); add('{path}')")
        assert _wait_for_count(server, path, count)
        _settle(page)

    assert server.paths().count(path) == count


def test_a_navigation_within_the_document_to_another_url_drops_the_download_in_flight(
    session: mitto.Session, server: RecordingServer
) -> None:
    held = _held_icon(server, "/icons/a.png")
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        # One that keeps the URL leaves the search alone, and its list is the same.
        _run(page, "history.replaceState(null, '', location.href)")
        _settle(page, 0.5)
        _run(page, "history.pushState(null, '', '/other')")
        # The second request may wait for the first, whose answer the HTTP cache waits for.
        _settle(page, 0.5)
        held.set()
        assert _wait_for_count(server, "/icons/a.png", 2)
        _settle(page)

    assert _icons(server) == ["/icons/a.png", "/icons/a.png"]


def test_a_navigation_within_the_document_once_the_icon_came_asks_for_nothing(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/icons/a.png", png(16, 16))
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        _settle(page, 0.5)
        _run(page, "history.pushState(null, '', '/other')")
        _settle(page)

    assert _icons(server) == ["/icons/a.png"]


@pytest.mark.parametrize(
    "handler",
    [
        pytest.param("new Promise(resolve => setTimeout(resolve, 300))", id="fulfilled"),
        pytest.param("new Promise((_, reject) => setTimeout(() => reject(new Error('no')), 300))", id="rejected"),
    ],
)
def test_an_intercepted_navigation_tells_of_the_icons_again_as_it_finishes(
    session: mitto.Session, server: RecordingServer, handler: str
) -> None:
    held = _held_icon(server, "/icons/a.png")
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        _run(
            page,
            f"navigation.addEventListener('navigate', event => event.intercept({{handler: () => {handler}}}));"
            " navigation.navigate('/other').finished.catch(() => {})",
        )
        _settle(page)
        held.set()
        assert _wait_for_count(server, "/icons/a.png", 2)
        _settle(page)

    assert _icons(server) == ["/icons/a.png", "/icons/a.png"]


@pytest.mark.parametrize(
    ("abort", "count"),
    [
        # The navigation that the first one is waiting on when window.stop() ends it.
        pytest.param("window.stop()", 2, id="stopped"),
        # Another, whose listener cancels it, ends the first as it starts.
        pytest.param("location.hash = 'next'", 2, id="superseded"),
        pytest.param("", 1, id="ongoing"),
    ],
)
def test_an_intercepted_navigation_that_ends_once_it_committed_tells_of_the_icons_again(
    session: mitto.Session, server: RecordingServer, abort: str, count: int
) -> None:
    held = _held_icon(server, "/icons/a.png")
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        # The first navigation commits and never finishes, and any after it is canceled.
        _run(
            page,
            "let first = true; navigation.addEventListener('navigate', event => {"
            " if (first) { first = false; event.intercept({handler: () => new Promise(() => {})}); }"
            " else { event.preventDefault(); } });"
            " navigation.navigate('/other').finished.catch(() => {})",
        )
        _settle(page, 0.5)
        _run(page, abort)
        _settle(page, 0.5)
        held.set()
        assert _wait_for_count(server, "/icons/a.png", count)
        _settle(page)

    assert _icons(server) == ["/icons/a.png"] * count


def test_a_scrolled_intercepted_navigation_that_window_stop_ends_tells_of_the_icons_again(
    session: mitto.Session, server: RecordingServer
) -> None:
    held = _held_icon(server, "/icons/a.png")
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        # Its abort leaves the progress of a navigation that scrolled, which the end of the stop completes.
        _run(
            page,
            "navigation.addEventListener('navigate', event => event.intercept({scroll: 'manual',"
            " handler: () => { event.scroll(); return new Promise(() => {}); }}));"
            " navigation.navigate('/other').finished.catch(() => {})",
        )
        _settle(page, 0.5)
        _run(page, "window.stop()")
        _settle(page, 0.5)
        held.set()
        assert _wait_for_count(server, "/icons/a.png", 2)
        _settle(page)

    assert _icons(server) == ["/icons/a.png", "/icons/a.png"]


def test_a_scrolled_intercepted_navigation_that_another_ends_leaves_the_icons_to_window_stop(
    session: mitto.Session, server: RecordingServer
) -> None:
    held = _held_icon(server, "/icons/a.png")
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><p>icon</p>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        # The second navigation, which its listener cancels, aborts the first, which leaves the frame's progress.
        _run(
            page,
            "let first = true; navigation.addEventListener('navigate', event => {"
            " if (first) { first = false; event.intercept({scroll: 'manual',"
            " handler: () => { event.scroll(); return new Promise(() => {}); }}); }"
            " else { event.preventDefault(); } });"
            " navigation.navigate('/other').finished.catch(() => {})",
        )
        _settle(page, 0.3)
        _run(page, "location.hash = 'next'")
        _settle(page, 0.3)
        _run(page, "window.stop()")
        _settle(page, 0.5)
        held.set()
        assert _wait_for_count(server, "/icons/a.png", 2)
        _settle(page)

    assert _icons(server) == ["/icons/a.png", "/icons/a.png"]


@pytest.mark.parametrize(
    ("handler", "icons"),
    [
        pytest.param("", ["/icons/a.png"], id="kept"),
        pytest.param("document.getElementById('icon').remove();", ["/favicon.ico"], id="removed"),
    ],
)
def test_an_intercepted_navigation_that_the_load_event_starts_holds_the_icons_until_it_finishes(
    session: mitto.Session, server: RecordingServer, handler: str, icons: list[str]
) -> None:
    server.image("/favicon.ico", png(16, 16))
    server.image("/icons/a.png", png(16, 16))
    url = server.page(
        "/",
        "<head><link id=icon rel=icon href=/icons/a.png></head><p>icon</p><script>onload = () => {"
        " navigation.addEventListener('navigate', event => event.intercept({handler: () => {"
        f" {handler} return new Promise(resolve => {{ window.finish = resolve; }}); }}}}));"
        " navigation.navigate('/other'); };</script>",
    )

    with _open_page(session, url) as page:
        _settle(page, 0.5)
        assert _icons(server) == []
        _run(page, "finish()")
        assert server.wait_for_path(icons[0], _ICON_SECONDS)
        _settle(page)

    assert _icons(server) == icons


@pytest.mark.parametrize(
    "then",
    [
        pytest.param("", id="alone"),
        # The drop lets the progress go though another intercepted navigation is ongoing, as Blink's has it.
        pytest.param("navigation.navigate('/third')", id="precommit-handler-pending"),
    ],
)
def test_an_intercepted_navigation_that_the_load_event_starts_tells_of_the_icons_once_the_next_one_is_dropped(
    session: mitto.Session, server: RecordingServer, then: str
) -> None:
    server.image("/icons/a.png", png(16, 16))
    no_content = threading.Event()
    server.routes["/no-content"] = Route(status=204, hold=no_content)
    # The intercepted navigation finishes while the one that its navigatesuccess starts waits for its 204.
    url = server.page(
        "/",
        "<head><link rel=icon href=/icons/a.png></head><p>icon</p><script>onload = () => {"
        " navigation.addEventListener('navigate', event => { const url = event.destination.url;"
        " if (url.endsWith('/other')) event.intercept({handler: () => new Promise(resolve => { window.finish = resolve; })});"
        " else if (url.endsWith('/third')) event.intercept({precommitHandler: () => new Promise(() => {})}); });"
        " navigation.addEventListener('navigatesuccess', () => { location.href = '/no-content'; }, {once: true});"
        " navigation.navigate('/other'); };</script>",
    )

    with _open_page(session, url) as page:
        _run(page, "finish()")
        assert server.wait_for_path("/no-content", _ICON_SECONDS)
        if then:
            _run(page, then)
        _settle(page, 0.5)
        assert _icons(server) == []
        no_content.set()
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        _settle(page)

    assert _icons(server) == ["/icons/a.png"]


def test_a_relative_icon_url_against_an_opaque_base_counts_as_no_icon_link(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/favicon.ico", png(16, 16))
    url = server.page("/", "<head><base href='mailto:icons@example.test'><link rel=icon href=icon.png></head>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)
        _settle(page, 0.5)

    assert _icons(server) == ["/favicon.ico"]


def test_an_icon_link_whose_url_may_be_dangling_markup_tells_of_nothing(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/favicon.ico", png(16, 16))
    server.image("/icons/a.png", png(16, 16))
    url = server.page("/", "<head><link id=icon rel=icon href=/icons/a.png></head><p>icon</p>")
    # A link in the body is in no list, but tells of the head's.
    in_body = (
        "const link = document.createElement('link'); link.rel = 'icon'; link.href = {href}; document.body.append(link)"
    )

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        _run(page, "document.getElementById('icon').remove()")
        _run(page, in_body.format(href="'/icons/x\\n<y.png'"))
        _settle(page)
        assert _icons(server) == ["/icons/a.png"]
        _run(page, in_body.format(href="'/icons/y.png'"))
        assert server.wait_for_path("/favicon.ico", _ICON_SECONDS)

    assert _icons(server) == ["/icons/a.png", "/favicon.ico"]


def test_a_page_that_stopped_its_own_load_asks_for_no_icon_it_adds_later(
    session: mitto.Session, server: RecordingServer
) -> None:
    server.image("/favicon.ico", png(16, 16))
    server.image("/icons/a.png", png(16, 16))
    url = server.page("/", "<p>before</p><script>window.stop()</script><p>after</p>")

    # Chrome's browser never hears that its load event was dispatched, which it waits for.
    with _open_page(session, url) as page:
        _settle(page, 0.5)
        _run(page, "add('/icons/a.png')")
        _settle(page)

    assert _icons(server) == []


def test_an_icon_link_added_in_a_frame_asks_for_nothing(session: mitto.Session, server: RecordingServer) -> None:
    server.image("/icons/a.png", png(16, 16))
    server.image("/icons/b.png", png(16, 16))
    server.page("/child", "<p>child</p>")
    url = server.page("/", "<head><link rel=icon href=/icons/a.png></head><iframe src=/child></iframe>")

    with _open_page(session, url) as page:
        assert server.wait_for_path("/icons/a.png", _ICON_SECONDS)
        _run(
            page,
            "const child = frames[0].document; const link = child.createElement('link'); link.rel = 'icon';"
            " link.href = '/icons/b.png'; child.head.append(link)",
        )
        _settle(page)

    assert _icons(server) == ["/icons/a.png"]
