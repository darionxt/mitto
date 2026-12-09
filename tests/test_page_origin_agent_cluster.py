"""Tests of what the Origin-Agent-Cluster header gives a Page's documents, on local servers.

tests/origin_agent_cluster_cases.js runs in a Page at http://127.0.0.1, whose frames, of more servers of
tests/origin_agent_cluster_frame.js's documents at other ports of 127.0.0.1, at localhost names and at insecure names
under .test, answer with the header or without it: it gives their originAgentCluster by header, host and scheme, as the
first document of an origin fixes it for the later ones, also one under a sandbox, that of local documents under a frame
that asked for a site-keyed agent cluster, whether a WebAssembly.Module goes between frames, or from a data: URL's
document to itself, and what touching another frame's document says, which names the frame's origin only where it is in
another process, as a data: URL's document under a frame that asked for an origin-keyed agent cluster is. A top-level
document asks too, at http://127.0.0.1 and at an insecure name. tests/origin_agent_cluster_no_document.js asks in frames
whose response makes no document, or that the browser refuses, an MHTML archive's that fails or one that
X-Frame-Options or frame-ancestors refuses, and then in a later document of the same origin, in a page whose
report-only policy reports each frame's request and response, also where a listener of the report of a response removes
a sandboxed frame of its origin. tests/origin_agent_cluster_error_pages.js has frames commit Chrome's error page, of a
download that fails and of a navigation that the page's frame-src refuses, then asks in a later document of the same
origin, and reads each error page's document, which the console's message says of only where it is in the page's
process.

tests/data/origin_agent_cluster_cases.json holds what headless Chrome for Testing 157.0.8103.79 gave for the same, with
every host mapped to 127.0.0.1: each record, and the console's lines that name an agent cluster, sorted, with origins
named as the record names them, and of the error pages the console's uncaught errors in order.
"""

import contextlib
import http.server
import json
import threading
import time
import urllib.parse
from collections.abc import Generator, Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._native import PrivateSettings
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "origin_agent_cluster_cases.js").read_text()
_NO_DOCUMENT_CASES = (_TESTS / "origin_agent_cluster_no_document.js").read_text()
_ERROR_PAGE_CASES = (_TESTS / "origin_agent_cluster_error_pages.js").read_text()
_FRAME_SCRIPT = (_TESTS / "origin_agent_cluster_frame.js").read_bytes()
_FRAME = b'<!doctype html><title>oac</title><body><script src="/oac.js"></script>'
_BLANK = b"<!doctype html><title>t</title><body>"
_HOSTS = ("localhost", "a.localhost", "a.oac.test", "b.oac.test", "c.oac.test")
_SERVERS = 22
_AS_CHROME = json.loads((_TESTS / "data" / "origin_agent_cluster_cases.json").read_text())


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


# The line of a page whose report-only policy reports each frame's request and response.
_REPORTS_FRAMES = ("Content-Security-Policy-Report-Only", "frame-src 'none'")
# The line of a page whose policy lets frames go to 127.0.0.1 and to /oac at a.localhost, and refuses the rest.
_REFUSES_FRAMES = ("Content-Security-Policy", "frame-src http://127.0.0.1:* http://a.localhost:*/oac")
# The lines of a frame's response that a query names.
_LINES = {"cd": "Content-Disposition", "x": "X-Frame-Options", "csp": "Content-Security-Policy"}


class _Handler(http.server.BaseHTTPRequestHandler):
    """Answers /oac?id=I&h=H&n=N with a document of tests/origin_agent_cluster_frame.js whose response has the
    Origin-Agent-Cluster line H N times, and the status S, the Content-Type T and the lines that s=S, ct=T, cd, x and csp
    name, for frame I, /top?h=H&n=N with an empty document so, /reported with an empty document whose report-only
    policy reports each frame, /refusing with one whose policy refuses frames but at 127.0.0.1 and /oac at a.localhost,
    and any other path with an empty document."""

    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        path, _, query = self.path.partition("?")
        params = urllib.parse.parse_qs(query)
        values = [params["h"][0]] * int(params.get("n", ["1"])[0]) if "h" in params else []
        headers = [("Origin-Agent-Cluster", value) for value in values]
        body, content_type, status = _BLANK, "text/html", 200
        if path == "/oac.js":
            body, content_type, headers = _FRAME_SCRIPT, "text/javascript", []
        elif path == "/oac":
            body, status = _FRAME, int(params.get("s", ["200"])[0])
            content_type = params.get("ct", [content_type])[0]
            headers += [(name, params[key][0]) for key, name in _LINES.items() if key in params]
            if status in (204, 205):
                body = b""
        elif path == "/reported":
            headers = [_REPORTS_FRAMES]
        elif path == "/refusing":
            headers = [_REFUSES_FRAMES]
        elif path != "/top":
            headers = []
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        for name, value in headers:
            self.send_header(name, value)
        if status != 204:
            self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@contextlib.contextmanager
def _serving(count: int) -> Generator[list[int]]:
    """The ports of `count` servers of _Handler on 127.0.0.1, which poll often, so that they all shut down quickly."""
    servers = [QuietServer(("127.0.0.1", 0), _Handler) for _ in range(count)]
    for server in servers:
        threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    try:
        yield [server.server_port for server in servers]
    finally:
        for server in servers:
            server.shutdown()
            server.server_close()


