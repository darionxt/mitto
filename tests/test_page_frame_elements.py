"""What the navigations of a frame element's frame ask for, from a frameset and from a body, on a local server.

A frame element's frame goes to the destination frame, as Chrome's NavigationRequest takes it from the element that holds
the frame, whoever starts the navigation and whatever it goes through. The requests here are what headless Chrome for
Testing 157.0.8103.79 made for the same pages.
"""

import http.server
import threading
import urllib.parse
from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import PurePosixPath
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT = 60
# How long a page has to show that it asks for nothing more once all that Chrome asked for has come.
_GRACE_SECONDS = 0.2


@dataclass(frozen=True, slots=True, order=True)
class Asked:
    """A navigation's request. "A" stands for the page's origin, and "B" for the other site's.

    Attributes:
        where: Its method and its URL.
        destination: Its Sec-Fetch-Dest.
        site: Its Sec-Fetch-Site.
        referer: Its Referer.
        posted: Its Origin, its Content-Type and its body, if it is a POST.
        cache: Its Cache-Control, if it has any.
        user: Its Sec-Fetch-User, if it has any.
    """

    where: str
    destination: str
    site: str
    referer: str
    posted: tuple[str, ...] = ()
    cache: str = ""
    user: str = ""


@dataclass(frozen=True, slots=True)
class Case:
    """What a page does once it has loaded, and which navigations its frames then make, the first ones too.

    Attributes:
        script: What it does, with `a` as the window of its first frame.
        asks: The requests beside those of the frames' first documents.
        body: What it has in place of a frameset of two frames, "a" of its origin and "b" of the other site.
    """

    script: str
    asks: tuple[Asked, ...]
    body: str | None = None


_FORM = "application/x-www-form-urlencoded"
_IN_A = 'a.document.body.innerHTML = `{}`; a.document.querySelector("a, form")'
_LOADED = """const frame = document.querySelector("frame, iframe");
        const loaded = () => new Promise((resolve) => frame.addEventListener("load", resolve, {once: true}));"""
_GOES_BACK = (
    _LOADED
    + ' setTimeout(async () => { frames[0].location = "/next"; await loaded(); setTimeout(() => history.back()); });'
)
# The fetch() of a response of no-store keeps the page out of the back/forward cache.
_LEAVES_ONCE = (
    _LOADED.replace("{", "{{").replace("}", "}}")
    + """ setTimeout(async () => {{
          if (sessionStorage.left) return;
          sessionStorage.left = 1;
          await (await fetch("/kept-out")).text();
          {first}
          setTimeout(() => {{ location = "/goes-back"; }});
        }});"""
)

