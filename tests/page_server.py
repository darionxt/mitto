"""A local server for the tests of a Page's subresources: it answers each path from a route and records the header lines
of each request it gets, in order, so a test can check what the Page sent and in which order."""

import http.server
import io
import select
import socket
import struct
import threading
import time
import zlib
from collections.abc import Iterable
from dataclasses import dataclass, field
from typing import Any, Literal

from tests.local_server import QuietServer

# Longer than any local load takes, even on a busy runner.
TIMEOUT_SECONDS = 30.0

HTML = "text/html; charset=utf-8"
PNG = "image/png"
# What a Page asks for once its document has loaded, as Chrome's favicon driver does, for a document that names no icon.
FAVICON_PATH = "/favicon.ico"


def without_favicon(paths: Iterable[str]) -> list[str]:
    """Return `paths` but for the favicon, which comes after the document's load, before or after a test looks."""
    return [path for path in paths if path != FAVICON_PATH]


def png(width: int, height: int) -> bytes:
    """Return a PNG of `width` by `height` grey pixels."""

    def chunk(kind: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    header = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    rows = b"".join(b"\0" + b"\x80" * width for _ in range(height))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


@dataclass
class Route:
    """What the server answers for one path. With `hold`, it answers only once that is set. With `read_hold`, it reads the
    first 64 KiB of a request's body, and the rest only once that is set. With `bodies`, each request takes the next of
    them, in the order the requests came, and `body` once none is left. It sets `written` once it has written a body
    whole. With `etag`, it sends that ETag, and answers a request whose If-None-Match names it with a 304 and no body.
    With `body_hold`, it writes the first half of a body, sets `half_written`, and the rest only once `body_hold` is
    set, noting the path in the server's `cut_off` as soon as the client closes the connection meanwhile, unless
    `body_hold` was set already. With `revalidation_fails`, a request with an If-None-Match fails: "at once" closes
    the connection before any answer, and "mid-body" closes it halfway through the body of a 200. With `no_response`,
    it answers, once `hold` lets it, with a line that is no HTTP response, which a client refuses on a port other than
    80 without trying again, as Chrome does, and closes the connection."""

    body: bytes = b""
    status: int = 200
    headers: list[tuple[str, str]] = field(default_factory=list[tuple[str, str]])
    hold: threading.Event | None = None
    read_hold: threading.Event | None = None
    bodies: list[bytes] = field(default_factory=list[bytes])
    written: threading.Event | None = None
    etag: str | None = None
    body_hold: threading.Event | None = None
    half_written: threading.Event | None = None
    revalidation_fails: Literal["at once", "mid-body"] | None = None
    no_response: bool = False


class RecordingServer:
    """A local server that records the header lines of each request it gets, in order, by path.

    It writes a response's head and body at once, but for a body that a route holds or cuts. A path without a route gets
    a 404 of text. A CORS preflight, an OPTIONS, is refused, and its path recorded in `preflights`. `cut_off` has the
    path of each response whose body a route held, once for each that the client cut off, closing the connection while
    the rest of the body was held.
    """

    def __init__(self) -> None:
        self.routes: dict[str, Route] = {}
        self.requests: list[tuple[str, list[tuple[str, str]]]] = []
        self.preflights: list[str] = []
        self.cut_off: list[str] = []
        self.client_ports: list[tuple[str, int]] = []
        self.requested = threading.Condition()
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def do_GET(self) -> None:
                with server.requested:
                    server.requests.append((self.path, list(self.headers.items())))
                    server.client_ports.append((self.path, self.client_address[1]))
                    server.requested.notify_all()
                    route = server.routes.get(self.path, Route(b"not here", 404, [("Content-Type", "text/plain")]))
                    if_none_match = self.headers.get("If-None-Match")
                    fails = route.revalidation_fails if if_none_match is not None else None
                    not_modified = fails is None and route.etag is not None and if_none_match == route.etag
                    body = b"" if not_modified else route.bodies.pop(0) if route.bodies else route.body
                if fails == "at once":
                    self.close_connection = True
                    return
                if route.hold is not None:
                    route.hold.wait(TIMEOUT_SECONDS)
                if route.no_response:
                    self.close_connection = True
                    self.wfile.write(b"XYZ\r\n")
                    return
                split = bool(body) and (fails == "mid-body" or route.body_hold is not None)
                socket_file = self.wfile
                whole = io.BytesIO()
                if not split:
                    # The head and the body in one write, so that the client has the body as soon as the head.
                    self.wfile = whole
                self.send_response(304 if not_modified else route.status)
                for name, value in route.headers:
                    self.send_header(name, value)
                if route.etag is not None:
                    self.send_header("ETag", route.etag)
                if not not_modified:
                    self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                if split:
                    self.wfile.write(body[: len(body) // 2])
                    self.wfile.flush()
                    if fails == "mid-body":
                        self.close_connection = True
                        return
                    assert route.body_hold is not None
                    if route.half_written is not None:
                        route.half_written.set()
                    self._hold_body(route.body_hold)
                    body = body[len(body) // 2 :]
                self.wfile.write(body)
                if not split:
                    self.wfile = socket_file
                    socket_file.write(whole.getvalue())
                if route.written is not None:
                    route.written.set()

            def _hold_body(self, body_hold: threading.Event) -> None:
                """Wait until `body_hold` is set, noting the path in `cut_off` as soon as the client closes the
                connection meanwhile, unless it was set already."""
                if body_hold.is_set():
                    return
                deadline = time.monotonic() + TIMEOUT_SECONDS
                cut_off = False
                while not body_hold.wait(0.02) and time.monotonic() < deadline:
                    if not cut_off and self._closed_by_client():
                        cut_off = True
                        with server.requested:
                            server.cut_off.append(self.path)
                            server.requested.notify_all()

            def _closed_by_client(self) -> bool:
                """Return whether the client has closed the connection: it has nothing more to read but its end."""
                readable, _, _ = select.select([self.connection], [], [], 0)
                if not readable:
                    return False
                try:
                    return self.connection.recv(1, socket.MSG_PEEK) == b""
                except OSError:
                    return True

            def do_POST(self) -> None:
                # The body is read before the answer, which is as for a GET.
                left = int(self.headers.get("Content-Length") or 0)
                route = server.routes.get(self.path)
                first = True
                while left > 0:
                    left -= len(self.rfile.read(min(left, 65536))) or left
                    if first and route is not None and route.read_hold is not None:
                        route.read_hold.wait(TIMEOUT_SECONDS)
                    first = False
                self.do_GET()

            def do_OPTIONS(self) -> None:
                with server.requested:
                    server.preflights.append(self.path)
                    server.requested.notify_all()
                self.send_response(405)
                self.send_header("Content-Length", "0")
                self.end_headers()

            def log_message(self, format: str, *args: Any) -> None:
                pass

        self._server = QuietServer(("127.0.0.1", 0), Handler)
        self._thread = threading.Thread(target=self._server.serve_forever, daemon=True)

    @property
    def origin(self) -> str:
        return f"http://127.0.0.1:{self._server.server_port}"

    def url(self, path: str) -> str:
        return f"{self.origin}{path}"

    def page(self, path: str, markup: str, headers: list[tuple[str, str]] | None = None) -> str:
        self.routes[path] = Route(markup.encode(), headers=[("Content-Type", HTML), *(headers or [])])
        return self.url(path)

    def route(self, path: str, body: bytes, content_type: str, headers: list[tuple[str, str]] | None = None) -> str:
        self.routes[path] = Route(body, headers=[("Content-Type", content_type), *(headers or [])])
        return self.url(path)

    def image(self, path: str, body: bytes, *, status: int = 200, headers: list[tuple[str, str]] | None = None) -> str:
        self.routes[path] = Route(body, status, [("Content-Type", PNG), *(headers or [])])
        return self.url(path)

    def headers_of(self, path: str) -> list[list[tuple[str, str]]]:
        """Return the header lines of each request for `path`, in the order they came."""
        with self.requested:
            return [headers for requested, headers in self.requests if requested == path]

    def wait_for_path(self, path: str, timeout: float = TIMEOUT_SECONDS) -> bool:
        """Return whether a request for `path` has come, waiting up to `timeout` for one."""
        with self.requested:
            return self.requested.wait_for(lambda: any(requested == path for requested, _ in self.requests), timeout)

    def connections_of(self, paths: Iterable[str]) -> list[int]:
        """Return which connection each request for one of `paths` came on, in the order they came, each numbered by when
        its first request came."""
        wanted = set(paths)
        with self.requested:
            ports = [port for path, port in self.client_ports if path in wanted]
        numbers: dict[int, int] = {}
        return [numbers.setdefault(port, len(numbers)) for port in ports]

    def paths(self) -> list[str]:
        """Return the path of each request, in the order they came."""
        with self.requested:
            return [path for path, _ in self.requests]

    def __enter__(self) -> "RecordingServer":
        self._thread.start()
        return self

    def __exit__(self, *exc_info: object) -> None:
        self._server.shutdown()
        self._server.server_close()
