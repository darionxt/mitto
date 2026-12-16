"""Tests of an iframe's csp attribute, CSP Embedded Enforcement, on a local server.

Each case is a page of one origin (A) that frames a child, of A or of another origin (B), whose element has a csp attribute,
or a frame under such a child. The child's response says its Content-Security-Policy and its Allow-CSP-From in its query.
The page logs its frames' load events and where they ended, and each child that runs says whether eval() ran and what its
origin is. The server keeps the Sec-Required-CSP line of each request for a child, and the names of the lines before it.
The expected values in tests/data/csp_embedded_enforcement_cases.json are what headless Chrome for Testing 157.0.8103.79
gave for the same pages, the same twice, with the console of every frame of the page.
"""

from __future__ import annotations

import contextlib
import html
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
    (Path(__file__).parent / "data" / "csp_embedded_enforcement_cases.json").read_text(encoding="utf-8")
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
# What a child says once it runs: its name, whether eval() ran, and its origin.
_SAY = (
    "<script>let ran; try { eval('1'); ran = 'eval ran'; } catch (e) { ran = 'eval refused'; }"
    "postMessage.call(parent, 'child ran NAME ' + ran + ' ' + self.origin, '*');</script>"
)
_REQUIRED = "script-src 'unsafe-inline'"
_Q = urllib.parse.quote


def _child_script(name: str) -> str:
    return _SAY.replace("NAME", name)


def _frame(host: str, query: str, csp: str | None = _REQUIRED, fid: str = "f") -> str:
    """An iframe of the page whose child is at `host`, A or B, with `query`, and whose csp attribute is `csp`."""
    attribute = "" if csp is None else f' csp="{csp}"'
    return (
        f"<iframe id={fid}{attribute} src='http://{{{host}}}/child?{query}'"
        f" onload=\"log('frame load {fid} ' + where(this))\"></iframe>"
    )


def _local_frame(source: str) -> str:
    """An iframe of the page with the required csp attribute and `source`, a srcdoc or a src."""
    return f'<iframe id=f csp="{_REQUIRED}" {source} onload="log(\'frame load f \' + where(this))"></iframe>'


# What a document between the page and a child says: what it hears, and its own frames' load events.
_MID_HEAD = (
    "<script>const log = (text) => postMessage.call(parent, 'via mid ' + text, '*');"
    "onmessage = ({data}) => log(data);"
    "const where = (frame) => { try { return frame.contentWindow.location.href.replace("
    "/^http:\\/\\/[^/]*/, ''); } catch (e) { return 'cross'; } };</script>"
)
_DATA_URL = "data:text/html," + _Q(_child_script("data"))
_BLOB_FRAME = (
    "<script>addEventListener('DOMContentLoaded', () => {"
    f"const f = document.createElement('iframe'); f.id = 'f'; f.setAttribute('csp', \"{_REQUIRED}\");"
    "f.onload = () => log('frame load f ' + where(f));"
    f"f.src = URL.createObjectURL(new Blob([{json.dumps(_child_script('blob')).replace('</', '<\\/')}],"
    " {type: 'text/html'}));"
    "document.body.append(f); });</script>"
)
# The frame goes to a second entry of its own origin once the page has loaded, as one that goes before replaces its
# entry, then back, with its element's csp attribute changed in between, so the traversal's request says the new one.
_TRAVERSAL_FRAME = (
    _frame("A", "name=first&acf=*&nostore=1", fid="f").replace(
        "onload=\"log('frame load f ' + where(this))\"", "onload='traverse(this)'"
    )
    + "<script>let loads = 0; const traverse = (f) => { loads++; log('frame load f ' + where(f));"
    " if (loads === 1) setTimeout(() => { f.src = '/child?name=second&acf=*&nostore=1'; }, 200);"
    " else if (loads === 2) setTimeout(() => {"
    " f.setAttribute('csp', \"script-src 'unsafe-inline'; img-src 'none'\"); f.contentWindow.history.back(); }, 200);"
    " };</script>"
)


