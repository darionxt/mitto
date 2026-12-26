"""Tests of the fonts that a Page's @font-face rules and FontFaces load, through Session._open_page(), which stays private
until M10.

Each case is a page whose faces name fonts of the web, one for each question that it asks: which faces load theirs, by the
text that is there, its style and the kind of source; when, against the page's own requests and its load event; how often
one URL is asked for; with which referrer, mode and initiator; and what comes of the page's text as a font lands, late or
not at all. A local server stands for the page's origin, {A}, and for another, {B}, and records each request.
tests/data/web_fonts_cases.json keeps what headless Chrome for Testing 157.0.8103.79 gave for each case, each in a profile
of its own, through the same server and scripts: the requests for fonts with the header lines that tell how they were
asked for, their resource entries, what the page's script found, and what the console says of files that are no fonts.
The two of local() sources ask for fonts of the machine, and are what headless Chrome 157.0.8103.39 gave on Windows.
"""

import base64
import json
import os
import re
import subprocess
import threading
import time
from collections.abc import Callable, Iterable, Iterator, Mapping
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_fonts import font
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

# Every page has a query, so that a Referer tells a whole URL from an origin.
_PAGE_PATH = "/page.html?q=1"
# The last request of each case, which the test makes.
_END_PATH = "/end"
RELEASE_PATH = "/release"
# Once a script has the answer of the first, the server holds back the held path's next answers until the second.
_HOLD_PATH = "/hold"
_RELEASE_AGAIN_PATH = "/release-again"

