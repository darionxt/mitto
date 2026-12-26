"""Tests of the font faces that a Page's document has of its own, those of @font-face rules and of FontFace, through
Session._open_page(), which stays private until M10.

Each case is a page and a script that asks one question about them: what a descriptor takes and gives, which faces
document.fonts holds and in which order, what a face made of a buffer says of itself, and which face text is laid out
in. tests/data/font_faces_cases.json keeps what headless Chrome for Testing 157.0.8103.79 gave for each case, each in a
profile of its own, through the same server and scripts. The two of local() sources ask for fonts of the machine, and are what headless
Chrome 157.0.8103.39 gave on Windows. No face here has a url() source that is asked for.
"""

import json
from collections.abc import Callable, Iterator, Mapping
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_fonts import font
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

# At 20px, an A of these is 20, 10 and 4 pixels wide, which no font of a Machine's or of a Mac's monospace is. The B of
# the first is of another width, as a face may have only some of a text's characters.
_FONTS = {
    "/whole.ttf": font({"A": 1000, "B": 800, "0": 700, "x": 600}, ascent=900, descent=300, x_height=400),
    "/half.ttf": font({"A": 500, "0": 300, "x": 300}, x_height=600),
    "/fifth.ttf": font({"A": 200, "0": 250}, ascent=1000, descent=0),
    "/kerned.ttf": font({"A": 1000, "B": 800}, kerning={"AB": -300}),
    "/no-font.ttf": b"not a font at all",
}

# What every page can use: buffer(name) for the bytes of a font, face(name, font, descriptors) for one made of them,
# width(text, style) for how wide a text comes out, and used(style) for the font that an A of a style is in. described()
# has a face as text, and caught() what a script threw. A promise that nobody asks about says nothing.
_HELPERS = """
window.buffer = async (name) => (await fetch(name + '.ttf')).arrayBuffer();
window.face = async (family, name, descriptors) => {
  const made = new FontFace(family, await buffer(name), descriptors);
  made.loaded.catch(() => {});
  return made;
};
window.width = (text, style, doc = document) => {
  const span = doc.createElement('span');
  span.style.cssText = 'display: inline-block; white-space: pre; font: 20px monospace;' + style;
  span.textContent = text;
  doc.body.append(span);
  const { width } = span.getBoundingClientRect();
  span.remove();
  return width;
};
window.used = (style, doc = document) =>
  ({ 20: 'whole', 10: 'half', 4: 'fifth' })[width('AAAA', style, doc) / 4] ?? 'another';
window.named = (doc = document) => [...doc.fonts].map((f) => f.family);
window.DESCRIPTORS = ['family', 'style', 'weight', 'stretch', 'width', 'unicodeRange', 'variant', 'featureSettings',
  'variationSettings', 'display', 'ascentOverride', 'descentOverride', 'lineGapOverride', 'sizeAdjust'];
window.described = (f) => Object.fromEntries([...DESCRIPTORS, 'status'].map((name) => [name, String(f[name])]));
window.caught = (run) => { try { return String(run()); } catch (e) { return `${e.constructor.name} ${e.name}: ${e.message}`; } };
window.settled = (promise) => promise.then((v) => `fulfilled ${v?.constructor?.name}`,
  (e) => `rejected ${e?.constructor?.name} ${e?.name}: ${e?.message}`);
"""


@dataclass(frozen=True)
class Case:
    """A page, and what the test asks of it."""

    id: str
    # What the page runs once it has loaded: the body of an async function, whose value the case keeps.
    script: str
    # The page's markup, after its doctype and the helpers.
    markup: str = ""
    # The style sheets it fetches, by path.
    sheets: Mapping[str, str] = field(default_factory=dict[str, str])


