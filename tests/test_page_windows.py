"""Tests of the windows that a Page's pages open, its Popups, in a Session that allows pop-ups: what window.open(), a link
and a form give, what the window that they open sees, the messages between the two, what close() does and what the
console says, as Chrome for Testing 157.0.8103.79 gave them for the same pages and scripts with its pop-up blocker off and
its pop-up content setting allowed, which a Session that allows pop-ups models, and what the private API of Popups gives:
Page.popups, Page.wait_for_popup() and PagePopup. The cases named "blocked ..." ran with Chrome's pop-up blocker on, and
run in a Session as it is by default.

The local server of tests/windows_server.py serves each page, and tests/data/windows_cases.json holds what Chrome gave for
the cases of tests/windows_cases.js. Each test goes through both APIs, and needs a native library with the Page program
beside it, as CI's native job installs it on every Host.
"""

import json
import time
import urllib.parse
from collections.abc import Callable, Iterator
from threading import Thread
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._errors import PageTimeoutError, ScriptError
from mitto._page import Page, PageNavigation, PagePopup
from tests.page_server import TIMEOUT_SECONDS
from tests.windows_server import WindowsServer, recorded

pytestmark = pytest.mark.usefixtures("both_apis")

_RECORD: dict[str, dict[str, Any]] = recorded()["record"]
# How long Chrome's record went on after a case posted what it saw, for the console of what closed after.
_SETTLE_SECONDS = 1.0


@pytest.fixture
def server() -> Iterator[WindowsServer]:
    with WindowsServer() as windows_server:
        thread = Thread(target=windows_server.serve_forever, daemon=True)
        thread.start()
        yield windows_server
        windows_server.shutdown()
        thread.join()


def _skip_without_page_program() -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session that allows pop-ups, through each API in turn, or skip if no Page program lies beside the
    library."""
    _skip_without_page_program()
    with mitto.Session(_allow_popups=True) as allowing:
        yield allowing


@pytest.fixture
def blocking_session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session as it is by default, whose pop-up blocker blocks every window that a page opens."""
    _skip_without_page_program()
    with mitto.Session() as blocking:
        yield blocking


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _until[T](read: Callable[[], T], wanted: Callable[[T], bool], seconds: float = TIMEOUT_SECONDS) -> T:
    """Return what `read` gives once `wanted` holds of it, or what it gives once `seconds` have passed."""
    deadline = time.monotonic() + seconds
    while not wanted(value := read()) and time.monotonic() < deadline:
        time.sleep(0.02)
    return value


# Chrome for Testing ran Chromium's field trial testing config, which deprecates unload on an allow list that holds
# 127.0.0.1 but not localhost, where a Page deprecates it as the seed of the Session's Persona says, on every page of
# HTTP or HTTPS (docs/persona.md, "What a Page of each Persona turns on and off", "Unload's deprecation"): the window of
# localhost refuses its unload listener too, as Chrome does with that seed.
_PERSONA_CONSOLE = {
    case: ["Permissions policy violation: unload is not allowed in this document."]
    for case in ("cross", "link cross", "coop same-origin cross")
}

# Known Gaps (docs/runtime.md): a Page writes none of the console warnings of report-only COOP's access monitors,
# which Chrome writes as a window reads the closed of one that the policy would have put in another browsing context
# group, or calls its postMessage().
_GAP_CONSOLE = {"report-only coop": ["Permissions policy violation: unload is not allowed in this document."]}


# The cases that Chrome ran with its pop-up blocker on, as a Session has it by default, and the others.
_BLOCKED = sorted(case for case in _RECORD if case.startswith("blocked "))
_ALLOWED = sorted(case for case in _RECORD if not case.startswith("blocked "))


@pytest.mark.parametrize("case", _ALLOWED)
def test_a_window_that_a_page_opens_acts_as_chromes(server: WindowsServer, session: mitto.Session, case: str) -> None:
    _check_case(server, session, case)


@pytest.mark.parametrize("case", _BLOCKED)
def test_a_link_or_a_form_opens_no_window_where_the_pop_up_blocker_refuses_it(
    server: WindowsServer, blocking_session: mitto.Session, case: str
) -> None:
    _check_case(server, blocking_session, case)


def _check_case(server: WindowsServer, session: mitto.Session, case: str) -> None:
    """Run case `case` of tests/windows_cases.js in a Page of `session`, and check what it saw, the requests of its
    windows' pages and the console against Chrome's record."""
    console = _PERSONA_CONSOLE.get(case, _GAP_CONSOLE.get(case, _RECORD[case]["console"]))
    expected = {**_RECORD[case], "console": console}

    with _open_page(session, f"{server.url}/case?c={urllib.parse.quote(case, safe='=:')}") as page:
        log = server.wait_for_result(case, TIMEOUT_SECONDS)
        console = _until(
            lambda: [server.plain(message.text) for message in page.console_messages],
            lambda texts: texts == expected["console"],
            _SETTLE_SECONDS,
        )

    assert log == expected["log"]
    assert server.requests.get(case, []) == expected["requests"]
    assert console == expected["console"]


