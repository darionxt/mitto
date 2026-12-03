"""Tests of Opaque Response Blocking, which the library holds a Page's requests of mode no-cors to, on two local servers.

Each case is a page of one origin (A) that loads images, scripts or fetch()es of mode no-cors from another (B), whose
responses go over the MIME types, X-Content-Type-Options, statuses and first bytes that ORB reads, each with
`Timing-Allow-Origin: *`, so that the Resource Timing of one that ORB blocks shows its stripped header lines. B speaks
HTTP/1.1 with keep-alive and logs the connection of each request, and whether the client closes it, as Chrome's network
service closes the connection of a response that ORB blocks. The expected values in tests/data/orb_cases.json are what
headless Chrome for Testing 157.0.8103.79 gave for the same pages, the same twice: what the page found, its console,
its uncaught errors, the requests that B had, in order, which an HTTP cache that kept a response spares, and the
requests after which the client closed its connection, of every request but the last, whose connection Chrome may close
as the case ends. One more case leaves the page before B answers three keepalive fetch()es, whose responses ORB checks
by their head alone: the client closes the connection of the one that ORB blocks, as Chrome did in each of five
recordings. Chrome's KeepAliveURLLoader drops the others as their head comes, once their page has gone, so whether their
connections close depends on how much of their bodies //net has read, and the case says nothing of them. Chrome's
console lines of failed loads, which no Page writes, are left out, and so is the favicon's entry in the Resource Timing
that a page reads, which the Page asks for as soon as the window's load event has been dispatched and Chrome later.
"""

from __future__ import annotations

import contextlib
import http.server
import json
import select
import socket
import threading
import time
from collections.abc import Generator
from dataclasses import dataclass
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
# How long a case may go on, once it has found what Chrome did, for its connections to close.
_SETTLE_SECONDS = 0.5
_AS_CHROME: dict[str, Any] = json.loads(
    (Path(__file__).parent / "data" / "orb_cases.json").read_text(encoding="utf-8")
)["record"]
_HEAD = "<!doctype html><html><head>"
_GIF = (
    "GIF89a\x01\x00\x01\x00\x80\x00\x00\xff\xff\xff\x00\x00\x00!\xf9\x04\x01\x00\x00\x00\x00,\x00\x00\x00\x00\x01\x00"
    "\x01\x00\x00\x02\x02D\x01\x00;"
)
_TAO = ("Timing-Allow-Origin", "*")
_PNG = bytes.fromhex(
    "89504e470d0a1a0a0000000d4948445200000001000000010806000000"
    "1f15c4890000000d49444154789c6360000002000154a24f5d0000000049454e44ae426082"
).decode("latin-1")
_NO_STORE = ("Cache-Control", "no-store")


@dataclass(frozen=True)
class _Response:
    """What a path answers: its body, as Latin-1 where it is binary, its header lines and its status."""

    body: str
    lines: tuple[tuple[str, str], ...] = ()
    status: int = 200
    latin1: bool = False
    # Whether the server waits to answer until the case lets it.
    held: bool = False


def _resource(
    content_type: str, body: str, *extra: tuple[str, str], status: int = 200, latin1: bool = False
) -> _Response:
    return _Response(body, (("Content-Type", content_type), _TAO, *extra), status, latin1)