# Values of each descriptor, some of which it does not take.
_VALUES = {
    "family": ["y", "y z", "'y'", '"y z"', "1y", "a 1", "y, z", "serif", "inherit", "", " y ", "y  z", "\\\\31 y"],
    "style": [
        "normal",
        "italic",
        "oblique",
        "oblique 20deg",
        "oblique 10deg 30deg",
        "oblique 30deg 10deg",
        "ITALIC",
        "oblique 100deg",
        "left",
        "inherit",
        "",
    ],
    "weight": ["normal", "bold", "400", "100 900", "900 100", "350.5", "0", "1001", "bolder", "calc(100 + 300)", "x"],
    "stretch": ["normal", "condensed", "50%", "50% 200%", "200% 50%", "ultra-expanded", "-1%", "1", "x"],
    "width": ["normal", "condensed", "50% 200%", "x"],
    "unicodeRange": ["U+41", "u+0041-005a", "U+4??", "U+0-10FFFF", "U+41, U+61-7A", "U+5A-41", "U+110000", "A", ""],
    "variant": ["normal", "small-caps", "none", "common-ligatures small-caps", "x"],
    "featureSettings": ["normal", "'smcp'", '"smcp" off', "'smcp' 1, 'liga' 0", "'toolong'", "smcp"],
    "variationSettings": ["normal", "'wght' 500", '"wght" 1.5, "wdth" 2', "'wght'", "x"],
    "display": ["auto", "block", "swap", "fallback", "optional", "SWAP", "none", "x"],
    "ascentOverride": ["normal", "50%", "0%", "-1%", "10px", "calc(10% + 5%)", "x"],
    "descentOverride": ["normal", "120%", "-1%", "1"],
    "lineGapOverride": ["normal", "0%", "-1%", "auto"],
    "sizeAdjust": ["100%", "50%", "0%", "-1%", "normal", "1"],
}

_SOURCES = [
    "url(x.ttf)",
    "url('x.ttf') format('woff2')",
    "url(x.ttf) format(woff2) tech(variations)",
    "url(x.ttf) format(nothing)",
    "url(x.ttf), local(Arial)",
    "local(No Such Font)",
    "local('No Such Font'), url(x.ttf)",
    "url()",
    "none",
    "inherit",
    "x.ttf",
    "url(x.ttf),",
    "",
]


def _descriptor_cases() -> Iterator[Case]:
    """What the descriptors take and give."""
    yield Case("descriptors-defaults", "return described(new FontFace('x', 'local(No Such Font)'));")
    for name, values in _VALUES.items():
        texts = json.dumps(values)
        if name != "family":
            yield Case(
                f"descriptors-made-{name}",
                f"return Promise.all({texts}.map(async (value) => {{"
                f" const f = new FontFace('x', 'url(x.ttf)', {{ {name}: value }});"
                f" return [value, f.{name}, f.status, f.status === 'error' ? await settled(f.loaded) : null]; }}));",
            )
        yield Case(
            f"descriptors-set-{name}",
            f"return {texts}.map((value) => {{ const f = new FontFace('x', 'url(x.ttf)');"
            f" return [value, caught(() => {{ f.{name} = value; }}), f.{name}, f.status]; }});",
        )
    yield Case(
        "descriptors-families",
        f"return {json.dumps(_VALUES['family'])}.map((value) => {{"
        " const f = new FontFace(value, 'url(x.ttf)'); return [value, f.family, f.status]; });",
    )
    yield Case(
        "descriptors-sources",
        f"return Promise.all({json.dumps(_SOURCES)}.map(async (value) => {{ const f = new FontFace('x', value);"
        " return [value, f.status, f.status === 'error' ? await settled(f.loaded) : null]; }));",
    )
    yield Case(
        "descriptors-two-that-fail",
        "const f = new FontFace('x', 'x', { weight: 'x', style: 'y' });"
        " return [described(f), await settled(f.loaded), await settled(f.load())];",
    )
    yield Case(
        "descriptors-arguments",
        "return [caught(() => new FontFace()), caught(() => new FontFace('x')), caught(() => FontFace('x', 'y')),"
        " caught(() => new FontFace('x', 'url(x)', 1)), caught(() => new FontFace('x', 'url(x)', null).weight)];",
    )
    rule = (
        "@font-face { font-family: 'x y'; src: url(x.ttf); font-style: oblique 40deg; font-weight: bold;"
        " font-stretch: ultra-expanded; unicode-range: U+4??; font-variant: small-caps; font-feature-settings: 'smcp' off;"
        " font-variation-settings: 'wght' 500; font-display: fallback; ascent-override: 50%; descent-override: 30%;"
        " line-gap-override: 10%; size-adjust: 90% }"
    )
    yield Case("descriptors-of-a-rule", "return [...document.fonts].map(described);", f"<style>{rule}</style>")
    yield Case(
        "descriptors-of-rules-that-leave-some-out",
        "return [...document.fonts].map(described);",
        "<style>@font-face { font-family: a; src: url(x.ttf) } @font-face { font-family: b }"
        "@font-face { src: url(x.ttf) } @font-face { font-family: ''; src: url(x.ttf) }"
        "@font-face { font-family: c; src: url(x.ttf); font-weight: x; font-display: none }"
        "@font-face { font-family: d; src: x } @font-face { font-family: e, f; src: url(x.ttf) }"
        "@font-face { font-family: serif; src: url(x.ttf) } @font-face {}</style>",
    )
    yield Case(
        "descriptors-set-on-a-rules-face",
        "const [f] = document.fonts; const [rule] = document.styleSheets[0].cssRules; const before = rule.cssText;"
        "f.weight = '900'; f.family = 'z'; const after = [f.weight, f.family, rule.cssText === before];"
        "rule.style.setProperty('font-weight', '300'); const [g] = document.fonts;"
        "return [after, f === g, g.weight, g.family, f.weight, document.fonts.has(f)];",
        "<style>@font-face { font-family: x; src: url(x.ttf); font-weight: 100 }</style>",
    )


