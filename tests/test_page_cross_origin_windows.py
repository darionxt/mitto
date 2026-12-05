"""Tests of what a Page's scripts reach of the windows of other origins, on a local server.

tests/frames_cross_origin_cases.js runs in a Page at an HTTP origin, with frames of another site, of another origin of its
site, of its own URL but sandboxed, and of a data: URL, and gives what the page reaches of their windows and what each
frame reaches of the page's: the members of Web IDL's [CrossOrigin], the SecurityError for any other property, the
functions, keys and descriptors of such a window, and its children, also once its frame has gone or navigated.
tests/data/frames_cross_origin_cases.json holds what headless Chrome for Testing 157.0.8103.79 gave for the same scripts,
with the page's origin as ORIGIN, the other site's as OTHER and the other origin of its site as SAME_SITE.
"""

import copy
import http.server
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "frames_cross_origin_cases.js").read_text()
_CHILD_SCRIPT = (_TESTS / "frames_cross_origin_child.js").read_bytes()
_CHILD = b'<!doctype html><title>child</title><iframe name="inner"></iframe><script src="/child.js"></script>'
_AS_CHROME = json.loads((_TESTS / "data" / "frames_cross_origin_cases.json").read_text())
# The frames of other origins, with the origin each has in its own messages.
_KINDS = {"site": "OTHER", "origin": "SAME_SITE", "sandboxed": "null", "data": "null"}


def _until_location_checks(record: dict[str, Any]) -> dict[str, Any]:
    """What a Page gives where Chrome gives a window's Location: a Location checks no caller of its own yet (#286), so
    a window of another origin keeps `location` from a caller of another origin, which gets a SecurityError for it and
    no `location` among its keys, as for any member without [CrossOrigin]."""
    record = copy.deepcopy(record)

    def blocked(origin: str) -> str:
        return (
            "threw DOMException SecurityError 18: Failed to read a named property 'location' from 'Window': Blocked a"
            f' frame with origin "{origin}" from accessing a cross-origin frame.'
        )

    def without_location(keys: str) -> str:
        return keys.replace(",location,", ",")

    for kind, own_origin in _KINDS.items():
        record[f"{kind} reads"]["location"] = blocked("ORIGIN")
        record[f"{kind} reads"]["location.href"] = blocked("ORIGIN")
        record[f"{kind} descriptors"]["location"] = blocked("ORIGIN")
        record[f"{kind} functions"]["location setter"] = blocked("ORIGIN")
        for name in ("ownKeys", "getOwnPropertyNames"):
            record[f"{kind} object"][name] = without_location(record[f"{kind} object"][name])
        record[f"{kind} removed"]["ownKeys"] = without_location(record[f"{kind} removed"]["ownKeys"])
        for told in record[f"{kind} of its parent"]:
            if isinstance(told, dict):
                answer = cast(dict[str, str], told)
                answer["location"] = blocked(own_origin)
                answer["ownKeys"] = without_location(answer["ownKeys"])
    return record


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def page_url() -> Iterator[str]:
    """The URL of an empty page on 127.0.0.1, whose server answers /child with a document of a frame named `inner` and
    tests/frames_cross_origin_child.js, with the port of a second such server as its query."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            body, content_type = b"<!doctype html><title>t</title><body>", "text/html"
            if self.path.startswith("/child.js"):
                body, content_type = _CHILD_SCRIPT, "text/javascript"
            elif self.path.startswith("/child"):
                body = _CHILD
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    servers = [QuietServer(("127.0.0.1", 0), Handler) for _ in range(2)]
    for server in servers:
        threading.Thread(target=server.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{servers[0].server_port}/app/page?{servers[1].server_port}"
    for server in servers:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
def test_windows_of_other_origins_are_chrome_s(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)

    expected = _until_location_checks(_AS_CHROME["record"])
    assert set(record) == set(expected)
    for section, value in expected.items():
        assert record[section] == value, section
