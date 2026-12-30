"""Tests of the order in which a Page's documents run their animation frames, and of the frames of a document that
window.stop() stops, through Session._open_page() and AsyncSession._open_page(), which stay private until M10.

Each case is a page whose scripts log what runs, with frames in it, and a local server that may hold a response, or a
piece of one, until the page sends a mark, fetch('/mark/NAME'). What a case logs is what Chrome for Testing
157.0.8103.79 logged in five runs, headless on macOS against the same pages and server. Each test goes through both
APIs, and needs a native library with the Page program beside it.
"""

from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.script_pages import Case, Route, ScriptServer

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 30.0

_HTML = "text/html; charset=utf-8"

# `log()`, `finish()`, which settles `done` with what was logged so far, once, `mark()`, `frames(count, then)`, which
# calls `then` in the top-level document's frame `count` frames on, and an end after 8 s of a case that never got there.
_SCRIPT = (
    "<script>"
    "window.logged = []; function log(x) { logged.push(String(x)); }"
    "let finished = false;"
    "window.done = new Promise(resolve => {"
    " window.finish = () => { if (!finished) { finished = true; resolve(logged.slice()); } }; });"
    "done.then(l => fetch('/result', {method: 'POST', body: JSON.stringify(l)}));"
    "function mark(name) { fetch('/mark/' + name); }"
    "function frames(count, then) { requestAnimationFrame(() => count > 1 ? frames(count - 1, then) : then()); }"
    "setTimeout(() => { log('gave up'); finish(); }, 8000);"
    "</script>"
)
_PRELUDE = "<!doctype html>" + _SCRIPT
# What holds a document's first frame: a link of rel=expect whose element never comes, a script that blocks rendering
# and a font preload, neither of which the server ever answers.
_EXPECT = "<link rel=expect href=#never blocking=render>"
_BLOCKING_SCRIPT = "<script async blocking=render src=/never.js></script>"
_FONT = "<link rel=preload as=font type=font/woff2 href=/never.woff2 crossorigin>"
_NEVER = {
    "/never.js": Route(body="log('never.js ran');", hold="never"),
    "/never.woff2": Route(body="font", content_type="font/woff2", hold="never"),
}


def _page(html: str, routes: dict[str, Route] | None = None) -> Case:
    """Return a case whose page at / is `html`, with `routes` beside it."""
    return Case({"/": Route(body=html, content_type=_HTML), **(routes or {})})


_CASES: dict[str, Case] = {}

