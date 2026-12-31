"""Tests of a Page's frames, on a local server.

tests/frames_cases.js runs in a Page at an HTTP origin and gives what its iframes did without the network: the initial
about:blank and the about:blank that a frame commits at once, the frame tree on the window, contentWindow and
contentDocument, realms, writing into a frame's document, named and indexed access, and a frame that goes.
tests/data/frames_cases.json holds what Chrome 157 gave for the same script on the same kind of page, headless Chrome for
Testing on macOS (157.0.8103.79), with the page's origin as ORIGIN. tests/frames_srcdoc_cases.js and
tests/frames_navigation_cases.js do the same for srcdoc and later about:blank documents, and for frames that navigate
through the Session, tests/frames_place_cases.js for a frame's viewport, its ancestors' origins and its Navigation
API entries, tests/frames_inactive_cases.js for listeners and callbacks of documents that are not fully active,
tests/frames_inactive_async_cases.js for the later callbacks and the streams of a removed frame,
tests/frames_downloads_cases.js, on a DownloadsServer, for frames whose sandbox withholds downloads, and
tests/frames_failed_downloads_cases.js for downloads whose status is not a success, tests/frames_blob_cases.js for
frames that navigate to blob: URLs, with their UUIDs taken out, tests/frames_history_cases.js for frames in the session
history, and tests/frames_gone_cases.js for the realms of frames that go and for cloned frames. The other tests check
what a frame reports, what the Session hears of a frame's document, and what frames do as they go or move, where the
expected values are what the same Chrome gave for the same scripts.
"""

import dataclasses
import html
import http.server
import json
import select
import socket
import ssl
import threading
import time
from collections.abc import Iterable, Iterator, Mapping
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._native import PrivateSettings
from mitto._persona import WINDOWS_PERSONAS, load_persona
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_PAGE = b"<!doctype html><title>t</title><body><p id=x>top</p>"
_FRAMED_PAGE = b"<!doctype html><title>t</title><body><iframe src=/framed-child></iframe>"
_OPENED_PAGE = b"""<!doctype html><title>t</title><body><script>
  const element = document.createElement('iframe');
  document.body.appendChild(element);
  element.contentDocument.open();
  element.contentDocument.write('<p>');
  window.removedAt = -1;
  setTimeout(() => { removedAt = performance.now(); element.remove(); }, 1000);
</script>"""
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "frames_cases.js").read_text()
_AS_CHROME = json.loads((_TESTS / "data" / "frames_cases.json").read_text())
_SRCDOC_CASES = (_TESTS / "frames_srcdoc_cases.js").read_text()
_SRCDOC_AS_CHROME = json.loads((_TESTS / "data" / "frames_srcdoc_cases.json").read_text())
_NAVIGATION_CASES = (_TESTS / "frames_navigation_cases.js").read_text()
_NAVIGATION_AS_CHROME = json.loads((_TESTS / "data" / "frames_navigation_cases.json").read_text())
_PLACE_CASES = (_TESTS / "frames_place_cases.js").read_text()
_PLACE_AS_CHROME = json.loads((_TESTS / "data" / "frames_place_cases.json").read_text())
_INACTIVE_CASES = (_TESTS / "frames_inactive_cases.js").read_text()
_INACTIVE_AS_CHROME = json.loads((_TESTS / "data" / "frames_inactive_cases.json").read_text())
_INACTIVE_ASYNC_CASES = (_TESTS / "frames_inactive_async_cases.js").read_text()
_INACTIVE_ASYNC_AS_CHROME = json.loads((_TESTS / "data" / "frames_inactive_async_cases.json").read_text())
_DOWNLOADS_CASES = (_TESTS / "frames_downloads_cases.js").read_text()
_DOWNLOADS_AS_CHROME = json.loads((_TESTS / "data" / "frames_downloads_cases.json").read_text())
_FAILED_DOWNLOADS_CASES = (_TESTS / "frames_failed_downloads_cases.js").read_text()
_FAILED_DOWNLOADS_AS_CHROME = json.loads((_TESTS / "data" / "frames_failed_downloads_cases.json").read_text())
_GONE_CASES = (_TESTS / "frames_gone_cases.js").read_text()
_GONE_AS_CHROME = json.loads((_TESTS / "data" / "frames_gone_cases.json").read_text())
_BLOB_CASES = (_TESTS / "frames_blob_cases.js").read_text()
_BLOB_AS_CHROME = json.loads((_TESTS / "data" / "frames_blob_cases.json").read_text())
_JAVASCRIPT_URL_CASES = (_TESTS / "frames_javascript_url_cases.js").read_text()
_JAVASCRIPT_URL_AS_CHROME = json.loads((_TESTS / "data" / "frames_javascript_url_cases.json").read_text())
_DOCUMENT_OPEN_CASES = (_TESTS / "frames_document_open_cases.js").read_text()
_DOCUMENT_OPEN_AS_CHROME = json.loads((_TESTS / "data" / "frames_document_open_cases.json").read_text())
_STOP_CASES = (_TESTS / "frames_stop_cases.js").read_text()
_STOP_AS_CHROME = json.loads((_TESTS / "data" / "frames_stop_cases.json").read_text())
_REALM_CASES = (_TESTS / "frames_realm_cases.js").read_text()
_REALM_AS_CHROME = json.loads((_TESTS / "data" / "frames_realm_cases.json").read_text())
_HISTORY_CASES = (_TESTS / "frames_history_cases.js").read_text()
_HISTORY_AS_CHROME = json.loads((_TESTS / "data" / "frames_history_cases.json").read_text())
_LOADING_CASES = (_TESTS / "frames_loading_cases.js").read_text()
_LOADING_AS_CHROME = json.loads((_TESTS / "data" / "frames_loading_cases.json").read_text())
_OBJECT_CASES = (_TESTS / "frames_object_cases.js").read_text()
# The tests' private certificate, which a Session takes for one of any name.
_PRIVATE_CERTIFICATE = _TESTS / "data" / "private_certificate.pem"
_PRIVATE_CERTIFICATE_SPKI_HASH = "nVtNMMWlVAx2QAb+AXEK53cS8Fm8sDeKSomcP5jydFk="
_OBJECT_AS_CHROME = json.loads((_TESTS / "data" / "frames_object_cases.json").read_text())
# A frame's document whose script reads performance.timing while it parses.
# Its script runs once the response has ended, after a script that comes late: a body's end is a message of its own, in
# Chrome too, which a script that runs as soon as the body has come may precede.
_TIMING_PAGE = b"""<!doctype html><script src=/hold.js></script><script>
const t = performance.timing;
parent.timingAtParse = {
  domLoading: t.domLoading >= t.navigationStart && t.domLoading > 0,
  domInteractive: t.domInteractive,
  domContentLoadedEventStart: t.domContentLoadedEventStart,
  domComplete: t.domComplete,
  loadEventStart: t.loadEventStart,
  loadEventEnd: t.loadEventEnd,
  fetchStart: t.fetchStart >= t.navigationStart,
  responseEnd: t.responseEnd >= t.fetchStart,
  entries: performance.getEntriesByType('navigation').length,
};
</script>"""
# Gives the document's URL, and how often a callback has reached it, 0 if none has after LIMIT milliseconds.
_REACHED = """
  new Promise((resolve) => {
    const started = performance.now();
    const check = () => {
      if (document.reached || performance.now() - started > LIMIT) resolve([location.href, document.reached || 0]);
      else setTimeout(check, 50);
    };
    check();
  })
"""
# The request headers that /echo gives back, which a frame's navigation sends.
_ECHOED = (
    "accept",
    "referer",
    "sec-fetch-dest",
    "sec-fetch-mode",
    "sec-fetch-site",
    "sec-fetch-user",
    "upgrade-insecure-requests",
)


# The paths of /once... that the frames' server has answered.
_ANSWERED_ONCE: set[str] = set()
# The paths of /unparseable... that the frames' server has redirected.
_REDIRECTED_ONCE: set[str] = set()
# The responses of /held?... that /release?... with the same query let go, one each, and how many requests of each came.
_HELD: dict[str, threading.Semaphore] = {}
_HELD_ASKED: dict[str, int] = {}
_HELD_LOCK = threading.Lock()


def _held(query: str) -> threading.Semaphore:
    with _HELD_LOCK:
        return _HELD.setdefault(query, threading.Semaphore(0))