_RESOURCES: dict[str, _Response] = {
    "/r/html": _resource("text/html", "<html><body>secret</body></html>"),
    "/r/html-nosniff": _resource("text/html", "<p>secret", ("X-Content-Type-Options", "nosniff")),
    "/r/json-nosniff": _resource("application/json", '{"a": 1}', ("X-Content-Type-Options", "nosniff")),
    "/r/json": _resource("application/json", '{"a": 1, "b": 2}'),
    "/r/json-breaker": _resource("application/json", ')]}\'\n{"a": 1}'),
    "/r/breaker-as-js": _resource("application/javascript", ')]}\'\n{"a": 1}'),
    "/r/zip": _resource("application/zip", "PK\x03\x04\x14\x00\x00\x00", latin1=True),
    "/r/gif": _resource("image/gif", _GIF, latin1=True),
    "/r/gif-as-plain": _resource("text/plain", _GIF, latin1=True),
    "/r/gif-as-html": _resource("text/html", _GIF, latin1=True),
    "/r/gif2": _resource("image/gif", _GIF, latin1=True),
    "/r/js": _resource("application/javascript", "window.ran = (window.ran || '') + 'js ';"),
    "/r/js-as-plain": _resource("text/plain", "window.ran = (window.ran || '') + 'plain ';"),
    "/r/js-as-html": _resource("text/html", "window.ran = (window.ran || '') + 'html ';"),
    "/r/css": _resource("text/css", "body { color: red }"),
    "/r/svg": _resource("image/svg+xml", "<svg xmlns='http://www.w3.org/2000/svg' width='1' height='1'/>"),
    "/r/xml": _resource("text/xml", "<?xml version='1.0'?><a/>"),
    "/r/html-404": _resource("text/html", "<html>missing</html>", status=404),
    "/r/empty-html": _resource("text/html", ""),
    "/r/range": _resource("text/plain", "abcdef", ("Content-Range", "bytes 5-10/100"), status=206),
    "/r/gif-404": _resource("image/gif", _GIF, status=404, latin1=True),
    "/r/cached-html": _resource(
        "text/html", "<!doctype html><title>x</title><p>page", ("Cache-Control", "max-age=600")
    ),
    "/r/cached-gif": _resource("image/gif", _GIF, ("Cache-Control", "max-age=600"), latin1=True),
    "/favicon.ico": _Response(_GIF, (("Content-Type", "image/gif"),), latin1=True),
    "/not-stored": _Response("", (("Content-Type", "text/plain"), _NO_STORE)),
    "/second": _Response(_HEAD + "</head><body><p>second</p></body></html>"),
    "/r/held-zip": _Response(
        "PK\x03\x04\x14\x00\x00\x00" + "z" * 4096,
        (("Content-Type", "application/zip"), _NO_STORE),
        latin1=True,
        held=True,
    ),
    "/r/held-png": _Response(_PNG, (("Content-Type", "image/png"), _NO_STORE), latin1=True, held=True),
    "/r/held-css": _Response("body { color: red }" + " " * 4096, (("Content-Type", "text/css"), _NO_STORE), held=True),
}
# A page that three keepalive fetch()es of mode no-cors outlive, B's answers to which wait until it has gone: one that
# ORB blocks by its head, one that it lets through once it has sniffed it, and one that it lets through by its head. A page of
# no-store whose script's request gets a response of no-store is not kept in the back/forward cache, so it unloads.
_KEEPALIVE_PAGE = (
    _HEAD + "</head><body><script>"
    "fetch('http://{B}/r/held-zip', {mode: 'no-cors', keepalive: true});"
    " fetch('http://{B}/r/held-png', {mode: 'no-cors', keepalive: true});"
    " fetch('http://{B}/r/held-css', {mode: 'no-cors', keepalive: true});"
    " fetch('/not-stored').then(r => r.text()).then(() => setTimeout(() => { location.href = '/second'; }, 300));"
    "</script></body></html>"
)
# What a case's page reads of the Resource Timing of each resource.
_REPORT = """
function timing() {
  const t = {};
  for (const e of performance.getEntriesByType('resource')) {
    t[e.name.replace(/^http:\\/\\/[^/]*/, '')] = [e.responseStatus, e.encodedBodySize, e.decodedBodySize, e.transferSize > 0, e.responseEnd > 0, e.nextHopProtocol];
  }
  return t;
}
"""
_IMAGES = [
    "html",
    "html-nosniff",
    "json-nosniff",
    "json",
    "json-breaker",
    "zip",
    "gif",
    "gif-as-plain",
    "gif-as-html",
    "svg",
    "xml",
    "html-404",
    "empty-html",
    "css",
]
_SCRIPTS = [
    "js",
    "js-as-plain",
    "js-as-html",
    "html",
    "json",
    "json-breaker",
    "breaker-as-js",
    "zip",
    "css",
    "html-nosniff",
]
_FETCHES = ["html", "html-nosniff", "json-nosniff", "zip", "gif", "js", "html-404"]
# Each case's page body, which names B as {B}.
_CASES: dict[str, str] = {
    "img-matrix": "<script>window.out = {img: {}}; (async () => { for (const n of "
    + json.dumps(_IMAGES)
    + ") { window.out.img[n] = await new Promise(res => { const i = new Image(); i.onload = () => res('load');"
    " i.onerror = () => res('error'); i.src = 'http://{B}/r/' + n; }); }"
    " await new Promise(r => setTimeout(r, 300)); window.out.timing = timing(); })()</script>",
    "script-matrix": "<script>window.out = {script: {}}; (async () => { for (const n of "
    + json.dumps(_SCRIPTS)
    + ") { window.out.script[n] = await new Promise(res => { const s = document.createElement('script');"
    " s.onload = () => res('load'); s.onerror = () => res('error'); s.src = 'http://{B}/r/' + n;"
    " document.head.append(s); }); }"
    " window.out.ran = window.ran; await new Promise(r => setTimeout(r, 300)); window.out.timing = timing(); })()"
    "</script>",
    "fetch-matrix": "<script>window.out = {fetch: {}}; (async () => { for (const n of "
    + json.dumps(_FETCHES)
    + ") { try { const r = await fetch('http://{B}/r/' + n, {mode: 'no-cors'});"
    " window.out.fetch[n] = [r.type, r.status, (await r.arrayBuffer()).byteLength]; }"
    " catch (e) { window.out.fetch[n] = String(e); } }"
    " try { const r = await fetch('http://{B}/r/range', {mode: 'no-cors', headers: {Range: 'bytes=5-10'}});"
    " window.out.fetch.range = [r.type, r.status]; } catch (e) { window.out.fetch.range = String(e); }"
    " await new Promise(r => setTimeout(r, 300)); window.out.timing = timing(); })()</script>",
    "sequential": "<script>window.out = {seq: []}; const order = ['gif', 'html', 'gif2', 'zip', 'js'];"
    "(async () => { for (const n of order) { await new Promise(res => { const i = new Image();"
    " i.onload = () => { window.out.seq.push(n + ' load'); res(); };"
    " i.onerror = () => { window.out.seq.push(n + ' error'); res(); }; i.src = 'http://{B}/r/' + n; });"
    " await new Promise(r => setTimeout(r, 200)); } })()</script>",
    "img-404": "<script>window.out = {}; const i = new Image(); i.onload = () => window.out.r = 'load';"
    " i.onerror = () => window.out.r = 'error'; i.src = 'http://{B}/r/html-404';</script>",
    "fetch-404": "<script>window.out = {}; fetch('http://{B}/r/html-404', {mode: 'no-cors'})"
    ".then(r => window.out.r = [r.type, r.status], e => window.out.r = String(e));</script>",
    "img-404-gif": "<script>window.out = {}; const i = new Image(); i.onload = () => window.out.r = 'load';"
    " i.onerror = () => window.out.r = 'error'; i.src = 'http://{B}/r/gif-404';</script>",
    # A response that the HTTP cache may keep: one that ORB blocks closes its connection before the cache has it all, so
    # each fetch asks again, and one that it lets through is asked for once.
    **{
        name: "<script>window.out = {r: []}; (async () => { for (let i = 0; i < 5; ++i) {"
        f" const r = await fetch('http://{{B}}/r/{name}#' + i, {{mode: 'no-cors'}}); window.out.r.push([r.type, r.status]);"
        " await new Promise(r => setTimeout(r, 100)); } })()</script>"
        for name in ("cached-html", "cached-gif")
    },
}


