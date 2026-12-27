"""What the user's activation lets a page do, through both APIs: the windows that a click or a key opens, a navigation that
says the user started it, and one of the top-level frame that a frame of another site starts.

The expected values are what Blink's and Chrome's sources of 157 make of the same input, and those of `Sec-Fetch-User` are
also in the Baselines of the clicks. docs/runtime.md, "Input", says what a Page does.
"""

import threading
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page, PagePopup
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

pytestmark = pytest.mark.usefixtures("both_apis")

# The element that a test clicks is `t`, and each document counts what its navigate events say of the user in its
# sessionStorage, which outlives it.
_PAGE = """<!DOCTYPE html><title>t</title>
<style>
  body { margin: 0; height: 400px; }
  #t { position: absolute; left: 0; top: 0; width: 100px; height: 100px; margin: 0; border: 0; padding: 0; }
</style>
<script>
  navigation.onnavigate = (event) => {
    sessionStorage.log = JSON.stringify([...JSON.parse(sessionStorage.log || "[]"), event.userInitiated]);
  };
</script>"""
_LOGGED = "JSON.parse(sessionStorage.log || '[]')"
_WHERE = "[location.pathname + location.search, navigator.userActivation.isActive]"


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


def _click(page: Page, button: str = "left") -> None:
    page.mouse.move([(50.0, 50.0, 0.0)], timeout=TIMEOUT_SECONDS)
    page.mouse.down(button, timeout=TIMEOUT_SECONDS)
    page.mouse.up(button, timeout=TIMEOUT_SECONDS)


def _popup_of(page: Page) -> PagePopup:
    popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)
    popup.wait_for_load(timeout=TIMEOUT_SECONDS)
    return popup


def _user_of(server: RecordingServer, path: str) -> list[str | None]:
    """Return the Sec-Fetch-User of each request for `path`."""
    return [dict(headers).get("Sec-Fetch-User") for headers in server.headers_of(path)]


@pytest.mark.parametrize(
    ("markup", "path", "user", "initiated"),
    [
        ('<a id="t" href="/next">t</a>', "/next", "?1", True),
        ('<form action="/next"><input name="q" hidden><button id="t">t</button></form>', "/next?q=", "?1", True),
        # The user's activation goes with what a script does of it, which no event of the user's starts by itself.
        ("""<div id="t" onclick="location.href = '/next'"></div>""", "/next", "?1", False),
        ('<div id="t" onclick="a.click()"></div><a id="a" href="/next">a</a>', "/next", "?1", False),
        (
            '<div id="t" onclick="f.submit()"></div><form id="f" action="/next"><input name="q" hidden></form>',
            "/next?q=",
            "?1",
            False,
        ),
        # A window that opened first has used it up. A listener in the markup has the document's open() for its own.
        ("""<div id="t" onclick="window.open('/popup'); location.href = '/next'"></div>""", "/next", None, False),
    ],
    ids=["a link", "a button", "location", "a script's click", "a script's submission", "after a window"],
)
def test_a_navigation_that_a_click_starts_is_the_user_s(
    session: mitto.Session, server: RecordingServer, markup: str, path: str, user: str | None, initiated: bool
) -> None:
    server.page(path, _PAGE)
    server.page("/popup", _PAGE)
    with _open_page(session, server.page("/", _PAGE + markup)) as page:
        _click(page)
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        # The activation that began the navigation is not the next document's.
        assert page.evaluate(_WHERE) == [path, False]
        assert page.evaluate(_LOGGED) == [initiated]
    assert _user_of(server, path) == [user]


def test_a_navigation_without_a_click_is_not_the_user_s(session: mitto.Session, server: RecordingServer) -> None:
    server.page("/next", _PAGE)
    with _open_page(session, server.page("/", _PAGE + '<a id="t" href="/next">t</a>')) as page:
        page.evaluate("t.click()")
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        assert page.evaluate(_LOGGED) == [False]
    assert _user_of(server, "/next") == [None]