CASES = {
    "load": Case("", ()),
    "location": Case('a.location = "/next"', (Asked("GET A/next", "frame", "same-origin", "A/location"),)),
    "src": Case(
        'document.querySelector("frame").src = "/next"', (Asked("GET A/next", "frame", "same-origin", "A/src"),)
    ),
    "open": Case('open("/next", "b")', (Asked("GET A/next", "frame", "same-origin", "A/open"),)),
    "link": Case(
        _IN_A.format('<a target="b" href="/next">') + ".click()", (Asked("GET A/next", "frame", "same-origin", "A/a"),)
    ),
    "link-top": Case(
        _IN_A.format('<a target="_top" href="/next">') + ".click()",
        (Asked("GET A/next", "document", "same-origin", "A/a"),),
    ),
    "post": Case(
        _IN_A.format('<form method="post" target="b" action="/next"><input name="x" value="1"></form>') + ".submit()",
        (Asked("POST A/next", "frame", "same-origin", "A/a", ("A", _FORM, "x=1"), "max-age=0"),),
    ),
    "post-to-the-other-site": Case(
        _IN_A.format('<form method="post" target="b" action="B/next"><input name="x" value="1"></form>') + ".submit()",
        (Asked("POST B/next", "frame", "cross-site", "A/", ("A", _FORM, "x=1"), "max-age=0"),),
    ),
    "get-form": Case(
        _IN_A.format('<form target="b" action="/next"><input name="x" value="1"></form>') + ".submit()",
        (Asked("GET A/next?x=1", "frame", "same-origin", "A/a"),),
    ),
    "reload": Case("a.location.reload()", (Asked("GET A/a", "frame", "same-origin", "A/a", cache="max-age=0"),)),
    "refresh": Case(
        'a.location = "/refreshes"',
        (
            Asked("GET A/refreshes", "frame", "same-origin", "A/refresh"),
            Asked("GET A/next", "frame", "same-origin", "A/refreshes"),
        ),
    ),
    "redirect": Case(
        'a.location = "/redirects"',
        (
            Asked("GET A/redirects", "frame", "same-origin", "A/redirect"),
            Asked("GET B/redirects-back", "frame", "cross-site", "A/"),
            Asked("GET A/next", "frame", "cross-site", "A/"),
        ),
    ),
    # A traversal counts as the user's if no document asked for the page itself, as here.
    "back": Case(
        _GOES_BACK,
        (
            Asked("GET A/next", "frame", "same-origin", "A/back"),
            Asked("GET A/a", "frame", "same-origin", "A/back", user="?1"),
        ),
    ),
    "back-in-an-iframe": Case(
        _GOES_BACK,
        (
            Asked("GET A/a", "iframe", "same-origin", "A/back-in-an-iframe"),
            Asked("GET A/next", "iframe", "same-origin", "A/back-in-an-iframe"),
            Asked("GET A/a", "iframe", "same-origin", "A/back-in-an-iframe", user="?1"),
        ),
        body='<body><iframe src="/a"></iframe></body>',
    ),
    # A page that a script opened is no doing of the user's, so its frame's traversal is none either.
    "back-in-a-page-of-a-script": Case(
        'setTimeout(() => { location = "/goes-back-in-a-frame"; });',
        (
            Asked("GET A/goes-back-in-a-frame", "document", "same-origin", "A/back-in-a-page-of-a-script"),
            Asked("GET A/a", "iframe", "same-origin", "A/goes-back-in-a-frame"),
            Asked("GET A/next", "iframe", "same-origin", "A/goes-back-in-a-frame"),
            Asked("GET A/a", "iframe", "same-origin", "A/goes-back-in-a-frame"),
        ),
        body="<body>A page.</body>",
    ),
    # The page itself goes back, and its frame loads anew, where the entry has it.
    "page-goes-back": Case(
        _LEAVES_ONCE.format(first=""),
        (
            Asked("GET A/a", "iframe", "same-origin", "A/page-goes-back"),
            Asked("GET A/goes-back", "document", "same-origin", "A/page-goes-back"),
            Asked("GET A/a", "iframe", "same-origin", "A/page-goes-back", user="?1"),
        ),
        body='<body><iframe src="/a"></iframe></body>',
    ),
    "page-goes-back-to-a-frame-that-moved": Case(
        _LEAVES_ONCE.format(first='frames[0].location = "/next"; await loaded();'),
        (
            Asked("GET A/a", "iframe", "same-origin", "A/page-goes-back-to-a-frame-that-moved"),
            Asked("GET A/next", "iframe", "same-origin", "A/page-goes-back-to-a-frame-that-moved"),
            Asked("GET A/goes-back", "document", "same-origin", "A/page-goes-back-to-a-frame-that-moved"),
            Asked("GET A/next", "iframe", "same-origin", "A/page-goes-back-to-a-frame-that-moved", user="?1"),
        ),
        body='<body><iframe src="/a"></iframe></body>',
    ),
    # A frame inside the frame has an element of its own.
    "iframe-within": Case(
        'a.location = "/holds-an-iframe"',
        (
            Asked("GET A/holds-an-iframe", "frame", "same-origin", "A/iframe-within"),
            Asked("GET A/next", "iframe", "same-origin", "A/holds-an-iframe"),
        ),
    ),
    "frameset-within": Case(
        'a.location = "/holds-a-frameset"',
        (
            Asked("GET A/holds-a-frameset", "frame", "same-origin", "A/frameset-within"),
            Asked("GET A/next", "frame", "same-origin", "A/holds-a-frameset"),
        ),
    ),
    # The parser passes over a frame element in a body, but a script can put one there.
    "in-a-body": Case(
        """const frame = document.createElement("frame"); frame.src = "/next"; document.body.append(frame);""",
        (Asked("GET A/next", "frame", "same-origin", "A/in-a-body"),),
        body="<body><p>A body.</p></body>",
    ),
}
"""The pages by the last part of their paths."""

_FRAMES = '<frameset cols="*,*"><frame name="a" src="/a"><frame name="b" src="B/b"></frameset>'
_OF_THE_FRAMES = [("GET A/a", "same-origin"), ("GET B/b", "cross-site")]
_DOCUMENTS = {
    "/refreshes": '<meta http-equiv="refresh" content="0; url=/next">',
    "/holds-an-iframe": '<iframe src="/next"></iframe>',
    "/goes-back-in-a-frame": '<iframe src="/a"></iframe><script>addEventListener("load", () => {'
    f"{_GOES_BACK}"
    "});</script>",
    "/goes-back": '<script>addEventListener("load", () => { setTimeout(() => history.back()); });</script>',
    "/holds-a-frameset": '<frameset><frame src="/next"></frameset>',
}
_REDIRECTS = {"/redirects": "B/redirects-back", "/redirects-back": "A/next"}


