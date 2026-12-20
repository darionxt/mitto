"""Tests of when an XML document's parser runs in a Page, against other tasks: Session._open_page(), which stays private
until M10.

Blink's XMLDocumentParser parses each piece of a response's body as it comes, and its end, and runs a parser-blocking
script once it is ready, in that task, before it parses on and ends. So another frame sees an XML document with each
piece that has come already parsed, and a task that a script posts runs after the rest of the document. A local server
serves each response, in pieces where a test says so, and each test goes through both APIs. What each test expects is
what Chrome for Testing 157.0.8103.79 gave on the Mac for the same pages. They need a native library with the Page
program beside it, as CI's native job installs it on every Host.
"""

import collections
import http.server
import threading
import time
import urllib.parse
from collections.abc import Iterator
from dataclasses import dataclass
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.local_server import QuietServer

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 30.0

_XHTML = b'xmlns="http://www.w3.org/1999/xhtml"'


@dataclass(frozen=True)
class _Piece:
    """A piece of a body, which comes `wait` seconds after the one before, or once the parent has said that each of its
    frames shows the state `after` (`_POLLING_PARENT`)."""

    body: bytes
    wait: float = 0.0
    after: str | None = None


@dataclass(frozen=True)
class _Route:
    """A response: its Content-Type, the seconds before its headers, and its body's pieces, with a Content-Length of
    `length` that they fall short of, which makes the body fail as the connection closes."""

    content_type: str
    pieces: tuple[_Piece, ...]
    wait: float = 0.0
    length: int | None = None


def _whole(content_type: str, body: bytes, wait: float = 0.0) -> _Route:
    """A response whose body comes whole with its headers, which wait `wait` seconds."""
    return _Route(content_type, (_Piece(body),), wait)


class _Server:
    """A local server that answers each path, whatever its query, with its route. A body of one piece that waits for
    nothing has a Content-Length; any other ends as its connection closes after the last piece.

    It keeps named signals. `/ack?NAME` gives one, such as that the parent's frames show a state, and `/wait?NAME`
    answers once it has been given. The server gives `headers:PATH` once it has sent a route's headers, and
    `ended:PATH` once it has sent all of its body that it will."""

    def __init__(self) -> None:
        self.routes: dict[str, _Route] = {}
        self._signals: collections.defaultdict[str, threading.Event] = collections.defaultdict(threading.Event)
        self._signals_lock = threading.Lock()
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def do_GET(self) -> None:
                path, _, query = self.path.partition("?")
                if path in ("/ack", "/wait"):
                    signal = server._signal(urllib.parse.unquote(query))
                    if path == "/ack":
                        signal.set()
                    else:
                        signal.wait(_TIMEOUT_SECONDS)
                    self.send_response(204)
                    self.end_headers()
                    return
                route = server.routes.get(path)
                if route is None:
                    self.send_response(404)
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                time.sleep(route.wait)
                first = route.pieces[0]
                whole = len(route.pieces) == 1 and first.wait == 0 and first.after is None
                self.send_response(200)
                self.send_header("Content-Type", route.content_type)
                self.send_header("Cache-Control", "no-store")
                if route.length is not None:
                    self.send_header("Content-Length", str(route.length))
                    self.send_header("Connection", "close")
                    self.close_connection = True
                elif whole:
                    self.send_header("Content-Length", str(len(first.body)))
                else:
                    self.send_header("Connection", "close")
                    self.close_connection = True
                self.end_headers()
                self.wfile.flush()
                server._signal(f"headers:{path}").set()
                try:
                    for piece in route.pieces:
                        time.sleep(piece.wait)
                        if piece.after is not None and not server._signal(piece.after).wait(_TIMEOUT_SECONDS):
                            return
                        self.wfile.write(piece.body)
                        self.wfile.flush()
                finally:
                    server._signal(f"ended:{path}").set()

            def log_message(self, format: str, *args: Any) -> None:
                pass

        self._server = QuietServer(("127.0.0.1", 0), Handler)
        self._thread = threading.Thread(target=self._server.serve_forever, daemon=True)

    def _signal(self, name: str) -> threading.Event:
        with self._signals_lock:
            return self._signals[name]

    def serve(self, path: str, route: _Route) -> str:
        self.routes[path] = route
        return f"http://127.0.0.1:{self._server.server_port}{path}"

    def __enter__(self) -> "_Server":
        self._thread.start()
        return self

    def __exit__(self, *exc_info: object) -> None:
        self._server.shutdown()
        self._server.server_close()


