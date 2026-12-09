"""Tests of what a Page keeps apart at the edges of its frames, on local servers.

tests/frame_boundaries_cases.js runs in Pages at http://127.0.0.1, one for each of its sections: the workers of blob:null
URLs that a sandboxed frame and a data: frame start, and what other contexts make of those URLs; what a sandboxed frame's
history.back() and navigation.back() traverse of the page's session history; and, in a cross-origin isolated page, what a
MessagePort hears of a SharedArrayBuffer, a WebAssembly.Module or an object that it took while its other end sat in a
frame of another site, of another origin of the page's site, or of the page's origin. Its frames' documents are
tests/frame_boundaries_child.html.

tests/data/frame_boundaries_cases.json holds what headless Chrome for Testing 157.0.8103.79 gave for the same, with
the page's origin as ORIGIN, each blob:null URL as BLOB_NULL and the key of a navigation API entry as KEY.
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

_TIMEOUT_SECONDS = 180
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "frame_boundaries_cases.js").read_text()
_CHILD = (_TESTS / "frame_boundaries_child.html").read_bytes()
_PAGE = b"<!doctype html><title>page</title><body>"
_AS_CHROME = json.loads((_TESTS / "data" / "frame_boundaries_cases.json").read_text())
# A response under /coi/ is of a cross-origin isolated document, which a frame of another origin may embed.
_ISOLATED = [
    ("Cross-Origin-Opener-Policy", "same-origin"),
    ("Cross-Origin-Embedder-Policy", "require-corp"),
    ("Cross-Origin-Resource-Policy", "cross-origin"),
]


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


class _Handler(http.server.BaseHTTPRequestHandler):
    """Answers /child and /coi/child with tests/frame_boundaries_child.html and any other path with an empty document,
    as a cross-origin isolated one under /coi/."""

    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        path = self.path.partition("?")[0]
        body = _CHILD if path in ("/child", "/coi/child") else _PAGE
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        for name, value in _ISOLATED if path.startswith("/coi/") else []:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def ports() -> Iterator[list[int]]:
    """The ports of two servers of _Handler on 127.0.0.1, the page's and that of another origin of its site, which poll
    often, so that they shut down quickly."""
    servers = [QuietServer(("127.0.0.1", 0), _Handler) for _ in range(2)]
    for server in servers:
        threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    yield [server.server_port for server in servers]
    for server in servers:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(
    ("section", "path"),
    [("workers", "/workers"), ("history", "/history"), ("ports", "/coi/ports?{port}")],
    ids=["blob-null-workers", "sandboxed-traversals", "ports-across-processes"],
)
def test_a_page_keeps_apart_what_chrome_s_keeps_apart(section: str, path: str, ports: list[int]) -> None:
    url = f"http://127.0.0.1:{ports[0]}{path.format(port=ports[1])}"
    expected = _AS_CHROME["record"][section]
    with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)

    assert set(record) == set(expected)
    for case, value in expected.items():
        assert record[case] == value, case
