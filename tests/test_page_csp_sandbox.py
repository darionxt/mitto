"""Tests of the sandbox directive of a Content-Security-Policy, on a local server.

Each case is a page of one origin (A) whose own response sandboxes it, or that frames a child, of A or of another
origin (B), whose response does, or whose element's csp attribute requires a sandbox of it, and frames under those.
The page logs its frames' load events and where they ended, and each document that runs says its origin and what
`document.domain = document.domain` did. The server keeps the Sec-Fetch-Site of each request for a child, a download, a
download that fails or a 304, and whether the client read each download or closed its connection before its end. The expected values in
tests/data/csp_sandbox_cases.json are what headless Chrome for Testing 157.0.8103.79 gave for the same pages, the same
twice, with the console of every frame of the page. Chrome's "Failed to load resource" lines, such as those of a download
that fails, are left out: DevTools alone hears them, as FrameConsole::DidFailLoading() keeps them in the console's
storage, no page's script sees them, and a Page logs none.
"""

from __future__ import annotations

import contextlib
import html
import http.server
import json
import select
import socket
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
    (Path(__file__).parent / "data" / "csp_sandbox_cases.json").read_text(encoding="utf-8")
)["record"]
_HEAD = """<!doctype html><link rel=icon href="data:,"><script>
const said = [];
const log = (text) => said.push(text);
onmessage = ({data}) => log(data);
const where = (frame) => {
  try {
    return frame.contentWindow.location.href.replace(/^http:\\/\\/[^/]*/, '').replace(/[0-9a-f-]{36}$/, 'ID');
  } catch (e) {
    return 'cross';
  }
};
addEventListener('load', () => {
  log('parent load');
  setTimeout(() => {
    for (const f of document.querySelectorAll('iframe[id]')) log('at end ' + f.id + ' ' + where(f));
    window.finished = true;
  }, WAIT);
});
</script>"""
# What `document.domain = document.domain` did in the document that runs it.
_DOMAIN = (
    "let domain; try { document.domain = document.domain; domain = 'domain set'; }"
    " catch (e) { domain = e.name + ': ' + e.message; }"
)
# What a child says once it runs: its name, its origin and what its domain's setter did.
_SAY_BODY = _DOMAIN + "postMessage.call(parent, 'child ran NAME ' + self.origin + ' ' + domain, '*');"
# What the page says of itself.
_SELF = "<script>" + _DOMAIN + "log('page ' + self.origin + ' ' + domain);</script>"
_SANDBOX = "sandbox allow-scripts allow-same-origin"
_Q = urllib.parse.quote
_DOWNLOAD_HALF = 64 * 1024


def _child_script(name: str) -> str:
    return "<script>" + _SAY_BODY.replace("NAME", name) + "</script>"


def _frame(host: str, query: str, fid: str = "f", csp: str | None = None) -> str:
    """An iframe of the page whose child is at `host`, A or B, with `query`, and whose csp attribute is `csp`."""
    attribute = "" if csp is None else f' csp="{csp}"'
    return (
        f"<iframe id={fid}{attribute} src='http://{{{host}}}/child?{query}'"
        f" onload=\"log('frame load {fid} ' + where(this))\"></iframe>"
    )


def _local_frame(source: str, csp: str = _SANDBOX, fid: str = "f") -> str:
    """An iframe of the page whose csp attribute is `csp`, with `source`, a srcdoc or a src."""
    return f'<iframe id={fid} csp="{csp}" {source} onload="log(\'frame load {fid} \' + where(this))"></iframe>'