# The documents of a page run their callbacks in the order of the frame tree, the children in the order their frames
# were made, which is not the order of their elements, nor that of the requests. As in WPT's
# html/webappapis/update-rendering/child-document-raf-order.html.
_CASES["made_order"] = _page(
    _PRELUDE + "<body><script>"
    "function make() {"
    " const frame = document.createElement('iframe'); frame.srcdoc = \"<body onload='parent.ready()'>\"; return frame; }"
    "const second = make(); document.body.prepend(second);"
    "const first = make(); document.body.prepend(first);"
    "let waiting = 2;"
    "window.ready = () => {"
    " if (--waiting) return;"
    " first.contentWindow.requestAnimationFrame(() => log('first'));"
    " second.contentWindow.requestAnimationFrame(() => log('second'));"
    " requestAnimationFrame(() => { log('parent'); frames(1, finish); }); };"
    "</script>"
)
# Each frame before its children, and its children before the frames after it.
_CASES["tree_order"] = _page(
    _PRELUDE + "<body>"
    "<iframe id=a srcdoc=\"<iframe id=a1 srcdoc='<p>a1'></iframe>\"></iframe>"
    "<iframe id=b srcdoc='<p>b'></iframe>"
    "<script>"
    "onload = () => {"
    " const a = document.getElementById('a').contentWindow;"
    " const b = document.getElementById('b').contentWindow;"
    " const a1 = a.document.getElementById('a1').contentWindow;"
    " b.requestAnimationFrame(() => log('b'));"
    " a1.requestAnimationFrame(() => log('a1'));"
    " a.requestAnimationFrame(() => log('a'));"
    " requestAnimationFrame(() => { log('parent'); frames(1, finish); }); };"
    "</script>"
)
# A callback that the parent's asks of a later frame's document runs in the same frame, while one that a child's asks of
# the parent's, which has run its callbacks, runs in the next.
_CASES["same_frame"] = _page(
    _PRELUDE + "<body>"
    "<iframe id=a srcdoc='<p>a'></iframe><iframe id=b srcdoc='<p>b'></iframe>"
    "<script>"
    "let n = 0; let b;"
    "function tick() {"
    " n++; log('parent ' + n);"
    " if (n == 1) b.requestAnimationFrame(() => log('b in ' + n));"
    " if (n < 3) requestAnimationFrame(tick); else finish(); }"
    "onload = () => {"
    " const a = document.getElementById('a').contentWindow;"
    " b = document.getElementById('b').contentWindow;"
    " requestAnimationFrame(tick);"
    " a.requestAnimationFrame(() => { log('a in ' + n); requestAnimationFrame(() => log('asked by a in ' + n)); }); };"
    "</script>"
)
# Each step runs for every document before the next: the events that the DOM queued, such as a dialog's close, of every
# document come before the callbacks of any.
_CASES["events_first"] = _page(
    _PRELUDE + "<body>"
    "<dialog id=d open></dialog><iframe id=c srcdoc='<dialog open></dialog>'></iframe>"
    "<script>"
    "onload = () => {"
    " const c = document.getElementById('c').contentWindow;"
    " const dialog = c.document.querySelector('dialog');"
    " dialog.onclose = () => log('child close');"
    " document.getElementById('d').onclose = () => log('parent close');"
    " c.requestAnimationFrame(() => log('child frame'));"
    " dialog.close();"
    " requestAnimationFrame(() => { log('parent frame'); frames(1, finish); });"
    " document.getElementById('d').close(); };"
    "</script>"
)
# A new document's pagereveal comes in its first frame before the callbacks of every document, the parent's too.
_CASES["page_reveal_first"] = _page(
    _PRELUDE + "<body><script>"
    "window.go = () => requestAnimationFrame(() => { log('parent frame'); frames(1, finish); });"
    "</script><iframe src=/child></iframe>",
    {
        "/child": Route(
            body="<!doctype html><body><script>"
            "onpagereveal = () => parent.log('child pagereveal');"
            "requestAnimationFrame(() => parent.log('child frame')); parent.go();"
            "</script>",
            content_type=_HTML,
        )
    },
)
# A child whose own rendering waits, here for an element that a link of rel=expect names, takes no part in the frames
# that its parent's document runs meanwhile, and runs its callbacks once its rendering has begun.
_CASES["child_waits"] = Case(
    {
        "/": Route(
            body=_PRELUDE + "<body><script>"
            "window.childBody = () => frames(3, () => { log('parent 3 frames'); mark('target'); });"
            "</script><iframe src=/child></iframe>",
            content_type=_HTML,
        ),
        "/child": Route(
            content_type=_HTML,
            pieces=[
                (
                    None,
                    "<!doctype html><link rel=expect href=#target blocking=render>"
                    "<script>requestAnimationFrame(() => { parent.log('child frame'); parent.finish(); });</script>"
                    "<body><script>parent.log('child body'); parent.childBody();</script>",
                ),
                ("target", "<p id=target></p><script>parent.log('target');</script>"),
            ],
        ),
    }
)
# While the top-level document's rendering waits, no document of the page runs a frame, as Chrome's compositor begins
# none: a child that has loaded runs its callbacks once the top-level document's rendering has begun.
_CASES["top_waits"] = Case(
    {
        "/": Route(
            content_type=_HTML,
            pieces=[
                (
                    None,
                    _PRELUDE + "<link rel=expect href=#target blocking=render>"
                    "<script>requestAnimationFrame(() => log('top frame'));</script><body>"
                    "<iframe srcdoc=\"<script>requestAnimationFrame(() => { parent.log('child frame'); parent.finish(); });"
                    "</script>\" onload=\"log('child loaded'); setTimeout(() => mark('target'), 300);\"></iframe>",
                ),
                ("target", "<p id=target></p><script>log('target');</script>"),
            ],
        )
    }
)