@pytest.fixture
def server() -> Iterator[_Server]:
    with _Server() as local_server:
        yield local_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session through each API in turn, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


# A parent that makes `count` frames of `src`?i and looks at each from a MessageChannel loop, as fast as its tasks run,
# recording each distinct state that `state` gives of a frame's window w and document d once d's URL is `src`'s, until
# each frame's document is complete. Each state that every frame shows, it tells the server once (`/ack`).
_POLLING_PARENT = r"""<!DOCTYPE html><script>
window.states = []; window.done = false;
const acked = new Set();
const frames = [];
for (let i = 0; i < COUNT; i++) {
  const f = document.createElement('iframe');
  f.src = 'SRC?' + i;
  document.documentElement.append(f);
  frames.push(f);
  states.push([]);
}
const channel = new MessageChannel();
const start = performance.now();
channel.port1.onmessage = () => {
  frames.forEach((f, i) => {
    const w = f.contentWindow, d = f.contentDocument;
    if (d && d.URL.includes('SRC')) {
      const s = STATE;
      if (states[i][states[i].length - 1] !== s) states[i].push(s);
    }
  });
  const last = states.map(s => s[s.length - 1]);
  if (last.every(s => s !== undefined && s === last[0]) && !acked.has(last[0])) {
    acked.add(last[0]);
    fetch('ack?' + encodeURIComponent(last[0]));
  }
  const ended = last.every(s => s !== undefined && s.startsWith('complete'));
  if (ended || performance.now() - start > 20000) done = true; else channel.port2.postMessage(0);
};
channel.port2.postMessage(0);
</script>"""

# A frame's readyState and its document element's local name with those of its children.
_TREE = (
    "d.readyState + ':' + (d.documentElement ? [d.documentElement.localName,"
    " ...[...d.documentElement.children].map(c => c.localName)].join(',') : '')"
)


def _polling_parent(count: int, src: str, state: str) -> _Route:
    page = _POLLING_PARENT.replace("COUNT", str(count)).replace("SRC", src).replace("STATE", state)
    return _whole("text/html", page.encode())


def _frame_states(page: Page) -> list[list[str]]:
    return page.evaluate(
        "(async () => { while (!window.done) await new Promise(r => setTimeout(r, 50)); return states; })()",
        timeout=_TIMEOUT_SECONDS,
    )


def test_another_frame_sees_an_xml_document_with_each_piece_of_its_body_parsed(
    session: mitto.Session, server: _Server
) -> None:
    # A frame's application/xml response whose body comes in pieces, the first 0.3 s after its headers and each next
    # once the parent has seen every frame with the one before. Chrome commits it once the first bytes have come, which
    # it sniffs, and parses what came in that task, so its parent sees it loading with its first piece parsed, then with
    # each next one, then complete, and never empty. A body that comes whole is parsed whole in that
    # task. Chrome's parent then sees the document loading, as the response's end comes from a later task, once the
    # commit has bound its loader's client. A Page's end comes with the body's last bytes, in their task, so its parent
    # may see the document complete at its first look, a Known Gap.
    server.serve(
        "/t.xml",
        _Route(
            "application/xml",
            (
                _Piece(b'<?xml version="1.0"?>\n<r ' + _XHTML + b"><a/>", wait=0.3),
                _Piece(b"<b/>", after="loading:r,a"),
                _Piece(b"</r>", after="loading:r,a,b"),
            ),
        ),
    )
    server.serve("/w.xml", _whole("application/xml", b'<?xml version="1.0"?>\n<r ' + _XHTML + b"><a/><b/></r>"))
    trickled = server.serve("/trickled.html", _polling_parent(5, "t.xml", _TREE))
    whole = server.serve("/whole.html", _polling_parent(5, "w.xml", _TREE))

    with _open_page(session, trickled) as page:
        assert _frame_states(page) == [["loading:r,a", "loading:r,a,b", "complete:r,a,b"]] * 5
    with _open_page(session, whole) as page:
        states = _frame_states(page)
    assert all(s in (["loading:r,a,b", "complete:r,a,b"], ["complete:r,a,b"]) for s in states), states