def test_a_page_gives_each_popup_that_its_pages_open_once_and_in_order(
    server: WindowsServer, session: mitto.Session
) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        assert page.popups == []

        assert page.evaluate("[open('/p?n=1'), open('/p?n=2')].every(w => w !== null)") is True
        first = page.wait_for_popup(timeout=TIMEOUT_SECONDS)
        second = page.wait_for_popup(timeout=TIMEOUT_SECONDS)

        assert page.popups == [first, second]
        first.wait_for_load(timeout=TIMEOUT_SECONDS)
        second.wait_for_load(timeout=TIMEOUT_SECONDS)
        assert (first.url, second.url) == (f"{server.url}/p?n=1", f"{server.url}/p?n=2")
        assert first.evaluate("[location.search, opener.location.pathname, history.length]") == ["?n=1", "/p", 1]
        # The Page's own window stays the one that its calls mean.
        assert page.evaluate("location.pathname") == "/p"
        with pytest.raises(PageTimeoutError):
            page.wait_for_popup(timeout=0.2)

    # A Page that has closed has no Popup open.
    assert page.popups == []
    assert first.closed is True


def test_a_popup_that_a_task_opens_loads_the_document_that_its_open_asked_for(
    server: WindowsServer, session: mitto.Session
) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate("for (let n = 1; n <= 5; n++) setTimeout(() => open(`/p?n=${n}`), 20 * n); undefined")

        for number in range(1, 6):
            popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)
            # Its opening reaches the caller before the navigation that open() started, which the wait still takes.
            popup.wait_for_load(timeout=TIMEOUT_SECONDS)
            assert popup.url == f"{server.url}/p?n={number}"
            assert popup.evaluate("document.readyState") == "complete"


def test_a_popup_closes_as_its_own_script_closes_it(server: WindowsServer, session: mitto.Session) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate("open('/p?n=1'); undefined")
        popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)
        popup.wait_for_load(timeout=TIMEOUT_SECONDS)

        assert popup.evaluate("close()") is None

        assert _until(lambda: popup.closed, bool) is True
        assert page.popups == []
        assert page.evaluate("1 + 1") == 2
        with pytest.raises(ScriptError, match=r"^Execution context was destroyed\.$"):
            popup.evaluate("1")


def test_a_popup_that_its_opener_closes_has_no_navigation_to_wait_for(
    server: WindowsServer, session: mitto.Session
) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate("w = open(); undefined")
        popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)

        page.evaluate("w.close()")

        with pytest.raises(ValueError, match=r"^this Popup has closed$"):
            popup.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        assert popup.closed is True


def test_a_popup_with_no_url_has_the_about_blank_it_opened_with(server: WindowsServer, session: mitto.Session) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate("open(); undefined")
        popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)

        popup.wait_for_load(timeout=TIMEOUT_SECONDS)

        assert popup.url == "about:blank"
        assert popup.evaluate("[document.readyState, origin === opener.origin]") == ["complete", True]
        assert popup.closed is False


def test_a_popup_that_a_sandboxed_frame_opens_with_no_opener_and_no_url_is_in_its_sandbox(
    server: WindowsServer, session: mitto.Session
) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate(
            "const frame = document.createElement('iframe'); frame.sandbox = 'allow-scripts allow-popups';"
            " frame.srcdoc = `<script>open('', '_blank', 'noopener')<\\/script>`; document.body.append(frame); undefined"
        )
        popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)

        # A frame under it takes its sandbox, as the Session checks.
        frames = popup.evaluate("document.body.append(document.createElement('iframe')); frames.length")
        storage = popup.evaluate("try { sessionStorage; 'none' } catch (error) { error.message }")

        assert frames == 1
        assert storage.endswith("The document is sandboxed and lacks the 'allow-same-origin' flag.")
        assert page.evaluate("1") == 1