_X_AND_Y = (
    "<style id=s>@font-face { font-family: x; src: url(x.ttf) } @font-face { font-family: y; src: url(y.ttf) }</style>"
)


def _set_cases() -> Iterator[Case]:
    """Which faces document.fonts holds."""
    yield Case(
        "set-of-nothing",
        "return [document.fonts.size, document.fonts.status, String(document.fonts), document.fonts === document.fonts,"
        " document.fonts.constructor.name, caught(() => new FontFaceSet())];",
    )
    yield Case(
        "set-order",
        "const f = new FontFace('z', 'url(z.ttf)'); document.fonts.add(f);"
        "const style = document.createElement('style'); style.textContent = '@font-face { font-family: w; src: url(w.ttf) }';"
        "document.head.append(style); return named();",
        _X_AND_Y,
    )
    yield Case(
        "set-add-and-delete",
        "const [x] = document.fonts; const f = new FontFace('z', 'url(z.ttf)');"
        "return [document.fonts.has(f), document.fonts.add(f) === document.fonts, document.fonts.add(f).size,"
        " document.fonts.has(f), caught(() => document.fonts.add(x)), document.fonts.size, document.fonts.delete(x),"
        " document.fonts.size, document.fonts.delete(f), document.fonts.delete(f), document.fonts.size,"
        " caught(() => document.fonts.add({})), caught(() => document.fonts.delete()), document.fonts.has(x)];",
        _X_AND_Y,
    )
    yield Case(
        "set-clear",
        "document.fonts.add(new FontFace('z', 'url(z.ttf)')); return [document.fonts.clear(), named()];",
        _X_AND_Y,
    )
    yield Case(
        "set-iteration",
        "document.fonts.add(new FontFace('z', 'url(z.ttf)')); const [x] = document.fonts; const seen = [];"
        "for (const f of document.fonts) { seen.push(f.family);"
        " if (seen.length === 1) document.fonts.add(new FontFace('late', 'url(z.ttf)')); }"
        "document.fonts.forEach(function (value, key, set) {"
        " seen.push([value.family, value === key, set === document.fonts, this.a]); }, { a: 1 });"
        "const entry = document.fonts.entries().next();"
        "return [seen, entry.done, entry.value.length, entry.value[0] === x, entry.value[1] === x,"
        " [...document.fonts.keys()].length, document.fonts[Symbol.iterator] === document.fonts.values,"
        " Object.prototype.toString.call(document.fonts.values())];",
        _X_AND_Y,
    )
    yield Case(
        "set-sheet-removed",
        "const sheet = s; const faces = [...document.fonts]; sheet.remove(); const without = [document.fonts.size, document.fonts.has(faces[0])];"
        "document.head.append(sheet); const [again] = document.fonts;"
        "return [without, named(), again === faces[0], faces.map((f) => f.status)];",
        _X_AND_Y,
    )
    yield Case(
        "set-faces-kept",
        "const [x, y] = document.fonts; const kept = () => { const now = [...document.fonts]; return [now[0] === x, now.at(-1) === y]; };"
        "const add = (text, where) => { const style = document.createElement('style'); style.textContent = text; where(style); };"
        "const results = [];"
        "add('p { color: red }', (style) => document.body.append(style)); results.push(kept());"
        "add('p { color: red }', (style) => s.before(style)); results.push(kept());"
        "s.sheet.insertRule('p { color: blue }', 0); results.push(kept());"
        "document.body.className = 'x'; results.push(kept());"
        "add('@font-face { font-family: w; src: url(w.ttf) }', (style) => document.body.append(style));"
        "results.push([...document.fonts].slice(0, 2).map((f, i) => f === [x, y][i]));"
        "return [results, named()];",
        _X_AND_Y,
    )
    yield Case(
        "set-which-sheets",
        "const sheet = new CSSStyleSheet(); sheet.replaceSync('@font-face { font-family: adopted; src: url(x.ttf) }');"
        "document.adoptedStyleSheets = [sheet]; const all = named();"
        "document.adoptedStyleSheets = []; disabled.disabled = false; return [all, named()];",
        "<link rel=stylesheet href=linked.css><style>@media print { @font-face { font-family: print; src: url(x.ttf) } }"
        "@media screen { @font-face { font-family: screen; src: url(x.ttf) } }"
        "@supports (color: red) { @font-face { font-family: supports; src: url(x.ttf) } }"
        "@supports (color: 1x) { @font-face { font-family: no-supports; src: url(x.ttf) } }"
        "@container (width > 0) { @font-face { font-family: container; src: url(x.ttf) } }"
        "@layer a { @font-face { font-family: layer; src: url(x.ttf) } }"
        "p { @font-face { font-family: nested; src: url(x.ttf) } }</style>"
        "<style media=print>@font-face { font-family: print-sheet; src: url(x.ttf) }</style>"
        "<link id=disabled rel=stylesheet href=disabled.css disabled>",
        {
            "/linked.css": "@import 'imported.css'; @font-face { font-family: linked; src: url(x.ttf) }",
            "/imported.css": "@font-face { font-family: imported; src: url(x.ttf) }",
            "/disabled.css": "@font-face { font-family: disabled; src: url(x.ttf) }",
        },
    )
    yield Case(
        "set-layers",
        "return [...document.fonts].map((f) => [f.family, f.weight]);",
        "<style>@layer a, b; @font-face { font-family: x; src: url(x.ttf); font-weight: 100 }"
        "@layer b { @font-face { font-family: x; src: url(x.ttf); font-weight: 200 } }"
        "@layer a { @font-face { font-family: x; src: url(x.ttf); font-weight: 300 } }</style>",
    )
    yield Case(
        "set-shadow-tree",
        "h.attachShadow({ mode: 'open' }).innerHTML = '<style>@font-face { font-family: x; src: url(x.ttf) }</style>x';"
        "return [named(), h.shadowRoot.styleSheets[0].cssRules.length];",
        "<div id=h></div>",
    )
    yield Case(
        "set-of-two-documents",
        "const other = frame.contentDocument; const f = new FontFace('z', 'url(z.ttf)'); document.fonts.add(f);"
        "other.fonts.add(f); const both = [document.fonts.has(f), other.fonts.has(f), named(other)];"
        "document.fonts.delete(f); return [both, named(), named(other)];",
        "<iframe id=frame srcdoc='<style>@font-face { font-family: inner; src: url(x.ttf) }</style>x'></iframe>",
    )
    yield Case(
        "set-of-documents-without-windows",
        "const made = document.implementation.createHTMLDocument('');"
        "made.head.innerHTML = '<style>@font-face { font-family: x; src: url(x.ttf) }</style>';"
        "return [new Document(), made].map((d) => caught(() => [d.fonts === null, d.fonts?.size, d.fonts?.status]));",
    )
    yield Case(
        "set-of-a-removed-frame",
        "const { fonts } = frame.contentDocument; const inner = frame.contentWindow.FontFace; const before = fonts.size;"
        "frame.remove(); return [before, fonts.size, caught(() => fonts.add(new FontFace('z', 'url(z.ttf)')).size),"
        " caught(() => new inner('z', 'url(z.ttf)').status)];",
        "<iframe id=frame srcdoc='<style>@font-face { font-family: inner; src: url(x.ttf) }</style>x'></iframe>",
    )