def test_another_frame_sees_a_sniffed_xml_document_with_each_piece_of_its_body_parsed(
    session: mitto.Session, server: _Server
) -> None:
    # A response of no type whose body starts with <?xml, which Chrome sniffs as text/xml, commits with its first piece
    # as one of that type does, so its parent never sees it empty.
    server.serve(
        "/u.xml",
        _Route(
            "",
            (
                _Piece(b'<?xml version="1.0"?>\n<r ' + _XHTML + b"><a/>", wait=0.3),
                _Piece(b"<b/>", after="loading:r,a"),
                _Piece(b"</r>", after="loading:r,a,b"),
            ),
        ),
    )
    parent = server.serve("/untyped.html", _polling_parent(5, "u.xml", _TREE))

    with _open_page(session, parent) as page:
        assert _frame_states(page) == [["loading:r,a", "loading:r,a,b", "complete:r,a,b"]] * 5


def test_another_frame_sees_an_xhtml_document_empty_until_its_late_body_comes(
    session: mitto.Session, server: _Server
) -> None:
    # Chrome sniffs no application/xhtml+xml response, so it commits a frame's at its headers: the parent sees the
    # document loading and empty until its body comes, which it does once the parent has seen every frame so, then
    # complete, at times with the body parsed but not yet ended between.
    server.serve(
        "/l.xhtml", _Route("application/xhtml+xml", (_Piece(b"<r " + _XHTML + b"><a/><b/></r>", after="loading:"),))
    )
    parent = server.serve("/late.html", _polling_parent(5, "l.xhtml", _TREE))

    with _open_page(session, parent) as page:
        states = _frame_states(page)
    seen = (["loading:", "complete:r,a,b"], ["loading:", "loading:r,a,b", "complete:r,a,b"])
    assert len(states) == 5
    assert all(s in seen for s in states), states


def test_another_frame_never_sees_an_xml_document_between_its_parser_blocking_script_and_what_follows(
    session: mitto.Session, server: _Server
) -> None:
    # The script that a frame's XHTML document waits for comes once the parent has seen every frame's document loading
    # without it. Chrome runs it once it has come, then parses the rest of the document, ends it and fires its load, all
    # in that task: the parent sees the document loading without the script's work or the element after it, then
    # complete with both.
    server.serve("/ran.js", _Route("text/javascript", (_Piece(b"window.ran = true;", after="loading:false:false"),)))
    markup = b"<html " + _XHTML + b'><head><script src="ran.js"></script></head><body><p id="after"/></body></html>'
    server.serve("/s.xhtml", _whole("application/xhtml+xml", markup))
    parent = server.serve(
        "/script.html",
        _polling_parent(4, "s.xhtml", "d.readyState + ':' + !!w.ran + ':' + !!d.getElementById('after')"),
    )

    with _open_page(session, parent) as page:
        assert _frame_states(page) == [["loading:false:false", "complete:true:true"]] * 4