def answer(path: str, headers: Mapping[str, str]) -> tuple[int, dict[str, str], bytes]:
    """The status, headers and body with which the frames' server answers a GET of `path`.

    /from-... gives the request's Referer, or "none"; /echo the headers in _ECHOED that came, in a script element of id h;
    /204 nothing; /redirect a redirect to /child?redirected; /drop no response at all, as status 0; /timing a document
    whose script puts what it reads of performance.timing into parent.timingAtParse, after /hold.js, an empty script
    that comes after 300 ms; /framed a page whose markup holds an iframe of /framed-child; /opened a page whose script
    opens a frame's document and removes the frame a second later; /slow, after 300 ms, and /child... and /dir/... a
    document whose paragraph of id c holds its path, not to be stored with no-store in its query; /held?... that
    document, not to be stored, once /release?... with the same query lets it go, one for each, and /held-asked?... how
    many requests of /held?... with that query came; /nested a document with a frame of /slow?inner, whose load and its
    own go into top.order; /xml an XML document with a document type; /once... the document of /child..., which is
    not to be stored, for its first request and no response for each later one, after 500 ms for one with -slow; /events an
    event stream of one message, after 300 ms; /unparseable... a redirect to a URL of the request's host that does not
    parse for its first request and the document of /child... for each later one; /star a text body whose type is */*;
    /mhtml and /rfc822 a body of the types that Chrome downloads as MHTML;
    /embed/... a document that posts its URL to its parent; /doc.svg an SVG document of 4 by 5; /missing a 404 with an HTML body, an attachment for a query that says download; anything else the top-level page.
    """
    html_type = {"Content-Type": "text/html"}
    if path.startswith("/from-"):
        return 200, {"Content-Type": "text/plain"}, (headers.get("referer") or "none").encode()
    if path.split("?")[0] == "/echo":
        echoed = {name: headers[name] for name in _ECHOED if name in headers}
        script = html.escape(json.dumps(echoed, sort_keys=True), quote=False)
        return 200, html_type, f"<!doctype html><script type=application/json id=h>{script}</script>".encode()
    if path == "/204":
        return 204, {}, b""
    if path == "/drop":
        return 0, {}, b""
    if path == "/framed":
        return 200, html_type, _FRAMED_PAGE
    if path == "/opened":
        return 200, html_type, _OPENED_PAGE
    if path == "/timing":
        return 200, html_type, _TIMING_PAGE
    if path == "/hold.js":
        time.sleep(0.3)
        return 200, {"Content-Type": "text/javascript"}, b""
    if path.startswith("/events"):
        time.sleep(0.3)
        return 200, {"Content-Type": "text/event-stream"}, b"data: message\n\n"
    if path.startswith("/held?"):
        query = path.removeprefix("/held?")
        with _HELD_LOCK:
            _HELD_ASKED[query] = _HELD_ASKED.get(query, 0) + 1
        _held(query).acquire(timeout=10)
        body = f"<!doctype html><title>child</title><p id=c>{html.escape(path)}</p>".encode()
        return 200, {**html_type, "Cache-Control": "no-store"}, body
    if path.startswith("/release?"):
        _held(path.removeprefix("/release?")).release()
        return 200, {"Content-Type": "text/plain", "Cache-Control": "no-store"}, b"released"
    if path.startswith("/held-asked?"):
        with _HELD_LOCK:
            asked = _HELD_ASKED.get(path.removeprefix("/held-asked?"), 0)
        return 200, {"Content-Type": "text/plain", "Cache-Control": "no-store"}, str(asked).encode()
    if path == "/xml":
        return 200, {"Content-Type": "text/xml"}, b"<!DOCTYPE root [ <!ELEMENT root (#PCDATA)> ]><root>x</root>"
    if path == "/redirect":
        return 302, {"Location": "/child?redirected"}, b""
    if path == "/nested":
        body = (
            "<!doctype html><body onload=\"top.order.push('nested ' + document.readyState)\">"
            "<iframe src=/slow?inner onload=\"top.order.push('inner ' + this.contentDocument.readyState)\"></iframe>"
        )
        return 200, html_type, body.encode()
    if path.startswith("/unparseable"):
        if path not in _REDIRECTED_ONCE:
            _REDIRECTED_ONCE.add(path)
            return (
                302,
                {"Location": f"http://{headers.get('host', '')}:notaport/child", "Cache-Control": "no-store"},
                b"",
            )
        body = f"<!doctype html><title>child</title><p id=c>{html.escape(path)}</p>".encode()
        return 200, {**html_type, "Cache-Control": "no-store"}, body
    if path == "/star":
        return 200, {"Content-Type": "*/*"}, b"Hello World!"
    if path.startswith("/embed/"):
        body = b"<!doctype html><script>parent.postMessage(location.href, '*')</script>"
        return 200, {**html_type, "Cache-Control": "no-store"}, body
    if path.startswith("/doc.svg"):
        body = b'<svg xmlns="http://www.w3.org/2000/svg" width="4" height="5"><title>svg</title></svg>'
        return 200, {"Content-Type": "image/svg+xml", "Cache-Control": "no-store"}, body
    if path.startswith("/missing"):
        missing_headers = {**html_type, "Cache-Control": "no-store"}
        if "download" in path:
            missing_headers["Content-Disposition"] = "attachment"
        return 404, missing_headers, b"<!doctype html><p id=c>missing</p>"
    if path in {"/mhtml", "/rfc822"}:
        content_type = "multipart/related" if path == "/mhtml" else "message/rfc822"
        return 200, {"Content-Type": content_type}, b"<!doctype html><p>archived"
    if path.startswith("/once"):
        if "-slow" in path:
            time.sleep(0.5)
        if path in _ANSWERED_ONCE:
            return 0, {}, b""
        _ANSWERED_ONCE.add(path)
        # No store, so that a traversal to its entry asks again.
        body = f"<!doctype html><title>child</title><p id=c>{html.escape(path)}</p>".encode()
        return 200, {**html_type, "Cache-Control": "no-store"}, body
    if path.startswith(("/slow", "/child", "/dir/")):
        if path.startswith("/slow"):
            time.sleep(0.3)
        # Not to be stored with no-store in its query, so that a traversal to its entry asks again.
        headers = {**html_type, "Cache-Control": "no-store"} if "no-store" in path else html_type
        return 200, headers, f"<!doctype html><title>child</title><p id=c>{html.escape(path)}</p>".encode()
    return 200, html_type, _PAGE


# Half of the body of each download of the downloads server: more than a client reads with its response's start.
_DOWNLOAD_HALF = 64 * 1024
# A document whose link with download, to a URL of its server, it follows once it has loaded.
_DOWNLOAD_LINK_PAGE = (
    b"<!doctype html><a id=a download href=/child?opaque-origin>a</a>"
    b"<script>onload = () => setTimeout(() => document.getElementById('a').click());</script>"
)
# A document that follows a link with download to a blob: URL that it made, once it has loaded, and asks the server for
# /report?beforeunload if a navigation starts, and for /report?after half a second after the click.
_BLOB_DOWNLOAD_LINK_PAGE = (
    b"<!doctype html><script>"
    b"addEventListener('beforeunload', () => fetch('/report?beforeunload', {mode: 'no-cors', keepalive: true}));"
    b"onload = () => {"
    b" const a = document.createElement('a'); a.download = ''; a.href = URL.createObjectURL(new Blob(['x']));"
    b" document.body.append(a); setTimeout(() => a.click());"
    b" setTimeout(() => fetch('/report?after', {mode: 'no-cors'}), 500); };</script>"
)
# Documents that navigate to /attachment?NAME: themselves 300 ms after they load, or the top-level frame through a link, at
# a message.
_NAVIGATE_SELF_PAGE = (
    "<!doctype html><script>onload = () => setTimeout(() => {{ location.href = '/attachment?{name}'; }}, 300);</script>"
)
_NAVIGATE_TOP_PAGE = (
    "<!doctype html><a id=a target=_top href=/attachment?{name}>a</a>"
    "<script>onmessage = () => document.getElementById('a').click();</script>"
)


# The header lines and a byte of the body that it repeats of each kind of 404 at /failed-KIND?NAME of a
# DownloadsServer: one that would be a download, as an attachment, a text whose binary byte the network service sniffs
# as one, and MHTML, and the same as an HTML document for an object, whose fallback content takes the place of a 404.
_FAILED_DOWNLOADS: dict[str, tuple[dict[str, str], bytes]] = {
    "attachment": (
        {"Content-Type": "application/octet-stream", "Content-Disposition": "attachment; filename=failed.bin"},
        b"d",
    ),
    "sniffed": ({"Content-Type": "text/plain"}, b"\0"),
    "mhtml": ({"Content-Type": "multipart/related"}, b"m"),
    "html-attachment": ({"Content-Type": "text/html", "Content-Disposition": "attachment"}, b"h"),
}


