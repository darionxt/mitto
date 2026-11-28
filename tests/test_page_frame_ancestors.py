"""Tests of X-Frame-Options and a Content-Security-Policy's frame-ancestors, on a local server.

Each case is a page that frames a child whose response says one or the other, at the page's origin (A) or another (B), or under a
frame of B or a sandboxed one. The page logs its frames' load events and where they ended, and the children that ran say so. The
expected values in tests/data/frames_ancestors_cases.json are what headless Chrome for Testing 157.0.8103.79 gave for the same pages,
the same twice, with the console of every frame of the page.
"""

from __future__ import annotations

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
_AS_CHROME: dict[str, Any] = json.loads((Path(__file__).parent / "data" / "frames_ancestors_cases.json").read_text())[
    "record"
]
_HEAD = """<!doctype html><script>
const said = [];
const log = (text) => said.push(text);
onmessage = ({data}) => log(data);
const where = (frame) => {
  try {
    return frame.contentWindow.location.href.replace(/^http:\\/\\/[^/]*/, '');
  } catch (e) {
    return 'cross';
  }
};
addEventListener('load', () => {
  log('parent load');
  setTimeout(() => {
    for (const f of document.querySelectorAll('iframe')) log('at end ' + f.id + ' ' + where(f));
    window.finished = true;
  }, 1200);
});
</script>"""
_CHILD = "<!doctype html><script>postMessage.call(parent, 'child ran ' + location.search, '*');</script>"
_Q = urllib.parse.quote
# Each case's frame: its ID, A or B for its host, and the query of /child, whose keys say the response's lines.
_CASES: dict[str, tuple[str, str, str]] = {
    "xfo-deny": ("f", "A", "xfo=DENY"),
    "xfo-deny-lower": ("f", "A", "xfo=deny"),
    "xfo-same-same": ("f", "A", "xfo=SAMEORIGIN"),
    "xfo-same-cross": ("f", "B", "xfo=SAMEORIGIN"),
    "xfo-same-nested": ("f", "B", "mid=1&inner=" + _Q("xfo=SAMEORIGIN")),
    "xfo-conflict": ("f", "A", "xfo=DENY,SAMEORIGIN"),
    "xfo-conflict2": ("f", "A", "xfo=DENY&xfo2=SAMEORIGIN"),
    "xfo-same-twice": ("f", "A", "xfo=SAMEORIGIN&xfo2=sameorigin"),
    "xfo-invalid": ("f", "A", "xfo=" + _Q("ALLOW-FROM http://x")),
    "xfo-allowall": ("f", "A", "xfo=ALLOWALL"),
    "xfo-csp-wins": ("f", "A", "xfo=DENY&csp=" + _Q("frame-ancestors *")),
    "xfo-ro-csp": ("f", "A", "xfo=DENY&cspro=" + _Q("frame-ancestors 'none'")),
    "xfo-redirect": ("f", "A", "redirectxfo=DENY"),
    "xfo-204": ("f", "A", "xfo=DENY&status=204"),
    "csp-none": ("f", "A", "csp=" + _Q("frame-ancestors 'none'")),
    "csp-self-same": ("f", "A", "csp=" + _Q("frame-ancestors 'self'")),
    "csp-self-cross": ("f", "B", "csp=" + _Q("frame-ancestors 'self'")),
    "csp-host": ("f", "B", "csp=" + _Q("frame-ancestors http://127.0.0.1:*")),
    "csp-host-wrong": ("f", "B", "csp=" + _Q("frame-ancestors http://127.0.0.2:*")),
    "csp-scheme": ("f", "B", "csp=" + _Q("frame-ancestors http:")),
    "csp-star": ("f", "B", "csp=" + _Q("frame-ancestors *")),
    "csp-nested": ("f", "B", "mid=1&inner=" + _Q("csp=" + _Q("frame-ancestors 'self'"))),
    "csp-ro": ("f", "A", "cspro=" + _Q("frame-ancestors 'none'")),
    "csp-two": ("f", "B", "csp=" + _Q("frame-ancestors *") + "&csp2=" + _Q("frame-ancestors 'self'")),
    "csp-invalid": ("f", "B", "csp=" + _Q("frame-ancestors 'unsafe-inline' http://127.0.0.1:*")),
    "csp-other-directive": ("f", "A", "csp=" + _Q("script-src 'none'; frame-ancestors 'none'")),
    "csp-sandboxed-parent": ("f", "A", "sandbox=1&inner=" + _Q("csp=" + _Q("frame-ancestors 'self'"))),
    "csp-top-sandboxed": ("f", "A", "csp=" + _Q("frame-ancestors 'self'")),
    "xfo-top-sandboxed": ("f", "A", "xfo=SAMEORIGIN"),
    "csp-none-mixed": ("f", "A", "csp=" + _Q("frame-ancestors 'none' 'self'")),
    "xfo-empty-deny": ("f", "A", "xfo=&xfo2=DENY"),
    # A frame of B whose response sandboxes it, which goes to a data: URL whose document frames a frame of A that frames
    # the child: the data: URL's document takes the frame's sandbox, so both are opaque ancestors.
    "csp-sandboxed-to-data": (
        "f",
        "B",
        "todata=1&csp="
        + _Q("sandbox allow-scripts")
        + "&inner="
        + _Q("mid=1&inner=" + _Q("cspro=" + _Q("frame-ancestors 'self'"))),
    ),
    # A frame of B whose response sandboxes it, under which a frame of A frames the child: both are opaque ancestors.
    "csp-inherited-sandbox": (
        "f",
        "B",
        "mid=1&csp="
        + _Q("sandbox allow-scripts")
        + "&inner="
        + _Q("mid=1&inner=" + _Q("cspro=" + _Q("frame-ancestors 'self'"))),
    ),
}
# The lines of the page's own response, whose Content-Security-Policy sandboxes its origin in Chrome.
_PAGE_LINES = {
    "csp-top-sandboxed": [("Content-Security-Policy", "sandbox allow-scripts")],
    "xfo-top-sandboxed": [("Content-Security-Policy", "sandbox allow-scripts")],
}
# How many source expressions that frame-ancestors does not support the case "many" sends, more than may wait as console
# messages of a Page.
_MANY = 1005
_LINES = (
    ("xfo", "X-Frame-Options"),
    ("xfo2", "X-Frame-Options"),
    ("csp", "Content-Security-Policy"),
    ("csp2", "Content-Security-Policy"),
    ("cspro", "Content-Security-Policy-Report-Only"),
)