def _buffer_cases() -> Iterator[Case]:
    """What a face made of a buffer says of itself."""
    yield Case(
        "buffer-font",
        "const bytes = await buffer('whole'); const f = new FontFace('x', bytes);"
        "return [f.status, bytes.byteLength > 0, await settled(f.loaded), (await f.loaded) === f, f.status,"
        " f.loaded === f.loaded, await settled(f.load()), f.load() === f.loaded];",
    )
    yield Case(
        "buffer-no-font",
        "const f = new FontFace('x', await buffer('no-font'));"
        "return [f.status, await settled(f.loaded), await settled(f.load()), f.status, described(f)];",
    )
    yield Case(
        "buffer-views",
        "const bytes = await buffer('half'); const padded = new Uint8Array(bytes.byteLength + 8);"
        "padded.set(new Uint8Array(bytes), 4);"
        "return ['whole', 'inside', 'shifted', 'empty', 'data'].map((name) => new FontFace('x', {"
        " whole: new Uint8Array(bytes), inside: padded.subarray(4, 4 + bytes.byteLength), shifted: padded,"
        " empty: new ArrayBuffer(0), data: new DataView(bytes) }[name]).status);",
    )
    yield Case(
        "buffer-invalid-descriptor",
        "const f = new FontFace('x', await buffer('whole'), { weight: 'x' });"
        "return [f.status, await settled(f.loaded), f.weight];",
    )
    yield Case(
        "buffer-changed-later",
        "const bytes = await buffer('whole'); const f = new FontFace('x', bytes); document.fonts.add(f);"
        "new Uint8Array(bytes).fill(0); return used('font-family: x');",
    )
    yield Case(
        "buffer-when-it-settles",
        "const bytes = await buffer('whole'); const seen = [];"
        "const f = new FontFace('x', bytes); f.loaded.then(() => seen.push('loaded'));"
        "Promise.resolve().then(() => seen.push('microtask')); queueMicrotask(() => seen.push('microtask 2'));"
        "seen.push('script'); await f.loaded; await null; return seen;",
    )


