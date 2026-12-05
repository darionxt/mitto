"""Tests of what a Page's scripts reach of the windows of other origins, on a local server.

tests/frames_cross_origin_cases.js runs in a Page at an HTTP origin, with frames of another site, of another origin of its
site, of its own URL but sandboxed, and of a data: URL, and gives what the page reaches of their windows and what each
frame reaches of the page's: the members of Web IDL's [CrossOrigin], the SecurityError for any other property, the
functions, keys and descriptors of such a window, and its children, also once its frame has gone or navigated, or where
they are named as its properties. tests/frames_cross_origin_uncaught.js reads such windows both ways where no script
catches the SecurityError, also in a promise that rejects with no handler, which a console reports.
tests/frames_cross_origin_cost.js times refused reads by and of frames whose URLs are long.
tests/frames_cross_origin_location.js gives what the page reaches of such a window's Location: `href`'s setter and
replace(), the SecurityError for any other property, its functions, keys and descriptors, and the navigations that it
starts, also through a Location kept while its frame navigates or after its frame has gone.
tests/data/frames_cross_origin_cases.json holds what headless Chrome for Testing 157.0.8103.79 gave for the same scripts:
the record, the Location's, and the console's lines for the uncaught errors, sorted, with the page's origin as ORIGIN,
the other site's as OTHER and the other origin of its site as SAME_SITE.
"""

import http.server
import json
import threading
import time
import urllib.parse
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "frames_cross_origin_cases.js").read_text()
_CHILD_SCRIPT = (_TESTS / "frames_cross_origin_child.js").read_bytes()
_CHILD = b'<!doctype html><title>child</title><iframe name="inner"></iframe><script src="/child.js"></script>'
_NAMED = (
    b'<!doctype html><title>named</title><iframe name="location"></iframe><iframe name="close"></iframe>'
    b'<iframe name="then"></iframe><iframe name="document"></iframe>'
)
_UNCAUGHT_CASES = (_TESTS / "frames_cross_origin_uncaught.js").read_text()
_COST_CASES = (_TESTS / "frames_cross_origin_cost.js").read_text()
_LOCATION_CASES = (_TESTS / "frames_cross_origin_location.js").read_text()
_UNCAUGHT = b'<!doctype html><title>child</title><script src="/uncaught.js"></script>'
_UNCAUGHT_SCRIPT = b"setTimeout(() => { parent.document; }, 100);\nsetTimeout(async () => { parent.name; }, 150);\n"
_AS_CHROME = json.loads((_TESTS / "data" / "frames_cross_origin_cases.json").read_text())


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
    tests/frames_cross_origin_child.js, /named with one of frames named as a window's properties, /uncaught with one
    whose script reads its parent's document, and /echo?QUERY with QUERY, decoded, with the port of a second such server
    as its query."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            body, content_type = b"<!doctype html><title>t</title><body>", "text/html"
            if self.path.startswith("/child.js"):
                body, content_type = _CHILD_SCRIPT, "text/javascript"
            elif self.path.startswith("/child"):
                body = _CHILD
            elif self.path.startswith("/named"):
                body = _NAMED
            elif self.path.startswith("/uncaught.js"):
                body, content_type = _UNCAUGHT_SCRIPT, "text/javascript"
            elif self.path.startswith("/uncaught"):
                body = _UNCAUGHT
            elif self.path.startswith("/echo?"):
                body = urllib.parse.unquote_to_bytes(self.path.removeprefix("/echo?"))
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

    expected = _AS_CHROME["record"]
    assert set(record) == set(expected)
    for section, value in expected.items():
        assert record[section] == value, section


@pytest.mark.usefixtures("page_program")
def test_locations_of_other_origins_are_chrome_s(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_LOCATION_CASES, timeout=_TIMEOUT_SECONDS)

    expected = _AS_CHROME["location"]
    assert set(record) == set(expected)
    for section, value in expected.items():
        assert record[section] == value, section


@pytest.mark.usefixtures("page_program")
def test_a_console_reports_a_refused_read_as_chrome_s(page_url: str) -> None:
    # The unsanitized message of each SecurityError, as Blink's DOMException keeps it, also for a rejection: of the
    # frames' URLs where a sandbox is in the way, a frame in another process than its caller's having only its origin,
    # "null" when sandboxed.
    page, second = page_url.split("/")[2].split(":")[1], page_url.split("?")[1]
    origins = {
        f"http://localhost:{page}": "OTHER",
        f"http://127.0.0.1:{second}": "SAME_SITE",
        f"http://127.0.0.1:{page}": "ORIGIN",
    }

    def as_recorded(text: str) -> str:
        for origin, name in origins.items():
            text = text.replace(origin, name)
        return text

    expected = _AS_CHROME["uncaught"]
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as opened:  # pyright: ignore[reportPrivateUsage]
        opened.evaluate(_UNCAUGHT_CASES, timeout=_TIMEOUT_SECONDS)
        end = time.monotonic() + 15
        while len(opened.uncaught_errors) < len(expected) and time.monotonic() < end:
            time.sleep(0.05)
        uncaught = sorted(as_recorded(text) for text in opened.uncaught_errors)

    assert uncaught == expected


@pytest.mark.alone
@pytest.mark.usefixtures("page_program")
def test_a_refusal_costs_no_more_where_a_url_is_long(page_url: str) -> None:
    # Each refusal builds the message that a console would show, of the frames' URLs, which Chrome holds parsed: Chrome
    # 157 took as long for 2,000 refused reads by and of a frame whose URL was a mebibyte long, a data: URL's document,
    # sandboxed or not, or a sandboxed frame's fragment, as for a short one, where reading such a URL anew for each
    # refusal takes seconds.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_COST_CASES, timeout=_TIMEOUT_SECONDS)

    for kind in ("long", "sandboxed", "sandboxed data"):
        for reader in ("frame", "page"):
            assert record[kind][reader] < 5 * record["short"][reader] + 50, (kind, reader, record)