class DownloadsServer:
    """The server of tests/frames_downloads_cases.js and tests/frames_failed_downloads_cases.js, which answers as
    answer() does but for /download-link, a document whose link with download it follows once it has loaded,
    /blob-download-link, one whose link with download goes to a blob: URL that it made, /navigate-self?NAME and
    /navigate-top?NAME, documents that navigate themselves or the top-level frame to /attachment?NAME,
    /child-after-attachment?NAME, a document that waits until a client asks for /attachment?NAME, and downloads:
    /attachment?NAME and /sniffed, which it sends in two halves, an attachment and a text whose binary byte makes a
    download of it, waiting a second between them for the client to close its connection, /failed-KIND?NAME, the same
    as a 404 of each kind of _FAILED_DOWNLOADS, /small-attachment?NAME, 16 bytes, after which it waits a second for
    the same, /not-modified?html and /not-modified?attachment, a 304, and /held-failed?NAME, a 404 text/plain
    attachment whose body waits until /release?NAME. It records the path of each request, but the favicon's, and of each download whether the client read it
    or closed its connection before its end, or for a small one, whether it kept the connection or closed it."""

    def __init__(self) -> None:
        self.paths: list[str] = []
        self.downloads: dict[str, str] = {}
        self._observed = threading.Condition()
        self._released: dict[str, threading.Event] = {}
        downloads_server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def do_GET(self) -> None:
                path = self.path
                if path != "/favicon.ico":
                    with downloads_server._observed:
                        downloads_server.paths.append(path)
                if path.startswith("/attachment?"):
                    name = path.partition("?")[2]
                    downloads_server.released(name).set()
                    headers = {
                        "Content-Type": "application/octet-stream",
                        "Content-Disposition": f"attachment; filename={name}.bin",
                    }
                    self._send_in_halves(name, headers, b"d" * _DOWNLOAD_HALF)
                    return
                if path == "/sniffed":
                    self._send_in_halves("sniffed", {"Content-Type": "text/plain"}, b"\0" * _DOWNLOAD_HALF)
                    return
                if path.startswith("/not-modified?"):
                    # A 304 with no body, an attachment's for ?attachment.
                    self.send_response(304)
                    if path.endswith("?attachment"):
                        self.send_header("Content-Disposition", "attachment")
                    self.send_header("Content-Type", "text/html")
                    self.end_headers()
                    return
                if path.startswith("/release?"):
                    downloads_server.released(path.partition("?")[2]).set()
                    self.send_response(204)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                if path.startswith("/held-failed?"):
                    # A 404 text/plain attachment, whose body waits until /release?NAME.
                    name = path.partition("?")[2]
                    self.send_response(404)
                    self.send_header("Content-Type", "text/plain")
                    self.send_header("Content-Disposition", "attachment")
                    self.send_header("Content-Length", "4")
                    self.end_headers()
                    self.wfile.flush()
                    downloads_server.released(name).wait(_TIMEOUT_SECONDS)
                    try:
                        self.wfile.write(b"held")
                    except OSError:
                        self.close_connection = True
                    return
                if path.startswith("/failed-"):
                    kind, _, name = path.removeprefix("/failed-").partition("?")
                    failed = _FAILED_DOWNLOADS.get(kind)
                    if failed is not None:
                        self._send_in_halves(name, failed[0], failed[1] * _DOWNLOAD_HALF, status=404)
                        return
                if path.startswith("/small-attachment?"):
                    self._send_whole(path.partition("?")[2])
                    return
                if path == "/download-link":
                    status, headers, body = 200, {"Content-Type": "text/html"}, _DOWNLOAD_LINK_PAGE
                elif path == "/blob-download-link":
                    status, headers, body = 200, {"Content-Type": "text/html"}, _BLOB_DOWNLOAD_LINK_PAGE
                elif path.startswith(("/navigate-self?", "/navigate-top?")):
                    page = _NAVIGATE_SELF_PAGE if path.startswith("/navigate-self?") else _NAVIGATE_TOP_PAGE
                    name = html.escape(path.partition("?")[2])
                    status, headers, body = 200, {"Content-Type": "text/html"}, page.format(name=name).encode()
                else:
                    if path.startswith("/child-after-attachment?"):
                        downloads_server.released(path.partition("?")[2]).wait(_TIMEOUT_SECONDS)
                    status, headers, body = answer(path, {name.lower(): value for name, value in self.headers.items()})
                self.send_response(status)
                for name, value in headers.items():
                    self.send_header(name, value)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def _send_in_halves(self, name: str, headers: dict[str, str], half: bytes, status: int = 200) -> None:
                self.send_response(status)
                for header, value in headers.items():
                    self.send_header(header, value)
                self.send_header("Content-Length", str(2 * len(half)))
                # A client may close the connection as soon as the header lines come, so that the first half fails
                # to go. One that sends nothing more on the connection while the response comes has closed it if
                # the connection is readable and gives no byte.
                try:
                    self.end_headers()
                    self.wfile.write(half)
                    self.wfile.flush()
                    closed = bool(select.select([self.connection], [], [], 1.0)[0]) and not self.connection.recv(
                        1, socket.MSG_PEEK
                    )
                except OSError:
                    closed = True
                with downloads_server._observed:
                    downloads_server.downloads[name] = "closed" if closed else "read"
                    downloads_server._observed.notify_all()
                if closed:
                    self.close_connection = True
                    return
                self.wfile.write(half)

            def _send_whole(self, name: str) -> None:
                # The header lines and the body in one write, so that the body comes with them. A client that has
                # all of the body keeps the connection for its next request, unless it closes it within a second.
                response = (
                    "HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\n"
                    f"Content-Disposition: attachment; filename={name}.bin\r\nContent-Length: 16\r\n\r\n"
                ).encode() + b"d" * 16
                try:
                    self.wfile.write(response)
                    closed = bool(select.select([self.connection], [], [], 1.0)[0]) and not self.connection.recv(
                        1, socket.MSG_PEEK
                    )
                except OSError:
                    closed = True
                with downloads_server._observed:
                    downloads_server.downloads[name] = "closed" if closed else "kept"
                    downloads_server._observed.notify_all()
                if closed:
                    self.close_connection = True

            def log_message(self, format: str, *args: Any) -> None:
                pass

        self._server = QuietServer(("127.0.0.1", 0), Handler)
        threading.Thread(target=self._server.serve_forever, daemon=True).start()
        self.port = self._server.server_port

    def released(self, name: str) -> threading.Event:
        """The event that /release?NAME and /attachment?NAME set, which the body of /held-failed?NAME and
        /child-after-attachment?NAME wait for."""
        with self._observed:
            return self._released.setdefault(name, threading.Event())

    def wait_for(self, names: Iterable[str]) -> None:
        """Wait, up to the timeout, until the server has seen how each download of `names` went."""
        expected = set(names)
        with self._observed:
            self._observed.wait_for(lambda: expected <= set(self.downloads), _TIMEOUT_SECONDS)

    def seen(self) -> dict[str, Any]:
        """What the server saw: the sorted paths that it got, and how each download went."""
        with self._observed:
            return {"paths": sorted(self.paths), "downloads": dict(sorted(self.downloads.items()))}

    def close(self) -> None:
        self._server.shutdown()
        self._server.server_close()


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def page_url() -> Iterator[str]:
    """The URL of a page with a paragraph on 127.0.0.1, which is a secure context, on a server that answers as answer()
    does."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            status, headers, body = answer(self.path, {name.lower(): value for name, value in self.headers.items()})
            if not status:
                self.close_connection = True
                return
            self.send_response(status)
            for name, value in headers.items():
                self.send_header(name, value)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield f"http://127.0.0.1:{server.server_port}/"
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_frames_without_the_network_are_chrome_s(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES)
    origin = page_url.rstrip("/")
    as_chrome = json.loads(json.dumps(_AS_CHROME["record"]).replace("ORIGIN", origin))

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_srcdoc_and_about_blank_frames_are_chrome_s(page_url: str) -> None:
    # tests/frames_srcdoc_cases.js against tests/data/frames_srcdoc_cases.json, as Chrome for Testing 157 gave it.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_SRCDOC_CASES)
    origin = page_url.rstrip("/")
    as_chrome = json.loads(json.dumps(_SRCDOC_AS_CHROME["record"]).replace("ORIGIN", origin))

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_viewport_and_place_are_chrome_s(page_url: str) -> None:
    # tests/frames_place_cases.js against tests/data/frames_place_cases.json, as Chrome for Testing 157 gave it.
    # The recording's display has a scale of 1. At another, a height of 150px may be no whole pixels of the display.
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_PLACE_CASES)
    origin = page_url.rstrip("/")
    as_chrome = json.loads(json.dumps(_PLACE_AS_CHROME["record"]).replace("ORIGIN", origin))

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_listeners_and_callbacks_of_documents_not_fully_active_are_chrome_s(page_url: str) -> None:
    # tests/frames_inactive_cases.js against tests/data/frames_inactive_cases.json, as Chrome for Testing 157 gave it.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_INACTIVE_CASES)
    origin = page_url.rstrip("/")
    as_chrome = json.loads(json.dumps(_INACTIVE_AS_CHROME["record"]).replace("ORIGIN", origin))

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


def _downloads_cases(path: str, downloads: Iterable[str], cases: str = _DOWNLOADS_CASES) -> dict[str, Any]:
    """What `cases`, tests/frames_downloads_cases.js unless it names another, gives on a page at `path` of a
    DownloadsServer of its own, with what the server saw once it has seen how each download of `downloads` went, before
    the Session's end closes its connections and runs its documents' listeners, and the server's origin as ORIGIN."""
    server = DownloadsServer()
    origin = f"http://127.0.0.1:{server.port}"
    try:
        with mitto.Session() as session, session._open_page(origin + path, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record = page.evaluate(cases, timeout=_TIMEOUT_SECONDS)
            server.wait_for(downloads)
            record["server"] = server.seen()
    finally:
        server.close()
    return json.loads(json.dumps(record).replace(origin, "ORIGIN"))


@pytest.mark.usefixtures("page_program")
def test_frames_downloads_are_chrome_s() -> None:
    # tests/frames_downloads_cases.js against tests/data/frames_downloads_cases.json, as Chrome for Testing 157 gave it.
    as_chrome = _DOWNLOADS_AS_CHROME["record"]
    record = _downloads_cases("/", as_chrome["server"]["downloads"])
    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section

    removed_later = _DOWNLOADS_AS_CHROME["removedLater"]
    assert _downloads_cases("/?removed-later", removed_later["server"]["downloads"]) == removed_later


@pytest.mark.usefixtures("page_program")
def test_a_download_of_the_top_level_frame_takes_the_load_event_of_a_frame_that_loads() -> None:
    # The same script and record, on a page at /?while-loading.
    as_chrome = _DOWNLOADS_AS_CHROME["whileLoading"]
    assert _downloads_cases("/?while-loading", as_chrome["server"]["downloads"]) == as_chrome


@pytest.mark.usefixtures("page_program")
def test_failed_downloads_of_frames_are_chrome_s() -> None:
    # tests/frames_failed_downloads_cases.js against tests/data/frames_failed_downloads_cases.json, as Chrome for
    # Testing 157 gave it: each frame commits Chrome's error page, and the browser cancels each request, an object's
    # too, whose fallback content shows with no body read.
    as_chrome = _FAILED_DOWNLOADS_AS_CHROME["record"]
    record = _downloads_cases("/", as_chrome["server"]["downloads"], _FAILED_DOWNLOADS_CASES)
    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_the_realms_of_frames_that_go_and_cloned_frames_are_chrome_s(page_url: str) -> None:
    # tests/frames_gone_cases.js against tests/data/frames_gone_cases.json, as Chrome for Testing 157 gave it on a
    # server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_GONE_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _GONE_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_later_callbacks_of_a_removed_frame_are_chrome_s(page_url: str) -> None:
    # tests/frames_inactive_async_cases.js against tests/data/frames_inactive_async_cases.json, as Chrome for Testing
    # 157 gave it.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_INACTIVE_ASYNC_CASES, timeout=_TIMEOUT_SECONDS)
    origin = page_url.rstrip("/")
    as_chrome = json.loads(json.dumps(_INACTIVE_ASYNC_AS_CHROME["record"]).replace("ORIGIN", origin))

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_frames_that_navigate_through_the_session_are_chrome_s(page_url: str) -> None:
    # tests/frames_navigation_cases.js against tests/data/frames_navigation_cases.json, as Chrome for Testing 157 gave
    # it on a server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_NAVIGATION_CASES, timeout=_TIMEOUT_SECONDS)
    origin = page_url.rstrip("/")
    as_chrome = json.loads(json.dumps(_NAVIGATION_AS_CHROME["record"]).replace("ORIGIN", origin))

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_frames_in_the_session_history_are_chrome_s(page_url: str) -> None:
    # tests/frames_history_cases.js against tests/data/frames_history_cases.json, as Chrome for Testing 157 gave it on
    # a server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        # Each case waits for a traversal that does not come for up to 2 seconds.
        record = page.evaluate(_HISTORY_CASES, timeout=2 * _TIMEOUT_SECONDS)
    as_chrome = _HISTORY_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_a_traversal_to_a_record_past_the_bound_goes_nowhere(page_url: str) -> None:
    # More frames' documents than the Session keeps the records of, 100, all in one entry, and more than it used to
    # keep the marks of their eviction: the top-level document's record went first, while its entry holds it still, and
    # history.back() to that entry goes nowhere, where the Page used to end.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert (
            page.evaluate(
                """(async () => {
              const loads = [];
              for (let i = 0; i < 205; i++) {
                const element = document.createElement('iframe');
                loads.push(new Promise(resolve => element.addEventListener('load', resolve, {once: true})));
                element.src = '/child?bound-' + i;
                document.body.append(element);
              }
              await Promise.all(loads);
              return history.length;
            })()""",
                timeout=_TIMEOUT_SECONDS,
            )
            == 1
        )
        page.evaluate("location.href = '/child?away'")
        page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        assert page.evaluate(
            """(async () => {
              history.back();
              await new Promise(resolve => setTimeout(resolve, 500));
              return [location.search, history.length, navigation.currentEntry.index];
            })()"""
        ) == ["?away", 2, 1]