# A document that comes into the window of its frame's initial about:blank, which stayed while a response that never
# came was awaited, has a clock of its own from its navigation's start, though the page's frames went on timing that
# window: its first callback's time is no more than the time since its frame's src was set, by the parent's clock.
_CASES["reused_window_clock"] = _page(
    _PRELUDE + "<body><script>"
    "const frame = document.createElement('iframe'); frame.src = '/never'; document.body.append(frame);"
    "frames(20, () => { window.navigated = performance.now(); frame.src = '/child'; });"
    "</script>",
    {
        "/never": Route(body="never", content_type=_HTML, hold="never"),
        "/child": Route(
            body="<!doctype html><body><script>"
            "requestAnimationFrame(t => {"
            " parent.log('within ' + (t <= parent.performance.now() - parent.navigated + 1)); parent.finish(); });"
            "</script>",
            content_type=_HTML,
        ),
    },
)

# A document that window.stop() stops before its body never gets a frame, whatever holds its rendering or nothing,
# while the frames of its parent's document go on.
_CASES["stop_child_before_body"] = Case(
    {
        "/": Route(body=_PRELUDE + "<body><iframe src=/child></iframe>", content_type=_HTML),
        "/child": Route(
            body="<!doctype html>" + _EXPECT + _BLOCKING_SCRIPT + _FONT + "<script>"
            "requestAnimationFrame(() => parent.log('child frame'));"
            "window.stop(); parent.log('child stopped');"
            "parent.frames(3, () => { parent.log('parent 3 frames'); parent.finish(); });"
            "</script><body>after",
            content_type=_HTML,
        ),
        **_NEVER,
    }
)
_CASES["stop_before_body"] = _page(
    _PRELUDE + "<script>"
    "requestAnimationFrame(() => log('frame'));"
    "window.stop(); log('stopped');"
    "setTimeout(() => { log('end'); finish(); }, 1500);"
    "</script><body>after"
)
# One that it stops in its body gets its frame once nothing more holds it: a script and a font let it go as the stop ends
# their fetches, but a link of rel=expect holds it on.
_STOP_IN_BODY = (
    "<body><script>"
    "requestAnimationFrame(() => { log('frame'); finish(); });"
    "window.stop(); log('stopped');"
    "setTimeout(() => { log('end'); finish(); }, END);"
    "</script>after"
)
_CASES["stop_in_body_script"] = _page(_PRELUDE + _BLOCKING_SCRIPT + _STOP_IN_BODY.replace("END", "5000"), _NEVER)
_CASES["stop_in_body_font"] = _page(_PRELUDE + _FONT + _STOP_IN_BODY.replace("END", "5000"), _NEVER)
_CASES["stop_in_body_expect"] = _page(_PRELUDE + _EXPECT + _STOP_IN_BODY.replace("END", "1500"))

# A document whose parser waits, for more of the page, a script or a style sheet in the body, or for a deferred script,
# has frames meanwhile, before its DOMContentLoaded. What it waits for comes once the second frame has asked for it.
_LOG_FRAMES = (
    "<script>"
    "requestAnimationFrame(() => log('frame')); frames(2, () => { log('second frame'); mark('go'); });"
    "document.addEventListener('DOMContentLoaded', () => log('DOMContentLoaded'));"
    "addEventListener('load', () => { log('load'); finish(); });"
    "</script>"
)
_LATE_SCRIPT = {"/late.js": Route(body="log('script');", hold="go")}
_CASES["frames_before_the_rest"] = Case(
    {
        "/": Route(
            content_type=_HTML, pieces=[(None, _PRELUDE + _LOG_FRAMES + "<body><p>text</p>"), ("go", "<p>rest</p>")]
        )
    }
)
_CASES["frames_before_a_script"] = _page(
    _PRELUDE + _LOG_FRAMES + "<body><p>text</p><script src=/late.js></script><p>rest</p>", _LATE_SCRIPT
)
_CASES["frames_before_a_deferred_script"] = _page(
    _PRELUDE + _LOG_FRAMES + "<script defer src=/late.js></script><body><p>text</p>", _LATE_SCRIPT
)
_CASES["frames_before_a_sheet_in_the_body"] = _page(
    _PRELUDE + _LOG_FRAMES + "<body><p>text</p><link rel=stylesheet href=/late.css><script>log('script');</script>",
    {"/late.css": Route(content_type="text/css", hold="go")},
)

