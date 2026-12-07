"""Tests of the images of object and embed elements whose type is an image's, on a local server.

Each case is a top-level page of one origin (A) with objects and embeds of the type image/png, and images beside them,
of A or of another site (B). The page logs their load and error events, the document's violations of its policy, and,
once its load event has fired, what each element shows. The server keeps the lines of each request. The expected values in
tests/data/object_image_cases.json are what headless Chrome for Testing 157.0.8103.79 gave for the same pages, the same
twice, normalized as _normal_record() does: the events before the window's load event come in any order between
elements, and an image's own events, which may fire before the page listens, are left out. So are Chrome's "Failed to
load resource" lines, which DevTools alone hears, and its CORS error, which a Page logs for no image, an img's neither.
"""

from __future__ import annotations

import base64
import contextlib
import http.server
import json
import threading
import time
import urllib.parse
from collections.abc import Generator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_AS_CHROME: dict[str, Any] = json.loads(
    (Path(__file__).parent / "data" / "object_image_cases.json").read_text(encoding="utf-8")
)["record"]
_PNG = base64.b64decode(
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg=="
)
_SVG = b'<svg xmlns="http://www.w3.org/2000/svg" width="5" height="5"></svg>'
_HINTS = (
    "sec-ch-ua-full-version-list, sec-ch-ua-arch, sec-ch-ua-bitness, sec-ch-ua-model, sec-ch-ua-platform-version,"
    " sec-ch-ua-wow64, sec-ch-ua-form-factors, device-memory, sec-ch-device-memory, dpr, sec-ch-dpr, viewport-width,"
    " sec-ch-viewport-width, sec-ch-viewport-height, rtt, downlink, ect, sec-ch-prefers-color-scheme,"
    " sec-ch-prefers-reduced-motion, sec-ch-prefers-reduced-transparency"
)
# The page's script, after its elements: it logs their events, which it hears at the document, so that it reads nothing
# of the elements while the page parses, as a read of a plugin element's property lays the document out and runs the
# plugin updates at once, the document's violations, and what each element shows 1.5 seconds after the window's load
# event.
_SCRIPT = """<script>
window.said = [];
const log = (s) => said.push(s);
for (const t of ['load', 'error']) {
  document.addEventListener(t, (e) => {
    const n = e.target.getAttribute && e.target.getAttribute('data-n');
    if (n) log(n + ' ' + t);
  }, true);
}
document.addEventListener('securitypolicyviolation', (e) =>
  log('spv ' + e.violatedDirective + ' ' + e.blockedURI.replace(location.origin, 'A') + ' ' + e.disposition));
addEventListener('load', () => {
  log('window load');
  setTimeout(() => {
    for (const e of document.querySelectorAll('[data-n]')) {
      let shown = 'no document';
      try {
        const d = e.contentDocument || (e.getSVGDocument && e.getSVGDocument());
        if (d) shown = d.contentType + ' ' + d.URL.replace(location.origin, 'A');
      } catch (x) { shown = 'threw ' + x.name; }
      log(e.dataset.n + ' end ' + shown + ' frames=' + window.length);
    }
    window.finished = true;
  }, 1500);
});
</script>"""


def _fallback(name: str) -> str:
    """Fallback content that asks for something only once it shows: an object of a frame's type."""
    return f'<object type="text/html" data="/fallback?{name}"></object>fallback'


def _object(name: str, url: str, extra: str = "") -> str:
    return f'<object data-n="{name}" type="image/png" data="{url}" {extra}>{_fallback(name)}</object>'


def _embed(name: str, url: str, extra: str = "") -> str:
    return f'<embed data-n="{name}" type="image/png" src="{url}" {extra}>'


def _image(name: str, url: str) -> str:
    return f'<img data-n="{name}" src="{url}">'


def _response(query: str) -> str:
    return f"/resp?{query}"


