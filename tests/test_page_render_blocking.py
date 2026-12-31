"""Tests of how long the font preloads before the body hold back a document's first frame, through Session._open_page()
and AsyncSession._open_page(), which stay private until M10.

Each case is a page that logs its first animation frame among timers that it sets just before what the frame waits
for, and a local server that holds a response until the page sends a mark, fetch('/mark/NAME'). A frame that is due at
once comes before the last of five timers of 10 ms, each set by the one before, which one that fonts held would come
after. A stall of the main thread makes one of them late and not the rest, so the frame gets its turn between two of
them, where it could come after a single timer that fell due in the stall. A frame that fonts hold logs whether they
held it as long as they may, and comes before a timer of 1 s, which one that waited for a font that never comes would
come after. A time is only checked from below or against a timer, since a busy runner makes a frame late as it
makes a timer late. The timings in each case's comment are what Chrome for Testing 157.0.8103.79 gave in three runs,
headless on macOS against the same pages and server. Each test goes through both APIs, and needs a native library with
the Page program beside it.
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

# What every case's page starts with: `log()`, `finish()`, which settles `done` with what was logged, an end after 8 s
# of a case whose last timer has not come, a mark that releases what the server holds, `note()`, which keeps the time
# since `start` for a probe of Chrome to read, and the font's state. A runner that stops the page for seconds runs its
# timers late in the order they were due, so the last timer still comes before that end.
_PRELUDE = (
    "<!doctype html><script>"
    "window.logged = []; function log(x) { logged.push(String(x)); }"
    "window.done = new Promise(resolve => { window.finish = resolve; });"
    "done.then(l => fetch('/result', {method: 'POST', body: JSON.stringify(l)}));"
    "setTimeout(() => { if (!window.ending) { log('gave up'); finish(logged); } }, 8000);"
    "function mark(name) { fetch('/mark/' + name); }"
    "window.start = 0; window.times = [];"
    "function note(what) { times.push(what + ' +' + Math.round(performance.now() - start)); }"
    "window.fontState = 'loading';"
    "</script>"
)
# The timer of 1 s, after which the case ends.
_LAST_TIMER = "setTimeout(() => { log('1 s'); window.ending = true; setTimeout(() => finish(logged), 50); }, 1000);"
# The timers that a frame due at once is ordered against, the last timer after the others, and those of a frame that fonts
# hold.
_TIMERS = (
    "window.start = performance.now();"
    "(function next(left) { setTimeout(() => {"
    f" if (left > 1) {{ next(left - 1); }} else {{ log('5 timers'); {_LAST_TIMER} }} }}, 10); }})(5);"
)
_HELD_TIMERS = f"window.start = performance.now(); {_LAST_TIMER}"
# The timers, just before the parser inserts the body.
_BEFORE_BODY = f"<script>{_TIMERS}</script>"
_HELD_BEFORE_BODY = f"<script>{_HELD_TIMERS}</script>"
_BODY = "<body><p>text</p>"
# The first frame, which logs how the font stands and releases it.
_FRAME = "<script>requestAnimationFrame(() => { log('frame, font ' + fontState); note('frame'); mark('f'); });</script>"
# The first frame of a case whose fonts hold it, which logs too whether they held it as long as they may: 100 ms from
# `start`, or until 1500 ms after the navigation started, from which performance.now() counts, if that comes first, as
# on a busy runner it may. Less 2 ms for performance.now()'s coarsening, as a busy runner can only make it later.
_HELD_FRAME = (
    "<script>requestAnimationFrame(() => {"
    " const held = performance.now() - start, due = Math.min(100, 1500 - start);"
    " log('frame, font ' + fontState + (held >= due - 2 ? ', held as fonts may hold it'"
    " : ', held ' + Math.round(held) + ' of ' + Math.round(due) + ' ms'));"
    " note('frame'); mark('f'); });</script>"
)


def _font_link(on_settled: str = "", attributes: str = "") -> str:
    """Return a font preload with `attributes` that notes how it settles, then runs `on_settled`."""
    return (
        f"<link rel=preload as=font href=/f.woff2 crossorigin {attributes}"
        f" onload=\"fontState = 'loaded'; note('font load'); {on_settled}\""
        f" onerror=\"fontState = 'failed'; note('font error'); {on_settled}\">"
    )


def _font(hold: str | None = "f", status: int = 200) -> Route:
    """Return a font's answer: bytes that no font is made of, as a preload that nothing uses never decodes them."""
    return Route("x" * 64, "font/woff2", status, hold=hold)


def _settled_before_body(head: str, font: Route) -> Case:
    """Return a case whose body comes once the font preload in `head` has settled."""
    return Case(
        {
            "/": Route(
                content_type=_HTML,
                pieces=[(None, _PRELUDE + head + _font_link("mark('b');")), ("b", _BEFORE_BODY + _BODY + _FRAME)],
            ),
            "/f.woff2": font,
        }
    )


_CASES: dict[str, Case] = {}