@pytest.mark.parametrize(
    "tokens",
    [
        pytest.param("allow-scripts allow-popups", id="opaque-origin"),
        # A sandbox that neither makes the origin opaque nor withholds downloads, which message 340 tells of all the same.
        pytest.param("allow-scripts allow-popups allow-same-origin allow-downloads", id="same-origin-downloads"),
    ],
)
def test_a_popup_in_its_opener_s_sandbox_never_runs_a_page_whose_opener_policy_is_not_unsafe_none(
    server: WindowsServer, session: mitto.Session, tokens: str
) -> None:
    case = f"sandbox {tokens}"
    url = f"{server.url}/popup?c={urllib.parse.quote(case)}&coop=same-origin&tell=1"
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate(
            "const frame = document.createElement('iframe');"
            f" frame.sandbox = {json.dumps(tokens)};"
            f" frame.srcdoc = `<script>open({json.dumps(url)})<\\/script>`; document.body.append(frame); undefined"
        )
        popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)

        with pytest.raises(mitto.RequestError) as caught:
            popup.wait_for_navigation(timeout=TIMEOUT_SECONDS)
        kept = popup.evaluate("[location.href, document.readyState]")

        assert caught.value.name == "ERR_BLOCKED_BY_RESPONSE"
        # Chrome for Testing 157 blocked the response for both sandboxes, and the page never ran, which would have told
        # the server what it saw. Its opener then read the window's closed as true, as Chrome's error page committed in
        # a browsing context group of its own, where the window keeps its document (Known Gaps, docs/runtime.md).
        assert kept == ["about:blank", "complete"]
        assert server.take_told(case, 0.5) is None
        assert len(server.requests[case]) == 1
        assert popup.closed is False


def test_a_page_that_the_back_forward_cache_takes_opens_no_window_as_it_freezes(
    server: WindowsServer, session: mitto.Session
) -> None:
    with _open_page(session, f"{server.url}/p?n=1") as page:
        page.evaluate(
            "document.addEventListener('freeze', () => { window.opened = open('/p?n=3'); }); location.href = '/p?n=2'; 0"
        )
        assert page.wait_for_navigation(timeout=TIMEOUT_SECONDS).url == f"{server.url}/p?n=2"

        page.evaluate("history.back(); 0")

        # Chrome's browser has the page in its cache as it freezes, and opens no window for a page that is not active.
        assert page.wait_for_navigation(timeout=TIMEOUT_SECONDS).restored is True
        assert page.evaluate("String(window.opened)") == "null"
        assert page.popups == []


def test_a_popup_tells_of_its_navigations(server: WindowsServer, session: mitto.Session) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate("open('/p?n=1'); undefined")
        popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)

        # The first is the one that its opener's open() started.
        assert popup.wait_for_navigation(timeout=TIMEOUT_SECONDS) == PageNavigation(f"{server.url}/p?n=1", 200)
        popup.evaluate("location.hash = 'here'")
        assert popup.wait_for_navigation(timeout=TIMEOUT_SECONDS) == PageNavigation(
            f"{server.url}/p?n=1#here", 0, same_document=True
        )
        popup.evaluate("location.href = '/p?n=2'")
        assert popup.wait_for_navigation(timeout=TIMEOUT_SECONDS) == PageNavigation(f"{server.url}/p?n=2", 200)
        assert popup.url == f"{server.url}/p?n=2"
        # None of them is the Page's own.
        with pytest.raises(PageTimeoutError):
            page.wait_for_navigation(timeout=0.2)


def test_a_window_that_a_popup_opens_is_a_popup_of_the_page(server: WindowsServer, session: mitto.Session) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate("open('/p?n=1'); undefined")
        first: PagePopup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)
        first.wait_for_load(timeout=TIMEOUT_SECONDS)

        first.evaluate("open('/p?n=2'); undefined")
        second = page.wait_for_popup(timeout=TIMEOUT_SECONDS)
        second.wait_for_load(timeout=TIMEOUT_SECONDS)

        assert second.evaluate("opener.location.search") == "?n=1"
        assert page.popups == [first, second]


def test_the_console_of_a_popup_is_the_pages(server: WindowsServer, session: mitto.Session) -> None:
    with _open_page(session, f"{server.url}/p") as page:
        page.evaluate("open(); undefined")
        popup = page.wait_for_popup(timeout=TIMEOUT_SECONDS)

        popup.evaluate("console.log('from the popup')")

        assert [message.text for message in page.console_messages] == ["from the popup"]


def test_every_page_of_a_session_that_allows_pop_ups_may_open_windows(
    server: WindowsServer, session: mitto.Session
) -> None:
    with _open_page(session, f"{server.url}/p") as first, _open_page(session, f"{server.url}/p") as second:
        for page in (first, second, first):
            assert page.evaluate("open('/p?n=1') !== null") is True
            page.wait_for_popup(timeout=TIMEOUT_SECONDS).wait_for_load(timeout=TIMEOUT_SECONDS)


def test_a_session_blocks_pop_ups_by_default(server: WindowsServer, blocking_session: mitto.Session) -> None:
    with _open_page(blocking_session, f"{server.url}/p") as page:
        assert page.evaluate("open('/p?n=1') === null") is True

        assert page.popups == []
        with pytest.raises(PageTimeoutError):
            page.wait_for_popup(timeout=0.2)