@pytest.fixture
def ports() -> Iterator[list[int]]:
    """The ports of the servers that tests/origin_agent_cluster_cases.js's page and frames are at."""
    with _serving(_SERVERS) as ports:
        yield ports


@pytest.fixture
def port() -> Iterator[int]:
    """The port of one server, for a top-level document."""
    with _serving(1) as ports:
        yield ports[0]


def _names(ports: list[int]) -> dict[str, str]:
    names = {f"http://127.0.0.1:{port}": f"IP{n}" for n, port in enumerate(ports) if n}
    names[f"http://127.0.0.1:{ports[0]}"] = "PAGE"
    for host in _HOSTS:
        names[f"http://{host}:{ports[0]}"] = host.upper()
    return names


def _error_page_names(ports: list[int]) -> dict[str, str]:
    """The names of tests/origin_agent_cluster_error_pages.js's origins."""
    names = {f"http://127.0.0.1:{ports[0]}": "PAGE"}
    for n, port in enumerate(ports[1:], start=1):
        names[f"http://127.0.0.1:{port}"] = f"IP{n}"
        names[f"http://a.localhost:{port}"] = f"A{n}"
    return names


def _named(text: str, names: dict[str, str]) -> str:
    for origin in sorted(names, key=len, reverse=True):
        text = text.replace(origin, names[origin])
    return text


def _warnings(page: Any, names: dict[str, str]) -> list[str]:
    lines: list[str] = []
    for message in page.console_messages:
        if "agent cluster" in message.text:
            assert message.level == "warning", message
            lines.append(_named(message.text, names))
    return sorted(lines)


def _session() -> mitto.Session:
    return mitto.Session(_settings=PrivateSettings(host_resolver_rules="MAP * 127.0.0.1"))


@pytest.mark.usefixtures("page_program")
def test_frames_take_chrome_s_agent_clusters(ports: list[int]) -> None:
    url = f"http://127.0.0.1:{ports[0]}/app/page?{','.join(map(str, ports))}"
    expected = _AS_CHROME["frames"]
    names = _names(ports)
    with _session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        end = time.monotonic() + 15
        while len(page.uncaught_errors) < len(expected["uncaught"]) and time.monotonic() < end:
            time.sleep(0.05)
        uncaught = sorted(_named(text, names) for text in page.uncaught_errors)
        warnings = _warnings(page, names)

    assert set(record) == set(expected["record"])
    for section, value in expected["record"].items():
        assert record[section] == value, section
    assert warnings == expected["console"]
    # The console's message of each read by a removed frame's function: Blink's document-access policy for a frame in
    # the page's process, and the origins for one in a process of its origin's own.
    assert uncaught == expected["uncaught"]


@pytest.mark.usefixtures("page_program")
def test_frames_whose_response_makes_no_document_leave_chrome_s_agent_clusters() -> None:
    expected = _AS_CHROME["frames without a document"]
    with (
        _serving(13) as ports,
        _session() as session,
        session._open_page(  # pyright: ignore[reportPrivateUsage]
            f"http://127.0.0.1:{ports[0]}/reported?{','.join(map(str, ports))}", timeout=_TIMEOUT_SECONDS
        ) as page,
    ):
        record = page.evaluate(_NO_DOCUMENT_CASES, timeout=_TIMEOUT_SECONDS)
        warnings = _warnings(page, _names(ports))

    assert record == expected["record"]
    assert warnings == expected["console"]


@pytest.mark.usefixtures("page_program")
def test_frames_error_pages_come_of_chrome_s_origins_in_chrome_s_processes() -> None:
    expected = _AS_CHROME["error pages"]
    with (
        _serving(4) as ports,
        _session() as session,
        session._open_page(  # pyright: ignore[reportPrivateUsage]
            f"http://127.0.0.1:{ports[0]}/refusing?{','.join(map(str, ports))}", timeout=_TIMEOUT_SECONDS
        ) as page,
    ):
        record = page.evaluate(_ERROR_PAGE_CASES, timeout=_TIMEOUT_SECONDS)
        end = time.monotonic() + 15
        while len(page.uncaught_errors) < len(expected["uncaught"]) and time.monotonic() < end:
            time.sleep(0.05)
        names = _error_page_names(ports)
        uncaught = [_named(text, names) for text in page.uncaught_errors]
        warnings = _warnings(page, names)

    assert record == expected["record"]
    # Each error page is in a process of error pages, so the read of its document names no protocol of it, where one in
    # the page's process would name chrome-error, even of the page's site.
    assert uncaught == expected["uncaught"]
    assert warnings == expected["console"]


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(
    ("case", "host", "header"), [("top ?0", "127.0.0.1", "?0"), ("insecure top ?1", "a.oac.test", "?1")]
)
def test_a_top_level_document_takes_chrome_s_agent_cluster(port: int, case: str, host: str, header: str) -> None:
    url = f"http://{host}:{port}/top?h={urllib.parse.quote(header)}&n=1"
    expected = _AS_CHROME[case]
    with _session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        oac = page.evaluate("originAgentCluster", timeout=_TIMEOUT_SECONDS)
        warnings = _warnings(page, _names([port]))

    assert oac == expected["record"]["oac"]
    assert warnings == expected["console"]