def test_a_navigation_within_the_document_leaves_the_activation(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The page looks itself, as an activation lasts five seconds.
    markup = """<a id="t" href="#next">t</a><script>
      const changed = new Promise((resolve) => {
        onhashchange = () => resolve([location.hash, navigator.userActivation.isActive]);
      });
    </script>"""
    with _open_page(session, server.page("/", _PAGE + markup)) as page:
        _click(page)
        assert page.evaluate("changed", timeout=TIMEOUT_SECONDS) == ["#next", True]
        assert page.evaluate(_LOGGED) == [True]


def test_a_click_opens_one_window(session: mitto.Session, server: RecordingServer) -> None:
    script = "[window.open('/popup') !== null, navigator.userActivation.isActive, window.open('/second') !== null]"
    server.page("/popup", _PAGE)
    server.page("/second", _PAGE)
    markup = f"""<button id="t" onclick="window.opened = {script}">t</button>"""
    with _open_page(session, server.page("/", _PAGE + markup)) as page:
        assert page.evaluate(script) == [False, False, False]
        _click(page)
        assert page.evaluate("opened") == [True, False, False]
        popup = _popup_of(page)
        assert popup.evaluate("[location.pathname, opener !== null, navigator.userActivation.isActive]") == [
            "/popup",
            True,
            False,
        ]
        assert page.evaluate("open('/second') === null")
        assert len(page.popups) == 1
    assert _user_of(server, "/popup") == ["?1"]
    assert "/second" not in server.paths()


@pytest.mark.parametrize("target", ['target="_blank"', 'target="named"', 'target="_blank" rel="opener"'])
def test_a_click_opens_the_window_that_a_link_names(
    session: mitto.Session, server: RecordingServer, target: str
) -> None:
    server.page("/popup", _PAGE)
    markup = f'<a id="t" href="/popup" {target}>t</a>'
    with _open_page(session, server.page("/", _PAGE + markup)) as page:
        _click(page)
        popup = _popup_of(page)
        assert popup.evaluate("[location.pathname, opener !== null]") == ["/popup", target != 'target="_blank"']
        assert page.evaluate(_WHERE) == ["/", False]
    assert _user_of(server, "/popup") == ["?1"]


_LINK = '<a id="t" href="/popup" target="_self">t</a>'
_FORM = '<form action="/popup"><button id="t">t</button></form>'


@pytest.mark.parametrize(
    ("markup", "path", "held", "how"),
    [
        (_LINK, "/popup", "Control", "left"),
        (_LINK, "/popup", "Shift", "left"),
        (_LINK, "/popup", None, "middle"),
        (_LINK, "/popup", "Control", "Enter"),
        (_LINK, "/popup", "Shift", "Enter"),
        (_FORM, "/popup?", "Control", "left"),
        (_FORM, "/popup?", "Shift", "Enter"),
    ],
)
def test_the_keys_and_the_button_of_a_click_ask_for_a_new_tab_or_window(
    session: mitto.Session, server: RecordingServer, markup: str, path: str, held: str | None, how: str
) -> None:
    server.page(path, _PAGE)
    url = server.page("/", _PAGE + markup)
    with _open_page(session, url) as page:
        page.evaluate("sessionStorage.own = 'yes'")
        if how == "Enter":
            page.evaluate("t.focus()")
        if held is not None:
            page.keyboard.down(held, timeout=TIMEOUT_SECONDS)
        if how == "Enter":
            page.press("Enter", timeout=TIMEOUT_SECONDS)
        else:
            _click(page, how)
        if held is not None:
            page.keyboard.up(held, timeout=TIMEOUT_SECONDS)
        popup = _popup_of(page)
        # A tab of its own, which the page has no hold of and which has none of its storage.
        assert popup.evaluate("[opener, name, document.referrer, sessionStorage.own ?? null, history.length]") == [
            None,
            "",
            url,
            None,
            1,
        ]
        # The page stays, with no navigate event, and the window has used the activation up.
        assert page.evaluate(f"[...{_WHERE}, {_LOGGED}]") == ["/", False, []]
    assert _user_of(server, path) == ["?1"]


def test_a_script_s_click_with_control_opens_a_tab_only_with_the_activation(
    session: mitto.Session, server: RecordingServer
) -> None:
    script = "l.dispatchEvent(new MouseEvent('click', {ctrlKey: true, cancelable: true}))"
    server.page("/popup", _PAGE)
    markup = f"""<div id="t" onclick="{script}"></div><a id="l" href="/popup">l</a>"""
    with _open_page(session, server.page("/", _PAGE + markup)) as page:
        page.evaluate(script)
        assert "/popup" not in server.paths()
        _click(page)
        assert _popup_of(page).evaluate("location.pathname") == "/popup"
        assert page.evaluate(_WHERE) == ["/", False]
        assert len(page.popups) == 1
    assert _user_of(server, "/popup") == ["?1"]


@pytest.mark.parametrize("sandbox", ["", 'sandbox="allow-scripts allow-top-navigation-by-user-activation"'])
def test_a_frame_of_another_site_navigates_the_page_once_it_has_been_clicked(
    session: mitto.Session, server: RecordingServer, sandbox: str
) -> None:
    other = server.origin.replace("127.0.0.1", "localhost")
    server.page("/next", _PAGE)
    server.page(
        "/frame",
        f"""{_PAGE}<div id="t"></div><script>
          const go = () => {{ try {{ top.location.href = "{other}/next"; return "went"; }} catch (e) {{ return e.name; }} }};
          parent.postMessage(go(), "*");
          t.onclick = go;
        </script>""",
    )
    markup = f"""<script>window.said = new Promise((resolve) => {{ onmessage = (e) => resolve(e.data); }});</script>
      <iframe id="t" {sandbox} src="{other}/frame"></iframe>"""
    with _open_page(session, server.page("/", _PAGE + markup)) as page:
        assert page.evaluate("said", timeout=TIMEOUT_SECONDS) == "SecurityError"
        assert page.evaluate("location.pathname") == "/"
        _click(page)
        assert page.wait_for_navigation(timeout=TIMEOUT_SECONDS).url == f"{other}/next"
    # Chrome's browser takes the gesture out of what a document of another process asks of the page's frame.
    assert _user_of(server, "/next") == [None]


_NEVER_ACTIVATED = (
    "Blocked attempt to show a 'beforeunload' confirmation panel for a frame that never had a user gesture since its load."
    " https://www.chromestatus.com/feature/5082396709879808"
)
_ONE_ALREADY = "Blocked attempt to show multiple 'beforeunload' confirmation panels for a single navigation."


@pytest.mark.parametrize(
    ("clicked", "sandbox", "said"),
    [
        (False, "", [_NEVER_ACTIVATED, _NEVER_ACTIVATED]),
        # Chrome asks the user about the page's, which leaves here, and not again about the frame's.
        (True, "", [_ONE_ALREADY]),
        (True, 'sandbox="allow-scripts allow-same-origin"', [_ONE_ALREADY]),
    ],
    ids=["no click", "a click", "a click and a sandbox"],
)
def test_a_canceled_beforeunload_says_why_chrome_asks_nobody(
    session: mitto.Session, server: RecordingServer, clicked: bool, sandbox: str, said: list[str]
) -> None:
    cancel = "<script>onbeforeunload = (event) => event.preventDefault();</script>"
    server.page("/next", _PAGE)
    server.page("/frame", _PAGE + cancel)
    markup = f'<div id="t"></div><iframe {sandbox} src="/frame" style="margin-top: 200px"></iframe>{cancel}'
    with _open_page(session, server.page("/", _PAGE + markup)) as page:
        if clicked:
            _click(page)
        page.evaluate("location.href = '/next'; 0")
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        assert page.evaluate("location.pathname") == "/next"
        assert [message.text for message in page.console_messages if "beforeunload" in message.text] == said


@pytest.mark.parametrize("clicked", [False, True], ids=["a script", "a click"])
def test_only_the_user_s_navigation_takes_the_place_of_a_history_navigation_that_waits(
    session: mitto.Session, server: RecordingServer, clicked: bool
) -> None:
    # The window that the blocker refuses keeps the page out of the back/forward cache, and no-store out of the HTTP
    # cache, so going back to it asks the server again.
    first = server.page("/first", "<script>open('/popup')</script>", [("Cache-Control", "no-store")])
    server.page("/second", _PAGE + '<a id="t" href="/next">t</a>')
    server.page("/next", _PAGE)
    released = threading.Event()
    with _open_page(session, first) as page:
        page.evaluate("location.href = '/second'; 0")
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        server.routes["/first"].hold = released
        try:
            page.evaluate("history.back(); 0")
            with server.requested:
                assert server.requested.wait_for(
                    lambda: [path for path, _ in server.requests].count("/first") == 2, TIMEOUT_SECONDS
                )
            if clicked:
                _click(page)
                assert server.wait_for_path("/next")
            else:
                page.evaluate("t.click()")
        finally:
            released.set()
        if clicked:
            with pytest.raises(mitto.RequestError, match="ERR_ABORTED"):
                page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        page.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        assert page.evaluate("location.pathname") == ("/next" if clicked else "/first")
    assert ("/next" in server.paths()) == clicked
