"""Tests of loads of a blob: URL across storage partitions in a Page, on a local server.

tests/blob_partition_cases.js runs in a Page at http://127.0.0.1, whose frames are of the same origin, or of localhost,
another site. tests/data/blob_partition_cases.json holds what Chrome for Testing 157 (157.0.8103.79), headless on macOS,
gave for the same script on the same server, twice with the same result.
"""

import http.server
import json
import threading
import urllib.parse
from collections.abc import Iterator
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "blob_partition_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "blob_partition_cases.json").read_text(encoding="utf-8"))

# A frame that fetches the URL of its `u` query, reports what came, then reports a blob: URL of its own.
_INNER = """<!doctype html><body><script>(async () => {
  const url = new URLSearchParams(location.search).get('u');
  const got = await fetch(url).then((response) => response.text(), (error) => `${error.name}: ${error.message}`);
  await fetch('/report?r=' + encodeURIComponent(got));
  await fetch('/report?r=' + encodeURIComponent(URL.createObjectURL(new Blob(['third']))));
})()</script>"""


class _Server(QuietServer):
    reports: list[str]


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        server = cast(_Server, self.server)
        url = urllib.parse.urlsplit(self.path)
        query = urllib.parse.parse_qs(url.query)
        content_type, body = "text/plain", b""
        if url.path == "/blank":
            content_type, body = "text/html", b"<!doctype html><title>b</title><body>"
        elif url.path == "/mid":
            content_type = "text/html"
            body = f'<!doctype html><body><iframe src="{query["inner"][0].replace('"', "&quot;")}"></iframe>'.encode()
        elif url.path == "/inner":
            content_type, body = "text/html", _INNER.encode()
        elif url.path == "/report":
            server.reports.append(query["r"][0])
        elif url.path == "/reset":
            server.reports.clear()
        elif url.path == "/reports":
            content_type, body = "application/json", json.dumps(server.reports).encode()
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server() -> Iterator[_Server]:
    """The server of the cases."""
    server = _Server(("127.0.0.1", 0), _Handler)
    server.reports = []
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield server
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_a_blob_url_loads_only_in_its_partition_as_in_chrome(server: _Server) -> None:
    with (
        mitto.Session() as session,
        session._open_page(f"http://127.0.0.1:{server.server_port}/blank", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcomes = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)

    assert outcomes == _AS_CHROME["outcomes"]