class _Server(QuietServer):
    """Serves the cases, and keeps the queries of /child that it was asked for."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.asked: list[str] = []
        self.a = f"127.0.0.1:{self.server_port}"
        self.b = f"localhost:{self.server_port}"

    def clean(self, text: str) -> str:
        return text.replace(self.a, "A").replace(self.b, "B")


def _mid(query: str, host: str) -> str:
    """A frame's document that frames the child that `query`'s inner says, and passes on what it hears."""
    inner = dict(urllib.parse.parse_qsl(query)).get("inner", "")
    return (
        "<!doctype html><script>onmessage = ({data}) => postMessage.call(parent, 'via mid ' + data, '*');</script>"
        f"<iframe src='http://{host}/child?{inner}' onload=\"postMessage.call(parent, 'inner load', '*')\"></iframe>"
    )


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        path, _, query = self.path.partition("?")
        q = urllib.parse.parse_qs(query, keep_blank_values=True)
        a = self.server.a
        if path == "/child":
            self.server.asked.append(self.server.clean(urllib.parse.unquote(query)))
        if path == "/child" and "redirectxfo" in q:
            self.send_response(302)
            self.send_header("X-Frame-Options", q["redirectxfo"][0])
            self.send_header("Location", "/child?after=redirect")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        status = int(q.get("status", ["200"])[0])
        lines: list[tuple[str, str]] = []
        if path == "/child":
            lines = [(name, q[key][0]) for key, name in _LINES if key in q]
            if "many" in q:
                lines.append(("Content-Security-Policy", "frame-ancestors *" + " 'unsafe-inline'" * _MANY))
            if "todata" in q:
                data_url = "data:text/html," + urllib.parse.quote(_mid(query, a))
                body = f"<!doctype html><script>location.href = {json.dumps(data_url)};</script>"
            elif "mid" in q:
                body = _mid(query, a)
            elif "sandbox" in q:
                body = (
                    f"<!doctype html><iframe sandbox='allow-scripts' src='http://{a}/sbmid?{query}'></iframe>"
                    "<script>onmessage = ({data}) => postMessage.call(parent, 'via sb ' + data, '*');</script>"
                )
            else:
                body = _CHILD
        elif path == "/sbmid":
            body = _mid(query, a)
        elif path == "/many":
            body = (
                "<!doctype html><script>addEventListener('load', () => window.finished = true);</script>"
                f"<iframe src='http://{a}/child?many=1'></iframe>"
            )
        else:
            lines = _PAGE_LINES.get(path[1:], [])
            fid, host, frame_query = _CASES[path[1:]]
            body = _HEAD + (
                f"<iframe id={fid} src='http://{a if host == 'A' else self.server.b}/child?{frame_query}'"
                f" onload=\"log('frame load {fid} ' + where(this))\"></iframe>"
            )
        data = body.encode() if status != 204 else b""
        self.send_response(status)
        for name, value in lines:
            self.send_header(name, value)
        if status != 204:
            self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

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
def _page_of(name: str) -> Generator[tuple[Any, _Server]]:
    """Open the case `name` and give its Page and the server."""
    server = _Server()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f"http://{server.a}/{name}"
    try:
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            yield page, server
    finally:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_a_frame_s_ancestors_are_held_to_its_response_as_chrome_holds_them(name: str) -> None:
    expected = _AS_CHROME[name]
    with _page_of(name) as (page, server):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
            assert time.monotonic() < deadline
            time.sleep(0.05)
        said = [server.clean(line) for line in page.evaluate("said", timeout=_TIMEOUT_SECONDS)]
        console = sorted(server.clean(message.text) for message in page.console_messages)
        # What a child or a frame under one says comes before or after its frame's load event, as its own load ends.
        assert [line for line in said if not line.startswith(("child ran", "via ", "inner load"))] == expected["said"]
        assert sorted(line for line in said if line.startswith(("child ran", "via ", "inner load"))) == expected["ran"]
        assert server.asked == expected["asked"]
        assert console == expected["console"]


@pytest.mark.usefixtures("page_program")
def test_what_the_parser_of_a_frame_s_policy_finds_past_the_limit_counts_as_dropped() -> None:
    """The library keeps as many of the parser's errors as may wait untaken, and the note of dropped ones counts the rest."""
    with _page_of("many") as (page, _):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
            assert time.monotonic() < deadline
            time.sleep(0.05)
        kept = [(message.level, message.text) for message in page.console_messages]
        page.evaluate("console.log('after')", timeout=_TIMEOUT_SECONDS)
        messages = list(page.console_messages)
    unsupported = "The Content-Security-Policy directive 'frame-ancestors' does not support the source expression ''unsafe-inline''"
    dropped = _MANY - 1000
    assert kept == [("error", unsupported)] * 1000
    assert [(message.level, message.text) for message in messages[-2:]] == [
        (
            "warning",
            f"the library dropped {dropped} console messages and uncaught errors of this Page, because too many waited"
            " untaken",
        ),
        ("log", "after"),
    ]