def _text_cases() -> Iterator[Case]:
    """Which face text is laid out in."""
    yield Case(
        "text-of-a-face",
        "const f = await face('My Face', 'whole'); const before = used('font-family: My Face'); document.fonts.add(f);"
        "const with_it = ['My Face', '\"my face\"', 'MY FACE, serif', 'serif, My Face', 'My', 'nothing, My Face']"
        ".map((family) => used(`font-family: ${family}`));"
        "document.fonts.delete(f); const deleted = used('font-family: My Face');"
        "document.fonts.add(f); const again = used('font-family: My Face'); document.fonts.clear();"
        "return [before, with_it, deleted, again, used('font-family: My Face')];",
    )
    yield Case(
        "text-that-is-there-already",
        "const width = (e = x) => e.getBoundingClientRect().width; const widths = []; const f = await face('x', 'whole');"
        "document.fonts.add(f); widths.push(width()); f.family = 'y'; widths.push(width() === width(other));"
        "f.family = 'x'; widths.push(width()); f.unicodeRange = 'U+42'; widths.push(width() === width(other));"
        "f.unicodeRange = 'U+41'; widths.push(width()); f.sizeAdjust = '50%'; widths.push(width());"
        "document.fonts.delete(f); widths.push(width() === width(other)); return widths;",
        "<style>span { font: 20px x, monospace; display: inline-block } #other { font-family: monospace }</style>"
        "<span id=x>AAAA</span><br><span id=other>AAAA</span>",
    )
    yield Case(
        "text-weights",
        "for (const [name, weight] of [['fifth', '100'], ['half', '400'], ['whole', '700 800']])"
        " document.fonts.add(await face('x', name, { weight }));"
        "return [1, 100, 200, 300, 400, 450, 500, 501, 600, 750, 900].map((w) => [w, used(`font: ${w} 20px x`)]);",
    )
    # Each face is wider than the one before by 2 pixels, so a width says which of them it is. The one that Chrome takes
    # goes, until there is none.
    yield Case(
        "text-descriptors-that-overlap",
        "const bytes = await buffer('whole'); let faces; const add = (name, value) => { const f = new FontFace('x', bytes,"
        " { [name]: value, sizeAdjust: `${10 * (faces.length + 1)}%` }); faces.push(f); document.fonts.add(f); };"
        "const start = (name, values) => { document.fonts.clear(); faces = []; for (const value of values) add(name, value); };"
        "const taken = (style) => faces[Math.round(width('A', `font-family: x; ${style}`) / 2) - 1];"
        "const emptied = (name, style) => { const order = []; while (document.fonts.size) { const f = taken(style);"
        " order.push(f[name]); document.fonts.delete(f); } return order; };"
        "const results = {}; for (const [name, style, values] of ["
        "['weight', 'font-weight: 450', ['100 900', '1 1000', '450', '400 450', '400 500', '300 600', '200 700', '450 800']],"
        "['style', 'font-style: oblique 10deg', ['oblique 0deg 20deg', 'oblique 10deg', 'oblique -20deg 20deg',"
        " 'oblique 5deg 30deg', 'oblique -90deg 90deg']],"
        "['stretch', 'font-stretch: 100%', ['50% 200%', '100%', '75% 125%', '100% 150%', '62.5% 100%']]]) {"
        " const pairs = values.map((a) => values.map((b) => { if (a === b) return a; start(name, [a, b]); return taken(style)[name]; }));"
        " start(name, values); const all = emptied(name, style); start(name, values.toReversed()); const reversed = emptied(name, style);"
        " start(name, values.slice(0, 4)); for (const f of faces.slice(1, 3)) document.fonts.delete(f);"
        " for (const value of values.slice(4)) add(name, value); add(name, values[2]);"
        " results[name] = [pairs, all, reversed, emptied(name, style)]; } return results;",
    )
    yield Case(
        "text-styles-and-widths",
        "for (const [name, descriptors] of [['fifth', { style: 'italic' }], ['half', { stretch: 'condensed' }],"
        " ['whole', {}]]) document.fonts.add(await face('x', name, descriptors));"
        "return ['', 'font-style: italic', 'font-style: oblique', 'font-stretch: 50%', 'font-stretch: 90%',"
        " 'font-stretch: 150%', 'font-stretch: 75%; font-style: italic'].map((s) => [s, used(`font-family: x; ${s}`)]);",
    )
    yield Case(
        "text-features-that-change",
        "const read = async (text, source) => { const face = (more) => { const f = new FontFace('x', source, more);"
        " document.fonts.clear(); document.fonts.add(f); return f; }; const measure = () => width(text, 'font-family: x');"
        " face({ featureSettings: '\"kern\" 0' }); const without = measure(); const f = face({}); const kerned = measure();"
        " f.featureSettings = '\"kern\" 0'; const changed = measure(); f.featureSettings = 'normal'; const back = measure();"
        " return [kerned < without, changed === without, back === kerned]; };"
        "return [await read('ABAB', await buffer('kerned')), await read('AVAVAV', 'local(Arial)')];",
    )
    yield Case(
        "text-of-a-family-that-a-face-left",
        "const f = await face('x', 'half', { weight: '400' }); document.fonts.add(f);"
        "document.fonts.add(await face('x', 'whole', { weight: '700' }));"
        "const read = () => ['400 20px x', '700 20px x', '300 20px x', '400 20px y'].map((font) => used(`font: ${font}`));"
        "const before = read(); f.family = 'y'; const after = read(); document.fonts.add(await face('x', 'fifth', { weight: '100' }));"
        "return [before, after, read()];",
    )
    yield Case(
        "text-of-a-face-renamed-to-a-family-there-is",
        "const f = await face('x', 'half'); document.fonts.add(f); document.fonts.add(await face('y', 'whole'));"
        "const read = () => ['x', 'y'].map((name) => used(`font-family: ${name}`));"
        "const before = read(); f.family = 'y'; const after = read(); const deleted = document.fonts.delete(f);"
        "return [before, after, deleted, named(), read()];",
    )
    yield Case(
        "text-same-descriptors",
        "document.fonts.add(await face('x', 'half')); document.fonts.add(await face('x', 'whole'));"
        "const last = used('font-family: x'); const both = width('AB', 'font-family: x');"
        "document.fonts.add(await face('x', 'fifth')); return [last, both, width('AB', 'font-family: x')];",
    )
    yield Case(
        "text-unicode-ranges",
        "document.fonts.add(await face('x', 'whole', { unicodeRange: 'U+42' }));"
        "document.fonts.add(await face('x', 'half', { unicodeRange: 'U+41' }));"
        "return [width('A', 'font-family: x'), width('B', 'font-family: x'), width('ABAB', 'font-family: x'),"
        " width('0', 'font-family: x') === width('0', 'font-family: nothing')];",
    )
    yield Case(
        "text-metrics",
        "const heights = []; const measure = async (name, descriptors) => { document.fonts.clear();"
        " document.fonts.add(await face('x', name, descriptors)); heights.push([name, x.offsetHeight]); };"
        "await measure('whole', {}); await measure('half', {}); await measure('whole', { ascentOverride: '50%' });"
        "await measure('whole', { descentOverride: '100%', lineGapOverride: '50%' });"
        "await measure('whole', { sizeAdjust: '50%' }); return heights;",
        "<div id=x style='font: 20px x; line-height: normal'>A</div>",
    )
    yield Case(
        "text-units",
        "const read = () => ['ex', 'ch', 'lh', 'px'].map((unit) => document.getElementById(unit).offsetWidth);"
        "document.fonts.add(await face('x', 'whole')); const first = read(); document.fonts.clear();"
        "document.fonts.add(await face('x', 'half')); return [first, read()];",
        "<style>div { font: 20px x; line-height: normal; height: 1px } #ex { width: 10ex } #ch { width: 10ch }"
        "#lh { width: 10lh } #px { width: 10px }</style>"
        "<div id=ex></div><div id=ch></div><div id=lh></div><div id=px></div>",
    )
    # 15ch are 90 pixels in one font and 210 in the other, below and above how wide the containers are.
    yield Case(
        "text-units-of-a-container-query",
        "const read = () => ['fixed', 'own', 'inner'].map((id) => document.getElementById(id).firstElementChild.offsetWidth);"
        "const put = async (name) => { document.fonts.clear(); document.fonts.add(await face('x', name)); return read(); };"
        "const seen = [await put('half'), await put('whole'), await put('half'), await put('whole')];"
        "fixed.style.width = '190px'; seen.push(read()); fixed.style.width = '200px'; seen.push(read(), await put('half'));"
        "fixed.style.color = 'red'; seen.push(read(), await put('whole')); fixed.firstElementChild.className = 'x';"
        "seen.push(read()); fixed.style.fontSize = '20.5px'; seen.push(read()); return seen;",
        "<style>.c { container-type: inline-size; width: 200px; font: 20px x } .c p { width: 1px; height: 1px; margin: 0 }"
        "@container (min-width: 15ch) { .c p { width: 7px } } #own { width: calc(0ch + 200px) } #inner p { height: 1ch }</style>"
        "<div class=c id=fixed><p></p></div><div class=c id=own><p></p></div><div class=c id=inner><p></p></div>",
    )
    # The same, but the first layout finds the query false, as the elements come after the wider font.
    yield Case(
        "text-units-of-a-container-query-that-fails-first",
        "const read = () => ['fixed', 'inner'].map((id) => document.getElementById(id).firstElementChild.offsetWidth);"
        "const put = async (name) => { document.fonts.clear(); document.fonts.add(await face('x', name)); };"
        "await put('whole'); document.body.innerHTML ="
        "'<div class=c id=fixed><p></p></div><div class=c id=inner><p></p></div>'; const seen = [read()];"
        "await put('half'); seen.push(read()); fixed.style.color = inner.style.color = 'red'; seen.push(read());"
        "fixed.style.fontSize = inner.style.fontSize = '20.5px'; seen.push(read()); return seen;",
        "<style>.c { container-type: inline-size; width: 200px; font: 20px x } .c p { width: 1px; height: 1px; margin: 0 }"
        "@container (min-width: 15ch) { .c p { width: 7px } } #inner p { height: 1ch }</style>",
    )
    # 9lh are 180 pixels, then 270. Only `both` has an element that asks for them, `one` asks for 15ch alone.
    yield Case(
        "text-units-of-a-container-query-with-a-line-height",
        "const read = () => [...document.querySelectorAll('p')].map((p) => p.offsetWidth);"
        "const put = async (name) => { document.fonts.clear(); document.fonts.add(await face('x', name)); };"
        "await put('half'); document.body.innerHTML ="
        "'<div class=c id=both><p class=ch></p><p class=lh></p></div><div class=c id=one><p class=ch></p></div>';"
        "const seen = [read()]; await put('whole'); seen.push(read());"
        "for (const height of ['30px', '20px']) { both.style.lineHeight = one.style.lineHeight = height; seen.push(read()); }"
        "return seen;",
        "<style>.c { container-type: inline-size; width: 200px; font: 20px/20px x } .c p { width: 1px; height: 1px; margin: 0 }"
        "@container (min-width: 15ch) { .c .ch { width: 7px } } @container (min-width: 9lh) { .c .lh { width: 7px } }"
        "</style>",
    )
    # Whole pixels, as platforms round the advances of other sizes in ways of their own.
    yield Case(
        "text-size-adjusted",
        "document.fonts.add(await face('x', 'whole')); document.fonts.add(await face('y', 'half'));"
        "return ['x', 'y'].flatMap((name) => ['none', '0.3', 'from-font', 'ch-width 0.21'].map((adjust) =>"
        " [name, adjust, Math.round(width('AAAA', `font-family: ${name}; font-size-adjust: ${adjust}`))]));",
    )
    yield Case(
        "text-local",
        "const arial = width('Hamburg', 'font-family: Arial'), bold = width('Hamburg', 'font: bold 20px Arial');"
        "return ['one', 'two', 'three', 'four', 'five'].map((name) => {"
        " const got = width('Hamburg', `font-family: ${name}`); return [name, got === arial, got === bold]; });",
        "<style>@font-face { font-family: one; src: local(Arial) }"
        "@font-face { font-family: two; src: local('Arial Bold') }"
        "@font-face { font-family: three; src: local(No Such Font) }"
        "@font-face { font-family: four; src: local(No Such Font), local(Arial) }"
        "@font-face { font-family: five; src: local(arial) }</style>",
    )
    yield Case(
        "text-local-status",
        "const read = () => [...document.fonts].map((f) => f.status); const before = read();"
        "for (const name of ['one', 'two', 'three']) width('A', `font-family: ${name}`); const after = read();"
        "return [before, after, await Promise.all([...document.fonts].slice(0, 2).map((f) => settled(f.loaded)))];",
        "<style>@font-face { font-family: one; src: local(Arial) }"
        "@font-face { font-family: two; src: local(No Such Font) }"
        "@font-face { font-family: three; src: local(Arial); unicode-range: U+42 }</style>",
    )
    yield Case(
        "text-of-the-machines-name",
        "document.fonts.add(await face('Arial', 'whole')); const [mine] = [used('font-family: Arial')];"
        "document.fonts.clear(); return [mine, used('font-family: Arial')];",
    )
    yield Case(
        "text-of-two-documents",
        "const other = frame.contentDocument; const f = await face('x', 'whole'); document.fonts.add(f);"
        "const one = [used('font-family: x'), used('font-family: x', other)]; other.fonts.add(f);"
        "return [one, used('font-family: x', other)];",
        "<iframe id=frame srcdoc='<p>x'></iframe>",
    )
    yield Case(
        "text-of-two-documents-as-a-face-changes",
        "const other = frame.contentDocument; const f = await face('x', 'whole'); const g = await face('z', 'half');"
        "document.fonts.add(f); other.fonts.add(f); other.fonts.add(g);"
        "const read = () => [document, other].map((doc) => ['x', 'y', 'z', 'w'].map((name) => used(`font-family: ${name}`, doc)));"
        "const before = read(); f.family = 'y'; g.family = 'w'; const after = read();"
        "other.fonts.delete(f); other.fonts.delete(g); return [before, after, read()];",
        "<iframe id=frame srcdoc='<p>x'></iframe>",
    )
    yield Case(
        "text-in-a-shadow-tree",
        "document.fonts.add(await face('x', 'whole'));"
        "const root = h.attachShadow({ mode: 'open' }); root.innerHTML = '<span style=\"font: 20px x, monospace; display: inline-block\">AAAA</span>';"
        "return root.firstChild.getBoundingClientRect().width;",
        "<div id=h></div>",
    )