# A parent of four frames, of e.xml, f.xml, p.xml and d.xml, which it looks at as _POLLING_PARENT does, recording each
# frame's states (its URL's last part, its readyState, its type and its children with theirs), how many documents it
# has shown and how many load events its element got. Once p.xml shows its root, it tells the server (`/ack?p`). It
# takes d.xml's frame to next.html once the server has sent d.xml's headers, and tells the server once next.html has
# loaded (`/ack?left`). It is done 0.5 s after e.xml and next.html are complete, f.xml and p.xml have shown their
# documents and the server has ended them, which nothing in Chrome's page shows, or after 20 s, which times it out.
_HELD_PARENT = rb"""<!DOCTYPE html><script>
window.states = {}; window.documents = {}; window.loads = {}; window.done = false; window.timedOut = false;
const srcs = ['e.xml', 'f.xml', 'p.xml', 'd.xml'];
const seen = {};
const frames = srcs.map(src => {
  const f = document.createElement('iframe');
  states[src] = []; seen[src] = []; loads[src] = 0;
  f.onload = () => { loads[src]++; if (src == 'd.xml' && f.contentDocument.URL.endsWith('next.html')) fetch('ack?left'); };
  f.src = src;
  document.documentElement.append(f);
  return f;
});
const wait = name => fetch('wait?' + encodeURIComponent(name));
wait('headers:/d.xml').then(() => { frames[3].src = 'next.html'; });
let failed = false;
wait('ended:/f.xml').then(() => wait('ended:/p.xml')).then(() => { failed = true; });
const describe = n => n.nodeName + (n.childNodes.length ? '(' + [...n.childNodes].map(describe).join(',') + ')' : '');
const channel = new MessageChannel();
const start = performance.now();
let ready = null, acked = false;
channel.port1.onmessage = () => {
  frames.forEach((f, i) => {
    const d = f.contentDocument, src = srcs[i];
    if (!seen[src].includes(d)) seen[src].push(d);
    documents[src] = seen[src].length;
    const s = d.URL.split('/').pop() + ':' + d.readyState + ':' + d.contentType + ':' + [...d.childNodes].map(describe).join(',');
    if (states[src][states[src].length - 1] !== s) states[src].push(s);
    if (src == 'p.xml' && d.URL.endsWith('p.xml') && d.documentElement && !acked) { acked = true; fetch('ack?p'); }
  });
  const last = src => states[src][states[src].length - 1];
  const shown = src => states[src].some(s => s.startsWith(src));
  if (ready === null && last('e.xml').startsWith('e.xml:complete') && last('d.xml').startsWith('next.html:complete') &&
      failed && shown('f.xml') && shown('p.xml')) ready = performance.now();
  const now = performance.now();
  timedOut = ready === null && now - start > 20000;
  if ((ready !== null && now - ready > 500) || timedOut) done = true; else channel.port2.postMessage(0);
};
channel.port2.postMessage(0);
</script>"""


def test_a_held_xml_response_commits_once_with_what_follows_its_start(session: mitto.Session, server: _Server) -> None:
    # An application/xml response, which Chrome holds back until the first bytes of its body or its end have come,
    # commits once, with whatever comes first. One with an empty body commits with its end and completes, with one load
    # event. One whose body fails before its first byte commits empty, and one that fails after a piece commits with
    # it, each once. A frame that navigates elsewhere while its response waits for its body never shows it. Chrome
    # leaves a document whose body failed loading, with no load event, where a Page ends it, a Known Gap that this test
    # does not look at, nor at the empty document's state before its end, which Chrome shows loading.
    root = b'<?xml version="1.0"?>\n<r ' + _XHTML + b"><a/>"
    server.serve("/e.xml", _whole("application/xml", b""))
    server.serve("/f.xml", _Route("application/xml", (_Piece(b"", wait=0.2),), length=100))
    server.serve("/p.xml", _Route("application/xml", (_Piece(root, wait=0.2), _Piece(b"", after="p")), length=100))
    server.serve("/d.xml", _Route("application/xml", (_Piece(root + b"</r>", after="left"),)))
    server.serve("/next.html", _whole("text/html", b"<!DOCTYPE html><p>next</p>"))
    parent = server.serve("/held.html", _whole("text/html", _HELD_PARENT))
    blank = "about:blank:complete:text/html:HTML(HEAD,BODY)"

    with _open_page(session, parent) as page:
        seen = page.evaluate(
            "(async () => { while (!window.done) await new Promise(r => setTimeout(r, 50));"
            " return {states, documents, loads, timedOut}; })()",
            timeout=_TIMEOUT_SECONDS,
        )
    assert not seen["timedOut"], seen
    states, documents, loads = seen["states"], seen["documents"], seen["loads"]
    assert states["e.xml"][-1] == "e.xml:complete:application/xml:"
    assert set(states["e.xml"]) <= {blank, "e.xml:loading:application/xml:", "e.xml:complete:application/xml:"}
    assert loads["e.xml"] == 1
    failed_children = [s.split(":")[3] for s in states["f.xml"] if s.startswith("f.xml")]
    assert failed_children
    assert all(children == "" for children in failed_children)
    assert next(s for s in states["p.xml"] if s.startswith("p.xml")) == "p.xml:loading:application/xml:r(a)"
    assert {src: documents[src] - (states[src][0] == blank) for src in ("e.xml", "f.xml", "p.xml")} == {
        "e.xml": 1,
        "f.xml": 1,
        "p.xml": 1,
    }
    assert not any(s.startswith("d.xml") for s in states["d.xml"])
    assert states["d.xml"][-1] == "next.html:complete:text/html:html,HTML(HEAD,BODY(P(#text)))"
    assert loads["d.xml"] == 1


