"""Focus in a Page that a Session opened, as Chrome 157 gives it.

tests/focus_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared
with what Chrome for Testing 157.0.8103.79 gave for the same script on the same page, in tests/data/focus_cases.json:
focus(), blur(), activeElement and hasFocus(), the focus events and their order, which elements can have the focus,
shadow trees and delegatesFocus, what removal, moveBefore(), an attribute and a style do to the focused element,
:focus, :focus-visible and :focus-within, labels, select(), editing hosts, and the focus of frames. A Session's Page
runs them, as some wait for animation frames and tasks. docs/runtime.md, "Focus", says what a Page does.
"""

import http.server
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "focus_cases.js").read_text(encoding="utf-8")
_PAGE = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "focus_cases.json").read_text(encoding="utf-8"))["cases"]


@pytest.fixture(scope="module")
def page_url() -> Iterator[str]:
    """Serve the empty page at 127.0.0.1, and return its URL."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(_PAGE)))
            self.end_headers()
            self.wfile.write(_PAGE)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}/"
    finally:
        server.shutdown()
        server.server_close()


@pytest.fixture(scope="module")
def session() -> Iterator[mitto.Session]:
    """Open a Session for the module's Pages, or skip without the library and a Page program."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    with mitto.Session() as session:
        yield session


@pytest.fixture(scope="module")
def cases(session: mitto.Session, page_url: str) -> dict[str, str]:
    """Return what each case gave in a Page at the empty page."""
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_focus_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_a_page_has_the_focus_after_a_navigation_that_took_the_frame_that_had_it(
    session: mitto.Session, page_url: str
) -> None:
    focus = "[document.hasFocus(), document.activeElement.nodeName]"
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        page.evaluate("document.body.appendChild(document.createElement('iframe')).contentWindow.focus(); 0")
        assert page.evaluate(focus) == [True, "IFRAME"]
        page.evaluate("location.href = '/next'; 0")
        assert page.wait_for_navigation(timeout=_TIMEOUT_SECONDS).url == page_url + "next"
        assert page.evaluate(focus) == [True, "BODY"]


def test_a_page_that_the_cache_gives_back_has_the_focus_again(session: mitto.Session, page_url: str) -> None:
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # A focus listener must not run while the cache keeps the page, which evicts it.
        page.evaluate(
            "window.heard = []; for (const type of ['pageshow', 'focus'])"
            " addEventListener(type, () => heard.push(type)); location.href = '/next'; 0"
        )
        assert page.wait_for_navigation(timeout=_TIMEOUT_SECONDS).url == page_url + "next"
        page.evaluate("document.body.appendChild(document.createElement('iframe')).contentWindow.focus(); 0")
        page.evaluate("history.back(); 0")
        navigation = page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        assert (navigation.url, navigation.restored) == (page_url, True)
        assert page.evaluate("[document.hasFocus(), heard]") == [True, ["pageshow", "focus"]]


@pytest.mark.parametrize(("policy", "focused"), [("img-src *", "EMBED"), ("object-src 'none'", "BODY")])
def test_an_embed_can_have_the_focus_unless_the_policy_blocks_it(
    session: mitto.Session, page_url: str, policy: str, focused: str
) -> None:
    markup = f'<meta http-equiv="Content-Security-Policy" content="{policy}"><body><embed type="application/x-unknown" src="/x">'
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert (
            page.evaluate(
                "new Promise((resolve) => { const frame = document.createElement('iframe'); frame.onload = () => {"
                " const inner = frame.contentDocument; inner.querySelector('embed').focus();"
                f" resolve(inner.activeElement.nodeName); }}; frame.srcdoc = {json.dumps(markup)};"
                " document.body.appendChild(frame); })",
                timeout=_TIMEOUT_SECONDS,
            )
            == focused
        )
