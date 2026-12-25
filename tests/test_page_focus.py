"""Focus in a Page that a Session opened, as Chrome 157 gives it.

tests/focus_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared
with what Chrome for Testing 157.0.8103.79 gave for the same script on the same page, in tests/data/focus_cases.json:
focus(), blur(), activeElement and hasFocus(), the focus events and their order, which elements can have the focus,
shadow trees and delegatesFocus, what removal, moveBefore(), an attribute and a style do to the focused element,
:focus, :focus-visible and :focus-within, labels, select(), editing hosts, embeds, and the focus of frames. The cases
of _NAVIGATION_CASES leave their page, so each has a Page of its own, as it had a Chrome of its own. A Session's Page
runs them all, as some wait for animation frames and tasks. docs/runtime.md, "Focus", says what a Page does.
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
_CHROME: dict[str, Any] = json.loads((_TESTS / "data" / "focus_cases.json").read_text(encoding="utf-8"))
_CHROME_CASES: dict[str, str] = _CHROME["cases"]

# Cases that leave the page: each script with whether it leaves the document, whose value counts for nothing then.
_FOCUS_A_FRAME = "document.body.appendChild(document.createElement('iframe')).contentWindow.focus();"
_HEAR = (
    "window.heard = []; for (const type of ['pageshow', 'focus', 'blur'])"
    " addEventListener(type, () => heard.push([type, document.hasFocus()])); 0"
)
_FOCUS_ONCE_SETTLED = (
    "new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(resolve, 0))))"
    ".then(() => [document.hasFocus(), document.activeElement.nodeName, window.heard || null])"
)
_NAVIGATION_CASES: dict[str, list[tuple[str, bool]]] = {
    "a page after one whose frame had the focus": [
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back after one whose frame had the focus": [
        (_HEAR, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back after one that had the focus itself": [
        (_HEAR, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back whose focused frame had gone": [
        (_FOCUS_A_FRAME + _HEAR, False),
        ("document.querySelector('iframe').remove(); " + _FOCUS_ONCE_SETTLED, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back without the focus after one whose frame had it": [
        (_FOCUS_A_FRAME + _HEAR, False),
        ("document.querySelector('iframe').remove(); " + _FOCUS_ONCE_SETTLED, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("document.body.appendChild(document.createElement('input')).focus(); 0", False),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back with its focused element": [
        ("document.body.appendChild(document.createElement('input')).focus(); 0", False),
        (_HEAR, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("[':focus', ':focus-visible'].map((s) => document.querySelector('input').matches(s))", False),
        ("document.activeElement.blur(); 0", False),
        (_FOCUS_ONCE_SETTLED, False),
    ],
}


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


@pytest.mark.parametrize("name", list(_NAVIGATION_CASES))
def test_a_page_has_the_focus_as_in_chrome_after_a_navigation(session: mitto.Session, page_url: str, name: str) -> None:
    values: list[Any] = []
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        for script, leaves in _NAVIGATION_CASES[name]:
            value = page.evaluate(script, timeout=_TIMEOUT_SECONDS)
            if not leaves:
                values.append(value)
                continue
            while page.wait_for_navigation(timeout=_TIMEOUT_SECONDS).same_document:
                pass
    assert values == _CHROME["navigations"][name]