# What a case's texts name. At 20px, an A of a font is 20 pixels wide, but for these, whose name tells: half-*.ttf has one
# of 10 and fifth-*.ttf one of 4 pixels, broken-*.ttf is no font, empty-*.ttf has nothing in it, and missing-*.ttf is not
# there. No font of a Machine's or of a Mac's monospace has such letters. The server lets another origin read open-*.ttf.
_NAMED = re.compile(r"[a-z0-9-]+\.(?:ttf|woff2?|otf|svg|eot|EOT)")
_WHOLE = font({"A": 1000, "B": 800, "0": 700, "x": 600}, ascent=900, descent=300, x_height=400)
_FONTS = {
    "half": font({"A": 500, "0": 300, "x": 300}, x_height=600),
    "fifth": font({"A": 200, "0": 250}, ascent=1000, descent=0),
    "broken": b"not a font at all",
    "cut": _WHOLE[: len(_WHOLE) // 2],
    "empty": b"",
}

# The header lines of a request that tell how the page asked for it.
_LINES = ("Referer", "Origin", "Sec-Fetch-Site", "Sec-Fetch-Mode", "Sec-Fetch-Dest")

# What every page can use: landed() waits until none of the document's faces loads any more, and for the frames that
# show it. fontOf(element) tells the font of an element that has AAAA as its text, statuses() how far each face is,
# started(name) when the request of that name started, or null as long as it has no entry, which comes once it has
# ended, appeared(name) waits up to two seconds for that, and tick() for the clock to go on.
_HELPERS = """
window.frames2 = () => new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)));
window.sleep = (time) => new Promise((resolve) => setTimeout(resolve, time));
window.landed = async (doc = document) => {
  await frames2();
  for (let i = 0; i < 500 && [...doc.fonts].some((f) => f.status === 'loading'); ++i) await sleep(10);
  await frames2();
};
window.fontOf = (element) => ({ 20: 'whole', 10: 'half', 4: 'fifth' })[element.getBoundingClientRect().width / 4] ?? 'another';
window.fonts = () => [...document.querySelectorAll('.a')].map(fontOf);
window.statuses = (doc = document) => [...doc.fonts].map((f) => `${f.family} ${f.status}`);
window.started = (name) => {
  const entry = performance.getEntriesByType('resource').find((e) => new URL(e.name).pathname === '/' + name);
  return entry ? entry.startTime : null;
};
window.appeared = async (name) => {
  for (let i = 0; i < 100 && started(name) === null; ++i) await sleep(20);
  return started(name);
};
window.tick = () => { for (const now = performance.now(); performance.now() === now;); };
"""

# The resource entries of the page and of its frames.
_ENTRIES = """[window, ...Array.from(window)].flatMap((w) => w.performance.getEntriesByType('resource'))
  .filter((e) => e.name.startsWith('http')).map((e) => [e.name, e.initiatorType])"""

_LANDED = "await landed(); return [fonts(), statuses()];"
# Text of 20 pixels in no face, whose font a case names first.
_TEXT_RULE = ".a { font: 20px x, monospace; display: inline-block }"


@dataclass(frozen=True)
class Case:
    """A page, and what the test asks of it."""

    id: str
    # The page's markup, after its doctype and the helpers.
    markup: str
    # What the page runs once it has loaded: the body of an async function, whose value the case keeps.
    script: str = _LANDED
    # The page's own header lines.
    headers: tuple[tuple[str, str], ...] = ()
    # The style sheets it fetches, by path, and their header lines.
    sheets: Mapping[str, str] = field(default_factory=dict[str, str])
    sheet_headers: tuple[tuple[str, str], ...] = ()
    # The path that the server answers only once /release has been asked for.
    held_path: str | None = None


def face_rule(family: str, source: str, descriptors: str = "") -> str:
    """Return the rule of a face, where `source` is a URL or a whole src."""
    src = source if "(" in source else f"url({source})"
    return f"@font-face {{ font-family: {family}; src: {src}; {descriptors} }}"


def text_with(style: str = "", attributes: str = "") -> str:
    return f"<span class=a style='{style}' {attributes}>AAAA</span>"


def page_with(rules: str, body: str | None = None) -> str:
    return f"<style>{_TEXT_RULE} {rules}</style>{text_with() if body is None else body}"


def _container_cases() -> Iterator[Case]:
    """What loads for the text in a size container, whose size only layout tells."""
    faces = face_rule("fallback", "fallback.ttf") + face_rule("wide", "half-wide.ttf") + face_rule("wider", "wider.ttf")
    sized = (
        f"{faces} .c {{ container-type: inline-size; width: 200px }} .a {{ font-family: fallback }}"
        "@container (min-width: 100px) { .a { font-family: wide } }"
        "@container (min-width: 300px) { .a { font-family: wider } }"
    )
    inside = f"<div id=x class=c>{text_with()}</div>"
    yield Case("containers-wide", page_with(sized, inside))
    yield Case("containers-narrow", page_with(f"{sized} #x {{ width: 50px }}", inside))
    yield Case(
        "containers-starts-to-match",
        page_with(f"{sized} #x {{ width: 50px }}", inside),
        "await landed(); const before = [fonts(), statuses()]; x.style.width = '200px'; await landed();"
        "return [before, fonts(), statuses()];",
    )
    yield Case(
        "containers-pseudo-elements",
        page_with(
            f"{faces} #x {{ container-type: inline-size; width: 200px; font: 20px fallback }}"
            "#x::before { content: 'AAAA' } @container (min-width: 100px) { #x::before { font-family: wide } }",
            "<div id=x></div>",
        ),
        "await landed(); return statuses();",
    )
    yield Case(
        "containers-nested",
        page_with(
            f"{sized} #y {{ width: 50px }} @container (min-width: 150px) {{ #y {{ width: 320px }} }}",
            f"<div id=x class=c><div id=y class=c>{text_with()}</div></div>",
        ),
    )
    yield Case("containers-inline", page_with(f"{sized} #x {{ display: inline }}", inside))
    yield Case("containers-hidden", page_with(f"{sized} #x {{ content-visibility: hidden }}", inside))
    yield Case(
        "containers-read",
        page_with(sized, "<div id=x></div>"),
        f"x.innerHTML = `<div class=c>{text_with()}</div>`; const family = getComputedStyle(x.querySelector('.a'))"
        ".fontFamily; const early = statuses(); await landed(); return [family, early, fonts(), statuses()];",
    )


def _fallback_cases() -> Iterator[Case]:
    """What loads for the text in a positioned box, to which only layout gives one of its fallbacks."""
    rules = (
        f"{face_rule('own', 'own.ttf')} {face_rule('flipped', 'half-flipped.ttf')} .a {{ font-family: own }}"
        "@container anchored(fallback: flip-block) { .a { font-family: flipped } }"
        "#y { position: absolute; width: 40px; height: 40px; anchor-name: --y }"
        "#x { position: absolute; container-type: anchored; width: 200px; height: 30px; position-anchor: --y;"
        "top: anchor(bottom); position-try-fallbacks: flip-block }"
    )
    for name, top in (("fallbacks-taken", 260), ("fallbacks-left", 0)):
        yield Case(
            name,
            page_with(
                rules,
                "<div style='position: relative; width: 400px; height: 300px'>"
                f"<div id=y style='top: {top}px'></div><div id=x>{text_with()}</div></div>",
            ),
        )


def _which_cases() -> Iterator[Case]:
    """Which faces load their font."""
    yield Case(
        "which-is-used",
        page_with(face_rule("x", "used.ttf") + face_rule("y", "unused.ttf")),
    )
    yield Case("which-without-text", page_with(face_rule("x", "x.ttf"), "<div class=a></div>"))
    yield Case("which-whitespace", page_with(face_rule("x", "x.ttf"), "<div class=a> \n\t </div><pre class=a>  </pre>"))
    yield Case(
        "which-of-the-families",
        page_with(
            face_rule("x", "x.ttf") + face_rule("y", "y.ttf") + face_rule("z", "z.ttf") + face_rule("w", "w.ttf"),
            text_with("font-family: x, y")
            + text_with("font-family: monospace, z")
            + text_with("font-family: nothing, w"),
        ),
    )
    yield Case(
        "which-for-missing-letters",
        page_with(
            face_rule("x", "half-x.ttf") + face_rule("y", "y.ttf"),
            "<span class=a style='font-family: x, y'>AB</span>",
        ),
    )
    yield Case(
        "which-unicode-ranges",
        page_with(
            face_rule("x", "of-a.ttf", "unicode-range: U+41")
            + face_rule("x", "of-b.ttf", "unicode-range: U+42")
            + face_rule("x", "of-c.ttf", "unicode-range: U+43")
            + face_rule("y", "y-of-a.ttf", "unicode-range: U+41")
            + face_rule("y", "y-of-b.ttf", "unicode-range: U+42"),
            "<span class=a>AB</span><span class=a style='font-family: y'>BBBB</span>",
        ),
    )
    yield Case(
        "which-of-two-ranges",
        page_with(
            face_rule("x", "wider.ttf", "unicode-range: U+0-FF")
            + face_rule("x", "narrower.ttf", "unicode-range: U+41-5A"),
        ),
    )
    yield Case(
        "which-weights-and-styles",
        page_with(
            face_rule("x", "normal.ttf")
            + face_rule("x", "half-bold.ttf", "font-weight: 700")
            + face_rule("x", "fifth-italic.ttf", "font-style: italic")
            + face_rule("x", "wide.ttf", "font-stretch: 150%"),
            text_with("font-weight: 700") + text_with("font-style: italic"),
        ),
    )
    yield Case(
        "which-elements",
        page_with(
            "".join(face_rule(name, f"{name}.ttf") for name in ("none", "hidden", "clear", "zero", "before", "gone"))
            + "#before::before { content: 'A'; font-family: before } #gone::before { font-family: gone }",
            text_with("font-family: none; display: none")
            + text_with("font-family: hidden; visibility: hidden")
            + text_with("font-family: clear; opacity: 0")
            + text_with("font-family: zero; font-size: 0")
            + "<p id=before></p><p id=gone></p>",
        ),
        "await landed(); return statuses();",
    )
    yield Case(
        "which-marker",
        page_with(
            face_rule("marker", "marker.ttf")
            + "#marker { display: list-item } #marker::marker { content: 'A'; font-family: marker }",
            "<p id=marker></p>",
        ),
    )
    yield Case(
        "which-first-letter",
        page_with(
            face_rule("letter", "letter.ttf") + "#letter::first-letter { font-family: letter }", "<p id=letter>AB</p>"
        ),
    )
    yield Case(
        "which-button",
        page_with(face_rule("button", "button.ttf"), "<button style='font-family: button'>AAAA</button>"),
    )
    yield Case(
        "which-controls",
        page_with(
            "".join(
                face_rule(name, f"{name}.ttf") for name in ("value", "empty", "hint", "area", "option", "password")
            ),
            "<input value=AAAA style='font-family: value'><input style='font-family: empty'>"
            "<input placeholder=AAAA style='font-family: hint'><textarea style='font-family: area'>AAAA</textarea>"
            "<select style='font-family: option'><option>AAAA</select>"
            "<input type=password value=A style='font-family: password'>",
        ),
        "await landed(); return statuses();",
    )
    yield Case(
        "which-units-alone",
        page_with(
            face_rule("ex", "ex.ttf") + face_rule("ch", "ch.ttf") + face_rule("lh", "lh.ttf"),
            "<div style='font-family: ex; width: 2ex'></div><div style='font-family: ch; width: 2ch'></div>"
            "<div style='font-family: lh; height: 2lh'></div>",
        ),
        "document.body.offsetWidth; await landed(); return statuses();",
    )
    yield Case(
        "which-in-frames",
        "<iframe id=shown srcdoc=\"<style>@font-face { font-family: x; src: url(shown.ttf) }</style><p style='font-family: x'>A\">"
        "</iframe><iframe id=hidden style='display: none' srcdoc=\"<style>@font-face { font-family: x; src: url(hidden.ttf) }"
        "</style><p style='font-family: x'>A\"></iframe>",
        "await landed(shown.contentDocument); return [statuses(shown.contentDocument), statuses(hidden.contentDocument)];",
    )
    yield Case(
        "which-in-a-shadow-tree",
        page_with(face_rule("x", "x.ttf") + face_rule("y", "y.ttf"), "<div id=h></div>"),
        "h.attachShadow({ mode: 'open' }).innerHTML ="
        ' \'<style>@font-face { font-family: z; src: url(z.ttf) }</style><p style="font-family: x">A</p>'
        '<p style="font-family: z">A</p>\'; await landed(); return statuses();',
    )
    yield Case(
        "which-of-a-script",
        page_with("", text_with() + text_with("font-family: y") + text_with("font-family: z")),
        "const add = (f) => { document.fonts.add(f); return f; }; const x = add(new FontFace('x', 'url(x.ttf)'));"
        "const y = new FontFace('y', 'url(y.ttf)'); const w = add(new FontFace('w', 'url(w.ttf)'));"
        "await landed(); return [fonts(), [x, y, w].map((f) => f.status)];",
    )
    yield Case(
        "which-text-that-comes-later",
        page_with(face_rule("x", "x.ttf") + face_rule("y", "half-y.ttf"), ""),
        "const before = statuses(); document.body.insertAdjacentHTML('beforeend', '<span class=a>AAAA</span>');"
        "await landed(); const with_text = [fonts(), statuses()];"
        "document.querySelector('.a').style.fontFamily = 'y'; await landed(); return [before, with_text, fonts(), statuses()];",
    )


def _frame_cases() -> Iterator[Case]:
    """Which document's text a face of another window's is for."""
    text = "<span id=e style='font: 20px x, monospace; display: inline-block'>AAAA</span>"
    yield Case(
        "frames-with-a-face-of-the-page",
        f'<iframe id=frame srcdoc="{text}"></iframe>',
        "const doc = frame.contentDocument; const f = new FontFace('x', 'url(x.ttf)'); doc.fonts.add(f); await frames2();"
        "for (let i = 0; i < 100 && f.status === 'unloaded'; ++i) await sleep(10); const asked = f.status !== 'unloaded';"
        "await landed(doc); const e = doc.getElementById('e'); const seen = [asked, f.status, fontOf(e), statuses()];"
        "e.textContent = 'AAAA'; return [...seen, fontOf(e), statuses(doc)];",
    )


def _source_cases() -> Iterator[Case]:
    """Which of a face's sources load."""
    sources = {
        "plain": "url(plain.woff)",
        "format": "url(format.woff) format('woff')",
        "wrong-format": "url(wrong.woff) format('truetype')",
        "no-format": "url(no-format.ttf) format(nothing)",
        "tech": "url(tech.ttf) format(truetype) tech(variations)",
        "no-tech": "url(no-tech.ttf) format(truetype) tech(nothing)",
        "tech-that-is-off": "url(off.ttf) format(truetype) tech(incremental), url(half-next.ttf)",
        "svg": "url(old.svg) format('svg')",
        "plain-svg": "url(plain.svg)",
        "eot": "url(old.eot)",
        "eot-upper": "url(upper.EOT)",
        "eot-query": "url('query.eot?#iefix')",
        "eot-format": "url(format.eot) format('embedded-opentype')",
        "eot-as-truetype": "url(truetype.eot) format('truetype')",
    }
    yield Case(
        "source-formats",
        page_with(
            "".join(face_rule(name, source) for name, source in sources.items()),
            "".join(text_with(f"font-family: {name}, monospace") for name in sources),
        ),
        "await landed(); return statuses();",
    )
    for name, first in {
        "missing": "url(missing-one.ttf)",
        "broken": "url(broken-one.ttf)",
        "empty": "url(empty-one.ttf)",
        "eot": "url(one.eot)",
        "blocked": "url(//{B}/closed.ttf)",
        "nothing": "url(http://a:b:c/)",
        "local": "local(No Such Font)",
    }.items():
        yield Case(f"source-after-{name}", page_with(face_rule("x", f"{first}, url(half-next.ttf), url(last.ttf)")))
    yield Case(
        "source-files-that-are-no-fonts",
        page_with(
            face_rule("x", "broken-x.ttf") + face_rule("y", "cut-y.ttf") + face_rule("z", "empty-z.ttf"),
            text_with() + text_with("font-family: y") + text_with("font-family: z"),
        ),
    )
    yield Case("source-last-fails", page_with(face_rule("x", "url(missing-one.ttf), url(broken-two.ttf)")))
    yield Case(
        "source-local-first",
        page_with(face_rule("x", "local(Arial), url(x.ttf)")),
        "await landed(); return statuses();",
    )
    yield Case(
        "source-next-family-after-failure",
        page_with(face_rule("x", "missing-x.ttf") + face_rule("y", "half-y.ttf"), text_with("font-family: x, y")),
    )
    # Text gives these their status too, with no script that reads a width.
    yield Case(
        "source-local-alone",
        page_with(
            "".join(face_rule(name, "local(Arial)") for name in ("x", "unused"))
            + face_rule("y", "local(No Such Font)")
            + face_rule("z", "local(No Such Font), local(Arial)"),
            text_with() + text_with("font-family: y") + text_with("font-family: z"),
        ),
        "await landed(); const before = statuses(); document.fonts.add(new FontFace('w', 'local(Arial)'));"
        "document.querySelector('.a').style.fontFamily = 'w'; await landed(); return [before, statuses()];",
    )
    yield Case(
        "source-data",
        page_with("", text_with() + text_with("font-family: unused")),
        "const bytes = new Uint8Array(await (await fetch('half-x.ttf')).arrayBuffer());"
        "const url = `data:font/ttf;base64,${btoa(String.fromCharCode(...bytes))}`;"
        "const style = document.createElement('style'); const [a] = document.querySelectorAll('.a');"
        "style.textContent = `@font-face { font-family: x; src: url(${url}) } @font-face { font-family: y; src: url(${url}) }"
        " @font-face { font-family: z; src: url(data:nothing), url(whole.ttf) }`; document.head.append(style);"
        "const seen = [fontOf(a), statuses()]; await landed(); a.style.fontFamily = 'z'; await landed();"
        "return [seen, statuses(), fontOf(a), performance.getEntriesByType('resource').filter((e) => e.name.startsWith('data:')).length];",
    )
    yield Case(
        "source-blob",
        page_with(""),
        "const url = URL.createObjectURL(await (await fetch('half-x.ttf')).blob());"
        "const gone = URL.createObjectURL(new Blob(['x'])); URL.revokeObjectURL(gone);"
        "const style = document.createElement('style');"
        "style.textContent = `@font-face { font-family: x; src: url(${gone}), url(${url}) }`; document.head.append(style);"
        "await landed(); return [fonts(), statuses()];",
    )


def _url_cases() -> Iterator[Case]:
    """How often one URL is asked for, and how."""
    yield Case(
        "urls-shared",
        page_with(
            face_rule("x", "same.ttf") + face_rule("y", "same.ttf") + face_rule("z", "url('same.ttf#part')"),
            text_with() + text_with("font-family: y") + text_with("font-family: z"),
        ),
        "document.fonts.add(new FontFace('w', 'url(same.ttf)')); document.body.style.font = '20px w';"
        "document.body.append('A'); await landed(); return [fonts(), statuses()];",
    )
    yield Case(
        "urls-face-made-again",
        "<style id=s>" + face_rule("x", "x.ttf") + face_rule("y", "missing-y.ttf") + f"</style><style>{_TEXT_RULE}</style>"
        + text_with() + text_with("font-family: y, monospace"),
        "await landed(); const sheet = s; const add = async (text, where) => { const style = document.createElement('style');"
        " style.textContent = text; where(style); await landed(); };"
        "await add('@font-face { font-family: w; src: url(w.ttf) }', (style) => s.before(style)); const first = fonts();"
        "s.sheet.insertRule('@font-face { font-family: v; src: url(v.ttf) }', 0); await landed();"
        "sheet.remove(); await landed(); const without = fonts(); document.head.append(sheet); await landed();"
        "return [first, without, fonts(), statuses()];",
    )  # fmt: skip
    yield Case(
        "urls-failed-again",
        page_with("", text_with()),
        "const add = async () => { document.fonts.clear(); document.fonts.add(new FontFace('x', 'url(missing-x.ttf)'));"
        " await landed(); }; await add(); await add(); return statuses();",
    )
    yield Case(
        "urls-of-another-origin",
        page_with(
            face_rule("x", "//{B}/closed.ttf") + face_rule("y", "//{B}/open-y.ttf"),
            text_with() + text_with("font-family: y, monospace"),
        ),
    )
    yield Case(
        "urls-modifiers",
        page_with(
            face_rule("a", "url('a.ttf' referrer-policy(no-referrer))")
            + face_rule("b", "url('//{B}/open-b.ttf' referrer-policy(unsafe-url))")
            + face_rule("c", "url('//{B}/open-c.ttf' cross-origin(anonymous))")
            + face_rule("d", "url('//{B}/open-d.ttf' cross-origin(use-credentials))")
            + face_rule("e", "url('e.ttf' integrity('sha256-AAAA'))"),
            "".join(text_with(f"font-family: {name}, monospace") for name in "abcde"),
        ),
    )
    yield Case(
        "urls-from-sheets",
        f"<link rel=stylesheet href=sheets/linked.css><style>{_TEXT_RULE}</style>"
        + text_with()
        + text_with("font-family: y"),
        sheets={
            "/sheets/linked.css": "@import 'imported.css';" + face_rule("x", "../half-linked.ttf"),
            "/sheets/imported.css": face_rule("y", "../fifth-imported.ttf"),
        },
    )
    # A relative url() resolves against no sheet of a data: URL, and for a font not against the document later either.
    unresolved = (
        "@font-face{font-family:x;src:url(x.ttf)}@font-face{font-family:y;src:url(y.ttf),url(http://{B}/open-half.ttf)}"
    )
    yield Case(
        "urls-unresolved",
        f"<link rel=stylesheet href='data:text/css,{unresolved}'><style>{_TEXT_RULE}</style>"
        + text_with()
        + text_with("font-family: y, monospace"),
    )
    for policy in ("no-referrer", "unsafe-url", "origin"):
        headers = (("Referrer-Policy", policy),)
        yield Case(
            f"urls-page-with-{policy}",
            f"<link rel=stylesheet href=sheets/linked.css><style>{_TEXT_RULE} {face_rule('y', 'inline.ttf')}"
            f"{face_rule('w', '//{B}/open-inline.ttf')}</style>"
            + "".join(text_with(f"font-family: {name}, monospace") for name in "xyzw"),
            "document.fonts.add(new FontFace('z', 'url(//{B}/open-script.ttf)')); await landed(); return statuses();",
            headers=headers,
            sheets={"/sheets/linked.css": face_rule("x", "../linked.ttf")},
        )
        yield Case(
            f"urls-sheet-with-{policy}",
            f"<link rel=stylesheet href=sheets/linked.css><style>{_TEXT_RULE}</style>"
            + text_with()
            + text_with("font-family: y"),
            sheets={"/sheets/linked.css": face_rule("x", "../linked.ttf") + face_rule("y", "//{B}/open-linked.ttf")},
            sheet_headers=headers,
        )
    listen = (
        "<script>window.violations = []; addEventListener('securitypolicyviolation', (event) =>"
        " violations.push([event.effectiveDirective, event.blockedURI.replace(location.origin, ''), event.disposition]));"
        "</script>"
    )
    for name, header in {
        "enforced": "Content-Security-Policy",
        "report-only": "Content-Security-Policy-Report-Only",
    }.items():
        yield Case(
            f"urls-csp-{name}",
            listen + page_with(face_rule("x", "url(blocked.ttf), url(blocked-too.ttf)") + face_rule("y", "unused.ttf")),
            "await landed(); return [violations, fonts(), statuses()];",
            headers=((header, "font-src 'none'"),),
        )
    preload = "<link rel=preload as=font href=x.ttf{}>"
    yield Case(
        "urls-of-a-page-that-goes-on",
        page_with(face_rule("x", "x.ttf"), "<div id=e>AAAA</div>"),
        "await frames2(); history.replaceState(null, '', '/other.html?q=2'); e.className = 'a'; await landed();"
        "document.fonts.add(new FontFace('y', 'url(y.ttf)')); e.style.fontFamily = 'y'; await landed();"
        "return [fontOf(e), statuses()];",
    )
    yield Case("urls-preloaded", preload.format(" crossorigin") + page_with(face_rule("x", "x.ttf")))
    yield Case("urls-preloaded-without-cors", preload.format("") + page_with(face_rule("x", "x.ttf")))
    yield Case("urls-preloaded-in-vain", preload.format(" crossorigin") + page_with(face_rule("x", "x.ttf"), ""))


def _when_cases() -> Iterator[Case]:
    """When a font is asked for, against the page's own requests and its load event, and what the text does then. The page
    compares when requests started, as Chrome sends a font's on another thread, so that they reach the server in either
    order."""
    own = "tick(); window.own = fetch('own'); tick();"
    named = page_with(face_rule("x", "x.ttf"), "<div id=e>AAAA</div>")
    for name, script in {
        "no-read": f"e.className = 'a'; {own}",
        "computed-style": f"e.className = 'a'; getComputedStyle(e).color; {own}",
        "computed-width": f"e.className = 'a'; getComputedStyle(e).width; {own}",
        "layout": f"e.className = 'a'; e.offsetWidth; {own}",
        "status": f"e.className = 'a'; statuses(); {own}",
        "microtask": f"e.className = 'a'; await null; {own}",
        "task": f"e.className = 'a'; await sleep(0); {own}",
        "animation-frame": f"e.className = 'a'; await new Promise(requestAnimationFrame); {own}",
        "two-animation-frames": f"e.className = 'a'; await frames2(); {own}",
        "changed-back": f"e.className = 'a'; e.className = ''; {own}",
    }.items():
        yield Case(
            f"when-{name}",
            named,
            f"{script} const font = await appeared('x.ttf'); return font && font < await appeared('own');",
        )
    yield Case(
        "when-status-changes",
        named,
        "const seen = [statuses()]; e.className = 'a'; seen.push(statuses()); getComputedStyle(e).color; seen.push(statuses());"
        "e.offsetWidth; seen.push(statuses(), fontOf(e)); await landed(); return [...seen, statuses(), fontOf(e)];",
    )
    yield Case(
        "when-loaded-already",
        named + text_with(),
        "await landed(); e.className = 'a'; const at_once = fontOf(e); document.fonts.add(new FontFace('y', 'url(x.ttf)'));"
        "e.style.fontFamily = 'y'; const first = [fontOf(e), statuses()]; await landed(); return [at_once, first, fontOf(e)];",
    )

    loaded = (
        "await appeared('x.ttf'); const [page] = performance.getEntriesByType('navigation');"
        "const [font] = performance.getEntriesByName(new URL('x.ttf', location).href);"
        "return font ? [font.startTime < page.loadEventStart, font.responseEnd <= page.loadEventStart] : null;"
    )
    release = f"fetch('{RELEASE_PATH}')"
    yield Case("when-parsed", page_with(face_rule("x", "x.ttf")), loaded)
    yield Case(
        "when-load-waits",
        page_with(face_rule("x", "x.ttf"))
        + "<script>addEventListener('DOMContentLoaded', () => requestAnimationFrame(() =>"
        f" setTimeout(() => {release}, 200)));</script>",
        loaded,
        held_path="/x.ttf",
    )
    yield Case(
        "when-named-in-load-event",
        named + "<script>addEventListener('load', () => { e.className = 'a'; });</script>",
        loaded,
    )

    # Text that has the next font of its style until the font lands, and then is laid out anew, with what goes by it.
    landing = (
        "const read = () => [fontOf(e), e.offsetHeight === other.offsetHeight, ...['ex', 'ch', 'lh', 'after'].map((id) =>"
        " document.getElementById(id).getBoundingClientRect().width === document.getElementById(id + '2').getBoundingClientRect().width)];"
        f"await frames2(); const before = read(); {release}; await landed(); return [before, fontOf(e), e.offsetHeight,"
        " ...['ex', 'ch', 'lh'].map((id) => document.getElementById(id).offsetWidth), document.getElementById('after').offsetLeft];"
    )
    rows = "".join(
        f"<div id={name}{number} style='font: 20px {family}monospace; line-height: normal; width: {width}'></div>"
        for number, family in (("", "x, "), ("2", ""))
        for name, width in (("ex", "10ex"), ("ch", "10ch"), ("lh", "10lh"))
    )
    inline = "<div style='font: 20px {}monospace'><span>AAAA</span><b id={} style='display: inline-block; width: 7px'></b></div>"
    yield Case(
        "when-it-lands",
        "<style>#e, #other { font: 20px x, monospace; display: inline-block; line-height: normal } #other { font-family: monospace }"
        f"</style><span id=e>AAAA</span><span id=other>AAAA</span>{rows}{inline.format('x, ', 'after')}{inline.format('', 'after2')}"
        "<script>addEventListener('load', () => { document.head.insertAdjacentHTML('beforeend',"
        f" '<style>{face_rule('x', 'x.ttf')}</style>'); }});</script>",
        landing,
        held_path="/x.ttf",
    )
    yield Case(
        "when-the-next-family-is-there",
        page_with("", text_with("font-family: x, y")),
        "const y = document.createElement('style'); y.textContent = '@font-face { font-family: y; src: url(half-y.ttf) }';"
        "document.head.append(y); document.body.insertAdjacentHTML('beforeend', '<span class=a style=\"font-family: y\">AAAA</span>');"
        "await landed(); const x = document.createElement('style');"
        "x.textContent = '@font-face { font-family: x; src: url(x.ttf) }'; document.head.append(x); await frames2();"
        f"const pending = fonts(); {release}; await landed(); return [pending, fonts(), statuses()];",
        held_path="/x.ttf",
    )
    for display in ("auto", "block", "swap", "fallback", "optional"):
        for name, wait in (("early", "await frames2(); await frames2();"), ("late", "await sleep(3400);")):
            yield Case(
                f"when-{display}-is-{name}",
                named,
                f"const f = new FontFace('x', 'url(half-held.ttf)', {{ display: '{display}' }}); document.fonts.clear();"
                f"document.fonts.add(f); e.className = 'a'; {wait} const before = f.status; {release}; await landed();"
                "e.style.color = 'red'; await landed(); const after = [f.status, fontOf(e) === 'half'];"
                "e.textContent = 'AAAA'; return [before, after, fontOf(e) === 'half'];",
                held_path="/half-held.ttf",
            )
    unnamed = page_with("", "<div id=e>AAAA</div>")
    # A frame that showed text before the font came keeps it from the text for good. Only a font that was there when the
    # face was made is in time, as a preload's is. That of another face is asked for again after the load event.
    preload = (
        "const link = document.createElement('link'); link.rel = 'preload'; link.as = 'font'; link.crossOrigin = '';"
        "const ended = new Promise((resolve) => { link.onload = resolve; }); link.href = 'half-held.ttf';"
        "document.head.append(link); await frames2();"
    )
    optional = (
        "const f = new FontFace('x', 'url(half-held.ttf)', { display: 'optional' }); document.fonts.add(f);"
        " {} e.className = 'a'; await frames2(); await frames2(); {release}; await landed();"
        " const after = [f.status, fontOf(e) === 'half']; e.textContent = 'AAAA'; return [after, fontOf(e) === 'half'];"
    )
    other = "const other = new FontFace('y', 'url(half-held.ttf)'); document.fonts.add(other); other.load(); await frames2();"
    loaded_and_held = f"{other} {release}; await other.loaded; await fetch('{_HOLD_PATH}');"
    release_again = f"fetch('{_RELEASE_AGAIN_PATH}')"
    for name, first, then, last in (
        ("a-script-loads", "", "f.load(); await frames2();", release),
        ("a-preload-loads", preload, "", release),
        ("another-face-loads", other, "", release),
        ("a-preload-has-loaded", f"{preload} {release}; await ended;", "", release),
        ("another-face-has-loaded", loaded_and_held, "", release_again),
    ):
        script = first + optional.replace("{}", then).replace("{release}", last)
        yield Case(f"when-optional-and-{name}", unnamed, script, held_path="/half-held.ttf")
    data_url = "data:font/ttf;base64," + base64.b64encode(_FONTS["half"]).decode()
    yield Case(
        "when-optional-of-a-data-url",
        unnamed,
        f"const f = new FontFace('x', 'url({data_url})', {{ display: 'optional' }}); document.fonts.add(f);"
        "e.className = 'a'; await frames2(); await landed(); e.textContent = 'AAAA'; return [f.status, fontOf(e)];",
    )


CASES = [
    *_which_cases(),
    *_container_cases(),
    *_fallback_cases(),
    *_frame_cases(),
    *_source_cases(),
    *_url_cases(),
    *_when_cases(),
]

# What a Page does otherwise than Chrome, each a Known Gap that docs/runtime.md names.
_KNOWN_GAPS = {
    "containers-hidden": "a script that measures hidden content does not have it laid out",
    "which-marker": "layout has no box for a ::marker",
    "which-first-letter": "layout has no box for a ::first-letter",
    "which-controls": "layout has no text in a control",
}


def run_case(
    case: Case,
    server: RecordingServer,
    evaluate: Callable[[str], Any],
    open_page: Callable[[str], None],
    expected: int | None = None,
) -> dict[str, Any]:
    """Run `case` against `server` in a page that `open_page` opens and `evaluate` runs scripts in, and return what
    came of it.

    Once the page has loaded and its script has run, two frames pass, and a request of the test's ends the case, so that
    every font that text needs has been asked for. It can pass theirs on another connection, so the server waits for
    `expected` of them, or, for a recording, until no other has come for a second.
    """
    # localhost is another origin than 127.0.0.1, and resolves to it.
    own_host = server.origin.removeprefix("http://")
    other_host = own_host.replace("127.0.0.1", "localhost")

    def fill(text: str) -> str:
        return text.replace("{A}", own_host).replace("{B}", other_host)

    def as_recorded(text: str) -> str:
        return text.replace(f"http://{other_host}", "{B}").replace(f"http://{own_host}", "{A}")

    texts = [case.markup, case.script, *case.sheets.values()]
    for name in {name for text in texts for name in _NAMED.findall(text)}:
        kind = name.split("-")[0]
        if kind != "missing":
            headers = [("Access-Control-Allow-Origin", "*")] if kind == "open" else []
            server.route(f"/{name}", _FONTS.get(kind, _WHOLE), "font/ttf", headers)
    for path, text in case.sheets.items():
        server.route(path, fill(text).encode(), "text/css", list(case.sheet_headers))
    for path in (RELEASE_PATH, _RELEASE_AGAIN_PATH, _HOLD_PATH, "/own", _END_PATH):
        server.route(path, b"x", "text/plain")
    if case.held_path is not None:
        server.routes[case.held_path].hold = release = threading.Event()
        threading.Thread(target=_release, args=(server, release), daemon=True).start()
        if _HOLD_PATH in case.script:
            server.routes[_HOLD_PATH].hold = held = threading.Event()
            threading.Thread(target=_hold_again, args=(server, release, held), daemon=True).start()
    markup = f"<!doctype html><link rel=icon href='data:,'><script>{_HELPERS}</script>{fill(case.markup)}"

    open_page(server.page(_PAGE_PATH, markup, list(case.headers)))
    value = evaluate(f"(async () => {{ {fill(case.script)} }})()")
    evaluate(f"frames2().then(() => fetch('{_END_PATH}')).then(() => null)")
    _wait_for_fonts(server, expected)
    entries = _entries_of_all(server, evaluate)

    with server.requested:
        requests = [
            [path, {name: as_recorded(value) for name, value in lines if name in _LINES}]
            for path, lines in server.requests
            if _is_of_font(path)
        ]
    return {
        "requests": sorted(requests, key=json.dumps),
        "entries": sorted([as_recorded(url), initiator] for url, initiator in entries if _is_of_font(_path_of(url))),
        "value": value,
    }


def font_messages(server: RecordingServer, messages: Iterable[tuple[str, str]]) -> list[list[str]]:
    """Return what a console says of files that are no fonts, by level and text without the server's origins. The files
    come in any order, and so do the messages of two of them."""
    return sorted(
        [level, text.replace(server.origin.replace("127.0.0.1", "localhost"), "{B}").replace(server.origin, "{A}")]
        for level, text in messages
        if text.startswith(("Failed to decode downloaded font: ", "OTS parsing error: "))
    )


def _release(server: RecordingServer, release: threading.Event) -> None:
    server.wait_for_path(RELEASE_PATH)
    release.set()


def _hold_again(server: RecordingServer, release: threading.Event, held: threading.Event) -> None:
    server.wait_for_path(_HOLD_PATH)
    release.clear()
    held.set()
    server.wait_for_path(_RELEASE_AGAIN_PATH)
    release.set()


def _path_of(url: str) -> str:
    return "/" + url.split("/", 3)[3].split("#")[0]


def _is_of_font(path: str) -> bool:
    return _NAMED.fullmatch(path.removeprefix("/").split("?")[0]) is not None


def _font_count(server: RecordingServer) -> int:
    return sum(_is_of_font(path) for path, _ in server.requests)


def _wait_for_fonts(server: RecordingServer, expected: int | None) -> None:
    with server.requested:
        if expected is not None:
            server.requested.wait_for(lambda: _font_count(server) >= expected, TIMEOUT_SECONDS)
            return
        while server.requested.wait(1):
            pass


def _entries_of_all(server: RecordingServer, evaluate: Callable[[str], Any]) -> list[tuple[str, str]]:
    """Return the resource entries once there is one for each font that the server was asked for."""
    deadline = time.monotonic() + TIMEOUT_SECONDS
    while True:
        entries: list[tuple[str, str]] = [(url, initiator) for url, initiator in evaluate(_ENTRIES)]
        missing = {path for path in server.paths() if _is_of_font(path)} - {_path_of(url) for url, _ in entries}
        if not missing or time.monotonic() > deadline:
            return entries
        time.sleep(0.05)


_RECORDED = Path(__file__).parent / "data" / "web_fonts_cases.json"


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session whose display has the scale of headless Chrome's, or skip if no Page program lies beside the
    library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session:
        yield session


@pytest.mark.parametrize(
    "case",
    [
        pytest.param(
            case,
            marks=[pytest.mark.xfail(reason=_KNOWN_GAPS[case.id], raises=AssertionError, strict=True)]
            if case.id in _KNOWN_GAPS
            else [],
            id=case.id,
        )
        for case in CASES
    ],
)
def test_a_face_loads_its_font_as_in_chrome(session: mitto.Session, server: RecordingServer, case: Case) -> None:
    everything = json.loads(_RECORDED.read_text(encoding="utf-8"))
    recorded = everything["cases"][case.id]
    pages: list[Any] = []

    def open_page(url: str) -> None:
        pages.append(session._open_page(url, timeout=TIMEOUT_SECONDS))  # pyright: ignore[reportPrivateUsage]

    def evaluate(script: str) -> Any:
        return pages[0].evaluate(script, timeout=TIMEOUT_SECONDS)

    # A gap is not worth the wait for requests that never come.
    expected = None if case.id in _KNOWN_GAPS else len(recorded["requests"])
    try:
        result = run_case(case, server, evaluate, open_page, expected)
        messages = font_messages(server, ((message.level, message.text) for message in pages[0].console_messages))
    finally:
        for page in pages:
            page.close()

    assert result == recorded
    assert messages == everything["console"].get(case.id, [])


def test_a_face_that_loads_outlives_a_collection() -> None:
    # The page holds only the promises. gc() is V8's, which --expose-gc gives the Page program.
    program = os.environ.get("MITTO_PAGE_PROGRAM")
    if not program:
        pytest.skip("no Page program; set MITTO_PAGE_PROGRAM to run this test")
    url = "data:font/ttf;base64," + base64.b64encode(_WHOLE).decode()
    script = f"""(async () => {{
        const load = (i) => new FontFace('x' + i, "url({url})").load().then((face) => face.family + face.status);
        const promises = Array.from({{ length: 8 }}, (_, i) => load(i));
        gc();
        return (await Promise.all(promises)).join();
    }})()"""
    result = subprocess.run(
        [program, "--js-flags=--expose-gc", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    expected = ",".join(f"x{i}loaded" for i in range(8))
    assert (result.returncode, result.stderr, result.stdout) == (0, "", f"{expected}\n")