_CHROME: dict[str, list[str]] = {
    "child_waits": ["child body", "parent 3 frames", "target", "child frame"],
    "events_first": ["parent close", "child close", "parent frame", "child frame"],
    "frames_before_a_deferred_script": ["frame", "second frame", "script", "DOMContentLoaded", "load"],
    "frames_before_a_script": ["frame", "second frame", "script", "DOMContentLoaded", "load"],
    "frames_before_a_sheet_in_the_body": ["frame", "second frame", "script", "DOMContentLoaded", "load"],
    "frames_before_the_rest": ["frame", "second frame", "DOMContentLoaded", "load"],
    "made_order": ["parent", "second", "first"],
    "page_reveal_first": ["child pagereveal", "parent frame", "child frame"],
    "reused_window_clock": ["within true"],
    "same_frame": ["parent 1", "a in 1", "b in 1", "parent 2", "asked by a in 2", "parent 3"],
    "stop_before_body": ["stopped", "end"],
    "stop_child_before_body": ["child stopped", "parent 3 frames"],
    "stop_in_body_expect": ["stopped", "end"],
    "stop_in_body_font": ["stopped", "frame"],
    "stop_in_body_script": ["stopped", "frame"],
    "top_waits": ["child loaded", "target", "top frame", "child frame"],
    "tree_order": ["parent", "a", "a1", "b"],
}


@pytest.fixture
def server() -> Iterator[ScriptServer]:
    with ScriptServer() as script_server:
        yield script_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


@pytest.mark.parametrize("name", sorted(_CHROME))
def test_a_pages_documents_run_their_frames_as_chrome_does(
    session: mitto.Session, server: ScriptServer, name: str
) -> None:
    server.case = _CASES[name]
    page = session._open_page(server.url(), timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
    with page:
        logged: list[str] = page.evaluate("done", timeout=_TIMEOUT_SECONDS)
        assert logged == _CHROME[name]
        assert page.uncaught_errors == []


# Whether the first frame has the time of a refresh of the display from before the page asked for it at its load event, or
# null if it came before that. `pagereveal` comes in the first frame.
FIRST_FRAME_PAGE = (
    "<!doctype html><script>let revealed = false; addEventListener('pagereveal', () => { revealed = true; });"
    "window.done = new Promise((resolve) => addEventListener('load', () => {"
    " if (revealed) { resolve(null); return; }"
    " const asked = performance.now(); requestAnimationFrame((time) => resolve(time <= asked)); }));</script><body>"
)


# Which comes first, the first frame or the load event, which waits for the style element's own one.
STYLED_PAGE = (
    "<!doctype html><style>p { color: red }</style><script>const logged = [];"
    "requestAnimationFrame(() => logged.push('frame')); addEventListener('load', () => logged.push('load'));"
    "window.done = new Promise((resolve) => addEventListener('load', () =>"
    " requestAnimationFrame(() => setTimeout(() => resolve(logged.join()), 20))));</script><body><p>text</p>"
)


def test_a_page_that_comes_at_once_can_load_before_its_first_frame(
    session: mitto.Session, server: ScriptServer
) -> None:
    """In Chrome the load event came first in 100 of 100 loads, each in a new tab. In a tab that went on to such a page
    after 300 milliseconds without a frame, the frame came first in most, as rendering counts as starved from 100 on. So
    it may in a Page that takes that long to start, and one load of many with Chrome's order is enough here. The rule
    itself is native/test/page/begin_frame_source_test.cc's."""
    server.case = _page(STYLED_PAGE)
    given: list[str] = []
    while "load,frame" not in given and len(given) < 20:
        with session._open_page(server.url(), timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            given.append(page.evaluate("done", timeout=_TIMEOUT_SECONDS))
    assert given[-1] == "load,frame"
    assert set(given[:-1]) <= {"frame,load"}


def test_a_page_has_its_first_frame_without_waiting_for_the_display(
    session: mitto.Session, server: ScriptServer
) -> None:
    """A page whose first frame comes after its load event has it at once, with the time of the display's last refresh. In
    Chrome that was so in 97 of 100 loads, and in the others the display refreshed between the two."""
    server.case = _page(FIRST_FRAME_PAGE)
    at_once: list[bool] = []
    for _ in range(40):
        with session._open_page(server.url(), timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            answer = page.evaluate("done", timeout=_TIMEOUT_SECONDS)
        if answer is not None:
            at_once.append(answer)
        if len(at_once) == 10:
            break
    assert len(at_once) == 10, "the first frame came before the load event in most loads"
    assert at_once.count(True) >= 8
