"""Tests of a Page's navigations of its top-level frame to blob: URLs, which the Page answers itself from its Blobs, on a
local server.

Each scenario of _SCENARIOS is a list of steps, each a script that the Page evaluates in its current document and whether
it starts a navigation. tests/data/blob_navigation_cases.json holds what Chrome for Testing 157 (157.0.8103.79), headless
on macOS, gave for the same steps on the same server, twice with the same result, with the server's port and each blob:
URL's UUID taken out.
"""

import json
import re
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import RequestError, _native
from mitto._page import Page, PageNavigation
from tests.test_page_unencoded_digest import DigestServer

_TIMEOUT_SECONDS = 60
_AS_CHROME = json.loads((Path(__file__).parent / "data" / "blob_navigation_cases.json").read_text(encoding="utf-8"))

_HTML = "{type: 'text/html'}"
# A document's view of itself after a navigation: its URL, title, origin, referrer and the length of the session
# history.
_LOOK = "JSON.stringify([location.href, document.title, origin, document.referrer, history.length])"

# Each step: what the Page evaluates, and whether it starts a navigation, within the document or to another, which the
# step waits for to end.
_SCENARIOS: dict[str, list[tuple[str, bool]]] = {
    "a blob: document": [
        (
            "(() => { window.u = URL.createObjectURL(new Blob(['<title>blob doc</title><p>hi'], " + _HTML + "));"
            " sessionStorage.x = '1'; history.pushState(null, '', '#a'); return history.length; })()",
            True,
        ),
        ("(() => { location.href = u; return 'assigned'; })()", True),
        (
            "JSON.stringify([location.href, document.title, origin, document.referrer, history.length,"
            " document.body.innerHTML, sessionStorage.x, document.contentType, document.characterSet,"
            " performance.getEntriesByType('navigation').map((e) => [e.name, e.type, e.initiatorType,"
            " e.nextHopProtocol, e.transferSize, e.encodedBodySize, e.responseStatus])])",
            False,
        ),
        ("(() => { history.back(); return 'back'; })()", True),
        ("JSON.stringify([location.href, history.length, typeof u])", False),
    ],
    "a revoke after the navigation starts": [
        (
            "(() => { const u = URL.createObjectURL(new Blob(['<title>B</title>'], " + _HTML + "));"
            " location.href = u; URL.revokeObjectURL(u); return 'revoked'; })()",
            True,
        ),
        (_LOOK, False),
    ],
    "a traversal to a blob: entry": [
        (
            "(() => { const u = URL.createObjectURL(new Blob(['<title>B</title>'], " + _HTML + "));"
            " location.href = u; return 'assigned'; })()",
            True,
        ),
        ("(() => { location.href = location.origin + '/?second'; return 'second'; })()", True),
        ("(() => { history.back(); return 'back'; })()", True),
        (
            "JSON.stringify([location.href, document.title, history.length,"
            " performance.getEntriesByType('navigation').map((e) => [e.type, e.responseStatus])])",
            False,
        ),
    ],
    "a blob of no type, then one that downloads": [
        ("(() => { location.href = URL.createObjectURL(new Blob(['hello text'])); return 'no type'; })()", True),
        ("JSON.stringify([location.href.slice(0, 5), document.contentType, document.body.textContent])", False),
        (
            "(() => { window.before = 1; location.href = URL.createObjectURL(new Blob(['%PDF'],"
            " {type: 'application/octet-stream'})); return 'octet'; })()",
            True,
        ),
        ("JSON.stringify([location.href.slice(0, 5), document.contentType, window.before])", False),
    ],
    "a blob: document's storage and cookies": [
        (
            "(() => { document.cookie = 'c=1'; localStorage.l = '2'; location.href = URL.createObjectURL(new"
            " Blob(['<title>B</title>'], {type: 'text/html; charset=utf-8'})); return 'go'; })()",
            True,
        ),
        (
            "JSON.stringify([document.cookie, (() => { document.cookie = 'd=2'; return document.cookie; })(),"
            " localStorage.l, document.characterSet, document.contentType, isSecureContext, typeof caches,"
            " typeof indexedDB])",
            False,
        ),
    ],
}


def plain(text: str, port: int) -> str:
    """`text` with the server's port and each blob: URL's UUID taken out."""
    text = text.replace(str(port), "PORT")
    return re.sub(r"[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}", "UUID", text)


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server() -> Iterator[DigestServer]:
    """The server of the scenarios."""
    server = DigestServer()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield server
    server.shutdown()
    server.server_close()


def _open(session: mitto.Session, server: DigestServer) -> Page:
    return session._open_page(f"http://{server.host}/", timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_SCENARIOS))
def test_a_blob_navigation_does_what_chrome_s_does(server: DigestServer, name: str) -> None:
    seen: list[str] = []
    with mitto.Session() as session, _open(session, server) as page:
        for script, navigates in _SCENARIOS[name]:
            seen.append(plain(json.dumps(page.evaluate(script, timeout=_TIMEOUT_SECONDS)), server.server_port))
            if navigates:
                page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)

    assert seen == _AS_CHROME[name]


@pytest.mark.usefixtures("page_program")
def test_the_navigations_of_a_blob_url_end_as_chrome_s_do(server: DigestServer) -> None:
    make = "URL.createObjectURL(new Blob(['<title>B</title>'], " + _HTML + "))"
    with mitto.Session() as session, _open(session, server) as page:
        # One whose Blob the Page holds commits, with the status of Chrome's BlobURLLoader.
        url = page.evaluate(f"(() => {{ const u = {make}; location.href = u; return u; }})()", timeout=_TIMEOUT_SECONDS)
        assert page.wait_for_navigation(timeout=_TIMEOUT_SECONDS) == PageNavigation(url=url, status=200)
        # A reload of it, once revoked, fails before a response, as Chrome's does, and the Page keeps the document,
        # where Chrome shows its error page.
        page.evaluate("URL.revokeObjectURL(location.href); location.reload()", timeout=_TIMEOUT_SECONDS)
        with pytest.raises(RequestError) as not_found:
            page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        assert (not_found.value.url, not_found.value.name) == (url, "ERR_FILE_NOT_FOUND")
        assert page.evaluate("location.href", timeout=_TIMEOUT_SECONDS) == url
        # One that downloads ends with no document.
        download = page.evaluate(
            "(() => { const u = URL.createObjectURL(new Blob(['x'], {type: 'application/octet-stream'}));"
            " location.href = u; return u; })()",
            timeout=_TIMEOUT_SECONDS,
        )
        assert page.wait_for_navigation(timeout=_TIMEOUT_SECONDS) == PageNavigation(
            url=download, status=200, kept_document=True
        )
        # One that a newer navigation takes the place of before its answer ends with ERR_ABORTED.
        replaced = page.evaluate(
            f"(() => {{ const u = {make}; location.href = u; location.href = location.origin + '/?next'; return u;"
            " })()",
            timeout=_TIMEOUT_SECONDS,
        )
        with pytest.raises(RequestError) as aborted:
            page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        assert (aborted.value.url, aborted.value.name) == (replaced, "ERR_ABORTED")
        assert page.wait_for_navigation(timeout=_TIMEOUT_SECONDS).url == f"http://{server.host}/?next"