_B = "http://{B}"
# Each case's policy, which its response gives, and its markup.
_CASES: dict[str, tuple[str, str]] = {
    "lines": (
        "",
        _image("img", "/png?img")
        + _object("object", "/png?object")
        + _embed("embed", "/png?embed")
        + f'<object data-n="object-ext" data="/x/object-ext.png">{_fallback("object-ext")}</object>'
        + '<embed data-n="embed-ext" src="/x/embed-ext.png">',
    ),
    "lines-cross-site": (
        "",
        _image("img", f"{_B}/png?img") + _object("object", f"{_B}/png?object") + _embed("embed", f"{_B}/png?embed"),
    ),
    "lines-hints": (
        "hints",
        _image("img", "/png?img") + _object("object", "/png?object") + _embed("embed", "/png?embed"),
    ),
    "lines-attrs": (
        "",
        _object("object-referrer", "/png?object-referrer", 'referrerpolicy="no-referrer"')
        + _object("object-high", "/png?object-high", 'fetchpriority="high"')
        + _embed("embed-low", "/png?embed-low", 'fetchpriority="low"')
        + _object("object-anonymous", f"{_B}/png?object-anonymous&acao=1", 'crossorigin="anonymous"')
        + _embed("embed-credentials", f"{_B}/png?embed-credentials&acao=1", 'crossorigin="use-credentials"')
        + _object("object-anonymous-nocors", f"{_B}/png?object-anonymous-nocors", 'crossorigin="anonymous"'),
    ),
    "orb": (
        "",
        _image("img-html", f"{_B}/resp?status=200&type=text/html&nosniff=1&n=img-html")
        + _object("object-html", f"{_B}/resp?status=200&type=text/html&nosniff=1&n=object-html")
        + _embed("embed-html", f"{_B}/resp?status=200&type=text/html&nosniff=1&n=embed-html")
        + _image("img-json", f"{_B}/resp?status=200&type=application/json&n=img-json")
        + _object("object-json", f"{_B}/resp?status=200&type=application/json&n=object-json")
        + _embed("embed-json", f"{_B}/resp?status=200&type=application/json&n=embed-json"),
    ),
    "corp": (
        "",
        _image("img-corp", f"{_B}/png?img-corp&corp=same-origin")
        + _object("object-corp", f"{_B}/png?object-corp&corp=same-origin")
        + _embed("embed-corp", f"{_B}/png?embed-corp&corp=same-origin"),
    ),
    "object-responses": (
        "",
        _object("404-png", _response("status=404&type=image/png&body=png&n=404-png"))
        + _object("404-html", _response("status=404&type=text/html&n=404-html"))
        + _object("200-html", _response("status=200&type=text/html&n=200-html"))
        + _object("200-text", _response("status=200&type=text/plain&n=200-text"))
        + _object("200-octet", _response("status=200&type=application/octet-stream&n=200-octet"))
        + _object("200-svg", _response("status=200&type=image/svg%2Bxml&body=svg&n=200-svg")),
    ),
    "embed-responses": (
        "",
        _embed("404-png", _response("status=404&type=image/png&body=png&n=404-png"))
        + _embed("404-html", _response("status=404&type=text/html&n=404-html"))
        + _embed("200-html", _response("status=200&type=text/html&n=200-html"))
        + _embed("200-text", _response("status=200&type=text/plain&n=200-text"))
        + _embed("200-octet", _response("status=200&type=application/octet-stream&n=200-octet")),
    ),
    "csp-blocked": (
        "csp-none",
        _object("object", "/png?object")
        + _embed("embed", "/png?embed")
        + f'<object data-n="object-ext" data="/x/object-ext.png">{_fallback("object-ext")}</object>',
    ),
    "csp-redirect": (
        "csp-self",
        _object("object", f"/redirect?to={_B}/png%3Fobject-target")
        + _embed("embed", f"/redirect?to={_B}/png%3Fembed-target"),
    ),
    "csp-img-none": ("csp-img-none", _object("object", "/png?object") + _embed("embed", "/png?embed")),
    "load-delay": ("", _object("object", "/png?object&delay=800") + _embed("embed", "/png?embed&delay=800")),
    "object-malformed": ("", _object("object", "//[") + _embed("embed", "//[")),
    "reuse": ("", _image("img", "/png?shared") + _object("object", "/png?shared") + _embed("embed", "/png?shared")),
}
# The request headers that the record keeps of each request.
_KEPT = ("sec-fetch-dest", "sec-fetch-mode", "sec-fetch-site", "accept")


def _normal_record(
    said: list[str], asked: list[tuple[str, str, dict[str, str]]], console: list[str]
) -> dict[str, list[Any]]:
    """What a case gave, in the form that tests/data/object_image_cases.json keeps.

    Args:
        said: What the page logged.
        asked: The origin, A or B, the path and the header lines, by lowercase name, of each request.
        console: The text of each console message.
    """
    end = said.index("window load") if "window load" in said else len(said)
    return {
        "said": sorted(line for line in said[:end] if not line.startswith("img")) + said[end:],
        "asked": sorted(
            [origin, path, *(headers.get(name, "") for name in _KEPT), "origin" in headers, headers.get("referer", "")]
            for origin, path, headers in asked
            if path != "/favicon.ico"
        ),
        "console": sorted(text for text in console if not text.startswith(("Failed to load resource", "Access to "))),
    }