# An invalid csp attribute leaves the element none, which the browser hears of only once the element tells it of its
# attributes again: the second navigation of the frame, which nothing in the element starts, takes the last valid one,
# and so does the third, unless the element's adauctionheaders came in a secure context between, or the second
# committed a document where the parent's renderer swaps in a new frame for it, as RenderDocument has it, for one in its
# own process, but not for one of another site, whose process swaps it.
def _invalid_csp_frame(host: str, second: str, adauctionheaders: bool = False) -> str:
    """The page's frame at `host`, whose csp attribute turns invalid after its first load.

    The page then navigates the frame by its name, which leaves the element as it is, to a child with `second` in its
    query, and, after the element's adauctionheaders comes if `adauctionheaders`, to a child that does not take the
    required policy: once the second has loaded, or a while after a 204, which commits nothing.

    The script comes before the frame: the parser may yield right after the frame, in Chrome as in a Page, and a frame
    that needs no server, as one of a javascript: URL, then loads before what follows it is there.
    """
    child = f"http://{{{host}}}/child?"
    third = (
        ("f.setAttribute('adauctionheaders', ''); " if adauctionheaders else "")
        + "setTimeout(() => { window.open('"
        + child
        + "name=third', 'fr'); }, 100);"
    )
    commits = "status=204" not in second
    return (
        "<script>let loads = 0; const step = (f) => { loads++; log('frame load f ' + where(f));"
        " if (loads === 1) setTimeout(() => { f.setAttribute('csp', \"img-src 'none', x\");"
        " window.open('"
        + child
        + "name=second&"
        + second
        + "', 'fr');"
        + ("" if commits else " setTimeout(() => { " + third + " }, 700);")
        + " }, 200);"
        + (" else if (loads === 2) setTimeout(() => { " + third + " }, 200);" if commits else "")
        + " };</script>"
        + _frame(host, "name=first&acf=*", fid="f")
        .replace("<iframe id=f", "<iframe id=f name=fr")
        .replace("onload=\"log('frame load f ' + where(this))\"", "onload='step(this)'")
    )


