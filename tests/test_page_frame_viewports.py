"""The viewports of frames in the Page program, as in Chrome 157.

tests/frame_viewport_cases.js runs on tests/data/frame_viewport_page.html, which a local server serves at 127.0.0.1 to a
Page that a Session opened, and each case's value is compared with what Chrome for Testing 157.0.8103.79 on macOS gave
twice for the same script on the same page, or Chrome 157.0.8103.39 on Windows where it differs: there the first
`innerWidth` after another zoom still goes by the old one. tests/data/frame_viewport_cases.json has both. The cases are
the sizes of frames by the boxes of their elements, those of objects by the SVG documents in them, what a frame reads
before the document around it has laid out, without a box and after a navigation, the zoom of those elements, and what
another size does and in which order: `resize`, media queries and viewport units. Each frame has the page's site. No
value depends on a font or a scrollbar. docs/runtime.md, "Frames", says what a Page does.
"""

import http.server
import json
import threading
from collections import defaultdict
from pathlib import Path
from typing import Any, ClassVar

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

# The recording's display has a scale of 1. At another, borders and the sizes of frames are whole pixels of the display
# and no whole CSS pixels.
_MACHINE = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
# Longer than the page's load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "frame_viewport_cases.js").read_text(encoding="utf-8")
# The page and what its frames show, as the recording's server had them.
_PAGES = {
    "/page": (_TESTS / "data" / "frame_viewport_page.html").read_bytes(),
    "/empty": b"<!DOCTYPE html><style>html, body { margin: 0; scrollbar-width: none }</style>",
    "/frameset": b'<frameset cols="25%,*" border=0><frame src="/empty"><frame src="/empty"></frameset>',
    # Of which every file is an empty 404.
    "/images": b'<!DOCTYPE html><link rel=preload as=image imagesizes="100vw" '
    b'imagesrcset="/preload-100.png 100w, /preload-300.png 300w, /preload-2000.png 2000w">'
    b'<link rel=preload as=image media="(min-width: 150px)" href="/preload-wide.png">'
    b'<link rel=preload as=image media="(min-device-width: 10000vw)" href="/preload-never.png">'
    b'<link rel=stylesheet media="(min-width: 150px)" href="/wide.css">'
    b'<img srcset="/img-100.png 100w, /img-300.png 300w, /img-2000.png 2000w">'
    b'<picture><source media="(min-width: 150px)" srcset="/wide.png"><img src="/narrow.png"></picture>',
}
_SVG_DOCUMENTS = {
    "/svg": b'<svg xmlns="http://www.w3.org/2000/svg"/>',
    "/talking-svg": b'<svg xmlns="http://www.w3.org/2000/svg" width="100" height="60"><script>'
    b"addEventListener('resize', () => parent.report(window)); parent.report(window)</script></svg>",
    "/fixed-zoom-svg": b'<svg xmlns="http://www.w3.org/2000/svg" zoomAndPan="disable"/>',
    "/no-size-svg": b'<svg xmlns="http://www.w3.org/2000/svg" width="0" height="0"><style>'
    b"rect { fill: rgb(1, 1, 1); stroke-width: 10vw } @media (min-width: 1px) { rect { fill: rgb(2, 2, 2) } }"
    b"</style><rect/></svg>",
}
# What "/held/<kind>/<number>" answers once "/release/<number>" is asked for.
_HELD = {
    "document": ("text/html; charset=utf-8", _PAGES["/empty"] + b"<script>parent.report(window)</script>"),
    "images": ("text/html; charset=utf-8", _PAGES["/images"]),
    "script": ("text/javascript", b" "),
    "style": ("text/css", b" "),
    "svg": ("image/svg+xml", _SVG_DOCUMENTS["/fixed-zoom-svg"]),
}
_RECORD = json.loads((_TESTS / "data" / "frame_viewport_cases.json").read_text(encoding="utf-8"))
_CHROME_CASES: dict[str, str] = _RECORD["cases"] | _RECORD["windows_cases"]

# What a Page does not tell yet, as it does not run those steps of a frame.
_KNOWN_GAPS = {
    name: pytest.mark.xfail(reason=reason, strict=True)
    for reason, names in {
        "the `change` event of a MediaQueryList": (
            "no box: hidden later",
            "zoom: later, and back",
            "zoom: with a size that makes up for it",
            "resize: media queries",
            "resize: media queries read at once",
        ),
        "a ResizeObserver": ("resize: a ResizeObserver",),
    }.items()
    for name in names
}


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves `_PAGES`, `_HELD` once it may, and an empty 404 at any other path."""

    _lock = threading.Lock()
    _released: ClassVar[defaultdict[str, threading.Event]] = defaultdict(threading.Event)

    def do_GET(self) -> None:
        _, kind, *rest = self.path.split("/")
        content_type, page = "text/html; charset=utf-8", _PAGES.get(self.path)
        if kind == "release":
            page = b""
            self._event(rest[0]).set()
        elif kind == "held":
            content_type, page = _HELD[rest[0]]
            self._event(rest[1]).wait(_TIMEOUT_SECONDS)
        elif self.path in _SVG_DOCUMENTS:
            content_type, page = "image/svg+xml", _SVG_DOCUMENTS[self.path]
        self.send_response(404 if page is None else 200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(page or b"")))
        self.end_headers()
        self.wfile.write(page or b"")

    @classmethod
    def hold_all(cls) -> None:
        """Hold again what earlier runs have released."""
        with cls._lock:
            cls._released.clear()

    def _event(self, number: str) -> threading.Event:
        with self._lock:
            return self._released[number]

    def log_message(self, format: str, *args: Any) -> None:
        pass


def _run(script: str) -> str:
    """Return what a script says in a Session's Page, or skip if no Page program lies beside the native library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    # A worker that comes back to these tests runs the cases again.
    _PageHandler.hold_all()
    server = QuietServer(("127.0.0.1", 0), _PageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session(machine=_MACHINE) as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(script, timeout=_TIMEOUT_SECONDS)
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    return result


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in the Page."""
    page_cases: dict[str, str] = json.loads(_run(_CASES))
    return page_cases


@pytest.mark.parametrize(
    "name",
    [pytest.param(name, marks=_KNOWN_GAPS.get(name, ())) for name in _CHROME_CASES],
)
def test_a_frame_has_the_viewport_that_chrome_gives_it(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_a_scrollbar_is_no_wider_in_a_frame_with_a_zoom() -> None:
    script = """(async () => {
        const said = [];
        for (const zoom of [1, 2, 0.5]) {
            const frame = document.createElement("iframe");
            frame.style.cssText = `width: 200px; height: 100px; border: 0; zoom: ${zoom}`;
            frame.srcdoc = "<!DOCTYPE html><style>html { overflow: scroll }</style>";
            const loaded = new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
            document.body.append(frame);
            await loaded;
            const root = frame.contentDocument.documentElement;
            said.push(`${frame.contentWindow.innerWidth}: ${root.getBoundingClientRect().width} ${root.clientWidth}`);
            frame.remove();
        }
        return said.join(", ");
    })()"""
    assert _run(script) == "200: 185 185, 200: 192.5 192, 200: 170 170"