@pytest.mark.usefixtures("page_program")
def test_frames_that_navigate_to_javascript_urls_are_chrome_s(page_url: str) -> None:
    # tests/frames_javascript_url_cases.js against tests/data/frames_javascript_url_cases.json, as Chrome for Testing
    # 157 gave it on a server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_JAVASCRIPT_URL_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _JAVASCRIPT_URL_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_frames_whose_documents_are_opened_are_chrome_s(page_url: str) -> None:
    # tests/frames_document_open_cases.js against tests/data/frames_document_open_cases.json, as Chrome for Testing 157
    # gave it on a server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_DOCUMENT_OPEN_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _DOCUMENT_OPEN_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_the_realms_of_a_frames_objects_and_callbacks_are_chrome_s(page_url: str) -> None:
    # tests/frames_realm_cases.js against tests/data/frames_realm_cases.json, as Chrome for Testing 157 gave it on a
    # server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_REALM_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _REALM_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_frames_load_as_chrome_s_where_a_reload_or_an_svg_link_decides(page_url: str) -> None:
    # tests/frames_loading_cases.js against tests/data/frames_loading_cases.json, as Chrome for Testing 157 gave it on a
    # server that answers as answer() does, which redirects /unparseable?1 once for each run.
    _REDIRECTED_ONCE.clear()
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_LOADING_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _LOADING_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_object_and_embed_frames_load_as_chrome_s(page_url: str) -> None:
    # tests/frames_object_cases.js against tests/data/frames_object_cases.json, as Chrome for Testing 157 gave it on a
    # server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_OBJECT_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _OBJECT_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_objects_in_a_hidden_frame_load_once_it_shows(page_url: str) -> None:
    # How many frames each frame's object and embed have made, first while something hides it and then once it shows,
    # as Chrome for Testing 157 gave it, whose browser asks for the page's content about a second after its load, which
    # lays out what a closed details and hidden=until-found hide.
    script = """(async () => {
      const kinds = {
        shown: ['', '', '', (f) => {}],
        none: ['', '', 'display: none', (f) => { f.style.display = 'block'; }],
        'in none': ['<div style="display: none">', '</div>', '', (f) => { f.parentNode.style.display = 'block'; }],
        'in hidden content': ['<div style="content-visibility: hidden">', '</div>', '',
          (f) => { f.parentNode.style.contentVisibility = 'visible'; }],
        'in details': ['<details><summary>s</summary>', '</details>', '', (f) => { f.parentNode.open = true; }],
        'in until-found': ['<div hidden=until-found>', '</div>', '', (f) => { f.parentNode.hidden = false; }],
        'none in until-found': ['<div hidden=until-found>', '</div>', 'display: none',
          (f) => { f.style.display = 'block'; f.parentNode.hidden = false; }],
      };
      const content = `<!DOCTYPE html><object type='text/html' data='/child?object'></object>` +
        `<embed type='text/html' src='/child?embed'>`;
      const loads = [];
      document.body.innerHTML = Object.entries(kinds).map(([name, [before, after, style]]) =>
        `${before}<iframe name="${name}" style="${style}"></iframe>${after}`).join('');
      const frames = Object.fromEntries([...document.querySelectorAll('iframe')].map((f) => [f.name, f]));
      for (const frame of Object.values(frames)) {
        loads.push(new Promise((resolve) => frame.addEventListener('load', resolve)));
        frame.srcdoc = content;
      }
      const count = () => Object.fromEntries(Object.entries(frames).map(([name, f]) => [name, f.contentWindow.length]));
      const settled = async (names) => {
        const end = performance.now() + 10000;
        while (names.some((name) => count()[name] != 2) && performance.now() < end) {
          await new Promise((resolve) => setTimeout(resolve, 20));
        }
        // The others have had the same time, and some more frames.
        for (let i = 0; i < 5; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
        return count();
      };
      await Promise.all(loads);
      const hidden = await settled(['shown', 'in details', 'in until-found']);
      for (const [name, [, , , show]] of Object.entries(kinds)) show(frames[name]);
      const shown = await settled(Object.keys(kinds));
      return Object.fromEntries(Object.keys(kinds).map((name) => [name, [hidden[name], shown[name]]]));
    })()"""
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == {
            "shown": [2, 2],
            "none": [0, 2],
            "in none": [0, 2],
            "in hidden content": [0, 2],
            "in details": [2, 2],
            "in until-found": [2, 2],
            "none in until-found": [0, 2],
        }