# What a document between the page and a child says: what it hears, and its own frames' load events.
_MID_HEAD = (
    "<script>const log = (text) => postMessage.call(parent, 'via mid ' + text, '*');"
    "onmessage = ({data}) => log(data);"
    "const where = (frame) => { try { return frame.contentWindow.location.href.replace("
    "/^http:\\/\\/[^/]*/, ''); } catch (e) { return 'cross'; } };</script>"
)
# A child that, once it has loaded, takes its document's place with a javascript: URL's string, whose script says
# what the child's does, under its name with -js.
_JAVASCRIPT_URL = (
    "<script>onload = () => setTimeout(() => { location.href = 'javascript:' + encodeURIComponent(JSON.stringify("
    "'<scr' + 'ipt>' + REPLACEMENT + '</scr' + 'ipt>')); }, 100);</script>"
)
# A child that, once it has loaded, navigates itself to a download.
_TO_ATTACHMENT = "<script>onload = () => setTimeout(() => { location.href = '/attachment?NAME'; }, 300);</script>"
# The same to a download that fails, an attachment or MHTML, whose status is 404.
_TO_FAILED = _TO_ATTACHMENT.replace("/attachment?", "/failed?")
_TO_MHTML = _TO_ATTACHMENT.replace("/attachment?", "/mhtml?")
# The same to a short download, all of whose body comes at once.
_TO_SHORT = _TO_ATTACHMENT.replace("/attachment?", "/short?")
# The same to a 204 of the kind that NAME names: attachment, octet-stream, unknown (application/unknown), or none,
# with no Content-Type.
_TO_NO_CONTENT = _TO_ATTACHMENT.replace("/attachment?", "/nocontent?")
# The frame's about:blank, which the page writes the child's script into once it has loaded.
_ABOUT_BLANK_FRAME = (
    f'<iframe id=f csp="{_SANDBOX}" src="about:blank"'
    " onload=\"log('frame load f ' + where(this)); this.contentDocument.write("
    + html.escape(json.dumps(_child_script("blank")).replace("</", "<\\/"))
    + '); this.contentDocument.close();"></iframe>'
)
_BLOB_FRAME = (
    "<script>addEventListener('DOMContentLoaded', () => {"
    f"const f = document.createElement('iframe'); f.id = 'f'; f.setAttribute('csp', '{_SANDBOX}');"
    "f.onload = () => log('frame load f ' + where(f));"
    f"f.src = URL.createObjectURL(new Blob([{json.dumps(_child_script('blob')).replace('</', '<\\/')}],"
    " {type: 'text/html'}));"
    "document.body.append(f); });</script>"
)
_TOP_TO_ATTACHMENT = (
    "<script>addEventListener('load', () => setTimeout(() => { location.href = '/attachment?top'; }, 300));</script>"
)
# A child that, once it has loaded, navigates itself to a 304, or to a blob: URL that is a download.
_TO_UNCHANGED = "<script>onload = () => setTimeout(() => { location.href = '/unchanged'; }, 300);</script>"
_TO_BLOB = (
    "<script>onload = () => setTimeout(() => { location.href = URL.createObjectURL("
    "new Blob(['data'], {type: 'application/octet-stream'})); }, 300);</script>"
)
# The page makes a frame whose sandbox attribute withholds downloads and sends it to a blob: URL that is a download.
_BLOB_TO_SANDBOXED_FRAME = (
    "<script>addEventListener('DOMContentLoaded', () => {"
    " const f = document.createElement('iframe'); f.id = 'f'; f.sandbox = 'allow-scripts allow-same-origin';"
    " f.src = URL.createObjectURL(new Blob(['data'], {type: 'application/octet-stream'}));"
    " document.body.append(f); });</script>"
)
# A top-level child that goes back once it has loaded, with no favicon to ask for.
_BACK = '<link rel=icon href="data:,"><script>onload = () => setTimeout(() => history.back(), 100);</script>'
# What a child says of its agent cluster.
_SAY_AGENT_CLUSTER = "<script>postMessage.call(parent, 'via agent cluster NAME ' + originAgentCluster, '*');</script>"
# A worker of a blob: URL, which says its origin.
_BLOB_WORKER = (
    "<script>const worker = new Worker(URL.createObjectURL(new Blob(['postMessage(self.origin)'])));"
    " worker.onmessage = ({data}) => log('via worker ' + data);</script>"
)
# The page goes to a document whose own response sandboxes its origin, which goes back, and the back/forward cache
# restores the page, which then makes a frame whose element requires a sandbox, which the response lets the page's
# origin enforce.
_RESTORED = (
    "<script>addEventListener('pageshow', (event) => {"
    " if (!event.persisted) {"
    "  if (!sessionStorage.getItem('went')) {"
    "   sessionStorage.setItem('went', '1');"
    "   setTimeout(() => { location.href = '/child?name=top&back=1&csp=" + _Q("sandbox allow-scripts") + "'; }, 100);"
    "  }"
    "  return;"
    " }"
    " log('restored');"
    f" const r = document.createElement('iframe'); r.id = 'r'; r.setAttribute('csp', '{_SANDBOX}');"
    " r.onload = () => log('frame load r ' + where(r));"
    " r.src = 'http://{A}/child?name=restored&acf=http://{A}';"
    " document.body.append(r);"
    "});</script>"
)
# A frame of B whose response sandboxes its origin goes once it has loaded, and then the page frames B again.
_AGENT_CLUSTER_AFTER = (
    "<iframe id=f src='http://{B}/child?name=gone&csp=" + _Q("sandbox allow-scripts") + "'"
    " onload=\"log('frame load f ' + where(this)); this.remove();\"></iframe>"
    "<script>addEventListener('load', () => {"
    " const g = document.createElement('iframe'); g.id = 'g'; g.onload = () => log('frame load g ' + where(g));"
    " g.src = 'http://{B}/child?name=later&oac=%3F0'; document.body.append(g); });</script>"
)
# Each case's markup of the page, with {A} and {B} for the two origins, and how long it waits after its load event.
_CASES: dict[str, tuple[str, int]] = {
    # The page's own response sandboxes it: the document keeps its origin, or has an opaque one, which a srcdoc of it
    # takes, and its frames inherit its sandbox. One of an opaque origin asks as that origin, and its worker of a
    # blob:null URL has it.
    "top-same-origin": (
        _SELF + '<iframe id=s srcdoc="' + html.escape(_child_script("srcdoc")) + '"></iframe>' + _frame("A", "name=a"),
        1200,
    ),
    "top-opaque": (_SELF + '<iframe id=s srcdoc="' + html.escape(_child_script("srcdoc")) + '"></iframe>', 1200),
    "top-opaque-requests": (_SELF + _BLOB_WORKER + _frame("A", "name=a"), 1500),
    # A page that the back/forward cache restores from under a document of an opaque origin is of its own origin
    # again, which a frame's Allow-CSP-From may name.
    "restored-required": (_RESTORED, 2500),
    # A frame's response sandboxes it.
    "frame-no-scripts": (_frame("A", "name=none&csp=sandbox"), 1200),
    "frame-scripts": (_frame("A", "name=scripts&csp=" + _Q("sandbox allow-scripts")), 1200),
    # A frame's document of an opaque origin asks for its own frame as that origin.
    "frame-opaque-requests": (
        _frame("A", "name=mid&csp=" + _Q("sandbox allow-scripts") + "&mid=" + _Q(_frame("A", "name=inner", fid="g"))),
        1500,
    ),
    "frame-same-origin": (_frame("A", "name=same&csp=" + _Q(_SANDBOX)), 1200),
    "frame-cross-origin": (_frame("B", "name=cross&csp=" + _Q(_SANDBOX)), 1200),
    # Neither a report-only policy nor a meta element's sandboxes anything.
    "frame-report-only": (_frame("A", "name=ro&cspro=" + _Q(_SANDBOX)), 1200),
    "frame-meta": (_frame("A", "name=meta&meta=" + _Q(_SANDBOX)), 1200),
    # The frames under a sandboxed child take its sandbox: a srcdoc and a child of the page's origin.
    "nested": (
        _frame(
            "A",
            "name=mid&csp="
            + _Q(_SANDBOX)
            + "&mid="
            + _Q(
                '<iframe id=s srcdoc="'
                + html.escape(_child_script("srcdoc"))
                + '" onload="log(\'frame load s\')"></iframe>'
                + _frame("A", "name=inner", fid="g")
            ),
        ),
        1500,
    ),
    # A javascript: URL's string keeps the document's sandbox, and its origin.
    "javascript-url-opaque": (_frame("A", "name=jsopaque&js=1&csp=" + _Q("sandbox allow-scripts")), 1500),
    "javascript-url-same-origin": (_frame("A", "name=jssame&js=1&csp=" + _Q(_SANDBOX)), 1500),
    # The policy that the frame's element requires of its documents sandboxes them.
    "required-srcdoc": (_local_frame(f'srcdoc="{html.escape(_child_script("srcdoc"))}"'), 1200),
    "required-srcdoc-opaque": (
        _local_frame(f'srcdoc="{html.escape(_child_script("srcdoc"))}"', csp="sandbox allow-scripts"),
        1200,
    ),
    "required-about-blank": (_ABOUT_BLANK_FRAME, 1200),
    "required-blob": (_BLOB_FRAME, 1200),
    "required-same-origin": (_frame("A", "name=reqsame&acf=*", csp=_SANDBOX), 1200),
    "required-cross-origin": (_frame("B", "name=reqcross&acf=*", csp=_SANDBOX), 1200),
    # A child whose own policy holds the required one, which Chrome does not add to its policies.
    "required-subsumed": (_frame("B", "name=subsumed&csp=" + _Q(_SANDBOX), csp=_SANDBOX), 1200),
    # A document whose sandbox withholds downloads downloads nothing that it navigates to, but where its sandbox
    # allows them.
    "download-frame": (_frame("A", "name=dl&go=1&csp=" + _Q(_SANDBOX)), 2500),
    "download-frame-allowed": (_frame("A", "name=dlok&go=1&csp=" + _Q(_SANDBOX + " allow-downloads")), 2500),
    "download-top": (_SELF + _TOP_TO_ATTACHMENT, 2500),
    # Chrome warns of a download that a sandbox withholds once in a page's life, an iframe's sandbox attribute's too.
    "download-frame-attribute": (
        _frame("A", "name=dlattr&go=1").replace(
            "<iframe id=f", '<iframe id=f sandbox="allow-scripts allow-same-origin"'
        ),
        2500,
    ),
    "download-twice": (
        _frame("A", "name=one&go=1&csp=" + _Q(_SANDBOX)) + _frame("A", "name=two&go=1&csp=" + _Q(_SANDBOX), fid="g"),
        2500,
    ),
    # A 304 is no download, and a blob: URL's download warns as a response's does.
    "download-304": (_frame("A", "name=unchanged&unchanged=1&csp=" + _Q(_SANDBOX)), 1500),
    "download-blob": (_frame("A", "name=blob&blob=1&csp=" + _Q(_SANDBOX)), 1500),
    "download-blob-into-frame": (_BLOB_TO_SANDBOXED_FRAME, 1500),
    # Chrome warns of a download that a sandbox withholds before it checks the response, so a download that fails
    # warns, a frame's MHTML too, which fails as no frame may hold one, and so does one that the frame's csp attribute
    # refuses, as the download's response does not allow it. A required policy of no source list, such as a sandbox
    # alone, any response holds, as Subsumes() takes it, so this one asks for img-src too. That download is a short one,
    # as what the library reads of a long one that a frame's check refuses is not what this case is about.
    "download-failed": (_frame("A", "name=failed&fail=1&csp=" + _Q(_SANDBOX)), 1500),
    "download-failed-mhtml": (_frame("A", "name=mhtml&mhtml=1&csp=" + _Q(_SANDBOX)), 1500),
    "download-embedded-enforcement": (_frame("A", "name=dlcsp&acf=*&short=1", csp=_SANDBOX + "; img-src 'none'"), 2500),
    # A 204 that the loader takes for a download warns though it makes no document either way, and one with no type
    # does not, nor one of a type that the network service sniffs, whose empty body it sniffs as text/plain.
    "download-204": (_frame("A", "name=attachment&nocontent=1&csp=" + _Q(_SANDBOX)), 1500),
    "download-204-octet-stream": (_frame("A", "name=octet-stream&nocontent=1&csp=" + _Q(_SANDBOX)), 1500),
    "download-204-no-type": (_frame("A", "name=none&nocontent=1&csp=" + _Q(_SANDBOX)), 1500),
    "download-204-unknown": (_frame("A", "name=unknown&nocontent=1&csp=" + _Q(_SANDBOX)), 1500),
    # A frame's document whose response sandboxes its origin is in an agent cluster of that opaque origin, whatever
    # its response asks for, and leaves its URL's origin free to ask for one of its site later.
    "agent-cluster-opaque": (_frame("B", "name=opaque&oac=%3F0&csp=" + _Q("sandbox allow-scripts")), 1200),
    "agent-cluster-after-opaque": (_AGENT_CLUSTER_AFTER, 1500),
}
# The lines of the page's own response.
_PAGE_LINES: dict[str, list[tuple[str, str]]] = {
    "top-same-origin": [("Content-Security-Policy", _SANDBOX)],
    "top-opaque": [("Content-Security-Policy", "sandbox allow-scripts")],
    "top-opaque-requests": [("Content-Security-Policy", "sandbox allow-scripts")],
    "download-top": [("Content-Security-Policy", _SANDBOX)],
}