class _Server(QuietServer):
    """Serves the cases at A, 127.0.0.1, and B, localhost, and keeps the lines of each request."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.a = f"127.0.0.1:{self.server_port}"
        self.b = f"localhost:{self.server_port}"
        self.asked: list[tuple[str, str, list[tuple[str, str]]]] = []
        self.lock = threading.Lock()

    def fill(self, text: str) -> str:
        return text.replace("{A}", self.a).replace("{B}", self.b)

    def clean(self, text: str) -> str:
        return text.replace(self.a, "{A}").replace(self.b, "{B}")


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        server = self.server
        origin = "A" if self.headers.get("Host") == server.a else "B"
        with server.lock:
            server.asked.append(
                (
                    origin,
                    server.clean(self.path),
                    [(name.lower(), server.clean(value)) for name, value in self.headers.items()],
                )
            )
        url = urllib.parse.urlsplit(self.path)
        q = {key: values[0] for key, values in urllib.parse.parse_qs(url.query).items()}
        status, body = 200, b""
        lines: list[tuple[str, str]] = []
        if url.path == "/case":
            policy, markup = _CASES[url.query]
            head = ""
            lines.append(("Content-Type", "text/html"))
            if policy == "hints":
                lines.append(("Accept-CH", _HINTS))
            elif policy == "csp-none":
                head = '<meta http-equiv="Content-Security-Policy" content="object-src \'none\'">'
            elif policy == "csp-self":
                lines.append(("Content-Security-Policy", "object-src 'self'"))
            elif policy == "csp-img-none":
                lines.append(("Content-Security-Policy", "object-src 'self'; img-src 'none'"))
            body = f"<!DOCTYPE html><head>{head}</head><body>{server.fill(markup)}{_SCRIPT}</body>".encode()
        elif url.path == "/png" or url.path.startswith("/x/"):
            if "delay" in q:
                time.sleep(int(q["delay"]) / 1000)
            lines.append(("Content-Type", "image/png"))
            if "corp" in q:
                lines.append(("Cross-Origin-Resource-Policy", q["corp"]))
            if "acao" in q:
                lines.append(("Access-Control-Allow-Origin", self.headers.get("Origin") or "*"))
                lines.append(("Access-Control-Allow-Credentials", "true"))
            body = _PNG
        elif url.path == "/resp":
            status = int(q["status"])
            lines.append(("Content-Type", q["type"]))
            if "nosniff" in q:
                lines.append(("X-Content-Type-Options", "nosniff"))
            body = {"png": _PNG, "svg": _SVG}.get(q.get("body", ""), b"<!DOCTYPE html><p id=c>not an image</p>")
        elif url.path == "/redirect":
            status = 302
            lines.append(("Location", server.fill(q["to"])))
        elif url.path == "/fallback":
            lines.append(("Content-Type", "text/html"))
            body = b"<p>fallback frame</p>"
        else:
            status = 404
        self.send_response(status)
        for name, value in lines:
            self.send_header(name, value)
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


@contextlib.contextmanager
def _case(name: str) -> Generator[tuple[list[str], _Server, list[str]]]:
    """Open the case `name`, and give what its page logged, the server and the console once the page has finished."""
    server = _Server()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with (
            mitto.Session() as session,
            session._open_page(f"http://{server.a}/case?{name}", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            deadline = time.monotonic() + _TIMEOUT_SECONDS
            while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
                assert time.monotonic() < deadline
                time.sleep(0.05)
            said = [server.clean(line) for line in page.evaluate("said", timeout=_TIMEOUT_SECONDS)]
            console = [server.clean(message.text) for message in page.console_messages]
            yield said, server, console
    finally:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_an_object_s_or_an_embed_s_image_loads_as_chrome_s_does(name: str) -> None:
    with _case(name) as (said, server, console):
        with server.lock:
            asked = [(origin, path, dict(headers)) for origin, path, headers in server.asked if path != f"/case?{name}"]
        assert _normal_record(said, asked, console) == _AS_CHROME[name]


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", ["lines", "lines-cross-site", "lines-hints"])
def test_an_object_s_or_an_embed_s_image_has_an_image_s_lines_but_for_accept_and_destination(name: str) -> None:
    # What Chrome for Testing 157 sent for each, client hints included, as the 155-157 Baselines have it too.
    with _case(name) as (_, server, _), server.lock:
        lines = {path.partition("?")[2]: headers for _, path, headers in server.asked if path.startswith("/png")}
    image = lines.pop("img")
    assert set(lines) == {"object", "embed"}
    for destination, headers in lines.items():
        assert headers == [
            (header, {"accept": "*/*", "sec-fetch-dest": destination}.get(header, value)) for header, value in image
        ], destination