# How a frame's about:blank document holds its required policy: one that the frame commits as its element goes in
# and one that a later navigation commits.
_EVAL_IN = (
    "<script>const evalIn = (f) => { try { f.contentWindow.eval('1'); return 'eval ran'; }"
    " catch (e) { return 'eval refused'; } };</script>"
)
_ABOUT_BLANK_FRAMES = (
    _EVAL_IN
    + f'<iframe id=f csp="{_REQUIRED}"></iframe>'
    + f'<iframe id=g csp="{_REQUIRED}" src="about:blank"></iframe>'
    + f'<iframe id=h csp="{_REQUIRED}" src="about:blank"></iframe>'
    + "<script>log('initial f ' + evalIn(f)); log('initial g ' + evalIn(g));"
    " addEventListener('load', () => { log('loaded f ' + evalIn(f)); log('loaded g ' + evalIn(g));"
    " h.onload = () => log('navigated h ' + evalIn(h)); h.contentWindow.location.href = 'about:blank'; });</script>"
)
# Each case's markup of the page, with {A} and {B} for the two origins, and how long it waits after its load event.
_CASES: dict[str, tuple[str, int]] = {
    "blocked": (_frame("B", "name=blocked"), 1200),
    "blocked-same-origin": (_frame("A", "name=same"), 1200),
    "subsumed": (_frame("B", "name=subsumed&csp=" + _Q(_REQUIRED)), 1200),
    "subsumed-stricter": (
        _frame("B", "name=stricter&csp=" + _Q(_REQUIRED), csp="script-src 'unsafe-inline' 'unsafe-eval'"),
        1200,
    ),
    "not-subsumed": (_frame("B", "name=looser&csp=" + _Q("script-src 'unsafe-inline' 'unsafe-eval'")), 1200),
    "report-only": (_frame("B", "name=ro&cspro=" + _Q(_REQUIRED)), 1200),
    "allow-star": (_frame("B", "name=star&acf=*"), 1200),
    "allow-origin": (_frame("B", "name=origin&acf=" + _Q("http://{A}")), 1200),
    "allow-origin-path": (_frame("B", "name=path&acf=" + _Q("http://{A}/some/path")), 1200),
    "allow-other-origin": (_frame("B", "name=other&acf=" + _Q("http://{B}")), 1200),
    "allow-invalid": (_frame("B", "name=invalid&acf=nonsense"), 1200),
    "allow-invalid-subsumed": (_frame("B", "name=invsub&acf=nonsense&csp=" + _Q(_REQUIRED)), 1200),
    "srcdoc": (_local_frame(f'srcdoc="{html.escape(_child_script("srcdoc"))}"'), 1200),
    "data": (_local_frame(f"src='{_DATA_URL}'"), 1200),
    "blob": (_BLOB_FRAME, 1200),
    "attribute-report-uri": (
        _frame("B", "name=reporturi&acf=*", csp="script-src 'unsafe-inline'; report-uri /r"),
        1200,
    ),
    "attribute-not-parsed": (_frame("B", "name=notparsed&acf=*", csp="script-src 'unsafe-inline'é"), 1200),
    "nested": (_frame("B", "name=mid&acf=*&mid=" + _Q(_frame("A", "name=inner&acf=*", csp=None, fid="g"))), 1500),
    "nested-subsumed": (
        _frame(
            "B",
            "name=mid&acf=*&mid="
            + _Q(_frame("A", "name=inner&acf=*", csp="script-src 'unsafe-inline'; img-src 'none'", fid="g")),
        ),
        1500,
    ),
    "nested-not-subsumed": (
        _frame("B", "name=mid&acf=*&mid=" + _Q(_frame("A", "name=inner&acf=*", csp="img-src *", fid="g"))),
        1500,
    ),
    "nested-own-policy": (
        _frame("B", "name=mid&acf=*&mid=" + _Q(_frame("A", "name=inner&csp=" + _Q(_REQUIRED), csp=None, fid="g"))),
        1500,
    ),
    "redirect": (_frame("B", "name=redirect&redirect=1&acf=*"), 1200),
    "traversal": (_TRAVERSAL_FRAME, 2500),
    # Chrome checks the response before it decides that it makes no document: one that it blocks commits an error page.
    "no-content": (_frame("B", "name=nocontent&status=204"), 1200),
    "no-content-allowed": (_frame("B", "name=nocontentok&status=204&acf=*"), 1200),
    "download": (_frame("B", "name=download&attach=1"), 1200),
    # What the check deferred goes to the error page that a later check commits too.
    "allow-invalid-then-xfo": (_frame("B", "name=invxfo&acf=nonsense&xfo=DENY&csp=" + _Q(_REQUIRED)), 1200),
    # A page whose response sandboxes its origin gives its srcdoc's required policy an opaque 'self'. The srcdoc's own
    # origin, which a Page leaves the page's (Known Gap), is not looked at.
    "sandboxed-parent-srcdoc": (
        '<iframe csp="img-src \'self\'" srcdoc="'
        + html.escape(
            "<img src='http://{A}/pixel' onload=\"parent.postMessage('child ran img loaded', '*')\""
            " onerror=\"parent.postMessage('child ran img refused', '*')\">"
        )
        + '" onload="log(\'frame load srcdoc\')"></iframe>',
        1200,
    ),
}
_CASES["invalid-kept"] = (_invalid_csp_frame("A", "acf=*&status=204"), 2000)
_CASES["invalid-then-adauctionheaders"] = (_invalid_csp_frame("A", "acf=*&status=204", adauctionheaders=True), 2000)
_CASES["invalid-then-commit"] = (_invalid_csp_frame("A", "acf=*"), 2000)
_CASES["invalid-then-commit-cross-site"] = (_invalid_csp_frame("B", "acf=*"), 2000)
# A frame of another site that turns to a srcdoc, of its parent's origin, swaps into the parent's process.
_CASES["invalid-then-srcdoc-cross-site"] = (
    _invalid_csp_frame("B", "acf=*").replace(
        "window.open('http://{B}/child?name=second&acf=*', 'fr');", "f.srcdoc = '<p>srcdoc</p>';"
    ),
    2000,
)
# A change of the element's src after its csp attribute turned invalid navigates the frame before the element tells the
# browser of its attributes again, as Blink's ParseAttribute() has it, so that navigation takes the last valid one, and
# the next, which a later change of its src starts, none.
_CASES["invalid-then-src"] = (
    _frame("A", "name=first&acf=*", fid="f").replace(
        "onload=\"log('frame load f ' + where(this))\"", "onload='step(this)'"
    )
    + "<script>let loads = 0; const step = (f) => { loads++; log('frame load f ' + where(f));"
    " if (loads === 1) setTimeout(() => { f.setAttribute('csp', \"img-src 'none', x\");"
    " f.src = 'http://{A}/child?name=second&acf=*'; }, 200);"
    " else if (loads === 2) setTimeout(() => { f.src = 'http://{A}/child?name=third&acf=*'; }, 200); };</script>",
    2000,
)
# A javascript: URL's result takes the place of the frame's initial about:blank in the renderer alone, and the frame's
# next document, which the browser commits, still tells it of the element's attributes again, as Chrome's does.
_CASES["invalid-after-javascript-url"] = (
    _invalid_csp_frame("A", "acf=*").replace(
        "src='http://{A}/child?name=first&acf=*'", "src=\"javascript:'<p>first</p>'\""
    ),
    2000,
)
_CASES["about-blank"] = (_ABOUT_BLANK_FRAMES, 600)
# A form's POST to a frame sends the required policy after its Origin.
_CASES["form-post"] = (
    '<iframe id=f name=t csp="' + _REQUIRED + '" onload="log(\'frame load f \' + where(this))"></iframe>'
    "<form method=post target=t action='http://{B}/child?name=post&acf=*'><input name=a value=1></form>"
    "<script>document.forms[0].submit();</script>",
    1200,
)
# The lines of a case that may swap places with each other, as Chrome's come in either order. The form's task, which
# starts the frame's navigation, races the end of the page's parsing, in Chrome as in a Page: once it runs first, the
# page's load waits for the frame's.
_EITHER_ORDER = {"form-post": frozenset({"parent load", "frame load f cross"})}
# A srcdoc whose required policy sandboxes its origin has an opaque origin, which an Allow-CSP-From of the page's
# origin does not name, so its frame, which takes its required policy, is blocked. The srcdoc's own origin, which a Page
# leaves the page's (Known Gap), is not looked at.
_CASES["sandboxed-srcdoc-nested"] = (
    '<iframe csp="'
    + _REQUIRED
    + '; sandbox allow-scripts" srcdoc="'
    + html.escape(_MID_HEAD + _frame("B", "name=deep&acf=" + _Q("http://{A}"), csp=None, fid="g"))
    + '" onload="log(\'frame load srcdoc\')"></iframe>',
    1500,
)
# The lines of the page's own response.
_PAGE_LINES = {"sandboxed-parent-srcdoc": [("Content-Security-Policy", "sandbox allow-scripts")]}
_PIXEL = bytes.fromhex("47494638396101000100800000000000ffffff21f90401000000002c00000000010001000002024401003b")