_ORDER_HEAD = b"""<script>
window.log = [];
document.addEventListener('readystatechange', () => log.push('rs:' + document.readyState));
document.addEventListener('DOMContentLoaded', () => log.push('dcl'));
window.addEventListener('load', () => log.push('load'));
</script>"""
# A script that posts a timer's task and a message's, and queues a microtask, and tells the server once both tasks have
# run (`/ack?posted:PATH`, with its document's path).
_ORDER_SCRIPT = b"""log.push('ext ' + document.readyState);
let posted = 0;
const ran = name => { log.push(name); if (++posted == 2) fetch('ack?posted:' + location.pathname); };
setTimeout(() => ran('timeout'), 0);
const c = new MessageChannel(); c.port1.onmessage = () => ran('message'); c.port2.postMessage(0);
Promise.resolve().then(() => log.push('microtask'));"""
_AFTER = b"<script>log.push('after ' + document.readyState)</script>"


def _order_document(script: str) -> tuple[bytes, bytes]:
    """The markup of a document whose external script logs what runs when, up to the script after it and from there."""
    return (
        b"<html " + _XHTML + b"><head>" + _ORDER_HEAD + b'<script src="' + script.encode() + b'"></script>',
        _AFTER + b"</head><body></body></html>",
    )


def _log(page: Page) -> list[str]:
    return page.evaluate(
        "(async () => { await new Promise(r => setTimeout(r, 300)); return log; })()", timeout=_TIMEOUT_SECONDS
    )


def test_an_xml_documents_parser_goes_on_and_ends_in_the_task_where_its_script_came(
    session: mitto.Session, server: _Server
) -> None:
    # The script comes 0.5 s after the whole document. In XHTML, Chrome runs it, then the script after it, then ends
    # the parse and fires load, before the tasks that the script posted. Its HTML parser goes on from later tasks, so
    # those tasks run first there. A script that comes before the rest of the body runs once it has, and the tasks it
    # posted run before that rest, which comes once they have.
    server.serve("/o.js", _whole("text/javascript", _ORDER_SCRIPT, wait=0.5))
    server.serve("/o2.js", _whole("text/javascript", _ORDER_SCRIPT, wait=0.2))
    head, rest = _order_document("o.js")
    xhtml = server.serve("/order.xhtml", _whole("application/xhtml+xml", head + rest))
    html = server.serve("/order.html", _whole("text/html", b"<!DOCTYPE html>" + head + rest))
    head, rest = _order_document("o2.js")
    split = server.serve(
        "/split.xhtml", _Route("application/xhtml+xml", (_Piece(head), _Piece(rest, after="posted:/split.xhtml")))
    )
    end = ["rs:interactive", "dcl", "rs:complete", "load"]

    with _open_page(session, xhtml) as page:
        assert _log(page) == ["ext loading", "microtask", "after loading", *end, "timeout", "message"]
    with _open_page(session, html) as page:
        assert _log(page) == ["ext loading", "microtask", "timeout", "message", "after loading", *end]
    with _open_page(session, split) as page:
        assert _log(page) == ["ext loading", "microtask", "timeout", "message", "after loading", *end]