class _Server(QuietServer):
    """Serves the cases, and keeps what each request for a child or a download said of its site, and each download."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.asked: list[list[Any]] = []
        self.downloads: dict[str, str] = {}
        self.observed = threading.Condition()
        self.a = f"127.0.0.1:{self.server_port}"
        self.b = f"localhost:{self.server_port}"

    def fill(self, text: str) -> str:
        return text.replace("{A}", self.a).replace("{B}", self.b)

    def clean(self, text: str) -> str:
        return text.replace(self.a, "{A}").replace(self.b, "{B}")

    def wait_for(self, downloads: list[str]) -> None:
        """Wait until the server has seen how each of `downloads` went."""
        with self.observed:
            assert self.observed.wait_for(lambda: set(downloads) <= set(self.downloads), _TIMEOUT_SECONDS)


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        path, _, query = self.path.partition("?")
        q = {key: values[0] for key, values in urllib.parse.parse_qs(query, keep_blank_values=True).items()}
        lines: list[tuple[str, str]] = []
        status = 200
        content_type = "text/html; charset=utf-8"
        if path in ("/child", "/attachment", "/unchanged", "/failed", "/mhtml", "/short", "/nocontent"):
            with self.server.observed:
                self.server.asked.append(
                    [
                        self.server.clean(self.headers["Host"]),
                        self.server.clean(self.path),
                        self.headers.get("Sec-Fetch-Site"),
                    ]
                )
        if path == "/attachment":
            self._send_in_halves(query)
            return
        if path == "/unchanged":
            self.send_response(304)
            self.end_headers()
            return
        if path == "/nocontent":
            self.send_response(204)
            if query == "attachment":
                self.send_header("Content-Disposition", "attachment; filename=nothing.bin")
            elif query == "octet-stream":
                self.send_header("Content-Type", "application/octet-stream")
            elif query == "unknown":
                self.send_header("Content-Type", "application/unknown")
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        if path == "/short":
            lines.append(("Content-Disposition", f"attachment; filename={query}.bin"))
            content_type = "application/octet-stream"
            body = "data"
        elif path in ("/failed", "/mhtml"):
            status = 404
            body = "missing"
            if path == "/failed":
                lines.append(("Content-Disposition", f"attachment; filename={query}.bin"))
            else:
                content_type = "multipart/related"
        elif path == "/child":
            if "csp" in q:
                lines.append(("Content-Security-Policy", q["csp"]))
            if "cspro" in q:
                lines.append(("Content-Security-Policy-Report-Only", q["cspro"]))
            if "acf" in q:
                lines.append(("Allow-CSP-From", self.server.fill(q["acf"])))
            if "oac" in q:
                lines.append(("Origin-Agent-Cluster", q["oac"]))
            name = q.get("name", "")
            body = "<!doctype html>"
            if "meta" in q:
                body += f'<meta http-equiv="Content-Security-Policy" content="{html.escape(q["meta"])}">'
            if "mid" in q:
                body += _MID_HEAD + self.server.fill(q["mid"])
            body += _child_script(name)
            if "js" in q:
                body += _JAVASCRIPT_URL.replace("REPLACEMENT", json.dumps(_SAY_BODY.replace("NAME", name + "-js")))
            if "go" in q:
                body += _TO_ATTACHMENT.replace("NAME", name)
            if "fail" in q:
                body += _TO_FAILED.replace("NAME", name)
            if "mhtml" in q:
                body += _TO_MHTML.replace("NAME", name)
            if "short" in q:
                body += _TO_SHORT.replace("NAME", name)
            if "nocontent" in q:
                body += _TO_NO_CONTENT.replace("NAME", name)
            if "unchanged" in q:
                body += _TO_UNCHANGED
            if "blob" in q:
                body += _TO_BLOB
            if "back" in q:
                body += _BACK
            if "oac" in q:
                body += _SAY_AGENT_CLUSTER.replace("NAME", name)
        elif path[1:] in _CASES:
            markup, wait = _CASES[path[1:]]
            lines = _PAGE_LINES.get(path[1:], [])
            body = _HEAD.replace("WAIT", str(wait)) + self.server.fill(markup)
        else:
            status = 404
            body = ""
        data = body.encode()
        self.send_response(status)
        for name, value in lines:
            self.send_header(name, value)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def _send_in_halves(self, name: str) -> None:
        # An attachment in two halves, a second apart: a client that downloads nothing closes its connection once the
        # header lines come, and one that sends nothing more on it has closed it if it is readable and gives no byte.
        assert isinstance(self.server, _Server)
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Disposition", f"attachment; filename={name}.bin")
        self.send_header("Content-Length", str(2 * _DOWNLOAD_HALF))
        try:
            self.end_headers()
            self.wfile.write(b"d" * _DOWNLOAD_HALF)
            self.wfile.flush()
            closed = bool(select.select([self.connection], [], [], 1.0)[0]) and not self.connection.recv(
                1, socket.MSG_PEEK
            )
        except OSError:
            closed = True
        with self.server.observed:
            self.server.downloads[name] = "closed" if closed else "read"
            self.server.observed.notify_all()
        if closed:
            self.close_connection = True
            return
        with contextlib.suppress(OSError):
            self.wfile.write(b"d" * _DOWNLOAD_HALF)

    def log_message(self, format: str, *args: Any) -> None:
        pass


def _siblings_in_any_order(said: list[str]) -> list[str]:
    """What the page said, with its frames' load events before its own sorted, as sibling frames load in any order."""
    end = said.index("parent load") if "parent load" in said else 0
    if all(line.startswith("frame load ") for line in said[:end]):
        return sorted(said[:end]) + said[end:]
    return said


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
def test_a_csp_sandbox_holds_as_chrome_s_does(name: str) -> None:
    expected = _AS_CHROME[name]
    with _page_of(name) as (page, server):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
            assert time.monotonic() < deadline
            time.sleep(0.05)
        said = [server.clean(line) for line in page.evaluate("said", timeout=_TIMEOUT_SECONDS)]
        server.wait_for(list(expected["downloads"]))
        console = sorted(server.clean(message.text) for message in page.console_messages)
        # What a child or a frame under one says comes before or after its frame's load event, as its own load ends.
        assert _siblings_in_any_order(
            [line for line in said if not line.startswith(("child ran", "via "))]
        ) == _siblings_in_any_order(expected["said"])
        assert sorted(line for line in said if line.startswith(("child ran", "via "))) == expected["ran"]
        # The requests of different frames come in either order.
        with server.observed:
            assert sorted(server.asked) == expected["asked"]
            assert server.downloads == expected["downloads"]
        assert console == expected["console"]
