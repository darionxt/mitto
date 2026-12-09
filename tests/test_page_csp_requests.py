"""Tests of Content-Security-Policy at the requests that a Page starts, on two local servers.

Each case is a page whose policies, from header lines or a meta element, enforced or report-only, hold its requests as
they start to connect-src, script-src, style-src, img-src, worker-src and their fallbacks child-src, script-src and
default-src, object-src, and every fetch directive at once for a prefetch, or a page with none, the regression guard. Its
script starts requests to its own origin, {A}, and to another, {B}: fetch(), a keepalive fetch(), an XMLHttpRequest, a
synchronous one, an EventSource, sendBeacon() and a JSON module's import(); script elements of the parser and of a
script, with nonces, a hash of their integrity metadata and 'strict-dynamic', a module script and an import(); style
sheets, an @import and images of the parser and of a script, a data: image and an icon; workers of a URL, of a blob: URL
and of a module, and a worker whose own policy holds its fetch() and importScripts(); a prefetch; an object; an image
that the preload scanner finds while the parser waits; and the default favicon and an icon link's under a report-only
img-src, and an icon link whose relations name a touch icon too, in each order, each recorded in a profile of its own, as
Chrome's favicon service asks once for an origin. Other cases make WebSockets and WebTransports, of a window and of a
worker, whose constructors connect-src holds: what each constructor threw, a refused socket's url, readyState and events,
a refused transport's two rejected promises, and a page's uncaught rejection of one. A socket or transport that its
policy allows goes to /ws-open or /wt-open, which Chrome connects and the Page does not, a Known Gap, so what Chrome's
connection said and asked for there is left out. Redirect cases hold the requests' redirects to the policies: those of
fetch(), keepalive or not, XMLHttpRequests, an EventSource, sendBeacon(), scripts, a module's import, a style sheet and
images, to another origin and back, report-only, with a source's path; a worker's script, fetch() and importScripts();
a fetch() that a window borrows from another, held to the policies of the window it is called on; a JSON module of a
module worker, held to its creator's; and a keepalive fetch() that window.stop() lets go of, whose redirect, which the
server answers only once the page has stopped, is followed. Navigation cases hold frames' navigations to frame-src and
child-src, as they start and at each redirect, from header lines, report-only, a meta element that a script adds before
or while one waits on its redirect, an object's and an embed's, and frames under a srcdoc and an initial about:blank;
srcdoc frames that a script appends just before and just after it adds a meta element's form-action, whose forms'
submissions their policies as their navigations started hold, and a frame's about:blank and data: URL documents that
take their initiator's policies as they were before the frame's navigate event, whose listener adds a meta element's
form-action; a meta element's policy whose ignored directive name
holds a noncharacter, which a frame's violation names whole; forms' submissions to form-action, of the top-level frame
and of a frame, whose navigate event stays open, and of the top-level frame while the page parses, after a navigation
to the network that the submission cancels too, and from a frame that the page removes before the library refuses it; a blob: or
data: URL's, which the Page holds itself, with both directives at once; a mailto: URL's, of a form and of a frame, and
frames of a revoked blob: URL and of a data: URL that does not parse, which have no response to check again; keepalive requests, sendBeacon() and
fetchLater(), whose redirects Chrome's browser holds to connect-src; and the same frames, forms and keepalive requests
with no policy, the guard. The expected values in tests/data/csp_requests_cases.json, which holds each case's pages
too, are what headless Chrome for Testing 157.0.8103.79 gave for the same pages, the same twice: what each request came
to, the fields of each securitypolicyviolation event, the page's console lines, its uncaught errors where a case has
them, and the methods and paths that each origin was asked for, so that a request that a policy refuses never reaches a
server. Chrome's "Failed to load resource" lines, such as those of keepalive requests whose redirects its browser
refuses, are left out: DevTools alone hears them, as FrameConsole::DidFailLoading() keeps them in the console's storage,
no page's script sees them, and a Page logs none.
"""

from __future__ import annotations

