"""Tests of crypto.subtle in Pages that a Session opened, on a local server.

tests/web_crypto_cases.js runs in a Page at an HTTP origin and in a worker of it, and gives what crypto.subtle did, which
tests/data/web_crypto_cases.json holds as Chrome 157 gave it for the same script on the same kind of page, headless on
macOS (157.0.8103.79). native/test/dom/normalize_algorithm_test.cc has the parameters of the algorithms, and
native/test/webcrypto the algorithms themselves.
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
from mitto._errors import PageTimeoutError
from tests.local_server import QuietServer
from tests.page_processes import process_is_gone

_TIMEOUT_SECONDS = 60
_SHORT_TIMEOUT = 0.3
_BLANK = b"<!doctype html><title>c</title><body>"
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "web_crypto_cases.js").read_text()
_AS_CHROME = json.loads((_TESTS / "data" / "web_crypto_cases.json").read_text())


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def blank_page() -> Iterator[str]:
    """The URL of a blank page on 127.0.0.1, which is a secure context."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(_BLANK)))
            self.end_headers()
            self.wfile.write(_BLANK)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{server.server_port}/"
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_digests_their_order_and_their_errors_are_chrome_s(blank_page: str) -> None:
    with mitto.Session() as session, session._open_page(blank_page, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for place in ("page", "worker"):
        assert set(record[place]) == set(as_chrome[place])
        for section, expected in as_chrome[place].items():
            assert record[place][section] == expected, f"{section} in a {place}"
    assert record["realms"] == as_chrome["realms"]
    assert record["gone"] == as_chrome["gone"]


@pytest.mark.usefixtures("page_program")
def test_a_context_that_is_not_secure_has_no_subtle_crypto() -> None:
    # A Page's first document, about:blank, has an opaque origin, as a new tab's in Chrome 157.
    script = "[isSecureContext, typeof crypto, 'subtle' in crypto, typeof SubtleCrypto, typeof CryptoKey]"
    with mitto.Session() as session, session._open_page("about:blank", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == _AS_CHROME["not secure"]


@pytest.mark.usefixtures("page_program")
def test_a_call_s_timeout_and_the_page_s_end_need_no_digest_to_finish(blank_page: str) -> None:
    # As in Chrome, a digest runs on the thread of the script that asked for it, which nothing can stop meanwhile. This
    # script spends its time in digests of 64 MiB, one after another, without an end.
    script = "const data = new Uint8Array(1 << 26); for (;;) crypto.subtle.digest('SHA-512', data)"
    with mitto.Session() as session:
        page = session._open_page(blank_page, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
        with pytest.raises(PageTimeoutError):
            page.evaluate(script, timeout=_SHORT_TIMEOUT)
        with pytest.raises(PageTimeoutError):
            page.evaluate("1", timeout=_SHORT_TIMEOUT)

        page.close()

        assert process_is_gone(page.process_id)