class _Server(QuietServer):
    """Serves the cases, and keeps what each request for a child said of its required policy."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.asked: list[list[Any]] = []
        self.a = f"127.0.0.1:{self.server_port}"
        self.b = f"localhost:{self.server_port}"

    def fill(self, text: str) -> str:
        return text.replace("{A}", self.a).replace("{B}", self.b)

    def clean(self, text: str) -> str:
        return text.replace(self.a, "{A}").replace(self.b, "{B}")


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        path, _, query = self.path.partition("?")
        q = {key: values[0] for key, values in urllib.parse.parse_qs(query, keep_blank_values=True).items()}
        lines: list[tuple[str, str]] = []
        status = 200
        content_type = "text/html; charset=utf-8"
        if path == "/child":
            names = list(self.headers.keys())
            required = self.headers.get("Sec-Required-CSP")
            before = names[: names.index("Sec-Required-CSP")] if required is not None else []
            self.server.asked.append([self.server.clean(self.headers["Host"]), q.get("name", ""), required, before])
            if "csp" in q:
                lines.append(("Content-Security-Policy", q["csp"]))
            if "cspro" in q:
                lines.append(("Content-Security-Policy-Report-Only", q["cspro"]))
            if "acf" in q:
                lines.append(("Allow-CSP-From", self.server.fill(q["acf"])))
            if "nostore" in q:
                lines.append(("Cache-Control", "no-store"))
            if "xfo" in q:
                lines.append(("X-Frame-Options", q["xfo"]))
            if "attach" in q:
                lines.append(("Content-Disposition", "attachment"))
            status = int(q.get("status", "200"))
            if "redirect" in q:
                status = 302
                after = urllib.parse.urlencode({k: v for k, v in q.items() if k != "redirect"} | {"name": "after"})
                lines.append(("Location", "/child?" + after))
                body = ""
            elif "mid" in q:
                body = "<!doctype html>" + _MID_HEAD + self.server.fill(q["mid"])
            elif status == 204:
                body = ""
            else:
                body = "<!doctype html>" + _child_script(q.get("name", ""))
        elif path[1:] in _CASES:
            markup, wait = _CASES[path[1:]]
            lines = _PAGE_LINES.get(path[1:], [])
            body = _HEAD.replace("WAIT", str(wait)) + self.server.fill(markup)
        elif path == "/pixel":
            body = ""
            content_type = "image/gif"
        else:
            status = 404
            body = ""
        data = _PIXEL if path == "/pixel" else body.encode()
        self.send_response(status)
        for name, value in lines:
            self.send_header(name, value)
        if status != 204:
            self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self) -> None:
        self.rfile.read(int(self.headers.get("Content-Length") or 0))
        self.do_GET()

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


def _in_either_order(lines: list[str], either: frozenset[str]) -> tuple[list[str | None], list[str]]:
    """`lines` with a blank for each line of `either`, which may take another's place, and those lines, sorted."""
    return [None if line in either else line for line in lines], sorted(line for line in lines if line in either)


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
def test_a_frame_s_csp_attribute_is_held_to_as_chrome_holds_it(name: str) -> None:
    expected = _AS_CHROME[name]
    with _page_of(name) as (page, server):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
            assert time.monotonic() < deadline
            time.sleep(0.05)
        said = [server.clean(line) for line in page.evaluate("said", timeout=_TIMEOUT_SECONDS)]
        console = sorted(server.clean(message.text) for message in page.console_messages)
        # What a child or a frame under one says comes before or after its frame's load event, as its own load ends.
        either = _EITHER_ORDER.get(name, frozenset[str]())
        page_said = [line for line in said if not line.startswith(("child ran", "via "))]
        assert _in_either_order(page_said, either) == _in_either_order(expected["said"], either)
        assert sorted(line for line in said if line.startswith(("child ran", "via "))) == expected["ran"]
        assert server.asked == expected["asked"]
        assert console == expected["console"]