@pytest.mark.usefixtures("page_program")
def test_a_frameset_s_frames_have_boxes_and_objects_whatever_their_display(page_url: str) -> None:
    # As Chrome for Testing 157 gave it: a frame and a frameset compute to display: block. Each frame's paragraph has a
    # width and one rect, and its object and embed have made a frame each.
    script = """(async () => {
      const content = `<!DOCTYPE html><p>x</p><object type='text/html' data='/child?object'></object>` +
        `<embed type='text/html' src='/child?embed'>`;
      const page = document.createElement('iframe');
      page.srcdoc = `<frameset cols="*,*,*"><frame name="shown"><frame name="none" style="display: none">
        <frameset style="display: none"><frame name="in none"></frameset></frameset>`;
      const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
      const shown = loaded(page);
      document.body.replaceChildren(page);
      await shown;
      const frames = [...page.contentDocument.querySelectorAll('frame')];
      for (const { contentDocument } of frames) {
        contentDocument.open();
        contentDocument.write(content);
        contentDocument.close();
      }
      const end = performance.now() + 10000;
      while (frames.some((f) => f.contentWindow.length != 2) && performance.now() < end) {
        await new Promise((resolve) => setTimeout(resolve, 20));
      }
      return Object.fromEntries(frames.map((f) => {
        const p = f.contentDocument.querySelector('p');
        return [f.name, [getComputedStyle(f).display, p.offsetWidth > 0, p.getClientRects().length, f.contentWindow.length]];
      }));
    })()"""
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == {
            name: ["block", True, 1, 2] for name in ("shown", "none", "in none")
        }


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("persona", sorted(WINDOWS_PERSONAS.values()))
def test_an_embed_in_a_drawable_canvas_loads_where_the_persona_draws_elements(page_url: str, persona: str) -> None:
    # LayoutHTMLCanvas lays out the children of a canvas whose content is drawable only with CanvasDrawElement, which
    # the Personas of Chrome 155 and 156 turn off and that of Chrome 157 leaves on.
    frames = 0 if "CanvasDrawElement" in load_persona(persona).page_features.disable_blink_features else 1
    script = """new Promise((resolve) => {
      const canvas = document.createElement('canvas');
      canvas.setAttribute('content', 'drawable');
      const embed = document.createElement('embed');
      embed.setAttribute('src', '/child?drawable-canvas');
      embed.setAttribute('type', 'text/html');
      canvas.appendChild(embed);
      document.body.appendChild(canvas);
      setTimeout(() => resolve(window.length), 1500);
    })"""
    with (
        mitto.Session(persona=persona) as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == frames


@dataclasses.dataclass
class _PlayerServer:
    """A server over TLS, with the tests' private certificate, which answers as answer() does and keeps the paths that
    it got."""

    origin: str
    paths: list[str]


@pytest.fixture
def player_server() -> Iterator[_PlayerServer]:
    paths: list[str] = []

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            paths.append(self.path)
            status, headers, body = answer(self.path, {name.lower(): value for name, value in self.headers.items()})
            self.send_response(status)
            for name, value in headers.items():
                self.send_header(name, value)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(_PRIVATE_CERTIFICATE)
    server = QuietServer(("127.0.0.1", 0), Handler)
    server.socket = context.wrap_socket(server.socket, server_side=True)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield _PlayerServer(f"https://www.youtube.com:{server.server_port}", paths)
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("tag", ["embed", "object"])
def test_a_flash_video_embed_loads_its_html_player(page_url: str, player_server: _PlayerServer, tag: str) -> None:
    # ChromeContentRendererClient::OverrideFlashEmbedWithHTML(): a YouTube Flash embed loads its player's /embed/ as
    # HTML, with its parameters put right, whatever type it says. YouTube's names are preloaded for HSTS, so the player
    # answers over TLS.
    attribute = "src" if tag == "embed" else "data"
    script = f"""new Promise((resolve) => {{
      const element = document.createElement('{tag}');
      element.setAttribute('type', 'application/x-shockwave-flash');
      element.setAttribute('{attribute}', '{player_server.origin}/v/video&t=5&u=6');
      element.addEventListener('load', () => resolve(window.length));
      document.body.appendChild(element);
    }})"""
    settings = PrivateSettings(
        host_resolver_rules="MAP www.youtube.com 127.0.0.1",
        ignore_certificate_errors_spki_list=[_PRIVATE_CERTIFICATE_SPKI_HASH],
    )
    with (
        mitto.Session(_settings=settings) as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == 1

    assert player_server.paths == ["/embed/video?t=5&u=6"]


@pytest.mark.usefixtures("page_program")
def test_frames_whose_window_stops_are_chrome_s(page_url: str) -> None:
    # tests/frames_stop_cases.js against tests/data/frames_stop_cases.json, as Chrome for Testing 157 gave it on a server
    # that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_STOP_CASES, timeout=_TIMEOUT_SECONDS)
    as_chrome = _STOP_AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(("past_the_limit", "body"), [(0, "<p>result</p>"), (1, '<p id="c">/child?long</p>')])
def test_a_javascript_url_at_a_url_too_long_for_a_message_takes_no_document_s_place(
    page_url: str, past_the_limit: int, body: str
) -> None:
    # A navigation within the document may leave it at a URL too long for a message to the Session, which no Chrome
    # would have: a javascript: URL's string then takes nothing's place, where the Page would end, while one at the
    # longest URL that message 70 holds, 27 bytes short of a payload's limit, commits.
    with mitto.Session() as session, session._open_page(page_url + "child?long", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        page.evaluate(
            f"const size = 16 * 1024 * 1024 - 27 + {past_the_limit}; const base = location.origin + '/child?';"
            " history.pushState(null, '', '/child?' + 'a'.repeat(size - base.length));"
            " location.href = 'javascript:\"<p>result</p>\"'; 0"
        )
        seen = page.evaluate(
            "new Promise((resolve) => setTimeout(() => resolve(document.body.innerHTML), 1000))",
            timeout=_TIMEOUT_SECONDS,
        )
    assert seen == body


@pytest.mark.usefixtures("page_program")
def test_frames_that_navigate_to_blob_urls_are_chrome_s(page_url: str) -> None:
    # tests/frames_blob_cases.js against tests/data/frames_blob_cases.json, as Chrome for Testing 157 gave it on a
    # server that answers as answer() does.
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_BLOB_CASES, timeout=_TIMEOUT_SECONDS)
    origin = page_url.rstrip("/")
    as_chrome = json.loads(json.dumps(_BLOB_AS_CHROME["record"]).replace("ORIGIN", origin))

    assert set(record) == set(as_chrome)
    for section, expected in as_chrome.items():
        assert record[section] == expected, section


@pytest.mark.usefixtures("page_program")
def test_a_page_whose_markup_holds_a_frame_of_another_url_loads(page_url: str) -> None:
    # A frame's initial about:blank holds back no load, as Blink's FrameLoader::Init() suppresses its finish: the
    # parent's load waits only for a frame's navigation that waits, or for a document of the frame that loads.
    with mitto.Session() as session, session._open_page(page_url + "framed", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate("[document.readyState, frames.length]") == ["complete", 1]


@pytest.mark.usefixtures("page_program")
def test_an_indexeddb_open_of_a_frame_that_goes_lets_its_connection_go(page_url: str) -> None:
    # Each frame asks for a database and goes before the open gives its connection, which the library then closes from
    # a task of its own, not inside the upgrade that it runs: the Session goes on, and the top-level document still
    # opens a database.
    script = """
      (async () => {
        for (let i = 0; i < 20; i++) {
          const element = document.createElement('iframe');
          document.body.appendChild(element);
          element.contentWindow.indexedDB.open('gone-' + i);
          element.remove();
        }
        await new Promise((resolve) => setTimeout(resolve, 500));
        return await new Promise((resolve) => {
          const request = indexedDB.open('after');
          request.onsuccess = () => resolve(request.result.name);
          request.onerror = () => resolve('error');
        });
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == "after"


@pytest.mark.usefixtures("page_program")
def test_a_callback_s_exception_goes_to_its_own_realm(page_url: str) -> None:
    # Blink's InvokeAndReportException() reports with the callback's relevant ScriptState, which Chrome 157 gave for
    # the same script: a frame's function that another frame's requestAnimationFrame(), timer, idle callback or
    # mutation observer runs fires the error event of its own frame's window.
    script = """
      (async () => {
        const windows = [0, 1, 2].map(() => {
          const element = document.createElement('iframe');
          document.body.appendChild(element);
          return element.contentWindow;
        });
        const calls = [];
        window.onerror = () => { calls.push('top'); return true; };
        windows.forEach((w, i) => { w.onerror = () => { calls.push('frame' + i); return true; }; });
        windows[0].requestAnimationFrame(new windows[1].Function('throw new parent.frames[2].Error("raf")'));
        windows[0].setTimeout(new windows[1].Function('throw new Error("timer")'), 0);
        windows[0].requestIdleCallback(new windows[2].Function('throw new Error("idle")'));
        new windows[0].MutationObserver(new windows[2].Function('throw new Error("records")'))
            .observe(document.body, {childList: true});
        document.body.appendChild(document.createElement('div'));
        await new Promise((resolve) => setTimeout(resolve, 200));
        return calls.sort();
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == ["frame1", "frame1", "frame2", "frame2"]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_document_reads_its_parent_s_cookies_and_goes_with_its_element(page_url: str) -> None:
    # The Session hears of the frame's document under the top-level one, and of its going once its element leaves the
    # document: the frame's document.cookie reads the parent's cookies through the Session while it lives.
    script = """
      document.cookie = 'shared=yes';
      const element = document.createElement('iframe');
      document.body.appendChild(element);
      const d = element.contentDocument;
      const before = d.cookie;
      d.cookie = 'from_frame=1';
      element.remove();
      [before, document.cookie.split('; ').sort()]
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == ["shared=yes", ["from_frame=1", "shared=yes"]]


@pytest.mark.usefixtures("page_program")
def test_a_srcdoc_frame_sends_its_parent_s_referrer_and_an_about_blank_frame_none(page_url: str) -> None:
    # Blink's OutgoingReferrer(): a srcdoc document's is its parent's URL, and about:blank gives none, as Chrome 157
    # sent them (#261). The Session works out both from the documents it heard of.
    script = """
      (async () => {
        const srcdoc = document.createElement('iframe');
        srcdoc.srcdoc = '<script>parent.fromSrcdoc = fetch("/from-srcdoc").then(r => r.text());<\\/script>';
        await new Promise((resolve) => { srcdoc.onload = resolve; document.body.appendChild(srcdoc); });
        const blank = document.createElement('iframe');
        document.body.appendChild(blank);
        const fromBlank = blank.contentWindow.eval('fetch("/from-blank").then(r => r.text())');
        return [await window.fromSrcdoc, await fromBlank];
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [page_url, "none"]


@pytest.mark.usefixtures("page_program")
def test_a_frame_that_removes_itself_as_its_parent_goes_goes_then(page_url: str) -> None:
    # The inner frame's pagehide listener removes the inner frame's element while the outer frame goes: the inner frame
    # goes inside that removal, its own child with it, and the outer one goes on with the rest.
    script = """
      const outer = document.createElement('iframe');
      document.body.appendChild(outer);
      const inner = outer.contentDocument.createElement('iframe');
      outer.contentDocument.body.appendChild(inner);
      const deeper = inner.contentDocument.createElement('iframe');
      inner.contentDocument.body.appendChild(deeper);
      const log = [];
      outer.contentWindow.addEventListener('pagehide', () => log.push('outer pagehide'));
      inner.contentWindow.addEventListener('pagehide', () => {
        log.push('inner pagehide');
        inner.remove();
        log.push('inner removed');
      });
      inner.contentWindow.addEventListener('unload', () => log.push('inner unload'));
      deeper.contentWindow.addEventListener('pagehide', () => log.push('deeper pagehide'));
      outer.remove();
      [log, outer.contentWindow, inner.contentWindow, inner.isConnected, frames.length]
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [
            ["outer pagehide", "inner pagehide", "deeper pagehide", "inner removed"],
            None,
            None,
            False,
            0,
        ]
        assert page.evaluate("document.title") == "t"


@pytest.mark.usefixtures("page_program")
def test_a_frame_that_its_own_timer_removes_goes_then(page_url: str) -> None:
    # A frame's setTimeout() callback and its setInterval() callback each remove the frame and throw: the timer
    # returns, the interval runs no more, the frame's window sets no timer, and each error goes to the callback's
    # window, as Chrome 157 gave for the same script.
    script = """
      (async () => {
        const errors = [];
        window.onerror = (message) => { errors.push(message); return true; };
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        const timeout = document.createElement('iframe');
        document.body.appendChild(timeout);
        const timeoutWindow = timeout.contentWindow;
        const set = await new Promise((resolve) => timeoutWindow.setTimeout(() => {
          timeout.remove();
          resolve(timeoutWindow.setTimeout(() => {}, 0));
          throw new Error('timeout');
        }, 0));
        const interval = document.createElement('iframe');
        document.body.appendChild(interval);
        let runs = 0;
        await new Promise((resolve) => interval.contentWindow.setInterval(() => {
          runs += 1;
          if (runs === 2) {
            interval.remove();
            resolve();
            throw new Error('interval');
          }
        }, 0));
        await wait(100);
        return [set, timeout.contentWindow, runs, errors, frames.length];
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [
            0,
            None,
            2,
            ["Uncaught Error: timeout", "Uncaught Error: interval"],
            0,
        ]
        assert page.evaluate("document.title") == "t"


@pytest.mark.usefixtures("page_program")
def test_a_frame_that_its_own_callback_removes_runs_nothing_more(page_url: str) -> None:
    # A frame's animation frame callback and its idle callback each remove the frame and throw, and a callback that
    # waits for the same animation frame, the frame's own or one of a frame that the parent's removes, never runs, as
    # Chrome 157 gave for the same script. A fetch() of a frame that goes once it has its body leaves the Page as it
    # was.
    script = """
      (async () => {
        const errors = [];
        window.onerror = (message) => { errors.push(message); return true; };
        const frame = () => {
          const element = document.createElement('iframe');
          document.body.appendChild(element);
          return element;
        };
        const ran = [];
        const own = frame();
        await new Promise((resolve) => {
          own.contentWindow.requestAnimationFrame(() => {
            ran.push('first');
            own.remove();
            setTimeout(resolve, 100);
            throw new Error('raf');
          });
          own.contentWindow.requestAnimationFrame(() => ran.push('second'));
        });
        const child = frame();
        await new Promise((resolve) => {
          requestAnimationFrame(() => {
            ran.push('parent');
            child.remove();
            setTimeout(resolve, 100);
          });
          child.contentWindow.requestAnimationFrame(() => ran.push('child'));
        });
        const idle = frame();
        await new Promise((resolve) => {
          idle.contentWindow.requestIdleCallback(() => {
            ran.push('idle');
            idle.remove();
            setTimeout(resolve, 100);
            throw new Error('idle');
          });
        });
        const fetched = frame();
        const text = await fetched.contentWindow.fetch('/fetched').then((response) => response.text());
        fetched.remove();
        return [ran, errors, text.length > 0, frames.length];
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [
            ["first", "parent", "idle"],
            ["Uncaught Error: raf", "Uncaught Error: idle"],
            True,
            0,
        ]
        assert page.evaluate("document.title") == "t"


@pytest.mark.usefixtures("page_program")
def test_a_nested_frame_s_storage_outlives_its_ancestor_s_removal(page_url: str) -> None:
    # The nested frame's Cache and storage bucket keep what they call once the outer frame goes, though the Session
    # hears nothing more of the frame's document, and the top-level document's storage still works.
    script = """
      (async () => {
        const outer = document.createElement('iframe');
        document.body.appendChild(outer);
        const inner = outer.contentDocument.createElement('iframe');
        outer.contentDocument.body.appendChild(inner);
        const cache = await inner.contentWindow.caches.open('nested');
        const bucket = await inner.contentWindow.navigator.storageBuckets.open('nested');
        outer.remove();
        cache.keys().catch(() => {});
        bucket.persisted().catch(() => {});
        await new Promise((resolve) => setTimeout(resolve, 200));
        const top = await caches.open('top');
        await top.put('/x', new Response('x'));
        return (await top.keys()).length;
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == 1


@pytest.mark.usefixtures("page_program")
def test_a_page_loads_once_a_frame_whose_opened_document_still_loads_goes(page_url: str) -> None:
    # The frame's document that open() made and nothing closed holds the page's load event back until the frame goes.
    with mitto.Session() as session, session._open_page(page_url + "opened", timeout=20) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(
            "[document.readyState, frames.length, removedAt > 0,"
            " performance.getEntriesByType('navigation')[0].loadEventStart >= removedAt]"
        ) == ["complete", 0, True, True]


@pytest.mark.usefixtures("page_program")
def test_a_frame_that_move_before_moves_keeps_its_window(page_url: str) -> None:
    # moveBefore() keeps the frame's window, whether it moves the frame's element or an ancestor of it.
    script = """
      const element = document.createElement('iframe');
      document.body.appendChild(element);
      const w = element.contentWindow;
      w.marker = 7;
      const holder = document.createElement('div');
      document.body.appendChild(holder);
      holder.moveBefore(element, null);
      const moved = [element.contentWindow === w, element.contentWindow?.marker, w.closed];
      document.body.moveBefore(holder, document.body.firstChild);
      [moved, element.contentWindow === w, w.closed, frames.length]
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [[True, 7, False], True, False, 1]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_about_blank_takes_its_creator_s_base_url(page_url: str) -> None:
    # The initial about:blank's base URL is its creator's at the time, and the about:blank that the frame then commits
    # at once keeps it, though the creator's base URL has changed since.
    script = """
      const base = document.createElement('base');
      base.href = '/sub/dir/';
      document.head.appendChild(base);
      const element = document.createElement('iframe');
      document.body.appendChild(element);
      const initial = element.contentDocument.baseURI;
      base.href = '/other/';
      const kept = element.contentDocument.baseURI;
      element.src = 'about:blank';
      const anchor = element.contentDocument.createElement('a');
      anchor.href = 'rel';
      [initial, kept, element.contentDocument.baseURI, element.contentDocument.URL, anchor.href]
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        origin = page_url.rstrip("/")
        assert page.evaluate(script) == [
            f"{origin}/sub/dir/",
            f"{origin}/sub/dir/",
            f"{origin}/sub/dir/",
            "about:blank",
            f"{origin}/sub/dir/rel",
        ]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_cookie_store_and_its_parent_s_each_hear_of_changes(page_url: str) -> None:
    # Each document's CookieStore listens on its own, so a frame's listener takes nothing from its parent's.
    script = """
      (async () => {
        const element = document.createElement('iframe');
        document.body.appendChild(element);
        const seen = [];
        cookieStore.onchange = (e) => seen.push('top ' + e.changed.map((c) => c.name).join());
        element.contentWindow.cookieStore.onchange = (e) => seen.push('frame ' + e.changed.map((c) => c.name).join());
        await new Promise((resolve) => setTimeout(resolve, 300));
        await cookieStore.set('from_top', '1');
        await new Promise((resolve) => setTimeout(resolve, 500));
        await element.contentWindow.cookieStore.set('from_frame', '2');
        await new Promise((resolve) => setTimeout(resolve, 500));
        return seen.sort();
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == ["frame from_frame", "frame from_top", "top from_frame", "top from_top"]


@pytest.mark.usefixtures("page_program")
def test_a_page_s_own_members_do_not_reach_a_frame_of_another_origin(page_url: str) -> None:
    # A getter, a setter or a method of the page's window, called on the window of a frame of another origin, throws, as
    # in Chrome 157 but for the members that another origin may reach, such as `location`, which gives the frame's
    # Location, whose own members other than `href`'s setter and replace() refuse the page in turn.
    script = """
      (async () => {
        const threw = (f) => { try { f(); return false; } catch (e) { return true; } };
        const element = document.createElement('iframe');
        element.src = `http://localhost:${location.port}/child?other`;
        document.body.appendChild(element);
        await new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const w = element.contentWindow;
        const get = (name) => Object.getOwnPropertyDescriptor(window, name).get.call(w);
        const set = (name, value) => Object.getOwnPropertyDescriptor(window, name).set.call(w, value);
        const refused = {
          document: () => get('document'), reflect: () => Reflect.get(window, 'document', w), href: () => get('location').href,
          localStorage: () => get('localStorage'), name: () => get('name'), origin: () => get('origin'), navigator: () => get('navigator'),
          frameElement: () => get('frameElement'), onload: () => get('onload'), setName: () => set('name', 'x'),
          setOnload: () => set('onload', () => 1), setSelf: () => set('self', 1), setOpener: () => set('opener', 1),
          fetch: () => fetch.call(w, '/'), setTimeout: () => setTimeout.call(w, () => 1), btoa: () => btoa.call(w, 'a'),
          structuredClone: () => structuredClone.call(w, 1), stop: () => stop.call(w), open: () => open.call(w, 'about:blank', '_self'),
          addEventListener: () => addEventListener.call(w, 'x', () => 1), dispatchEvent: () => dispatchEvent.call(w, new Event('x')),
          getComputedStyle: () => getComputedStyle.call(w, document.body), property: () => w.document,
        };
        const reached = {
          window: () => get('window') === w, self: () => get('self') === w, frames: () => get('frames') === w,
          location: () => get('location') === w.location,
          parent: () => get('parent') === window, top: () => get('top') === window, opener: () => get('opener') === null,
          length: () => get('length') === 0, closed: () => get('closed') === false,
          postMessage: () => postMessage.call(w, 1, '*') === undefined, blur: () => blur.call(w) === undefined,
        };
        const notRefused = Object.keys(refused).filter((name) => !threw(refused[name]));
        const notReached = Object.keys(reached).filter((name) => threw(reached[name]) || !reached[name]());
        return [element.contentDocument, notRefused, notReached];
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [None, [], []]


@pytest.mark.usefixtures("page_program")
def test_a_window_that_its_frame_left_reaches_only_a_window_of_its_origin(page_url: str) -> None:
    # A function of a window that its frame navigated away from takes the frame's current window for its bare members,
    # which it may use in a window of its own origin, and not in another's, and has no named elements, as in Chrome 157.
    script = """
      (async () => {
        const tried = (f) => { try { return f(); } catch (e) { return e.name === 'ReferenceError' ? e.message : 'refused'; } };
        const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const results = {};
        for (const origin of ['', `http://localhost:${location.port}`]) {
          const element = document.createElement('iframe');
          element.name = 'n';
          element.src = '/child?old';
          document.body.appendChild(element);
          await loaded(element);
          const w = element.contentWindow;
          w.eval("var mine = 'old'");
          const f = w.eval(`[
            () => c.localName, () => mine, () => window.document.URL, () => document.URL.includes('old') || document.URL,
            () => name, () => origin, () => typeof setTimeout(() => 1), () => typeof localStorage, () => location.pathname,
            () => 'document' in self, () => self === window, () => parent === top, () => length, () => closed,
            () => { const f = btoa; return [f('a'), btoa.call(undefined, 'a'), Reflect.apply(btoa, self, ['a'])]; },
            () => { const add = addEventListener; return [add('x', () => 1), addEventListener.call(null, 'x', () => 1)]; },
            () => Object.getOwnPropertyDescriptor(window, 'document').get.call(self).URL,
          ]`);
          const before = f[0]();
          element.src = origin + '/child?new';
          await loaded(element);
          results[origin ? 'other' : 'same'] = [before, ...f.map(tried)];
          element.remove();
        }
        return results;
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        results = page.evaluate(script)
    # What Chrome's `document` gives, the document that the window had, is a Known Gap: the frame's current document, if
    # the window may access it, and otherwise it is refused.
    new = f"{page_url}child?new"
    assert results["same"] == [
        *("p", "c is not defined", "old", new, new),
        *("n", page_url.rstrip("/"), "number", "object", "/child", True, True, True, 0, False),
        *(["YQ==", "YQ==", "YQ=="], [None, None], new),
    ]
    assert results["other"] == [
        *("p", "c is not defined", "old", "refused", "refused"),
        *("refused", "refused", "refused", "refused", "refused", "refused", True, True, 0, False),
        *("refused", "refused", "refused"),
    ]


@pytest.mark.usefixtures("page_program", "exposed_gc")
@pytest.mark.parametrize("host", ["127.0.0.1", "localhost"])
@pytest.mark.parametrize(
    ("where", "callback"),
    [("frame", "Atomics.waitAsync"), ("frame", "FinalizationRegistry"), ("page", "FinalizationRegistry")],
)
def test_a_callback_of_a_page_that_went_reaches_only_a_document_of_its_origin(
    page_url: str, where: str, callback: str, host: str
) -> None:
    # A callback that runs after its page went, in a frame's window or the page's own, still holds the top-level window,
    # which is then the next document's. The getter of `document` that it kept, called on that window, and the window's
    # property throw for a document of another origin, where Chrome 157 leaves the next document alone. One of its own
    # origin shows that the callback runs, which Chrome's does not reach either: a Known Gap.
    # The page arms it as it goes, at the commit: a wait that ends a millisecond later, or a collection that finds what
    # the registry holds gone. So the callback's task comes right after the commit, maybe before the next document's
    # markup, and no collection takes the old window, which nothing else holds then, before it.
    script = f"""
      const element = document.createElement('iframe');
      document.body.appendChild(element);
      const w = '{where}' === 'frame' ? element.contentWindow : window;
      w.eval(`
        var held = top, get = Object.getOwnPropertyDescriptor(window, 'document').get;
        var read = () => {{
          for (const f of [() => get.call(held), () => held.document]) {{
            try {{ f().reached = (f().reached || 0) + 1; }} catch (e) {{}}
          }}
        }};
        var wait = () => {{
          const cell = new Int32Array(new WebAssembly.Memory({{initial: 1, maximum: 1, shared: true}}).buffer);
          Atomics.waitAsync(cell, 0, 0, 1).value.then(read);
        }};
        var registry = new FinalizationRegistry(read);
      `);
      let registered = {{}};
      if ('{callback}' === 'FinalizationRegistry') w.registry.register(registered, 0);
      addEventListener('pagehide', () => {{
        registered = null;
        if ('{callback}' === 'Atomics.waitAsync') w.wait();
        else gc();
      }});
      setTimeout(() => {{ location.href = `http://{host}:${{location.port}}/child?next`; }});
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        page.evaluate(script)
        page.wait_for_navigation(timeout=_TIMEOUT_SECONDS)
        limit = "20000" if host == "127.0.0.1" else "2000"
        url, reached = page.evaluate(_REACHED.replace("LIMIT", limit), timeout=_TIMEOUT_SECONDS)

    assert url == page_url.replace("127.0.0.1", host) + "child?next"
    assert reached == (2 if host == "127.0.0.1" else 0)


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_document_keeps_its_origin_when_an_about_blank_frame_opens_it(page_url: str) -> None:
    # An about:blank frame's timer that opens another frame's document gives it its own URL, and the document keeps its
    # origin, so a function of its window still reaches the window of its origin that the frame then goes to, as in
    # Chrome 157.
    script = """
      (async () => {
        const tried = (f) => { try { return f(); } catch (e) { return e.name + ': ' + e.message; } };
        const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const element = document.createElement('iframe');
        element.src = '/child?old';
        document.body.appendChild(element);
        await loaded(element);
        const blank = document.createElement('iframe');
        document.body.appendChild(blank);
        const w = element.contentWindow;
        const f = w.eval("[() => btoa('a'), () => origin, () => window.document.URL]");
        await new Promise((resolve) => {
          blank.contentWindow.opened = resolve;
          blank.contentWindow.setTimeout(blank.contentWindow.eval(`() => {
            const target = parent.frames[0].document;
            target.open();
            target.write('<p>opened');
            target.close();
            opened();
          }`));
        });
        const opened = [w.document.URL, w.document.body.textContent, w.origin, w.location.href, ...f.map(tried)];
        element.src = '/child?new';
        await loaded(element);
        return [opened, f.map(tried)];
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        opened, left = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    origin = page_url.rstrip("/")
    assert opened == ["about:blank", "opened", origin, "about:blank", "YQ==", origin, "about:blank"]
    assert left == ["YQ==", origin, f"{page_url}child?new"]


@pytest.mark.usefixtures("page_program")
def test_a_page_s_own_members_take_calls_of_its_origin(page_url: str) -> None:
    # What Chrome 157 gives for the same script: calls with no receiver, in sloppy and in strict code, with another
    # object, on the window of a frame of the page's origin, and through such a frame's own functions.
    script = """
      (async () => {
        const tried = (f) => { try { return f(); } catch (e) { return e.name + ': ' + e.message; } };
        const body = `
          const get = (name) => Object.getOwnPropertyDescriptor(window, name).get;
          const set = (name) => Object.getOwnPropertyDescriptor(window, name).set;
          const results = {};
          const record = (name, f) => { try { results[name] = f(); } catch (e) { results[name] = e.name + ': ' + e.message; } };
          record('bare', () => { const f = setTimeout, b = btoa; return [typeof f(() => 1), b('a')]; });
          record('undefined', () => [typeof setTimeout.call(undefined, () => 1), btoa.call(undefined, 'a')]);
          record('null', () => [typeof setTimeout.call(null, () => 1), btoa.apply(null, ['a'])]);
          record('window', () => [typeof setTimeout.call(window, () => 1), btoa.call(self, 'a'), typeof Reflect.apply(setTimeout, window, [() => 1])]);
          record('get', () => [undefined, null, window].map((w) => get('document').call(w) === document));
          record('reflect get', () => Reflect.get(window, 'document', window) === document);
          record('set', () => { set('name').call(undefined, 'n1'); const first = name; set('name').call(window, 'n2'); return [first, name]; });
          record('handler', () => { set('onload').call(null, f0); return onload === f0; });
          record('listener', () => {
            let count = 0;
            const listener = () => count++;
            addEventListener.call(null, 'x', listener);
            const add = addEventListener, dispatch = dispatchEvent, remove = removeEventListener;
            add('x', listener, true);
            dispatch(new Event('x'));
            dispatchEvent.call(undefined, new Event('x'));
            remove('x', listener);
            removeEventListener.call(null, 'x', listener, true);
            dispatch(new Event('x'));
            return count;
          });
          record('object', () => setTimeout.call({}, () => 1));
          record('node', () => btoa.call(document, 'a'));
          record('object get', () => get('document').call({}));
          record('object set', () => set('name').call({}, 'x'));
          record('inherits', () => Object.create(window).document);
          record('proxy', () => new Proxy(window, {}).document);
          record('getComputedStyle', () => getComputedStyle.call(undefined, document.body) instanceof CSSStyleDeclaration);
          record('replaceable', () => { const before = get('self').call(undefined) === window; return [before, get('parent').call(null) === parent, get('frames').call(window) === window]; });
          record('fetched', () => Promise.all([fetch.call(undefined, '/child'), fetch.call(null, '/child'), Reflect.apply(fetch, window, ['/child'])])
              .then((all) => all.map((r) => r.status), (e) => e.message));
          return results;
        `;
        const f0 = () => 1;
        const settle = async (results) => { for (const name in results) results[name] = await results[name]; return results; };
        const record = {
          sloppy: await settle(Function('f0', body)(f0)),
          strict: await settle(Function('f0', "'use strict';" + body)(f0)),
        };
        onload = null;
        const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const element = document.createElement('iframe');
        element.src = '/child?same';
        document.body.appendChild(element);
        await loaded(element);
        const w = element.contentWindow;
        const get = (from, name) => Object.getOwnPropertyDescriptor(from, name).get;
        let heard = 0;
        record.frame = await settle({
          call: tried(() => [typeof setTimeout.call(w, () => 1), btoa.call(w, 'a'), typeof Reflect.apply(setTimeout, w, [() => 1])]),
          get: tried(() => [get(window, 'document').call(w) === w.document, Reflect.get(window, 'document', w) === w.document, get(window, 'self').call(w) === w]),
          set: tried(() => { Object.getOwnPropertyDescriptor(window, 'name').set.call(w, 'inner'); return [w.name, name]; }),
          listener: tried(() => { addEventListener.call(w, 'x', () => heard++); dispatchEvent.call(w, new w.Event('x')); w.dispatchEvent(new Event('x')); return heard; }),
          theirs: tried(() => [typeof w.setTimeout(() => 1), typeof w.setTimeout.call(window, () => 1), get(w, 'document').call(window) === document]),
          theirsBare: tried(() => { const f = w.setTimeout, b = w.btoa; return [typeof f(() => 1), b('a'), get(w, 'document').call(undefined) === w.document]; }),
          theirFunction: tried(() => [w.Function('return document')() === w.document, w.eval('parent.document === top.document'), typeof w.eval('parent.setTimeout(() => 1)')]),
          theirCall: tried(() => [w.eval('btoa').call(window, 'a'), w.eval("addEventListener.call(parent, 'y', () => 1)"), w.eval('Reflect.apply(btoa, parent, ["a"])')]),
          fetched: tried(() => Promise.all([fetch.call(w, '/child'), w.fetch.call(undefined, '/child'), w.fetch.call(window, '/child')]).then((all) => all.map((r) => r.status), (e) => e.message)),
          postMessage: tried(() => [postMessage.call(w, 1, '*'), w.postMessage(1, '*'), Reflect.apply(postMessage, w, [1, '*'])]),
        });
        return record;
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    own = {
        "bare": ["number", "YQ=="],
        "undefined": ["number", "YQ=="],
        "null": ["number", "YQ=="],
        "window": ["number", "YQ==", "number"],
        "get": [True, True, True],
        "reflect get": True,
        "set": ["n1", "n2"],
        "handler": True,
        "listener": 4,
        "object": "TypeError: Illegal invocation",
        "node": "TypeError: Illegal invocation",
        "object get": "TypeError: Illegal invocation",
        "object set": "TypeError: Illegal invocation",
        "inherits": "TypeError: Illegal invocation",
        "proxy": "TypeError: Illegal invocation",
        "getComputedStyle": True,
        "replaceable": [True, True, True],
        "fetched": [200, 200, 200],
    }
    assert record["sloppy"] == own
    assert record["strict"] == own
    assert record["frame"] == {
        "call": ["number", "YQ==", "number"],
        "get": [True, True, True],
        "set": ["inner", "n2"],
        "listener": 2,
        "theirs": ["number", "number", True],
        "theirsBare": ["number", "YQ==", True],
        "theirFunction": [True, True, "number"],
        "theirCall": ["YQ==", None, "YQ=="],
        "fetched": [200, 200, 200],
        "postMessage": [None, None, None],
    }


@pytest.mark.usefixtures("page_program")
def test_a_worker_s_own_members_take_its_own_calls(page_url: str) -> None:
    # What Chrome 157 gives for the same script.
    script = """
      (async () => {
        const body = `
          const record = (name, f) => { try { results[name] = f(); } catch (e) { results[name] = e.name + ': ' + e.message; } };
          const results = {};
          const get = Object.getOwnPropertyDescriptor(WorkerGlobalScope.prototype, 'location').get;
          record('bare', () => { const f = setTimeout, b = btoa; return [typeof f(() => 1), b('a')]; });
          record('undefined', () => [typeof setTimeout.call(undefined, () => 1), btoa.call(null, 'a')]);
          record('self', () => [typeof Reflect.apply(setTimeout, self, [() => 1]), btoa.call(self, 'a')]);
          record('get', () => [get.call(undefined) === location, get.call(null) === location, get.call(self) === location]);
          record('listener', () => {
            let count = 0;
            const listener = () => count++;
            addEventListener.call(null, 'x', listener);
            dispatchEvent.call(undefined, new Event('x'));
            const remove = removeEventListener;
            remove('x', listener);
            dispatchEvent(new Event('x'));
            return count;
          });
          record('object', () => setTimeout.call({}, () => 1));
          record('object get', () => get.call({}));
          return results;
        `;
        const source = `postMessage.call(null, [Function(${JSON.stringify(body)})(), Function(${JSON.stringify("'use strict';" + body)})()])`;
        const worker = new Worker(URL.createObjectURL(new Blob([source])));
        return new Promise((resolve) => { worker.onmessage = (e) => resolve(e.data); worker.onerror = (e) => resolve(e.message); });
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        sloppy, strict = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    own = {
        "bare": ["number", "YQ=="],
        "undefined": ["number", "YQ=="],
        "self": ["number", "YQ=="],
        "get": [True, True, True],
        "listener": 1,
        "object": "TypeError: Illegal invocation",
        "object get": "TypeError: Illegal invocation",
    }
    assert sloppy == own
    assert strict == own


@pytest.mark.usefixtures("page_program")
def test_a_script_that_a_parent_inserts_runs_as_its_frame_s(page_url: str) -> None:
    # A script that the parent's code inserts into a frame's document runs in the frame's window, whichever window's
    # function inserts it, and enters it, so that what it gives its location resolves against the frame's document, as in
    # Chrome 157. The parent's own code resolves against the parent's.
    script = """
      (async () => {
        const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const frame = async (src) => {
          const element = document.createElement('iframe');
          if (src) element.src = src;
          document.body.appendChild(element);
          if (src) await loaded(element);
          return element;
        };
        const inline = (element, source) => {
          const child = element.contentDocument.createElement('script');
          child.textContent = source;
          return child;
        };
        const runs = [];
        for (const src of ['/dir/child', '']) {
          const element = await frame(src);
          const body = element.contentDocument.body;
          const mark = (name) => inline(element, `(window.ran ||= []).push('${name}')`);
          body.appendChild(mark('its append'));
          Node.prototype.appendChild.call(body, mark('our append'));
          Element.prototype.append.call(body, mark('our append()'));
          Node.prototype.insertBefore.call(body, mark('our insertBefore'), body.firstChild);
          const module = inline(element, `(window.ran ||= []).push('module'); dispatchEvent(new Event('moduleran'))`);
          module.type = 'module';
          const moduleRan = new Promise((resolve) => element.contentWindow.addEventListener('moduleran', resolve));
          Node.prototype.appendChild.call(body, module);
          await moduleRan;
          runs.push([element.contentWindow.ran, window.ran]);
          element.remove();
        }
        const locations = [];
        for (const source of ["location.href = '#a'", "location = '#b'", "location.assign('#c')"]) {
          const element = await frame('/dir/child');
          const changed = new Promise((resolve) => { element.contentWindow.onhashchange = resolve; });
          element.contentDocument.body.appendChild(inline(element, source));
          await changed;
          locations.push(element.contentWindow.location.pathname + element.contentWindow.location.hash);
          element.remove();
        }
        for (const navigate of [
          (element) => element.contentDocument.body.appendChild(inline(element, "location.href = 'next'")),
          (element) => { element.contentWindow.location.href = 'next'; },
        ]) {
          const element = await frame('/dir/child');
          navigate(element);
          await loaded(element);
          locations.push(element.contentWindow.location.pathname);
          element.remove();
        }
        return [runs, locations];
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        runs, locations = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    ran = ["its append", "our append", "our append()", "our insertBefore", "module"]
    assert runs == [[ran, None], [ran, None]]
    assert locations == ["/dir/child#a", "/dir/child#b", "/dir/child#c", "/dir/next", "/next"]


@pytest.mark.usefixtures("page_program")
def test_a_document_that_its_frame_left_runs_no_script_and_shares_no_realm(page_url: str) -> None:
    # A script that the parent inserts into a document that its frame left, or that went with its frame, runs nowhere, as
    # in Chrome 157, and what the old window makes is of its own realm. A queuing strategy's size function is too, where
    # Chrome gives the next window's, which a Page may not for a window of another origin.
    script = """
      (async () => {
        const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const results = {};
        for (const way of ['about:blank', 'network', 'srcdoc', 'removed']) {
          const element = document.createElement('iframe');
          element.src = '/child?old';
          document.body.appendChild(element);
          await loaded(element);
          const oldDocument = element.contentDocument, oldFunction = element.contentWindow.Function;
          const Strategy = element.contentWindow.CountQueuingStrategy;
          if (way === 'removed') {
            element.remove();
          } else {
            const load = loaded(element);
            if (way === 'srcdoc') element.srcdoc = '<p>new';
            else element.src = way === 'network' ? '/child?new' : 'about:blank';
            await load;
            new element.contentWindow.CountQueuingStrategy({highWaterMark: 1}).size;
          }
          window.ran = [];
          for (const type of ['', 'module']) {
            for (const append of [Node.prototype.appendChild, oldDocument.body.appendChild]) {
              const child = oldDocument.createElement('script');
              child.type = type;
              child.textContent = "(window.ran ||= []).push(document.URL); try { top.ran.push('ran'); } catch (e) {}";
              append.call(oldDocument.body, child);
            }
          }
          const image = oldDocument.createElement('img');
          image.setAttribute('onerror', "top.ran.push('handler')");
          oldDocument.body.appendChild(image);
          image.dispatchEvent(new Event('error'));
          const form = oldDocument.createElement('form');
          form.name = 'named';
          oldDocument.body.appendChild(form);
          await new Promise((resolve) => setTimeout(resolve, 300));
          const current = element.contentWindow;
          results[way] = [
            window.ran, current ? current.ran === undefined && !('named' in current.document) : true,
            new Strategy({highWaterMark: 1}).size instanceof oldFunction,
            Object.getPrototypeOf(oldDocument) instanceof oldFunction('return Object')(),
          ];
          element.remove();
        }
        return results;
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        results = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    expected: list[Any] = [[], True, True, True]
    assert results == {"about:blank": expected, "network": expected, "srcdoc": expected, "removed": expected}


@pytest.mark.usefixtures("page_program")
def test_an_xml_document_in_a_frame_has_no_viewer(page_url: str) -> None:
    # Chrome 157 shows its XML tree viewer for the document of the top-level frame alone.
    script = """
      (async () => {
        const element = document.createElement('iframe');
        element.src = '/xml';
        document.body.appendChild(element);
        await new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const inner = element.contentDocument;
        return [inner.doctype.name, inner.documentElement.outerHTML, [...inner.childNodes].map((node) => node.nodeName)];
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == ["root", "<root>x</root>", ["root", "root"]]
    with mitto.Session() as session, session._open_page(page_url + "xml", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate("[document.doctype, document.documentElement.localName]") == [None, "html"]


@pytest.mark.usefixtures("page_program")
def test_a_listener_of_a_window_that_its_frame_left_runs_nothing(page_url: str) -> None:
    # A listener runs while its window's document is the frame's, as its document unloads too, and not once the frame
    # shows another document or has gone, whatever its target, as in Chrome 157.
    script = """
      (async () => {
        const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const results = {};
        for (const way of ['about:blank', 'network', 'removed']) {
          const element = document.createElement('iframe');
          element.src = '/child?old';
          document.body.appendChild(element);
          await loaded(element);
          const heard = [];
          window.heard = heard;
          const target = new EventTarget();
          window.target = target;
          const name = `x${way}`;
          element.contentWindow.eval(`
            const heard = top.heard;
            const tell = (what) => heard.push(what);
            top.target.addEventListener('${name}', () => tell('target'));
            top.document.addEventListener('${name}', {handleEvent() { tell('object'); }});
            top.addEventListener('${name}', function() { tell('window'); });
            top.document.body.onclick = () => tell('handler');
            addEventListener('pagehide', () => tell('pagehide'));
            onunload = () => tell('unload');
          `);
          const fire = () => {
            target.dispatchEvent(new Event(name));
            document.dispatchEvent(new Event(name));
            dispatchEvent(new Event(name));
            document.body.click();
          };
          fire();
          heard.push('|');
          if (way === 'removed') {
            element.remove();
          } else {
            const load = loaded(element);
            element.src = way === 'network' ? '/child?new' : 'about:blank';
            await load;
          }
          heard.push('|');
          fire();
          document.body.onclick = null;
          results[way] = heard.filter((what) => what !== 'unload').join(' ');
          element.remove();
        }
        return results;
      })()
    """
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        results = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    expected = "target object window handler | pagehide |"
    assert results == {"about:blank": expected, "network": expected, "removed": expected}


@pytest.mark.usefixtures("page_program")
def test_a_page_of_an_opaque_origin_is_of_its_own_origin() -> None:
    # The top-level about:blank, whose origin is opaque, opens and writes its own document, and reaches the document of
    # a frame that took its origin.
    script = """
      const element = document.createElement('iframe');
      document.body.appendChild(element);
      const reached = element.contentDocument !== null;
      document.open();
      document.write('<p>x');
      document.close();
      [reached, document.body.innerHTML]
    """
    with mitto.Session() as session, session._open_page("about:blank", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [True, "<p>x</p>"]


@pytest.mark.usefixtures("page_program")
def test_a_frame_of_its_parent_s_opaque_origin_is_reached_through_its_window() -> None:
    # A frame that took the top-level about:blank's opaque origin is of that origin through its window too: its parent
    # reaches its document and globals, and it its parent's, and so do its own frame and a sibling, as in Chrome 157.
    script = """
      const tried = (f) => { try { return f(); } catch (e) { return e.name + ': ' + e.message; } };
      const element = document.createElement('iframe');
      document.body.appendChild(element);
      const w = element.contentWindow;
      const sibling = document.createElement('iframe');
      document.body.appendChild(sibling);
      [
        tried(() => w.origin),
        tried(() => w.document === element.contentDocument),
        tried(() => { w.fromTop = 5; return w.eval('fromTop + 1'); }),
        tried(() => w.eval('[typeof parent.document, parent.document === top.document]')),
        tried(() => w.eval(`
          const inner = document.createElement('iframe');
          document.body.appendChild(inner);
          inner.contentWindow.k = 1;
          [inner.contentWindow.document === inner.contentDocument, inner.contentWindow.eval('[top.document.body.localName, k]')]
        `)),
        tried(() => sibling.contentWindow.eval('parent.frames[0].document === parent.document.querySelector("iframe").contentDocument')),
      ]
    """
    with mitto.Session() as session, session._open_page("about:blank", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == ["null", True, 6, ["object", True], [True, ["body", 1]], True]


@pytest.mark.usefixtures("page_program")
def test_a_frame_s_later_documents_of_its_parent_s_opaque_origin_are_reached_through_its_window() -> None:
    # Under the top-level about:blank, a frame's second srcdoc and the about:blank after it each come in a new window of
    # the parent's opaque origin, which the parent reaches, and which reaches the parent, as in Chrome 157.
    script = """
      (async () => {
        const tried = (f) => { try { return f(); } catch (e) { return e.name + ': ' + e.message; } };
        const loaded = (element) => new Promise((resolve) => element.addEventListener('load', resolve, {once: true}));
        const element = document.createElement('iframe');
        element.srcdoc = '<p>a';
        document.body.appendChild(element);
        await loaded(element);
        const first = tried(() => [element.contentWindow.document.body.textContent, element.contentWindow.origin]);
        element.srcdoc = '<p>b';
        await loaded(element);
        const second = tried(() => [
          element.contentWindow.document.body.textContent, element.contentWindow.eval('parent.document.body.localName'),
        ]);
        element.removeAttribute('srcdoc');
        await loaded(element);
        const blank = tried(() => [element.contentWindow.document.URL, element.contentWindow.eval('parent.document === top.document')]);
        return [first, second, blank];
      })()
    """
    with mitto.Session() as session, session._open_page("about:blank", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script) == [["a", "null"], ["b", "body"], ["about:blank", True]]
