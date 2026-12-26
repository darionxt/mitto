"""Tests of what document.fonts tells of its faces and loads for scripts, through Session._open_page(), which stays
private until M10: `status`, `ready`, `load()`, `check()` and the events, as docs/runtime.md, "Fonts and text", says.

Each case is a page whose script keeps what the set said, and in which order. The fonts come from a local server, and
tests/data/font_face_set_cases.json keeps what headless Chrome for Testing 157.0.8103.79 gave for each case, each in a
profile of its own, through the same server and scripts. The three that ask for fonts of the machine are what headless
Chrome 157.0.8103.39 gave on Windows. tests/test_page_web_fonts.py runs the cases, and says what the names of the fonts
stand for.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from tests.page_server import TIMEOUT_SECONDS, RecordingServer
from tests.test_page_web_fonts import RELEASE_PATH, Case, face_rule, page_with, run_case, server, session, text_with

__all__ = ["server", "session"]

# What the pages can use on top of the runner's helpers: `log`, which has each event of the set with the status of the
# set and of the event's faces, the window's load event and the first promise of `ready`; said(promise), what comes of
# a promise; caught(call), what a call gives or throws; and names(faces).
_LOG = """<script>
window.log = [];
window.names = (faces) => [...faces].map((f) => `${f.family} ${f.weight} ${f.status}`);
window.watch = (set, log, name = '') => {
  for (const type of ['loading', 'loadingdone', 'loadingerror'])
    set.addEventListener(type, (e) => log.push([name + e.type, set.status, names(e.fontfaces)]));
  set.ready.then((value) => log.push([name + 'ready', set.status, value === set]));
};
window.failure = (e) => `${e?.constructor.name} ${e?.name}: ${e?.message}`;
window.said = (promise) => promise.then((value) => Array.isArray(value) ? names(value) : String(value), failure);
window.caught = (call) => { try { return call(); } catch (e) { return failure(e); } };
watch(document.fonts, log);
addEventListener('load', () => log.push('load'));
</script>"""

_RELEASE = f"fetch('{RELEASE_PATH}')"

# What a script may name a font by, some of which is none.
_FONTS = (
    *("", " ", "x", "10px", "10px x", " 10px x ", "10px 'x'", "10px X", "10px x, y", "10px x,", "10px x;", "10px x y"),
    *(
        "10px x/**/",
        "10px/2 x",
        "10px/ x",
        "10px x 10px",
        "10px x !important",
        "0 x",
        "0px x",
        "-1px x",
        "5 x",
        "50% x",
    ),
    *("2em x", "2ex x", "2rem x", "calc(1px * 3) x", "calc(sibling-index() * 1px) x", "small x", "larger x", "math x"),
    *("bold 10px x", "bolder 10px x", "300 10px x", "1001 10px x", "calc(sibling-index() * 100) 10px x"),
    *(
        "oblique calc(sibling-index() * 1deg) 10px x",
        "oblique 20deg 10px x",
        "italic small-caps bold condensed 10px/2 x",
    ),
    *("small-caps 10px x", "all-small-caps 10px x", "condensed 10px x", "80% 10px x", "caption", "menu"),
    *("inherit", "initial", "unset", "default", "revert", "revert-layer", "10px inherit", "medium initial"),
    *("10px default", "var(--x) x", "var(--x, 10px) x", "10px var(--x)", "10px serif", "10px monospace, x", "10px ''"),
)


def _logged(id: str, markup: str, script: str = "", held_path: str | None = None) -> Case:
    """Return a case that gives the log of its page, once its script has run and every load has ended."""
    return Case(id, _LOG + markup, f"{script} await landed(); await sleep(50); return log;", held_path=held_path)


def _event_cases() -> Iterator[Case]:
    """What the set says of the loads that text and scripts begin."""
    yield _logged("events-of-no-face", text_with())
    yield _logged("events-of-no-face-used", page_with(face_rule("y", "y.ttf")))
    yield _logged("events-of-a-face", page_with(face_rule("x", "x.ttf")))
    yield Case(
        "events-of-some-that-fail",
        _LOG
        + page_with(
            face_rule("x", "x.ttf") + face_rule("y", "missing-y.ttf") + face_rule("z", "broken-z.ttf"),
            text_with() + text_with("font-family: y") + text_with("font-family: z"),
        ),
        # Which of two answers comes first is up to the network, and whether the load event comes before `loading` differs
        # from run to run in Chrome.
        "await landed(); await sleep(50); const events = log.filter((entry) => entry !== 'load');"
        "for (const [, , faces] of events) faces.sort?.(); return events;",
    )
    yield _logged("events-of-one-that-fails", page_with(face_rule("x", "missing-x.ttf")))
    yield _logged("events-of-local", page_with(face_rule("x", "local(Arial)") + face_rule("y", "local(No Such Font)")))
    yield _logged(
        "events-of-no-local",
        page_with(face_rule("x", "local(No Such Font)")),
        "await landed(); log.push(names(document.fonts));",
    )
    yield _logged(
        "events-of-a-buffer",
        page_with(""),
        "const bytes = await (await fetch('half-x.ttf')).arrayBuffer(); document.fonts.add(new FontFace('x', bytes));"
        "log.push([document.fonts.status, fonts()]);",
    )
    yield _logged(
        "events-of-another-round",
        page_with(face_rule("x", "x.ttf") + face_rule("y", "y.ttf")),
        "await landed(); await sleep(50); document.querySelector('.a').style.fontFamily = 'y';"
        "log.push(document.fonts.status); document.body.offsetWidth; log.push(document.fonts.status);",
    )
    yield _logged(
        "events-of-a-face-in-no-set",
        page_with(""),
        "await sleep(50); const f = new FontFace('x', 'url(x.ttf)'); f.load(); log.push([document.fonts.status, f.status]);"
        "await f.loaded; log.push([document.fonts.status, f.status]);",
    )
    yield Case(
        "events-themselves",
        _LOG + page_with(face_rule("x", "x.ttf"), ""),
        "const seen = []; for (const type of ['onloading', 'onloadingdone', 'onloadingerror']) {"
        " seen.push(document.fonts[type]);"
        " document.fonts[type] = function (e) { seen.push([type, this === document.fonts, String(e), e.target === this,"
        " e.bubbles, e.cancelable, e.isTrusted, e.fontfaces === e.fontfaces, Object.isFrozen(e.fontfaces),"
        " e.fontfaces[0] === [...document.fonts][0]]); }; }"
        "await document.fonts.load('10px x'); await document.fonts.ready; return seen;",
    )
    yield Case(
        "events-of-scripts",
        _LOG,
        "const f = new FontFace('x', 'url(x.ttf)'); const told = (e) => [e.type, e.bubbles, e.cancelable, e.isTrusted,"
        " names(e.fontfaces), e.fontfaces === e.fontfaces, Object.isFrozen(e.fontfaces)]; const E = FontFaceSetLoadEvent;"
        "const list = [f, f]; const e = new E('b', { fontfaces: list, bubbles: true }); list.pop();"
        "return [told(new E('a')), told(e), caught(() => new E()), caught(() => E('a')),"
        " caught(() => new E('a', { fontfaces: [{}] })), caught(() => new E('a', { fontfaces: f })),"
        " caught(() => told(new E('a', { fontfaces: undefined }))), E.length, E.name];",
    )

    begun = "await sleep(50); const f = new FontFace('x', 'url(held.ttf)'); const others = [];"
    ended = f"log.push(document.fonts.status, f.status); {_RELEASE}; await f.loaded; log.push(document.fonts.status);"
    for name, steps in {
        "added": "f.load(); log.push(document.fonts.status); document.fonts.add(f);",
        "deleted": "document.fonts.add(f); f.load(); log.push(document.fonts.status); document.fonts.delete(f);",
        "cleared": "document.fonts.add(f); f.load(); log.push(document.fonts.status); document.fonts.clear();",
        "added-again": "document.fonts.add(f); f.load(); document.fonts.delete(f); document.fonts.add(f);",
        "added-again-later": "document.fonts.add(f); f.load(); document.fonts.delete(f); await sleep(50); document.fonts.add(f);",
        "deleted-for-another": "document.fonts.add(f); f.load(); document.fonts.delete(f);"
        " const g = new FontFace('y', 'url(y.ttf)'); document.fonts.add(g); await g.load();",
    }.items():
        yield _logged(f"events-while-loading-{name}", "", begun + steps + ended, held_path="/held.ttf")
    yield _logged(
        "events-of-a-load-in-a-listener",
        "",
        "await sleep(50); const x = new FontFace('x', 'url(x.ttf)'); const y = new FontFace('y', 'url(y.ttf)');"
        "document.fonts.add(x); document.fonts.add(y); let ready;"
        "document.fonts.addEventListener('loadingdone', () => { y.load(); log.push(document.fonts.ready === ready); },"
        " { once: true });"
        "x.load(); ready = document.fonts.ready; ready.then(() => log.push(['x is ready', names([x, y])])); await ready;"
        "log.push(document.fonts.ready === ready); await document.fonts.ready;",
    )
    yield Case(
        "events-of-a-frame",
        "<iframe id=frame></iframe>",
        "const doc = frame.contentDocument; const log = []; const set = doc.fonts;"
        "for (const type of ['loading', 'loadingdone', 'loadingerror']) {"
        " set.addEventListener(type, (e) => log.push([type, String(e), e.target === set, [...e.fontfaces].map((f) => f.status)]));"
        " document.fonts.addEventListener(type, () => log.push('the page')); }"
        f"doc.body.innerHTML = `<style>{face_rule('x', 'x.ttf')}</style><span style='font-family: x'>A</span>`;"
        "await landed(doc); await set.ready; await sleep(50); return [log, statuses(doc), document.fonts.status];",
    )


def _ready_cases() -> Iterator[Case]:
    """When `ready` settles, and when it is another promise."""
    yield Case(
        "ready-is-the-same-promise",
        _LOG,
        "const set = document.fonts; const before = set.ready; const seen = [before === set.ready, await before === set];"
        "const f = new FontFace('x', 'url(x.ttf)'); set.add(f); seen.push(set.ready === before, set.status); f.load();"
        "const after = set.ready; seen.push(after === before, after === set.ready, set.status, await after === set,"
        " f.status, set.status, after === set.ready); return seen;",
    )
    yield Case(
        "ready-begins-loads",
        _LOG + page_with(face_rule("x", "x.ttf") + face_rule("y", "y.ttf"), ""),
        "await sleep(50); const set = document.fonts; const before = set.ready; const seen = [set.status];"
        f"document.body.insertAdjacentHTML('beforeend', `{text_with()}`); seen.push(set.status);"
        "const after = set.ready; seen.push(set.status, before === after); await after; seen.push(statuses());"
        "document.querySelector('.a').style.fontFamily = 'y'; await set.ready; seen.push(statuses()); return seen;",
    )
    yield Case(
        "ready-that-begins-a-load-as-it-settles",
        _LOG,
        "const set = document.fonts; const x = new FontFace('x', 'url(x.ttf)'); const y = new FontFace('y', 'url(y.ttf)');"
        "set.add(x); set.add(y); await x.load(); await sleep(50); let reads = 0; Object.defineProperty(set, 'then',"
        " { configurable: true, get() { ++reads; y.load(); } }); const ready = set.ready; const again = set.ready;"
        "const seen = [reads, set.status, names([x, y]), ready === again]; delete set.then;"
        "return [...seen, await ready === set, names([x, y]), await again === set, names([x, y])];",
    )
    yield Case(
        "ready-before-the-load-event",
        f"{_LOG}<script>const f = new FontFace('x', 'url(x.ttf)'); document.fonts.add(f); f.load();"
        f"f.loaded.then(() => sleep(100)).then(() => {_RELEASE});</script><link rel=stylesheet href=/held.css>",
        "await landed(); await sleep(50); return log;",
        sheets={"/held.css": ""},
        held_path="/held.css",
    )
    yield Case(
        "ready-in-a-frame-without-a-box",
        "<iframe id=frame style='display: none'></iframe>",
        "const set = frame.contentDocument.fonts; const settled = () => Promise.race([set.ready.then((s) => s === set),"
        " sleep(1000).then(() => 'pending')]); const seen = [await settled()];"
        "const f = new frame.contentWindow.FontFace('x', 'url(x.ttf)'); set.add(f); f.load(); seen.push(set.status);"
        "seen.push(await settled(), f.status, set.status); return seen;",
    )
    yield Case(
        "ready-of-a-frame-that-went",
        f"{_LOG}<iframe id=frame></iframe>",
        "const set = frame.contentDocument.fonts; const ready = set.ready; frame.remove();"
        "return [caught(() => String(set.ready)), set.status, set.size, caught(() => set.check('10px x')),"
        " caught(() => String(set.load('10px x'))), caught(() => set.check('x')), caught(() => String(set.load('x')))];",
    )
    yield Case(
        "ready-of-documents-without-a-window",
        _LOG + page_with(face_rule("x", "x.ttf"), ""),
        "const all = []; for (const doc of [new Document(), document.implementation.createHTMLDocument('')]) {"
        " const set = doc.fonts; all.push([set.status, set.size, caught(() => set.check('10px x')),"
        " caught(() => set.check('x')), await Promise.race([said(set.load('10px y')), sleep(500).then(() => 'pending')]),"
        " await Promise.race([Promise.resolve(set.ready).then((value) => value === set), sleep(500).then(() => 'pending')])]); }"
        "return all;",
    )


def _load_cases() -> Iterator[Case]:
    """Which faces load() and check() go by, and what comes of it."""
    fonts = json.dumps(_FONTS)
    faces = page_with(
        face_rule("x", "x.ttf")
        + face_rule("x", "bold.ttf", "font-weight: 700")
        + face_rule("x", "black.ttf", "font-weight: 900")
        + face_rule("x", "italic.ttf", "font-style: italic")
        + face_rule("x", "narrow.ttf", "font-stretch: 75%")
        + face_rule("y", "y.ttf"),
        "",
    )
    without = "const root = document.documentElement; root.remove();"
    # Chrome's page crashes as it resolves 2ex without a root.
    fonts_without = json.dumps([font for font in _FONTS if font != "2ex x"])
    for name, texts, begin, end in (
        ("", fonts, "", ""),
        ("-without-a-root", fonts_without, without, "document.append(root);"),
    ):
        yield Case(
            f"load-of-each-font{name}",
            _LOG + faces,
            f"{begin} const all = []; for (const font of {texts}) {{"
            f" all.push([font, await said(document.fonts.load(font))]); await frames2(); }} {end} return all;",
        )
        yield Case(
            f"check-of-each-font{name}",
            _LOG + faces,
            f"const [x] = document.fonts; await x.load(); {begin}"
            f"const all = {texts}.map((font) => [font, caught(() => document.fonts.check(font))]); {end} return all;",
        )
    yield Case(
        "load-goes-by-the-root",
        _LOG + faces,
        "const both = async () => all.push([await said(document.fonts.load('bolder 10px x')),"
        " await said(document.fonts.load('lighter 10px x'))]); const all = []; await both();"
        "for (const weight of [100, 600, 800]) { await frames2(); document.documentElement.style.fontWeight = weight;"
        " await both(); await frames2(); await both(); } return all;",
    )
    ranges = page_with(
        face_rule("x", "x.ttf")
        + face_rule("x", "of-a.ttf", "unicode-range: U+41")
        + face_rule("x", "missing-b.ttf", "unicode-range: U+42-43")
        + face_rule("x", "emoji.ttf", "unicode-range: U+1F600")
        + face_rule("x", "surrogate.ttf", "unicode-range: U+D83D")
        + face_rule("y", "y-of-a.ttf", "unicode-range: U+41, U+20"),
        "",
    )
    texts = json.dumps(["", " ", "A", "aB", "CA", "z", "\U0001f600", "\ud83d", "A\ud83dz", "\u00e9"])
    yield Case(
        "load-of-each-text",
        _LOG + ranges,
        f"const all = []; for (const text of {texts}) for (const font of ['10px x', '10px y', '10px y, x'])"
        " all.push([text.length, font, await said(document.fonts.load(font, text))]);"
        " all.push(await said(document.fonts.load('10px y', undefined)), await said(document.fonts.load('10px y', null)));"
        "return all;",
    )
    yield Case(
        "check-of-each-text",
        _LOG + ranges,
        f"const checks = () => {texts}.map((text) => ['10px x', '10px y', '10px y, x', '10px x, serif', '10px none']"
        " .map((font) => document.fonts.check(font, text))); const before = checks(); const [x, a, , , , y] = document.fonts;"
        "await Promise.all([x.load(), y.load()]); const some = checks(); await a.load(); return [before, some, checks()];",
    )
    # Text of the root's font may have to ask for one, which what a script names does not go by.
    yield Case(
        "check-goes-by-little-of-the-root",
        _LOG + page_with(face_rule("x", "x.ttf") + face_rule("y", "y.ttf"), ""),
        "const root = document.documentElement; root.style.cssText = 'font-size-adjust: 0.7; font-variant-ligatures: none;'"
        " + 'letter-spacing: 2px; zoom: 2'; const all = []; for (const font of ['10px x', '2em x', '10ex x', 'bold 10px y'])"
        " { all.push(document.fonts.check(font)); await frames2(); all.push(statuses()); }"
        "all.push(names(await document.fonts.load('10px x'))); return all;",
    )
    yield Case(
        "load-gives",
        _LOG + page_with(face_rule("x", "x.ttf") + face_rule("y", "y.ttf"), ""),
        "const own = new FontFace('x', 'url(own.ttf)'); document.fonts.add(own); const [x, y] = document.fonts;"
        "const faces = await document.fonts.load('10px serif, y, none, x'); const again = await document.fonts.load('10px x');"
        "return [faces.map((f) => [x, y, own].indexOf(f)), Array.isArray(faces), Object.isFrozen(faces),"
        " again.map((f) => [x, y, own].indexOf(f)), await said(document.fonts.load('10px none')), log.length > 0];",
    )
    yield Case(
        "load-of-some-that-fail",
        _LOG
        + page_with(face_rule("x", "x.ttf") + face_rule("y", "missing-y.ttf") + face_rule("z", "broken-z.ttf"), ""),
        "const [x, y, z] = document.fonts; const error = await document.fonts.load('10px x, y').catch((e) => e);"
        "return [failure(error), error === await y.loaded.catch((e) => e), await said(document.fonts.load('10px x, y')),"
        " await said(document.fonts.load('10px z')), await said(x.loaded) && names([x, y, z])];",
    )
    yield Case(
        "load-arguments",
        _LOG,
        "const set = document.fonts; const own = Object.getPrototypeOf(set);"
        "return [await said(set.load()), caught(() => set.check()), await said(set.load('10px x', { toString() { throw 1; } })),"
        " await said(own.load.call({}, '10px x')), caught(() => own.check.call({}, '10px x')), set.load.length,"
        " set.check.length, Object.keys(own), await said(set.load('10px x', 'a', 1)), String(set.load('10px x'))];",
    )
    yield Case(
        "check-of-the-machines-fonts",
        _LOG + page_with(face_rule("Arial", "x.ttf") + face_rule("Mine", "y.ttf") + face_rule("serif", "z.ttf"), ""),
        "return ['Arial', 'arial', 'Nonexistent', 'sans-serif', 'Nonexistent, monospace', 'N1, N2', 'Mine', 'Mine, Arial',"
        " 'serif', '\"serif\"', 'Nonexistent, Mine'].map((family) => [family, document.fonts.check('10px ' + family)]);",
    )
    yield Case(
        "load-of-local",
        _LOG + page_with(face_rule("x", "local(Arial)") + face_rule("y", "local(No Such Font)"), ""),
        "const [x, y] = document.fonts; const load = document.fonts.load('10px x'); const at_once = [x.status, y.status,"
        " document.fonts.status]; return [at_once, await said(load), await said(document.fonts.load('10px y')),"
        " document.fonts.check('10px x'), document.fonts.check('10px y')];",
    )

    # The order in which all that waits for one face hears of it.
    yield _logged(
        "order-of-the-promises",
        "",
        "await sleep(50); const f = new FontFace('x', 'url(x.ttf)'); document.fonts.add(f);"
        "document.fonts.load('10px x').then(() => log.push('load()')); f.loaded.then(() => log.push('loaded'));"
        "document.fonts.load('10px x').then(() => log.push('second load()')); document.fonts.ready.then(() => log.push('ready'));"
        "f.load().then(() => log.push('its load()')); setTimeout(() => log.push('a task'));",
    )


def _frame_cases() -> Iterator[Case]:
    """Whether the page's first frame waits for a face: how far each is in it."""
    face = "const f = new FontFace('x', 'url(held.ttf)'); document.fonts.add(f);"
    frame = "requestAnimationFrame(() => log.push(['frame', names([f])]));"
    release = f"setTimeout(() => {_RELEASE}, 300);"
    for name, markup in {
        "and-a-face-a-script-loads": f"<script>{face} f.load(); {frame} {release}</script><body>",
        "and-a-face-the-set-loads": f"<script>{face} document.fonts.load('10px x'); {frame} {release}</script><body>",
        "and-a-face-text-does-not-ask-for": f"<script>{face} {frame} {release}</script><body>",
        "and-a-face-of-the-body": f"<body><script>{face} f.load(); {frame} {release}</script>",
        "waits-no-longer-than-it-does": f"<script>{face} f.load(); {frame} requestAnimationFrame(() => {_RELEASE});"
        "</script><body>",
    }.items():
        yield Case(
            f"frame-{name}",
            _LOG + markup,
            f"await frames2(); {_RELEASE}; await landed(); return log.filter((entry) => entry[0] === 'frame');",
            held_path="/held.ttf",
        )


CASES = [*_event_cases(), *_ready_cases(), *_load_cases(), *_frame_cases()]

_RECORDED = Path(__file__).parent / "data" / "font_face_set_cases.json"


@pytest.mark.parametrize("case", [pytest.param(case, id=case.id) for case in CASES])
def test_the_set_does_as_in_chrome(session: mitto.Session, server: RecordingServer, case: Case) -> None:
    recorded = json.loads(_RECORDED.read_text(encoding="utf-8"))["cases"][case.id]
    pages: list[Any] = []

    def open_page(url: str) -> None:
        pages.append(session._open_page(url, timeout=TIMEOUT_SECONDS))  # pyright: ignore[reportPrivateUsage]

    def evaluate(script: str) -> Any:
        return pages[0].evaluate(script, timeout=TIMEOUT_SECONDS)

    try:
        result = run_case(case, server, evaluate, open_page, len(recorded["requests"]))
    finally:
        for page in pages:
            page.close()

    assert result == recorded
