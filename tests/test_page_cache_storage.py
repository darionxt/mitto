"""Tests of the Cache API in a Page that a Session opened, on a local server.

It needs an origin that is not opaque and a secure context, and so a Page that a Session opened on 127.0.0.1, with a
native library and the Page program beside it. The expected values of tests/cache_storage_cases.js are what Chrome 157
gave for the same script on the same kind of page, headless on macOS (157.0.8103.51), which
tests/data/cache_storage_cases.json keeps.
"""

import http.server
import json
import subprocess
import sys
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._native import PrivateSettings
from mitto._page import PageNavigation
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_BLANK = b"<!doctype html><title>c</title><body>"
_TESTS = Path(__file__).parent
_SAVED_STORAGE_CLIENT = _TESTS / "saved_storage_client.py"

# What the server answers for /res/<name>: a status, header lines and a body. /res/large gives a 200 of _LARGE_SIZE
# zero bytes, and any other name a 200 of "body <name>".
_RESOURCES: dict[str, tuple[int, list[tuple[str, str]], bytes]] = {
    "a": (200, [("Content-Type", "text/plain"), ("X-A", "1")], b"body a"),
    "missing": (404, [("Content-Type", "text/plain")], b"no"),
    "vary-star": (200, [("Vary", "*")], b"star"),
}
_LARGE_SIZE = 64 << 20