def page_html(name: str) -> str:
    """The page of case `name`, as Chrome for Testing was given it, with B as {B}."""
    return _HEAD + "<script>" + _REPORT + "</script></head><body>" + _CASES[name] + "</body></html>"


class _Handler(http.server.BaseHTTPRequestHandler):
    connection_id = 0

    def setup(self) -> None:
        super().setup()
        assert isinstance(self.server, _Server)
        self.connection_id = self.server.new_connection(self.connection)

    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        path = self.path.split("?")[0]
        self.server.note(self, ["request", path])
        if path == "/p":
            response = _Response(self.server.page.replace("{B}", self.server.b), self.server.page_lines)
        elif path in _RESOURCES:
            response = _RESOURCES[path]
        else:
            self.send_error(404)
            return
        data = response.body.encode("latin-1" if response.latin1 else "utf-8")
        if response.held:
            self.server.release.wait(_TIMEOUT_SECONDS)
        self.send_response(response.status)
        for name, value in response.lines:
            self.send_header(name, value)
        if not any(name == "Content-Type" for name, _ in response.lines):
            self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _KeepAliveHandler(_Handler):
    """HTTP/1.1 with keep-alive, whose server logs each connection's requests and whether the client closed it."""

    protocol_version = "HTTP/1.1"

    def handle(self) -> None:
        self.close_connection = True
        with contextlib.suppress(OSError):
            self.handle_one_request()
            while not self.close_connection:
                self.handle_one_request()
        assert isinstance(self.server, _Server)
        self.server.note(self, ["closed"])


class _Server(QuietServer):
    """Serves a case's page and the resources, and logs B's connections."""

    def __init__(self, handler: type[_Handler], page: str = "", page_lines: tuple[tuple[str, str], ...] = ()) -> None:
        super().__init__(("127.0.0.1", 0), handler)
        self.page = page
        self.page_lines = page_lines
        self.b = ""
        # Set once the held responses may go.
        self.release = threading.Event()
        self.log: list[tuple[int, str, str]] = []
        # Each connection's socket, by its number.
        self.sockets: dict[int, socket.socket] = {}
        self._lock = threading.Lock()

    def new_connection(self, connection: socket.socket) -> int:
        with self._lock:
            number = len(self.sockets) + 1
            self.sockets[number] = connection
            return number

    def note(self, handler: _Handler, event: list[str]) -> None:
        with self._lock:
            self.log.append((handler.connection_id, event[0], event[1] if len(event) > 1 else ""))