CASES = [*_descriptor_cases(), *_set_cases(), *_buffer_cases(), *_text_cases()]


def run_case(
    case: Case, server: RecordingServer, evaluate: Callable[[str], Any], open_page: Callable[[str], None]
) -> Any:
    """Return what the script of `case` gives in a page that `open_page` opens and `evaluate` runs scripts in."""
    for path, data in _FONTS.items():
        server.route(path, data, "font/ttf")
    for path, text in case.sheets.items():
        server.route(path, text.encode(), "text/css")
    markup = f"<!doctype html><link rel=icon href='data:,'><script>{_HELPERS}</script>{case.markup}"
    open_page(server.page("/page.html", markup))
    return evaluate(f"(async () => {{ {case.script} }})()")


_RECORDED = Path(__file__).parent / "data" / "font_faces_cases.json"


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


@pytest.mark.parametrize("case", [pytest.param(case, id=case.id) for case in CASES])
def test_font_faces_are_as_in_chrome(session: mitto.Session, server: RecordingServer, case: Case) -> None:
    recorded = json.loads(_RECORDED.read_text(encoding="utf-8"))["cases"][case.id]
    pages: list[Any] = []

    def open_page(url: str) -> None:
        pages.append(session._open_page(url, timeout=TIMEOUT_SECONDS))  # pyright: ignore[reportPrivateUsage]

    def evaluate(script: str) -> Any:
        return pages[0].evaluate(script, timeout=TIMEOUT_SECONDS)

    try:
        result = run_case(case, server, evaluate, open_page)
    finally:
        for page in pages:
            page.close()

    assert result == recorded