# A batch of three puts whose first fails, and what the page and the next Page of the Session see of the cache after it.
_ADD_ALL = "caches.open('batch').then((c) => c.addAll(['/res/fail', '/res/large', '/res/c']))"
_FAILED_ADD_ALL = "UnknownError: Failed to execute 'addAll' on 'Cache': Unexpected internal error."
_KEYS = "caches.open('batch').then((c) => c.keys()).then((keys) => keys.map((r) => new URL(r.url).pathname))"
_MATCHES = (
    "(async () => { const c = await caches.open('batch'); const third = await c.match('/res/c');"
    " return [await third.text(), (await c.match('/res/large')).headers.get('Content-Length'),"
    " await c.match('/res/fail') === undefined]; })()"
)


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server_origin() -> Iterator[str]:
    """The origin of a local server on 127.0.0.1, which is a secure context, with a blank page at / and resources at
    /res/<name>."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            path = self.path.split("?")[0]
            if path == "/res/large":
                status, headers, body = 200, [("Content-Type", "application/octet-stream")], bytes(_LARGE_SIZE)
            elif path.startswith("/res/"):
                name = path.removeprefix("/res/")
                status, headers, body = _RESOURCES.get(
                    name, (200, [("Content-Type", "text/plain")], b"body " + name.encode())
                )
            else:
                status, headers, body = 200, [("Content-Type", "text/html")], _BLANK
            self.send_response(status)
            for name, value in headers:
                self.send_header(name, value)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    yield f"http://127.0.0.1:{server.server_port}"
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_the_cache_api_stores_matches_and_fails_as_chrome_s(server_origin: str) -> None:
    script = (_TESTS / "cache_storage_cases.js").read_text(encoding="utf-8")
    expected = json.loads((_TESTS / "data" / "cache_storage_cases.json").read_text(encoding="utf-8"))

    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        outcome = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    assert outcome == expected


@pytest.mark.usefixtures("page_program")
def test_the_pages_of_a_session_share_its_caches(server_origin: str) -> None:
    with mitto.Session() as session:
        with session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as writer:  # pyright: ignore[reportPrivateUsage]
            writer.evaluate(
                "(async () => { const c = await caches.open('shared');"
                " await c.put('/res/x', new Response('kept', {headers: {'X-Kept': '1'}})); })()",
                timeout=_TIMEOUT_SECONDS,
            )
        with session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as reader:  # pyright: ignore[reportPrivateUsage]
            outcome = reader.evaluate(
                "(async () => { const r = await caches.match('/res/x');"
                " return [await caches.keys(), r.headers.get('x-kept'), await r.text()]; })()",
                timeout=_TIMEOUT_SECONDS,
            )

    assert outcome == [["shared"], "1", "kept"]


@pytest.mark.usefixtures("page_program")
def test_another_session_has_caches_of_its_own(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        page.evaluate("caches.open('mine')", timeout=_TIMEOUT_SECONDS)
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate("caches.keys()", timeout=_TIMEOUT_SECONDS) == []


@pytest.mark.usefixtures("page_program")
def test_about_blank_is_no_secure_context_so_it_has_no_caches() -> None:
    # A Page's first document is a tab's about:blank, whose opaque origin is not potentially trustworthy, so it has no
    # caches, as a new tab in Chrome 157 has none.
    with mitto.Session() as session, session._open_page("about:blank", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate("[isSecureContext, typeof caches]", timeout=_TIMEOUT_SECONDS) == [False, "undefined"]


@pytest.mark.usefixtures("page_program")
def test_a_session_closes_while_a_put_waits_for_its_body(server_origin: str) -> None:
    def put_and_close() -> None:
        with mitto.Session() as session:
            # The Page stays open: the Session ends it as it closes.
            page = session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
            # The put sends its 128 MiB a megabyte at a time, as the Session asks. The Session answers has() once it
            # has the put, whose body is still on its way when the Session closes.
            page.evaluate(
                "(async () => { const c = await caches.open('big');"
                " c.put('/res/big', new Response(new Uint8Array(128 << 20)));"
                " await new Promise((resolve) => setTimeout(resolve, 0)); await caches.has('big'); })()",
                timeout=_TIMEOUT_SECONDS,
            )

    closer = threading.Thread(target=put_and_close, daemon=True)
    closer.start()
    closer.join(timeout=_TIMEOUT_SECONDS)

    assert not closer.is_alive()


@pytest.mark.usefixtures("page_program")
def test_a_call_too_large_for_a_frame_fails_without_ending_the_page(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # The call takes 16,777,215 bytes, which fit a frame only without the ID of the document that asks.
        outcome = page.evaluate(
            "caches.open('x'.repeat(8388601)).then(() => 'opened', (e) => e.name)",
            timeout=_TIMEOUT_SECONDS,
        )
        alive = page.evaluate("1 + 1", timeout=_TIMEOUT_SECONDS)

    assert outcome != "opened"
    assert alive == 2


@pytest.mark.usefixtures("page_program")
def test_the_next_document_reaches_caches_after_a_navigation_in_the_middle_of_a_put(server_origin: str) -> None:
    with mitto.Session() as session, session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # The old document's put goes with it, with what it held, as the next document comes.
        page.evaluate(
            "(async () => { const c = await caches.open('nav');"
            " c.put('/res/big', new Response(new Uint8Array(128 << 20)));"
            " await new Promise((resolve) => setTimeout(resolve, 0)); await caches.has('nav');"
            " location.href = '/next'; })()",
            timeout=_TIMEOUT_SECONDS,
        )
        page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        outcome = page.evaluate(
            "(async () => { const c = await caches.open('nav'); await c.put('/res/small', new Response('small'));"
            " return [location.pathname, await caches.keys(), await (await c.match('/res/small')).text()]; })()",
            timeout=_TIMEOUT_SECONDS,
        )

    assert outcome == ["/next", ["nav"], "small"]


@pytest.mark.usefixtures("page_program")
def test_a_batch_whose_put_fails_keeps_its_other_entries_and_leaves_the_cache_to_the_next_page(
    server_origin: str,
) -> None:
    # Chrome 157 (157.0.8103.79), in an incognito window, rejected addAll() of three URLs whose first response was too
    # large for its memory backend, and kept the other two, which the page and another tab of the window then listed
    # and matched: the batch answers at its first error, and its other puts go on, each reading its body.
    settings = PrivateSettings(failed_cache_puts=[f"{server_origin}/res/fail"])
    with mitto.Session(_settings=settings) as session:
        with session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            outcome = page.evaluate(
                f"{_ADD_ALL}.then(() => 'added', (e) => `${{e.name}}: ${{e.message}}`)"
                f".then(async (outcome) => [outcome, await {_KEYS}])",
                timeout=_TIMEOUT_SECONDS,
            )
        with session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            matched = page.evaluate(_MATCHES, timeout=_TIMEOUT_SECONDS)

    assert outcome == [_FAILED_ADD_ALL, ["/res/large", "/res/c"]]
    assert matched == ["body c", str(_LARGE_SIZE), True]


@pytest.mark.usefixtures("page_program")
def test_a_kept_page_whose_batch_failed_leaves_the_cache_to_the_next_page(server_origin: str) -> None:
    # The page leaves as its batch rejects, while the puts after the first go on, so the back/forward cache keeps it as
    # they ask for its bodies and let them go, and the next Page of the Session matches what they put. Chrome 157 kept
    # the page in each of 4 runs that left with the batch on its way, and the next page listed the two entries.
    settings = PrivateSettings(failed_cache_puts=[f"{server_origin}/res/fail"])
    with (
        mitto.Session(_settings=settings) as session,
        session._open_page(f"{server_origin}/a", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcome = page.evaluate(
            f"{_ADD_ALL}.then(() => 'added', (e) => `${{e.name}}: ${{e.message}}`)"
            ".then((outcome) => { window.outcome = outcome; location.href = '/b'; return outcome; })",
            timeout=_TIMEOUT_SECONDS,
        )
        assert page.wait_for_navigation(timeout=_TIMEOUT_SECONDS).url == f"{server_origin}/b"
        with session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as other:  # pyright: ignore[reportPrivateUsage]
            matched = other.evaluate(_MATCHES, timeout=_TIMEOUT_SECONDS)
        page.evaluate("history.back()", timeout=_TIMEOUT_SECONDS)
        restored = page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        back = page.evaluate(f"{_KEYS}.then((keys) => [window.outcome, keys])", timeout=_TIMEOUT_SECONDS)

    assert outcome == _FAILED_ADD_ALL
    assert matched == ["body c", str(_LARGE_SIZE), True]
    assert restored == PageNavigation(url=f"{server_origin}/a", status=200, restored=True)
    assert back == [_FAILED_ADD_ALL, ["/res/large", "/res/c"]]


@pytest.mark.usefixtures("page_program")
def test_a_storage_directory_brings_caches_back_in_another_process(server_origin: str, tmp_path: Path) -> None:
    storage = tmp_path / "storage"
    with (
        mitto.Session(_storage=storage) as session,
        session._open_page(f"{server_origin}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        usage = page.evaluate(
            "(async () => { const c = await caches.open('kept'); await c.add('/res/a');"
            " await c.put('/made', new Response('made here', {headers: {'X-M': '2'}}));"
            " await caches.open('other');"
            " return (await navigator.storage.estimate()).usageDetails.caches; })()",
            timeout=_TIMEOUT_SECONDS,
        )

    assert (storage / "CacheStorage").is_dir()
    script = (
        "(async () => { const usage = (await navigator.storage.estimate()).usageDetails.caches;"
        " const names = await caches.keys(); const c = await caches.open('kept');"
        " const a = await c.match('/res/a'); const made = await c.match('/made');"
        " return [usage, names, (await c.keys()).map((r) => new URL(r.url).pathname), await a.text(),"
        " a.headers.get('X-A'), await made.text(), made.headers.get('X-M')]; })()"
    )
    completed = subprocess.run(
        [sys.executable, str(_SAVED_STORAGE_CLIENT), str(storage), f"{server_origin}/", script],
        capture_output=True,
        text=True,
        timeout=_TIMEOUT_SECONDS * 2,
        check=True,
    )
    printed = json.loads(completed.stdout)

    assert usage > 0
    assert printed["result"] == [usage, ["kept", "other"], ["/res/a", "/made"], "body a", "1", "made here", "2"]