def closed_after(log: list[tuple[int, str, str]]) -> list[str]:
    """The paths of the requests, but the last, after which the client closed their connection, sorted."""
    requests = [(index, entry) for index, entry in enumerate(log) if entry[1] == "request"]
    closed: list[str] = []
    for index, (connection, _, path) in requests[:-1]:
        later = next((entry for entry in log[index + 1 :] if entry[0] == connection), None)
        if later is not None and later[1] == "closed":
            closed.append(path)
    return sorted(closed)


def _without_favicon(value: Any) -> Any:
    """What a case's page found, without the favicon's Resource Timing."""
    if not isinstance(value, dict):
        return value
    found = cast(dict[str, Any], value)
    timing = found.get("timing")
    if not isinstance(timing, dict):
        return found
    entries = cast(dict[str, Any], timing)
    return {**found, "timing": {name: entry for name, entry in entries.items() if name != "/favicon.ico"}}


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@contextlib.contextmanager
def _page_of(html: str, lines: tuple[tuple[str, str], ...] = ()) -> Generator[tuple[Any, _Server]]:
    """Open a page of `html` and header `lines` on A, and give its Page and B."""
    a = _Server(_Handler, html, lines)
    b = _Server(_KeepAliveHandler)
    a.b = b.b = f"localhost:{b.server_port}"
    for server in (a, b):
        threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with (
            mitto.Session(cache="memory") as session,
            session._open_page(f"http://127.0.0.1:{a.server_port}/p", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            yield page, b
    finally:
        for server in (a, b):
            server.shutdown()
            server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_a_page_s_responses_of_mode_no_cors_are_blocked_as_chrome_blocks_them(name: str) -> None:
    expected = _AS_CHROME[name]
    expected_value = _without_favicon(expected["value"])
    with _page_of(page_html(name)) as (page, b):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        found: Any = None
        while found != expected_value:
            assert time.monotonic() < deadline, found
            time.sleep(0.05)
            found = _without_favicon(json.loads(page.evaluate("JSON.stringify(window.out)", timeout=_TIMEOUT_SECONDS)))
        time.sleep(_SETTLE_SECONDS)
        console = [[message.level, message.text] for message in page.console_messages]
        uncaught = list(page.uncaught_errors)
        log = list(b.log)
    assert console == expected["console"]
    assert uncaught == expected["uncaught"]
    assert [path for _, kind, path in log if kind == "request"] == expected["requests"]
    assert closed_after(log) == expected["closed_after"]


def closed(log: list[tuple[int, str, str]]) -> list[str]:
    """The paths of the requests whose connection the client closed, sorted."""
    paths = {connection: path for connection, kind, path in log if kind == "request"}
    return sorted(paths[connection] for connection, kind, _ in log if kind == "closed" and connection in paths)


def _still_open(connection: socket.socket) -> bool:
    """Whether the client has yet to close `connection`, on which the server reads nothing while it holds a response."""
    readable, _, _ = select.select([connection], [], [], 0)
    return not readable or connection.recv(1, socket.MSG_PEEK) != b""


def _requests(log: list[tuple[int, str, str]]) -> list[str]:
    """The paths of the requests, sorted."""
    return sorted(path for _, kind, path in log if kind == "request")


@pytest.mark.usefixtures("page_program")
def test_a_keepalive_fetch_that_its_page_left_closes_its_connection_if_orb_blocks_its_head() -> None:
    expected = _AS_CHROME["keepalive-detached"]
    with _page_of(_KEEPALIVE_PAGE, (_NO_STORE,)) as (page, b):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while (
            page.evaluate("location.pathname", timeout=_TIMEOUT_SECONDS) != expected["location"]
            or _requests(list(b.log)) != expected["requests"]
        ):
            assert time.monotonic() < deadline, b.log
            time.sleep(0.05)
        # The page has gone, and each request still waits on its connection: it is the response that closes one.
        assert all(_still_open(connection) for connection in list(b.sockets.values()))
        b.release.set()
        # The connections that Chrome closed in each recording.
        while not set(expected["closed"]) <= set(closed(list(b.log))):
            assert time.monotonic() < deadline, b.log
            time.sleep(0.05)
        console = [[message.level, message.text] for message in page.console_messages]
        log = list(b.log)
    assert _requests(log) == expected["requests"]
    assert console == expected["console"]
