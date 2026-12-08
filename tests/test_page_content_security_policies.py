"""Tests of the Content-Security-Policies that a document or a worker holds, on a local server.

Each case is a page whose response's header lines, meta elements, frames or workers give it policies, most of which the
parser finds something wrong in, and the consoles of its documents and workers say what as each takes them. The expected
values in tests/data/csp_policies_cases.json are what headless Chrome for Testing 157.0.8103.79 gave for the same pages,
the same twice, without DevTools' copies of a worker's messages on its page and what the favicon's request gave, but for
the report of its download that a report-only policy makes, which the two report-only nonce cases hold, each recorded
again in a profile of its own, as Chrome's favicon service asks once for an origin. The nonce cases log what a data:
frame under a local document of a page with a policy reads of its script's nonce.
"""

from __future__ import annotations

import contextlib
import http.server
import json
import threading
import time
from collections.abc import Generator
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
# How long a case may go on saying more once it has said as much as Chrome did.
_SETTLE_SECONDS = 0.5
_AS_CHROME: dict[str, Any] = json.loads(
    (Path(__file__).parent / "data" / "csp_policies_cases.json").read_text(encoding="utf-8")
)["record"]
_HEAD = "<!doctype html><html><head>"
_START = "<script>console.log('page start')</script>"
_PARENT_CSP = (("Content-Security-Policy", "img-src 'parent-err'"),)
_SCRIPT = ("Content-Type", "text/javascript")
_LATE_META = (
    "const m=document.createElement('meta');m.httpEquiv='Content-Security-Policy';m.content=\"img-src 'late-meta'\";"
    "document.head.appendChild(m);console.log('meta added');"
)


@dataclass(frozen=True)
class _Response:
    """What a path answers: its body, its header lines, and whether the body waits until the test releases it."""

    body: str
    lines: tuple[tuple[str, str], ...] = ()
    held: bool = False


@dataclass(frozen=True)
class _Case:
    """The responses of a case, by path, whose page is /p.

    Attributes:
        responses: What each path answers.
        ordered: Whether one document says it all, in an order that holds. The messages of several documents or workers
            interleave as their tasks run.
    """

    responses: dict[str, _Response]
    ordered: bool = True


def _page(body: str, *lines: tuple[str, str]) -> dict[str, _Response]:
    return {"/p": _Response(_HEAD + body, lines)}


def _nonce_data_url(label: str) -> str:
    """A data: URL whose script logs what its nonce attribute and its nonce say."""
    return (
        f"data:text/html,<script nonce=abc>console.log('{label} attr=['+document.currentScript.getAttribute('nonce')"
        "+'] prop=['+document.currentScript.nonce+']')</script>"
    )


def _nonce_under_srcdoc(head: str = "") -> str:
    """A page body whose srcdoc frame has a data: frame of _nonce_data_url()."""
    url = _nonce_data_url("srcdoc data").replace("<", "&lt;").replace(">", "&gt;")
    return (
        _START + head + f'</head><body><iframe srcdoc="<iframe src=&quot;{url}&quot;></iframe>"></iframe></body></html>'
    )


def _nonce_under_blank() -> str:
    """A page body whose about:blank frame's document adds a data: frame of _nonce_data_url()."""
    url = _nonce_data_url("blank data").replace("</script>", "<\\/script>")
    return (
        _START
        + "</head><body><iframe id=b></iframe><script>const d=b.contentDocument;const f=d.createElement('iframe');"
        f'f.src="{url}";d.body.appendChild(f);</script></body></html>'
    )