def requests_of(name: str) -> list[Asked]:
    """Return the requests that Chrome made for the page of a case, but for the page's own, sorted."""
    case = CASES[name]
    referers = {"same-origin": f"A/{name}", "cross-site": "A/"}
    first = [] if case.body else [Asked(where, "frame", site, referers[site]) for where, site in _OF_THE_FRAMES]
    return sorted((*first, *case.asks))


class FrameServer(QuietServer):
    """Serves the pages of the cases to one browser at a time, and keeps what the navigations of the page say."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.heard = threading.Condition()
        self.asked: list[Asked] = []
        self.unlike_a_navigation: list[str] = []
        self.origins = {"A": f"http://127.0.0.1:{self.server_port}", "B": f"http://localhost:{self.server_port}"}

    def named(self, text: str) -> str:
        """Return `text` with the names of the origins in place of them."""
        for name, origin in self.origins.items():
            text = text.replace(origin, name)
        return text

    def wait_for(self, count: int) -> list[Asked]:
        """Wait until so many requests have come, and a while for more, and return them sorted."""
        with self.heard:
            self.heard.wait_for(lambda: len(self.asked) >= count, _TIMEOUT)
            self.heard.wait_for(lambda: len(self.asked) > count, _GRACE_SECONDS)
            return sorted(self.asked)


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server: FrameServer  # pyright: ignore[reportIncompatibleVariableOverride]

    def do_GET(self) -> None:
        path = urllib.parse.urlsplit(self.path).path
        name = PurePosixPath(path).name
        if name in CASES:
            case = CASES[name]
            script = f"const a = frames.a; {self._with_origins(case.script)}"
            start = f'<script>addEventListener("load", () => {{ {script} }});</script>'
            self._answer(start + self._with_origins(case.body or _FRAMES))
            return
        if name == "kept-out":
            self._answer("")
            return
        self._keep()
        self._answer(_DOCUMENTS.get(path, "<body>A document.</body>"), _REDIRECTS.get(path))

    def do_POST(self) -> None:
        self.do_GET()

    def _with_origins(self, text: str) -> str:
        return text.replace('"B/', f'"{self.server.origins["B"]}/')

    def _keep(self) -> None:
        """Keep what the request says."""
        server = self.server
        origin = "A" if str(self.headers["Host"]).startswith("127.0.0.1") else "B"
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        posted = ()
        if self.command == "POST":
            posted = (server.named(str(self.headers["Origin"])), str(self.headers["Content-Type"]), body)
        asked = Asked(
            f"{self.command} {origin}{self.path}",
            str(self.headers["Sec-Fetch-Dest"]),
            str(self.headers["Sec-Fetch-Site"]),
            server.named(str(self.headers["Referer"])),
            posted,
            str(self.headers["Cache-Control"] or ""),
            str(self.headers["Sec-Fetch-User"] or ""),
        )
        # Only a POST says its Origin.
        as_navigation = self.headers["Sec-Fetch-Mode"] == "navigate"
        with server.heard:
            server.asked.append(asked)
            if not as_navigation or (not posted and "Origin" in self.headers):
                server.unlike_a_navigation.append(asked.where)
            server.heard.notify_all()

    def _answer(self, markup: str, location: str | None = None) -> None:
        # The data: icon keeps the browser from asking for one.
        content = f'<!DOCTYPE html><title>t</title><link rel="icon" href="data:,">{markup}'.encode()
        self.send_response(200 if location is None else 302)
        if location is not None:
            self.send_header("Location", self.server.origins[location[0]] + location[1:])
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(content)))
        self.end_headers()
        self.wfile.write(content)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def server(native_library: Any) -> Iterator[FrameServer]:
    """Serve the pages, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with FrameServer() as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield server
        server.shutdown()


# A frame made anew under a traversal's document takes nothing of the entry, a Known Gap: it goes to its src, and not as
# the user's.
_FRAMES_MADE_ANEW = ("page-goes-back", "page-goes-back-to-a-frame-that-moved")
_FROM_ENTRIES = pytest.mark.xfail(reason="Known Gap: a frame made anew takes no entry", strict=True)


@pytest.mark.parametrize(
    "name", [pytest.param(name, marks=_FROM_ENTRIES if name in _FRAMES_MADE_ANEW else ()) for name in CASES]
)
def test_a_frame_element_s_frame_asks_as_in_chrome(server: FrameServer, name: str) -> None:
    expected = requests_of(name)
    with (
        mitto.Session() as session,
        session._open_page(f"{server.origins['A']}/{name}", timeout=_TIMEOUT),  # pyright: ignore[reportPrivateUsage]
    ):
        assert server.wait_for(len(expected)) == expected
    assert server.unlike_a_navigation == []