# A font that has not come holds the first frame for 100 ms after the body, and no longer: Chrome's frame came 101 to
# 103 ms after the timers that the page set just before the body.
_CASES["font_late"] = Case(
    {
        "/": Route(_PRELUDE + _font_link() + _HELD_BEFORE_BODY + _BODY + _HELD_FRAME, _HTML),
        "/f.woff2": _font(),
    }
)
# The 100 ms start once only fonts are left: with a render-blocking script that ran 300 ms after the body, Chrome's frame
# came 100 to 102 ms after the script.
_CASES["font_after_script"] = Case(
    {
        "/": Route(
            _PRELUDE
            + _font_link()
            + "<script src=/s.js blocking=render async></script>"
            + _BODY
            + "<script>setTimeout(() => mark('go'), 300);</script>"
            + _HELD_FRAME,
            _HTML,
        ),
        "/s.js": Route(f"log('script'); {_HELD_TIMERS}", hold="go"),
        "/f.woff2": _font(),
    }
)
# A font that loads after the body, while a script holds the frame, holds it no more once it has loaded: Chrome's frame
# came 7 to 9 ms after the script.
_CASES["font_loaded_after_body"] = Case(
    {
        "/": Route(
            _PRELUDE
            + _font_link("mark('go');")
            + "<script src=/s.js blocking=render async></script>"
            + _BODY
            + "<script>mark('f');</script>"
            + _FRAME,
            _HTML,
        ),
        "/s.js": Route(f"log('script'); {_TIMERS}", hold="go"),
        "/f.woff2": _font(),
    }
)
# Nor one that loaded before the body: Chrome's frame came 0 or 1 ms after the timers just before the body.
_CASES["font_loaded_before_body"] = _settled_before_body("", _font(hold=None))
# Nor one that failed, of a 404: Chrome's frame came 0 ms after them, in each run.
_CASES["font_failed_before_body"] = _settled_before_body("", _font(hold=None, status=404))
# Nor one that the Content-Security-Policy refused, which fails at once: Chrome's frame came 0 or 1 ms after them.
_CASES["font_refused"] = _settled_before_body(
    "<meta http-equiv=Content-Security-Policy content=\"font-src 'none'\">", _font()
)
# Fonts hold the first frame until 1500 ms after the navigation started at most: with the body 1.7 s in, Chrome's frame
# came 0 ms after the timers just before it, in each run, though the font had not come.
_CASES["font_capped"] = Case(
    {
        "/": Route(
            content_type=_HTML,
            pieces=[
                (None, _PRELUDE + "<script>setTimeout(() => mark('b'), 1700);</script>" + _font_link()),
                ("b", _BEFORE_BODY + _BODY + _FRAME),
            ],
        ),
        "/f.woff2": _font(),
    }
)
# A font whose media changes after the body to another that matches holds the frame as before: Chrome's frame came 102
# or 103 ms after the timers just before the body.
_CASES["font_media_changed"] = Case(
    {
        "/": Route(
            _PRELUDE
            + _font_link(attributes="media=all")
            + _HELD_BEFORE_BODY
            + _BODY
            + "<script>document.querySelector('link').media = 'screen';</script>"
            + _HELD_FRAME,
            _HTML,
        ),
        "/f.woff2": _font(),
    }
)
# And one whose media changes after the body to another that does not match holds it no more: Chrome's frame came 0 to
# 2 ms after the timers just before the body, and the preload's load never fired.
_CASES["font_media_unmatched"] = Case(
    {
        "/": Route(
            _PRELUDE
            + _font_link(attributes="media=all")
            + _BEFORE_BODY
            + _BODY
            + "<script>document.querySelector('link').media = 'not all';</script>"
            + _FRAME,
            _HTML,
        ),
        "/f.woff2": _font(),
    }
)
# A frameset takes the body's place, so the 100 ms start with it: Chrome's frame came 102 to 104 ms after the timers
# just before it.
_CASES["font_frameset"] = Case(
    {
        "/": Route(_PRELUDE + _font_link() + _HELD_BEFORE_BODY + _HELD_FRAME + "<frameset></frameset>", _HTML),
        "/f.woff2": _font(),
    }
)
# A font preloaded in the body holds nothing: Chrome's frame came 0 ms after the timers just before the body, in each
# run.
_CASES["font_in_body"] = Case(
    {
        "/": Route(_PRELUDE + _BEFORE_BODY + _BODY + _font_link() + _FRAME, _HTML),
        "/f.woff2": _font(),
    }
)

_CHROME: dict[str, list[str]] = {
    "font_after_script": ["script", "frame, font loading, held as fonts may hold it", "1 s"],
    "font_capped": ["frame, font loading", "5 timers", "1 s"],
    "font_failed_before_body": ["frame, font failed", "5 timers", "1 s"],
    "font_in_body": ["frame, font loading", "5 timers", "1 s"],
    "font_late": ["frame, font loading, held as fonts may hold it", "1 s"],
    "font_loaded_after_body": ["script", "frame, font loaded", "5 timers", "1 s"],
    "font_loaded_before_body": ["frame, font loaded", "5 timers", "1 s"],
    "font_media_changed": ["frame, font loading, held as fonts may hold it", "1 s"],
    "font_media_unmatched": ["frame, font loading", "5 timers", "1 s"],
    "font_frameset": ["frame, font loading, held as fonts may hold it", "1 s"],
    "font_refused": ["frame, font failed", "5 timers", "1 s"],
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
def test_the_first_frame_waits_for_the_fonts_as_chrome_does(
    session: mitto.Session, server: ScriptServer, name: str
) -> None:
    server.case = _CASES[name]
    page = session._open_page(server.url(), timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
    with page:
        logged: list[str] = page.evaluate("done", timeout=_TIMEOUT_SECONDS)
        assert logged == _CHROME[name]
        assert page.uncaught_errors == []