_CASES: dict[str, _Case] = {
    "header-errors": _Case(
        _page(
            _START + "</head><body>b<script>console.log('page end')</script></body></html>",
            ("Content-Security-Policy", "foo bar; script-src 'self' 'unsafe-inline' 'wrong'; img-src 'none' x"),
        )
    ),
    "header-two-lines-commas": _Case(
        _page(
            _START + "</head></html>",
            ("Content-Security-Policy", "script-src 'unsafe-inline' 'nope1', style-src 'nope2'"),
            ("Content-Security-Policy", "img-src 'nope3'"),
            ("Content-Security-Policy-Report-Only", "sandbox; upgrade-insecure-requests; img-src 'nope4'"),
        )
    ),
    "meta-head": _Case(
        _page(
            _START
            + "<meta http-equiv='Content-Security-Policy' content=\"img-src 'nope'; frame-ancestors 'none'; report-uri"
            " /r; sandbox; foo\"><script>console.log('after meta')</script></head></html>"
        )
    ),
    "meta-report-only": _Case(
        _page(
            _START + "<meta http-equiv='Content-Security-Policy-Report-Only' content=\"img-src 'none'\">"
            "<script>console.log('after meta')</script></head></html>"
        )
    ),
    "meta-outside-head": _Case(
        _page(
            _START + "</head><body><meta http-equiv='Content-Security-Policy' content=\"img-src 'nope'\">"
            "<script>console.log('after meta')</script></body></html>"
        )
    ),
    "meta-dynamic": _Case(
        _page(
            _START
            + "</head><body><script>const m=document.createElement('meta');m.httpEquiv='content-security-policy';"
            "m.content=\"img-src 'dyn'\";document.head.appendChild(m);console.log('after dynamic');"
            "const n=document.createElement('meta');n.httpEquiv='Content-Security-Policy';n.content=\"img-src 'body'\";"
            "document.body.appendChild(n);console.log('after body');</script></body></html>"
        )
    ),
    "meta-attr-change": _Case(
        _page(
            _START + "<meta id=m http-equiv='refresh-not' content=\"img-src 'first'\"></head><body><script>"
            "m.httpEquiv='Content-Security-Policy';console.log('after equiv');m.content=\"img-src 'second'\";"
            "console.log('after content')</script></body></html>"
        )
    ),
    "meta-detached-doc": _Case(
        _page(
            _START + "</head><body><script>const d=document.implementation.createHTMLDocument('x');"
            "const m=d.createElement('meta');m.httpEquiv='Content-Security-Policy';m.content=\"img-src 'detached'\";"
            "d.head.appendChild(m);console.log('after detached');const t=document.createElement('template');"
            't.innerHTML="<meta http-equiv=Content-Security-Policy content=\\"img-src \'tmpl\'\\">";'
            "console.log('after template')</script></body></html>"
        )
    ),
    "meta-in-svg-head": _Case(
        _page(
            _START + "</head><body><script>const h=document.createElementNS('http://www.w3.org/1999/xhtml','head');"
            "document.body.appendChild(h);const m=document.createElement('meta');m.httpEquiv='Content-Security-Policy';"
            "m.content=\"img-src 'second-head'\";h.appendChild(m);console.log('after second head')</script></body></html>"
        )
    ),
    "header-then-meta": _Case(
        _page(
            _START + "<meta http-equiv='Content-Security-Policy' content=\"img-src 'meta'\">"
            "<script>console.log('after meta')</script></head></html>",
            ("Content-Security-Policy", "img-src 'hdr'"),
        )
    ),
    "srcdoc-about-inherit": _Case(
        _page(
            _START + "</head><body><iframe srcdoc=\"<script>console.log('srcdoc ran')</script>\"></iframe>"
            "<iframe id=b></iframe><script>b.contentDocument.write(\"<script>console.log('blank ran')<\\/script>\");"
            "b.contentDocument.close();console.log('page end')</script></body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    "blank-only": _Case(
        _page(
            _START + "</head><body><iframe id=b></iframe><script>console.log('page end')</script></body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    "srcdoc-only": _Case(
        _page(
            _START + "</head><body><iframe srcdoc=\"<script>console.log('srcdoc ran')</script>\"></iframe>"
            "<script>console.log('page end')</script></body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    "blank-src": _Case(
        _page(
            _START
            + "</head><body><iframe src=about:blank></iframe><script>console.log('page end')</script></body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    "blank-write": _Case(
        _page(
            _START + "</head><body><iframe id=b></iframe><script>console.log('before write');"
            "b.contentDocument.write(\"<script>console.log('blank ran')<\\/script>\");b.contentDocument.close();"
            "console.log('page end')</script></body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    "js-url": _Case(
        _page(
            _START + "</head><body><iframe id=j></iframe><script>console.log('before js');"
            "j.src=\"javascript:'<script>console.log(1+1)<\\/script>'\";console.log('page end')</script></body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    # A policy that a pagehide listener adds to the document that a javascript: URL's result replaces, which the new
    # document keeps.
    "js-url-pagehide-meta": _Case(
        _page(
            _START + "</head><body><iframe id=j></iframe><script>const add=(t)=>{const d=j.contentDocument;"
            "const m=d.createElement('meta');m.httpEquiv='Content-Security-Policy';m.content=\"img-src '\"+t+\"'\";"
            "d.head.appendChild(m);console.log('added '+t)};"
            "j.contentWindow.addEventListener('pagehide',()=>add('in-pagehide'));"
            "j.src=\"javascript:'<script>console.log(1+1)<\\\\/script>'\";console.log('page end')</script></body></html>"
        ),
        ordered=False,
    ),
    "data-frame-inherit": _Case(
        _page(
            _START + "</head><body><iframe src=\"data:text/html,<script>console.log('data ran')</script>\"></iframe>"
            "</body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    "network-frame": _Case(
        _page(_START + "</head><body><iframe src=/c></iframe></body></html>", *_PARENT_CSP)
        | {
            "/c": _Response(
                "<!doctype html><script>console.log('child ran')</script>",
                (("Content-Security-Policy", "img-src 'child-err'"),),
            )
        },
        ordered=False,
    ),
    "xfo-invalid-and-csp": _Case(
        _page(_START + "</head><body><iframe src=/c></iframe></body></html>")
        | {
            "/c": _Response(
                "<!doctype html><script>console.log('child ran')</script>",
                (("X-Frame-Options", "bogus"), ("Content-Security-Policy", "img-src 'child-err'")),
            )
        },
        ordered=False,
    ),
    "worker-response-csp": _Case(
        _page(
            _START + "</head><body><script>const w=new Worker('/w.js');"
            "w.onmessage=e=>console.log('from worker '+e.data)</script></body></html>"
        )
        | {
            "/w.js": _Response(
                "postMessage('hi')",
                (_SCRIPT, ("Content-Security-Policy", "img-src 'worker-err'; connect-src 'self' bogus^")),
            )
        },
        ordered=False,
    ),
    "worker-network-under-csp": _Case(
        _page(
            _START + "</head><body><script>const w=new Worker('/w.js');"
            "w.onmessage=e=>console.log('from worker '+e.data)</script></body></html>",
            *_PARENT_CSP,
        )
        | {"/w.js": _Response("postMessage('hi')", (_SCRIPT, ("Content-Security-Policy", "img-src 'worker-err'")))},
        ordered=False,
    ),
    "module-worker-under-csp": _Case(
        _page(
            _START + "</head><body><script>const w=new Worker('/w.js',{type:'module'});"
            "w.onmessage=e=>console.log('from worker '+e.data)</script></body></html>",
            *_PARENT_CSP,
        )
        | {"/w.js": _Response("postMessage('hi')", (_SCRIPT, ("Content-Security-Policy", "img-src 'worker-err'")))},
        ordered=False,
    ),
    "worker-blob-inherit": _Case(
        _page(
            _START + "</head><body><script>const u=URL.createObjectURL(new Blob([\"postMessage('blob hi')\"],"
            "{type:'text/javascript'}));const w=new Worker(u);w.onmessage=e=>console.log('from worker '+e.data)</script>"
            "</body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    "data-worker": _Case(
        _page(
            _START + "</head><body><script>const w=new Worker(\"data:text/javascript,postMessage('data hi')\");"
            "w.onmessage=e=>console.log('from worker '+e.data)</script></body></html>",
            *_PARENT_CSP,
        ),
        ordered=False,
    ),
    # A policy that a meta element adds as the worker's script loads, which the worker takes too.
    "worker-blob-then-meta": _Case(
        _page(
            _START + "</head><body><script>const u=URL.createObjectURL(new Blob([\"postMessage('blob hi')\"],"
            "{type:'text/javascript'}));const w=new Worker(u);w.onmessage=e=>console.log('from worker '+e.data);"
            + _LATE_META
            + "</script></body></html>"
        ),
        ordered=False,
    ),
    "worker-network-then-meta": _Case(
        _page(
            _START + "</head><body><script>const w=new Worker('/w.js');"
            "w.onmessage=e=>console.log('from worker '+e.data);" + _LATE_META + "</script></body></html>"
        )
        | {"/w.js": _Response("postMessage('hi')", (_SCRIPT,))},
        ordered=False,
    ),
    # A meta element in the document of a removed frame, whose window has no console.
    "detached-frame-meta": _Case(
        _page(
            _START + "</head><body><iframe id=f></iframe><script>const d=f.contentDocument;f.remove();"
            "const a=d.createElement('meta');a.httpEquiv='Content-Security-Policy';a.content=\"img-src 'gone-body'\";"
            "d.body.appendChild(a);const b=d.createElement('meta');b.httpEquiv='Content-Security-Policy';"
            "b.content=\"img-src 'gone-head'\";d.head.appendChild(b);console.log('page end')</script></body></html>"
        )
    ),
    # The parser's messages as a document commits: after its permissions policy's, before the sandbox's warning.
    "order-network-frame": _Case(
        _page(_START + "</head><body><iframe sandbox='allow-scripts allow-same-origin' src=/c></iframe></body></html>")
        | {
            "/c": _Response(
                "<!doctype html><script>console.log('child ran')</script>",
                (("Content-Security-Policy", "img-src 'child-err'"), ("Permissions-Policy", "bogus-feature=()")),
            )
        }
    ),
    "order-top": _Case(
        _page(
            _START + "</head></html>",
            ("Content-Security-Policy", "img-src 'top-err'"),
            ("Permissions-Policy", "bogus-feature=()"),
        )
    ),
    "order-srcdoc": _Case(
        _page(
            _START + "</head><body><iframe sandbox='allow-scripts allow-same-origin' "
            "srcdoc=\"<script>console.log('srcdoc ran')</script>\"></iframe></body></html>",
            *_PARENT_CSP,
        )
    ),
    # Header lines of bytes that are not UTF-8, which a document's message quotes as Blink's String::FromUTF8() takes the
    # network service's, and a worker's as Latin-1.
    "header-invalid-utf8": _Case(
        _page(_START + "</head></html>", ("Content-Security-Policy", "f\xffo; img-src 'x\xff'"))
    ),
    "header-utf8-name": _Case(
        _page(_START + "</head></html>", ("Content-Security-Policy", "f\xc3\xa9o; img-src 'ok'"))
    ),
    "worker-invalid-utf8": _Case(
        _page(
            _START + "</head><body><script>const w=new Worker('/w.js');"
            "w.onmessage=e=>console.log('from worker '+e.data)</script></body></html>"
        )
        | {"/w.js": _Response("postMessage('hi')", (_SCRIPT, ("Content-Security-Policy", "b\xffr")))},
        ordered=False,
    ),
    # A header's policy hides the nonces of elements, in a document that inherits it too, a report-only one as well.
    "nonce-data-under-srcdoc": _Case(
        _page(_nonce_under_srcdoc(), ("Content-Security-Policy-Report-Only", "img-src 'none'")), ordered=False
    ),
    "nonce-data-under-blank": _Case(
        _page(_nonce_under_blank(), ("Content-Security-Policy-Report-Only", "img-src 'none'")), ordered=False
    ),
    "nonce-data-under-srcdoc-enforced": _Case(
        _page(_nonce_under_srcdoc(), ("Content-Security-Policy", "img-src 'none'")), ordered=False
    ),
    "nonce-data-under-srcdoc-meta": _Case(
        _page(_nonce_under_srcdoc("<meta http-equiv=Content-Security-Policy content=\"img-src 'none'\">")),
        ordered=False,
    ),
    "nonce-data-no-policy": _Case(_page(_nonce_under_srcdoc()), ordered=False),
}
# A worker whose script's body waits, under a page with a policy.
_HELD_WORKER_BODY = _page(
    _START + "</head><body><script>const w=new Worker('/w.js');w.onmessage=e=>console.log('from worker '+e.data);"
    "setTimeout(()=>console.log('tick'),1000)</script></body></html>",
    *_PARENT_CSP,
) | {"/w.js": _Response("postMessage('hi')", (_SCRIPT,), held=True)}
# What SecurityPolicyViolationEvent's constructors make, of an empty page.
_EVENT_SCRIPT = """(() => {
  const out = {};
  try { new SecurityPolicyViolationEvent('x'); out.noinit = 'made'; } catch (e) { out.noinit = String(e); }
  try { new SecurityPolicyViolationEvent('x', {}); out.empty = 'made'; } catch (e) { out.empty = String(e); }
  const req = {violatedDirective: 'img-src', effectiveDirective: 'img-src', originalPolicy: 'img-src none', disposition: 'enforce'};
  try { new SecurityPolicyViolationEvent('x', {violatedDirective: 'a'}); out.partial = 'made'; } catch (e) { out.partial = String(e); }
  const e = new SecurityPolicyViolationEvent('securitypolicyviolation', {...req, bubbles: true, composed: true, blockedURI: 'https://x/', documentURI: 'd', referrer: 'r', sourceFile: 's', statusCode: 7, lineNumber: 3, columnNumber: 4, sample: 'smp'});
  for (const k of ['type','bubbles','cancelable','composed','documentURI','referrer','blockedURI','violatedDirective','effectiveDirective','originalPolicy','sourceFile','sample','disposition','statusCode','lineNumber','columnNumber']) out[k] = e[k];
  const d = new SecurityPolicyViolationEvent('y', req);
  out.defaults = [d.documentURI, d.referrer, d.blockedURI, d.sourceFile, d.sample, d.statusCode, d.lineNumber, d.columnNumber, d.bubbles, d.composed];
  try { new SecurityPolicyViolationEvent('z', {...req, disposition: 'bogus'}); } catch (e2) { out.baddisp = String(e2); }
  out.proto = Object.getOwnPropertyNames(SecurityPolicyViolationEvent.prototype).sort().join(',');
  return JSON.stringify(out);
})()"""


class _Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        response = self.server.responses.get(self.path)
        if response is None:
            self.send_error(404)
            return
        data = response.body.encode()
        self.send_response(200)
        for name, value in response.lines:
            self.send_header(name, value)
        if not any(name == "Content-Type" for name, _ in response.lines):
            self.send_header("Content-Type", "text/html")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        if response.held:
            self.wfile.flush()
            self.server.release.wait(_TIMEOUT_SECONDS)
        self.wfile.write(data)

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _Server(QuietServer):
    """Serves the responses of a case."""

    def __init__(self, responses: dict[str, _Response]) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.responses = responses
        self.a = f"127.0.0.1:{self.server_port}"
        # Set once a held body may go.
        self.release = threading.Event()


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@contextlib.contextmanager
def _page_of(responses: dict[str, _Response]) -> Generator[tuple[Any, _Server]]:
    """Open /p of `responses` and give its Page and the server."""
    server = _Server(responses)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with (
            mitto.Session() as session,
            session._open_page(f"http://{server.a}/p", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            yield page, server
    finally:
        server.release.set()
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_the_consoles_of_a_page_say_what_the_parser_of_its_policies_found_as_chrome_s_do(name: str) -> None:
    case = _CASES[name]
    expected = [tuple(message) for message in _AS_CHROME[name]["console"]]
    with _page_of(case.responses) as (page, server):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        while len(page.console_messages) < len(expected):
            assert time.monotonic() < deadline
            time.sleep(0.05)
        time.sleep(_SETTLE_SECONDS)
        said = [(message.level, message.text.replace(server.a, "{A}")) for message in page.console_messages]
    if case.ordered:
        assert said == expected
    else:
        assert sorted(said) == sorted(expected)


@pytest.mark.usefixtures("page_program")
def test_a_worker_says_its_creator_s_policies_before_its_script_s_body_comes() -> None:
    """The worker's console hears its outside settings' policies as its script's load starts, as Chrome's did while
    the body waited, before the test lets the body go."""
    expected = [tuple(message) for message in _AS_CHROME["worker-held-body"]["console"]]
    parent_error = expected[0]
    with _page_of(_HELD_WORKER_BODY) as (page, server):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        # The page's own message, then the worker's.
        while [(message.level, message.text) for message in page.console_messages].count(parent_error) < 2:
            assert time.monotonic() < deadline
            time.sleep(0.05)
        server.release.set()
        while len(page.console_messages) < len(expected):
            assert time.monotonic() < deadline
            time.sleep(0.05)
        time.sleep(_SETTLE_SECONDS)
        said = [(message.level, message.text) for message in page.console_messages]
    assert sorted(said) == sorted(expected)


@pytest.mark.usefixtures("page_program")
def test_a_security_policy_violation_event_is_made_as_chrome_makes_it() -> None:
    with _page_of({"/p": _Response(_HEAD + "</head></html>")}) as (page, _):
        made = json.loads(page.evaluate(_EVENT_SCRIPT, timeout=_TIMEOUT_SECONDS))
    assert made == _AS_CHROME["spv-event"]["value"]