import contextlib
import http.server
import json
import re
import threading
import time
from collections.abc import Generator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
# How long a case may go on saying more once it has found what Chrome did.
_SETTLE_SECONDS = 0.5
# How long a page that waits for other paths to be asked for waits at most.
_GATE_SECONDS = 10.0
# How long opening a page whose navigation form-action drops may take: much less than a timeout.
_DROP_SECONDS = 10.0
_DATA: dict[str, Any] = json.loads(
    (Path(__file__).parent / "data" / "csp_requests_cases.json").read_text(encoding="utf-8")
)
_CASES: dict[str, Any] = _DATA["cases"]
_AS_CHROME: dict[str, Any] = _DATA["record"]
# A blob: URL's UUID, which differs on each run.
_BLOB = re.compile(r"blob:http://\{A\}/[0-9a-f-]{36}")


class _Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self) -> None:
        assert isinstance(self.server, _Server)
        path = self.path.split("?")[0]
        if self.command == "GET":
            self.server.hit("GET", path)
        page = self.server.case["pages"].get(path)
        if page is None:
            self.send_error(404)
            return
        data = self.server.substitute(page.get("body", "")).encode("utf-8")
        # A gate that times out fails the case, which then has a hit that no record has, and answers nothing.
        if page.get("after_paths") and not self.server.wait_for_paths(page["after_paths"]):
            self.server.hit("GATE-TIMEOUT", path)
            self.send_error(504)
            return
        if page.get("hold_head_ms"):
            time.sleep(page["hold_head_ms"] / 1000)
        self.send_response(page.get("status", 200))
        for name, value in page.get("headers", []):
            self.send_header(name, self.server.substitute(value))
        if not any(name.lower() == "content-type" for name, _ in page.get("headers", [])):
            self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        if page.get("hold_ms"):
            self.wfile.flush()
            time.sleep(page["hold_ms"] / 1000)
        self.wfile.write(data)

    def do_POST(self) -> None:
        assert isinstance(self.server, _Server)
        self.rfile.read(int(self.headers.get("Content-Length") or 0))
        self.server.hit("POST", self.path.split("?")[0])
        self.do_GET()

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _Server(QuietServer):
    """Serves a case's pages, with {A} and {B} in their bodies and header lines named by the two origins.

    `hits` gathers, for both servers, which origin was asked for which method and path, and `seen` tells of each. A page
    with `after_paths` is answered once its origin has been asked for each of those paths.
    """

    def __init__(
        self,
        case: dict[str, Any],
        origins: dict[str, str],
        label: str,
        hits: set[tuple[str, str, str]],
        seen: threading.Condition,
    ) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.case = case
        self.origins = origins
        self.label = label
        self.hits = hits
        self.seen = seen

    def hit(self, method: str, path: str) -> None:
        with self.seen:
            self.hits.add((self.label, method, path))
            self.seen.notify_all()

    def wait_for_paths(self, paths: list[str]) -> bool:
        with self.seen:
            return self.seen.wait_for(
                lambda: all((self.label, "GET", path) in self.hits for path in paths), _GATE_SECONDS
            )

    def substitute(self, text: str) -> str:
        for placeholder, origin in self.origins.items():
            text = text.replace(placeholder, origin)
        return text


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@contextlib.contextmanager
def _page_of(
    case: dict[str, Any], timeout: float = _TIMEOUT_SECONDS
) -> Generator[tuple[Any, dict[str, str], set[tuple[str, str, str]]]]:
    """Open the page of `case` on {A}, beside {B}, waiting `timeout` seconds at most for it to stop loading, and give
    its Page, the two origins and what they were asked for."""
    origins: dict[str, str] = {}
    hits: set[tuple[str, str, str]] = set()
    seen = threading.Condition()
    servers = [_Server(case, origins, "{A}", hits, seen), _Server(case, origins, "{B}", hits, seen)]
    for server in servers:
        threading.Thread(target=server.serve_forever, daemon=True).start()
    origins["{A}"] = f"127.0.0.1:{servers[0].server_port}"
    origins["{B}"] = f"localhost:{servers[1].server_port}"
    try:
        with (
            mitto.Session() as session,
            session._open_page(  # pyright: ignore[reportPrivateUsage]
                f"http://{origins['{A}']}{case['start']}", timeout=timeout
            ) as page,
        ):
            yield page, origins, hits
    finally:
        for server in servers:
            server.shutdown()
            server.server_close()


