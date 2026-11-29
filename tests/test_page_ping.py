"""Tests of a hyperlink's pings: what a followed link with a ping attribute sends to each of its URLs, through
Session._open_page() and AsyncSession._open_page(), which stay private until M10.

Blink's AnchorElementUtils::SendPings() and PingLoader::SendLinkAuditPing() decide what goes: a keepalive POST of
"PING" as text/ping, with Cache-Control: max-age=0, Ping-To and, from an http: page or to the page's origin, Ping-From,
with no Referer, before the link's download or navigation. A local server stands for the page's origin and another for
a second origin, and a caller's ping of the same link is held to the same lines as the Page's, as the Session's Request
Kind makes both. Each test needs a native library with the Page program beside it.
"""

from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.test_page_requests import _Server, _value  # pyright: ignore[reportPrivateUsage]

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 30.0


@pytest.fixture
def server() -> Iterator[_Server]:
    with _Server() as page_server:
        yield page_server


@pytest.fixture
def other() -> Iterator[_Server]:
    with _Server() as other_server:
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
    return session._open_page(url, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _click(page: Page, markup: str) -> None:
    """Put `markup`, a link with the id "link", in the page's body, and click it."""
    page.evaluate(
        f"document.body.insertAdjacentHTML('beforeend', {markup!r}); document.getElementById('link').click();",
        timeout=_TIMEOUT_SECONDS,
    )


def test_a_followed_link_pings_each_url_of_its_ping_attribute_as_a_callers_ping(
    session: mitto.Session, server: _Server, other: _Server
) -> None:
    server.text("/ping", "")
    other.text("/ping", "")
    url = server.page("/", "<p>pings</p>")

    with _open_page(session, url) as page:
        # Each token goes once, as Blink's SpaceSplitString keeps it.
        _click(page, f'<a id="link" href="#next" ping=" /ping\t{other.url("/ping")}\n/ping">a link</a>')
        assert server.wait_for("/ping")
        assert other.wait_for("/ping")

    destination = f"{url}#next"
    session.post(server.url("/ping"), kind="ping", initiator=url, data="PING", headers={"Ping-To": destination})
    session.post(other.url("/ping"), kind="ping", initiator=url, data="PING", headers={"Ping-To": destination})
    for pinged in (server, other):
        page_lines, caller_lines = pinged.headers_of("/ping")
        assert page_lines == caller_lines
        assert _value(page_lines, "Content-Type") == "text/ping"
        assert _value(page_lines, "Cache-Control") == "max-age=0"
        assert _value(page_lines, "Content-Length") == "4"
        assert _value(page_lines, "Ping-To") == destination
        # The page is http:, so its URL goes to any origin.
        assert _value(page_lines, "Ping-From") == url
        assert _value(page_lines, "Referer") is None
        assert _value(page_lines, "Origin") == server.origin
        assert _value(page_lines, "Sec-Fetch-Mode") == "no-cors"
        assert _value(page_lines, "Sec-Fetch-Dest") == "empty"


def test_a_ping_from_https_says_where_it_was_followed_from_only_to_the_pages_origin(
    session: mitto.Session, server: _Server
) -> None:
    server.text("/ping", "")

    session.post(
        server.url("/ping"), kind="ping", initiator="https://example.com/page", headers={"Ping-To": "https://a.test/"}
    )
    session.post(
        server.url("/ping"), kind="ping", initiator=server.url("/page"), headers={"Ping-To": "https://a.test/"}
    )

    to_another_origin, to_its_own = server.headers_of("/ping")
    assert _value(to_another_origin, "Ping-From") is None
    assert _value(to_its_own, "Ping-From") == server.url("/page")


def test_a_link_pings_before_its_download_and_its_navigation(session: mitto.Session, server: _Server) -> None:
    server.text("/download-ping", "")
    server.text("/navigation-ping", "")
    server.page("/next", "<p>next</p>")
    url = server.page("/", "<p>pings</p>")

    with _open_page(session, url) as page:
        _click(page, '<a id="link" href="/next" download ping="/download-ping">a download</a>')
        assert server.wait_for("/download-ping")
        assert not server.headers_of("/next")
        page.evaluate(
            "const link = document.getElementById('link'); link.removeAttribute('download');"
            " link.ping = '/navigation-ping'; link.click();",
            timeout=_TIMEOUT_SECONDS,
        )
        assert server.wait_for("/next")
        # It outlives the document that the navigation replaces, over a connection of its own, so it may come later.
        assert server.wait_for("/navigation-ping")


def test_a_link_sends_no_ping_where_blink_sends_none(session: mitto.Session, server: _Server) -> None:
    for path in ("/dangling", "/area", "/disconnected-area", "/last"):
        server.text(path, "")
    url = server.page("/", "<p>pings</p>")

    with _open_page(session, url) as page:
        # A line break or a tab with a "<" may be dangling markup, and a URL that is not HTTP(S) gets none.
        _click(page, '<a id="link" href="#a" ping="/dangling\n<">a link</a>')
        page.evaluate(
            "document.getElementById('link').remove();"
            " const area = document.createElement('area'); area.href = '#b'; area.ping = '/disconnected-area';"
            " area.click();"
            " const map = document.createElement('map'); const shown = document.createElement('area');"
            " shown.href = '#c'; shown.ping = 'data:,ping /area'; map.append(shown); document.body.append(map);"
            " shown.click();"
            " const last = document.createElement('a'); last.href = '#d'; last.ping = '/last';"
            " document.body.append(last); last.click();",
            timeout=_TIMEOUT_SECONDS,
        )
        assert server.wait_for("/last")
        assert server.wait_for("/area")

    assert not server.headers_of("/dangling")
    assert not server.headers_of("/disconnected-area")


def test_a_link_pings_from_its_own_documents_window_whichever_script_clicks_it(
    session: mitto.Session, server: _Server
) -> None:
    server.text("/ping", "")
    frame = server.page("/frame", "<p>frame</p>")
    url = server.page("/", '<iframe id="frame" src="/frame"></iframe>')

    with _open_page(session, url) as page:
        page.evaluate(
            "new Promise((resolve) => {"
            " const frame = document.getElementById('frame');"
            " const go = () => { const link = document.createElement('a'); link.ping = '/ping'; link.href = '/next';"
            " frame.contentDocument.body.append(link); link.click(); resolve(); };"
            " frame.contentDocument.readyState === 'complete' ? go() : frame.onload = go; })",
            timeout=_TIMEOUT_SECONDS,
        )
        assert server.wait_for("/ping")

    (lines,) = server.headers_of("/ping")
    assert _value(lines, "Ping-From") == frame
    assert _value(lines, "Ping-To") == server.url("/next")


def test_a_ping_says_where_a_link_goes_as_chrome_writes_its_url(session: mitto.Session, server: _Server) -> None:
    for number in range(1, 7):
        server.text(f"/p{number}", "")
    url = server.page("/", "<p>pings</p>")

    with _open_page(session, url) as page:
        page.evaluate(
            "const click = (href, ping) => { const a = document.createElement('a'); a.setAttribute('href', href);"
            " a.ping = ping; document.body.append(a); a.click(); a.remove(); };"
            " click('//[', '/p1'); click('http://a b/', '/p2'); click('#x', '/p3 /p4'); click('mailto:x', '/p5');"
            " click('javascript:void 0', '/p6');",
            timeout=_TIMEOUT_SECONDS,
        )
        for number in range(1, 7):
            assert server.wait_for(f"/p{number}")

    # As Chrome for Testing 157 sent them: what a URL that does not resolve keeps of its text, and the document's URL
    # once the navigation to its fragment has given it one.
    sent = {
        number: (
            _value(server.headers_of(f"/p{number}")[0], "Ping-To"),
            _value(server.headers_of(f"/p{number}")[0], "Ping-From"),
        )
        for number in range(1, 7)
    }
    assert sent == {
        1: ("http://[/", url),
        2: ("http://a%20b/", url),
        3: (f"{url}#x", url),
        4: (f"{url}#x", url),
        5: ("mailto:x", f"{url}#x"),
        6: ("javascript:void 0", f"{url}#x"),
    }
