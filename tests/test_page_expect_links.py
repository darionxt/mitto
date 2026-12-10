"""Tests of how links of rel=expect hold back a document's first frame, through Session._open_page() and
AsyncSession._open_page(), which stay private until M10.

Each case is a page whose head has `<link rel=expect href=#target blocking=render>`, which logs its first animation
frame and what the parser reaches, and a local server that sends the body piece by piece, each once the page sends a
mark, fetch('/mark/NAME'). What a case logs is what Chrome for Testing 157.0.8103.79 logged in five runs, headless on
macOS against the same pages and server. Each test goes through both APIs, and needs a native library with the Page
program beside it.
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

# `log()`, `finish()`, which settles `done` with what was logged, an end after 8 s of a case that never got there, which
# sends the mark that waits for the first frame so that the rest can come and the page load, a mark that sends the next
# piece 200 ms later, one that sends it once the first frame has come, and the first frame, which logs whether the
# target is there. A case whose frame comes before the next piece asks for it from the frame, so
# that a busy runner cannot reorder them. The case ends once the first frame and the last piece have both come,
# whichever comes first.
_SCRIPT = (
    "<script>"
    "window.logged = []; function log(x) { logged.push(String(x)); }"
    "window.done = new Promise(resolve => { window.finish = resolve; });"
    "done.then(l => fetch('/result', {method: 'POST', body: JSON.stringify(l)}));"
    "function mark(name) { fetch('/mark/' + name); }"
    "function next(name) { setTimeout(() => mark(name), 200); }"
    "window.framed = false; window.queued = null;"
    "function afterFrame(name) { if (framed) mark(name); else queued = name; }"
    "function sendQueued() { const name = queued; queued = null; if (name) mark(name); }"
    "setTimeout(() => { log('gave up'); finish(logged); sendQueued(); }, 8000);"
    "window.parts = 2; function part() { if (--parts == 0) setTimeout(() => finish(logged), 50); }"
    "requestAnimationFrame(() => {"
    " log('frame, target ' + !!document.getElementById('target')); framed = true; sendQueued(); part(); });"
    "</script>"
)
_PRELUDE = "<!doctype html>" + _SCRIPT
_EXPECT = "<link rel=expect href=#target blocking=render>"
# The body, which asks for the next piece, t, or for it once the first frame has come.
_BODY = "<body><p>text</p><script>log('body'); next('t');</script>"
_BODY_AFTER_FRAME = "<body><p>text</p><script>log('body'); afterFrame('t');</script>"


def _case(head: str, *pieces: tuple[str | None, str], body: str = _BODY) -> Case:
    """Return a case whose page is `head`, then `body`, then `pieces`."""
    return Case({"/": Route(content_type=_HTML, pieces=[(None, head + body), *pieces])})


_CASES: dict[str, Case] = {}

# The target lets the first frame go as the parser inserts it, at its start tag, while the parser waits for the rest of
# its children.
_CASES["start_tag"] = _case(
    _PRELUDE + _EXPECT,
    ("t", "<div id=target><script>log('in target'); afterFrame('end');</script>"),
    ("end", "</div><script>log('after target'); part();</script>"),
)
# A target that never comes holds it until the parser is about to stop, once the document is interactive, before
# DOMContentLoaded, and the console says which link waited.
_CASES["missing"] = _case(
    _PRELUDE + _EXPECT + "<script>document.onreadystatechange = () => log(document.readyState);"
    " addEventListener('DOMContentLoaded', () => log('DOMContentLoaded'));</script>",
    ("t", "<script>log('end'); part();</script>"),
)
# An element whose ID a script sets to the target's lets it go.
_CASES["id_set"] = _case(
    _PRELUDE + _EXPECT,
    (
        "t",
        "<div id=other></div><script>log('other'); setTimeout(() => {"
        " document.getElementById('other').id = 'target'; log('set'); afterFrame('end'); }, 100);</script>",
    ),
    ("end", "<script>log('end'); part();</script>"),
)
# So does one in quirks mode whose ID a script sets with upper-case letters, as Blink lowers its case for the style
# resolution that it asks with, though getElementById() does not find it.
_CASES["quirks_id_set"] = _case(
    _SCRIPT + _EXPECT,
    (
        "t",
        "<div id=other></div><script>log(document.compatMode); setTimeout(() => {"
        " document.getElementById('other').id = 'TARGET'; log('set'); afterFrame('end'); }, 100);</script>",
    ),
    ("end", "<script>log('end'); part();</script>"),
)
# And an anchor whose name is the target's, as the parser inserts it.
_CASES["anchor_name"] = _case(
    _PRELUDE + _EXPECT,
    ("t", "<a name=target>x</a><script>log('anchor'); afterFrame('end');</script>"),
    ("end", "<script>log('end'); part();</script>"),
)
# An element of a shadow root does not, even one that a declarative shadow root puts in the document.
_CASES["shadow_root"] = _case(
    _PRELUDE + _EXPECT,
    (
        "t",
        "<div><template shadowrootmode=open><p id=target>shadow</p></template></div>"
        "<script>log('shadow ' + !!document.querySelector('div').shadowRoot); next('end');</script>",
    ),
    ("end", "<p id=target>light</p><script>log('target'); part();</script>"),
)
# A link in a shadow tree that would not load, one of rel=expect or one whose URL may be dangling markup, holds nothing
# and gets Chrome's warning, whether the parser, a script or its host's insertion connects it. One with no rel loads
# and gets none.
_CASES["shadow_links"] = _case(
    _PRELUDE + _EXPECT,
    (
        "t",
        "<div><template shadowrootmode=open><link rel=expect href=#target blocking=render></template></div>"
        "<script>"
        "const host = document.createElement('div'); document.body.append(host);"
        "const root = host.attachShadow({mode: 'open'});"
        "const expect = document.createElement('link'); expect.rel = 'expect'; expect.href = '#target';"
        "expect.setAttribute('blocking', 'render'); root.append(expect);"
        "const dangling = document.createElement('link'); dangling.rel = 'preload'; dangling.as = 'script';"
        "dangling.href = '/c\\n<d'; root.append(dangling);"
        "root.append(document.createElement('link'));"
        "const later = document.createElement('link'); later.rel = 'expect'; later.href = '#target';"
        "const other = document.createElement('div'); other.attachShadow({mode: 'open'}).append(later);"
        "document.body.append(other);"
        "log('links'); next('end');</script>",
    ),
    ("end", "<p id=target></p><script>log('target'); part();</script>"),
)
# A link of rel=expect that the parser meets in the body holds nothing, as nothing is added to what blocks rendering
# once the body is there.
_CASES["in_body"] = Case(
    {
        "/": Route(
            content_type=_HTML,
            pieces=[
                (None, _PRELUDE + "<body><p>text</p>" + _EXPECT + "<script>log('body'); afterFrame('t');</script>"),
                ("t", "<p id=target>x</p><script>log('target'); part();</script>"),
            ],
        )
    }
)
# Nor one whose URL is another document's.
_CASES["other_document"] = _case(
    _PRELUDE + "<link rel=expect href='/other#target' blocking=render>",
    ("t", "<p id=target>x</p><script>log('target'); part();</script>"),
    body=_BODY_AFTER_FRAME,
)
# A link that leaves the tree is found by its URL as it resolves then, so one whose base URL has since moved to another
# document's still holds the frame, as Blink's does.
_CASES["base_changed"] = _case(
    _PRELUDE + _EXPECT + "<base href='/elsewhere/'>",
    ("t", "<script>document.querySelector('link').remove(); log('removed'); next('end');</script>"),
    ("end", "<p id=target>x</p><script>log('target'); part();</script>"),
)

_CHROME: dict[str, list[str]] = {
    "anchor_name": ["body", "anchor", "frame, target false", "end"],
    "base_changed": ["body", "removed", "target", "frame, target true"],
    "id_set": ["body", "other", "set", "frame, target true", "end"],
    "in_body": ["body", "frame, target false", "target"],
    "missing": ["body", "end", "interactive", "DOMContentLoaded", "complete", "frame, target false"],
    "other_document": ["body", "frame, target false", "target"],
    "quirks_id_set": ["body", "BackCompat", "set", "frame, target false", "end"],
    "shadow_links": ["body", "links", "target", "frame, target true"],
    "shadow_root": ["body", "shadow true", "target", "frame, target true"],
    "start_tag": ["body", "in target", "frame, target true", "after target"],
}

# The warnings that Chrome's console said for each case.
_CHROME_WARNINGS: dict[str, list[str]] = {
    "missing": ['Did not find element expected to be parsed from: <link rel=expect href="#target">'],
    "shadow_links": ["HTML element <link> is ignored in shadow tree."] * 4,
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
def test_the_first_frame_waits_for_the_element_that_a_link_expects_as_chrome_does(
    session: mitto.Session, server: ScriptServer, name: str
) -> None:
    server.case = _CASES[name]
    page = session._open_page(server.url(), timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
    with page:
        logged: list[str] = page.evaluate("done", timeout=_TIMEOUT_SECONDS)
        assert logged == _CHROME[name]
        assert page.uncaught_errors == []
        warnings = [message.text for message in page.console_messages if message.level == "warning"]
        assert warnings == _CHROME_WARNINGS.get(name, [])