def _out_of(page: Any) -> Any:
    """What the page's script wrote, or None before it has run, with each blob: URL's UUID as {uuid}."""
    found = page.evaluate("JSON.stringify(window.out ?? null)", timeout=_TIMEOUT_SECONDS)
    return json.loads(_BLOB.sub("blob:http://{A}/{uuid}", found))


def _as_recorded(text: str, origins: dict[str, str]) -> str:
    for placeholder, origin in origins.items():
        text = text.replace(origin, placeholder)
    return _BLOB.sub("blob:http://{A}/{uuid}", text)


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(_CASES))
def test_requests_hold_to_the_policy_as_chrome_s_do(name: str) -> None:
    expected = _AS_CHROME[name]
    events = len(expected["value"]["events"])
    with _page_of(_CASES[name]) as (page, origins, hits):
        # The case says when it is done; the violation events come later, from tasks.
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        found = _out_of(page)
        while (found is None or not found.get("done") or len(found["events"]) < events) and (
            time.monotonic() < deadline
        ):
            time.sleep(0.05)
            found = _out_of(page)
        # A request may reach a server after the page is done, such as a keepalive request's next hop.
        while not {tuple(hit) for hit in expected["hits"]} <= hits.copy() and time.monotonic() < deadline:
            time.sleep(0.05)
        time.sleep(_SETTLE_SECONDS)
        settled = _out_of(page)
        console = [[message.level, _as_recorded(message.text, origins)] for message in page.console_messages]
        # The default favicon, which Chrome's favicon service asked for in the first case of its record alone, as it
        # keeps it for the origin, is left out, but of the favicon cases, each recorded in a profile of its own.
        asked = sorted([list(hit) for hit in hits if hit[2] != "/favicon.ico" or name.startswith("favicon-")])
        uncaught = [_as_recorded(error.split("\n", 1)[0], origins) for error in page.uncaught_errors]
    assert settled == expected["value"]
    assert console == expected["console"]
    assert asked == expected["hits"]
    if "uncaught" in expected:
        assert uncaught == expected["uncaught"]


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(
    ("name", "reported"),
    [
        ("websocket-no-policy", ["new WebSocket"]),
        ("websocket-connect-none", []),
        ("webtransport-connect-self", ["new WebTransport"]),
        ("webtransport-connect-none", []),
    ],
)
def test_a_socket_that_its_policy_allows_reports_its_connection_as_a_known_gap(name: str, reported: list[str]) -> None:
    # A socket or a transport that passes its constructor's checks connects nothing, which the Page reports once for its
    # document; one that its policy refuses reports nothing, as it would not connect in Chrome either.
    with _page_of(_CASES[name]) as (page, _, _):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        found = _out_of(page)
        while (found is None or not found.get("done")) and time.monotonic() < deadline:
            time.sleep(0.05)
            found = _out_of(page)
        gaps = [gap for gap in page.known_gaps if gap in ("new WebSocket", "new WebTransport")]
    assert found is not None
    assert found.get("done")
    assert gaps == reported


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(
    "name",
    [
        "navigation-form-action-drop-start",
        "navigation-form-action-drop-redirect",
        "navigation-form-action-drop-blob",
        "navigation-form-action-drop-blob-after-network",
        "navigation-form-action-drop-removed-child",
    ],
)
def test_a_submission_that_form_action_drops_ends_the_wait_for_the_page_s_load(name: str) -> None:
    # The page's script submits a form to the top-level frame while the page parses, which aborts its document, whose
    # load event then never fires, and form-action refuses the navigation, as it starts or at its redirect in the
    # library, or as the Page checks a blob: URL itself, after a navigation to the network that it cancels in one case.
    # In another, a frame submits it while an image keeps the page from its load event, and the page removes the frame
    # before the library refuses it at its redirect. Chrome's browser hears that the page stopped loading once it drops the navigation, and so does the caller:
    # opening the Page returns well before its timeout.
    with _page_of(_CASES[name], timeout=_DROP_SECONDS) as (page, _, _):
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        found = _out_of(page)
        while (found is None or not found.get("done")) and time.monotonic() < deadline:
            time.sleep(0.05)
            found = _out_of(page)
    assert found is not None
    assert found == _AS_CHROME[name]["value"]
    assert "load" not in found["order"]
