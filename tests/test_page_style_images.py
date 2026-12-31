"""Tests of the images that a Page's styles load, and the documents of their filters, through Session._open_page(), which
stays private until M10.

Each case is a page whose CSS names images, one for each question that it asks: which styles load theirs, by the element,
the pseudo-element, the declaration and the kind of image; when, against the page's own requests and its load event; in
which order; how often one URL is asked for; and with which referrer, mode and initiator. A local server stands for the
page's origin, {A}, and for another, {B}, and records each request. tests/data/style_images_cases.json keeps what
headless Chrome for Testing 157.0.8103.79 gave for each case, each in a profile of its own, through the same server and
scripts: the requests of what the CSS names with the header lines that tell how it was asked for, the resource entries,
and what the page's script found.
"""

import json
import re
import threading
import time
from collections.abc import Callable, Iterator, Mapping
from dataclasses import dataclass, field, replace
from functools import partial
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route, png

# Every page has a query, so that a Referer tells a whole URL from an origin.
_PAGE_PATH = "/page.html?q=1"
# The last request of each case, of an img element that the test adds.
_END_PATH = "/end.png"
# What a case's texts name: every image but those of these prefixes is there, and every SVG document.
_NAMED = re.compile(r"[a-z0-9-]+\.(?:png|svg)")
_MISSING = "missing"
_SVG = b"<svg xmlns='http://www.w3.org/2000/svg'><filter id='f'><feFlood/></filter></svg>"

# The header lines of a request that tell how the page asked for it.
_LINES = ("Referer", "Origin", "Sec-Fetch-Site", "Sec-Fetch-Mode", "Sec-Fetch-Dest")

# All but one of the six connections to the page's origin stay taken by these, which the server answers only at the end,
# so that it gets the requests that follow one by one, in the order in which the page started them.
_TAKEN_PATHS = tuple(f"/taken-{number}" for number in range(5))
_TAKE_CONNECTIONS = "".join(f"fetch('{path}');" for path in _TAKEN_PATHS)

# What every page can use: started(name) is when the request of that name started, or null as long as it has no entry,
# which comes once it has ended, appeared(name) waits up to two seconds for that, and tick() for the clock to go on.
_HELPERS = """
window.started = (name) => {
  const entry = performance.getEntriesByType('resource').find((e) => new URL(e.name).pathname === '/' + name);
  return entry ? entry.startTime : null;
};
window.appeared = async (name) => {
  for (let i = 0; i < 100 && started(name) === null; ++i) await new Promise((resolve) => setTimeout(resolve, 20));
  return started(name);
};
window.tick = () => { for (const now = performance.now(); performance.now() === now;); };
window.frames2 = () => new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)));
"""

# The resource entries of the page and of its frames.
_ENTRIES = """[window, ...Array.from(window)].flatMap((w) => w.performance.getEntriesByType('resource'))
  .filter((e) => e.name.startsWith('http')).map((e) => [e.name, e.initiatorType])"""


@dataclass(frozen=True)
class Case:
    """A page, and what the test asks of it."""

    id: str
    # The page's markup, after its doctype and the helpers.
    markup: str
    # What the page runs once it has loaded: the body of an async function, whose value the case keeps.
    script: str = "return null;"
    # The page's own header lines.
    headers: tuple[tuple[str, str], ...] = ()
    # The style sheets it fetches, by path, and their header lines.
    sheets: Mapping[str, str] = field(default_factory=dict[str, str])
    sheet_headers: tuple[tuple[str, str], ...] = ()
    # The path that the server answers only once another has been asked for.
    held_path: str | None = None
    released_by: str | None = None
    # Whether the case keeps the order of the requests too.
    ordered: bool = False


def _paths(ids: str) -> str:
    return "<svg>" + "".join(f"<path id={name} d='M0 0L9 9' />" for name in ids) + "</svg>"


def _styled(rules: str, body: str = "<div id=x>x</div>") -> str:
    return f"<style>{rules}</style>{body}"


# An element far below the viewport, as an image that shows in it gets a higher priority, which could pass others.
_BELOW = "#x, .x { position: absolute; top: 9000px; width: 9px; height: 9px }"

# Each property that takes an image, in an order that is not that of the alphabet or of Blink's.
_IMAGE_PROPERTIES = {
    "shape-outside": "url(shape.png)",
    "filter": "url(filter.svg#f)",
    "mask-image": "url(mask.png)",
    "content": "url(content.png)",
    "background-image": "url(background-1.png), url(background-2.png)",
    "-webkit-box-reflect": "below 0 url(reflect.png)",
    "cursor": "url(cursor.png), auto",
    "border-image-source": "url(border.png)",
    "-webkit-mask-box-image-source": "url(mask-box.png)",
    "list-style-image": "url(list.png)",
    "backdrop-filter": "url(backdrop.svg#f)",
}


def _which_cases() -> Iterator[Case]:
    """Which styles load their images."""
    yield Case("which-background", _styled("#x { background-image: url(a.png) }"))
    yield Case(
        "which-each-property",
        _styled("".join(f".p{i} {{ {name}: {value} }}" for i, (name, value) in enumerate(_IMAGE_PROPERTIES.items())))
        + "".join(f"<div class=p{i}>x</div>" for i in range(len(_IMAGE_PROPERTIES))),
    )
    yield Case(
        "which-svg-mask-and-filter",
        _styled("#a { mask: url(mask.svg#f) } #b { filter: url(filter.svg#f) }", _paths("ab")),
    )
    yield Case(
        "which-svg-references",
        _styled(
            "#a { clip-path: url(clip.svg#f) } #b { fill: url(fill.svg#f) } #c { stroke: url(stroke.svg#f) }"
            "#d { marker-start: url(marker.svg#f) }",
            _paths("abcd"),
        ),
    )
    yield Case(
        "which-not-rendered",
        _styled(
            "#none { display: none; background: url(none.png) } #none * { background: url(in-none.png) }"
            "#hidden { visibility: hidden; background: url(hidden.png) }"
            "#contents { display: contents; background: url(contents.png) }"
            "#clear { opacity: 0; background: url(clear.png) }"
            "#empty { width: 0; height: 0; background: url(empty.png) }"
            "#size { width: 9px; height: 9px; background: url(size.png) 0 0 / 0 0 }"
            "#below { position: absolute; top: 9000px; background: url(below.png) }"
            "#skipped { content-visibility: hidden } #skipped * { background: url(skipped.png) }",
            "<div id=none><b>x</b></div><div id=hidden>x</div><div id=contents>x</div><div id=clear>x</div>"
            "<div id=empty></div><div id=size></div><div id=below>x</div><div id=skipped><b>x</b></div>",
        ),
    )
    yield Case(
        "which-no-element",
        _styled(
            ".nothing { background: url(nothing.png) } @media print { #x { background: url(print.png) } }"
            "@supports (display: nothing) { #x { background: url(supports.png) } }"
            "#x { background: url(first.png); background: url(second.png); no-property: url(property.png);"
            " --custom: url(custom.png) }"
            "@font-face { font-family: never; src: url(font.png) } @counter-style s { symbols: url(counter.png) }"
        ),
    )
    yield Case(
        "which-before-and-after",
        _styled(
            "#x::before { content: 'x'; background: url(before.png) }"
            "#x::after { background: url(after-without-content.png) }"
            "#y::before { content: none; background: url(before-none.png) }"
            "#y::after { content: ''; display: none; background: url(after-display-none.png) }"
            "img::before { content: 'x'; background: url(before-img.png) }"
            "#z::before { content: url(content.png) url(content-2.png) }",
            "<div id=x>x</div><div id=y>x</div><div id=z>x</div><img>",
        ),
    )
    yield Case(
        "which-markers",
        _styled(
            "li::marker { content: url(marker.png) } #x::marker { content: url(marker-of-block.png) }"
            "ul { list-style-image: url(list.png) } ol { list-style-image: url(list-without-item.png) }",
            "<div id=x>x</div><ul><li>x<li>x</ul><ol></ol>",
        ),
    )
    yield Case(
        "which-first-letter-and-line",
        _styled(
            "#x::first-letter { background: url(letter.png) } #x::first-line { background: url(line.png) }"
            "span::first-letter { background: url(letter-of-inline.png) }"
            "#empty::first-letter { background: url(letter-of-nothing.png) }",
            "<div id=x>x</div><span>x</span><div id=empty></div>",
        ),
    )
    yield Case(
        "which-control-parts",
        _styled(
            "input::placeholder { background: url(placeholder.png) }"
            "input::file-selector-button { background: url(button.png) }"
            "details::details-content { background: url(details.png) }"
            "#x::selection { background: url(selection.png); cursor: url(selection-cursor.png), auto }",
            "<input placeholder=x><input type=file><details><summary>x</summary>x</details><div id=x>x</div>",
        ),
    )
    yield Case(
        "which-drawn-parts",
        _styled(
            "::file-selector-button { background: url(button.png) }"
            "::-webkit-search-cancel-button { background: url(cancel.png) }"
            "::-webkit-inner-spin-button { background: url(spin.png) }"
            "::-webkit-color-swatch-wrapper { background: url(wrapper.png) }"
            "::-webkit-color-swatch { background: url(swatch.png) }"
            "::-webkit-slider-runnable-track { background: url(track.png) }"
            "::-webkit-slider-thumb { background: url(thumb.png) }"
            "::-webkit-meter-bar { background: url(meter-bar.png) }"
            "::-webkit-meter-optimum-value { background: url(meter-optimum.png) }"
            "::-webkit-meter-suboptimum-value { background: url(meter-suboptimum.png) }"
            "::-webkit-progress-bar { background: url(progress-bar.png) }"
            "::-webkit-progress-value { background: url(progress-value.png) }",
            "<input type=file><input type=search value=x><input type=number><input type=color><input type=range>"
            "<meter value=.5></meter><progress value=.5></progress>",
        ),
    )
    yield Case(
        "which-drawn-parts-in-no-box",
        _styled(
            "::file-selector-button { background: url(button.png) }"
            "::-webkit-slider-thumb { background: url(thumb.png) }"
            "::-webkit-meter-bar { background: url(meter-bar.png) }"
            "input, meter { display: none }",
            "<input type=file><input type=range><meter></meter>",
        ),
    )
    yield Case(
        "which-options",
        _styled(
            "#a option { background: url(option.png) } #a optgroup { background: url(group.png) }"
            "#a option::before { content: 'x'; background: url(before.png) } #a i { background: url(i.png) }"
            "#a [hidden] { background: url(hidden.png) } #a [hidden] option { background: url(option-in-hidden.png) }"
            "#a div { background: url(div.png) } #a button { background: url(button.png) }"
            "#d i { background: url(i-of-base-picker.png) } #d::picker(select) { appearance: base-select }"
            "#b option { background: url(option-of-list.png) } #b optgroup { background: url(group-of-list.png) }"
            "#c option { background: url(option-of-base.png) } #c, #c::picker(select) { appearance: base-select }"
            "#c::picker(select) { background: url(picker.png) } #c::picker-icon { background: url(icon.png) }"
            "#c option::checkmark { background: url(checkmark.png) }",
            "<select id=d><option>x<i>x</i></select><select id=a><button>x</button><div>x</div>"
            "<option>x<i>x</i><optgroup label=x><option>x</optgroup>"
            "<optgroup hidden label=x><option>x</optgroup></select>"
            "<select id=b size=3><option>x<optgroup label=x><option>x</optgroup></select>"
            "<select id=c><option>x</select>",
        ),
    )
    yield Case(
        "which-backdrop",
        _styled("dialog::backdrop { background: url(backdrop.png) }", "<dialog id=x>x</dialog><dialog open>x</dialog>"),
        "const before = started('backdrop.png'); x.showModal(); await frames2(); return before;",
    )
    yield Case(
        "which-parts-of-hidden-content",
        _styled(
            "li::marker { content: url(marker.png) } dialog::backdrop { background: url(backdrop.png) }"
            ".skipped { content-visibility: hidden }",
            "<ul><li id=x class=skipped>x</ul><dialog id=y class=skipped>x</dialog>",
        ),
        "y.showModal(); await frames2(); await fetch('own.png');"
        "const before = [started('marker.png') !== null, started('backdrop.png') !== null];"
        "x.className = y.className = ''; await frames2(); return before;",
    )
    yield Case(
        "which-detached",
        "<div id=x></div>",
        "const detached = document.createElement('div'); detached.style.background = 'url(detached.png)';"
        "getComputedStyle(detached).backgroundImage;"
        "const parsed = new DOMParser().parseFromString('<p style=\"background: url(parsed.png)\">x', 'text/html');"
        "const inert = document.createElement('template'); inert.innerHTML = '<p style=\"background: url(inert.png)\">x';"
        "x.append(inert);"
        "const gone = document.createElement('div'); gone.style.background = 'url(gone.png)'; x.append(gone);"
        "gone.remove(); await frames2(); return parsed.body.childNodes.length;",
    )
    yield Case(
        "which-moved-from-another-document",
        "<div id=x></div>",
        "const parsed = new DOMParser().parseFromString('<p style=\"background: url(moved.png)\">x', 'text/html');"
        "x.append(parsed.body.firstChild);"
        "x.append(document.importNode(new DOMParser().parseFromString("
        "'<p style=\"background: url(imported.png)\">x', 'text/html').body.firstChild, true)); return null;",
    )
    yield Case(
        "which-shadow-tree",
        "<div id=x><b>x</b></div>",
        "x.attachShadow({mode: 'open'}).innerHTML = '<style>p { background: url(shadow.png) }"
        ":host { background: url(host.png) } ::slotted(b) { background: url(slotted.png) }</style><p>x</p><slot></slot>';"
        "return null;",
    )
    yield Case(
        "which-not-slotted",
        _styled(
            "b { background: url(not-slotted.png) }",
            "<div><template shadowrootmode=open><p>x</p></template><b>x</b></div>",
        ),
    )
    yield Case(
        "which-frames",
        "<iframe srcdoc='<p style=\"background: url(shown.png)\">x'></iframe>"
        "<iframe style='display: none' srcdoc='<p style=\"background: url(not-shown.png)\">x'></iframe>",
    )
    hidden = "<iframe id=x style='display: none' srcdoc='<p style=\"background: url(in-frame.png)\">x'></iframe>"
    yield Case("which-frame-shown-later", hidden, "x.style.display = 'block'; await frames2(); return null;")
    yield Case(
        "which-hidden-frame-read",
        hidden,
        "const p = x.contentDocument.querySelector('p');"
        "return [x.contentWindow.getComputedStyle(p).display, p.offsetWidth];",
    )
    around = {
        "content-visibility": ("<div id=x style='content-visibility: hidden'>", "</div>", "x.style = ''"),
        "details": ("<details id=x><summary>x</summary>", "</details>", "x.open = true"),
        "canvas": ("<canvas id=x>", "</canvas>", "document.body.append(x.firstChild)"),
        "table-column": ("<div id=x style='display: table-column'>", "</div>", "x.style = ''"),
    }
    for name, (start, end, show) in around.items():
        framed = f"{start}<iframe srcdoc='<p style=\"background: url(in-frame.png)\">x'></iframe>{end}"
        yield Case(f"which-frame-in-{name}", framed)
        yield Case(f"which-frame-out-of-{name}", framed, f"{show}; await frames2(); return null;")
    yield Case(
        "which-frame-in-table-column-group",
        "<div id=x style='display: table-column-group'>"
        "<iframe srcdoc='<p style=\"background: url(in-frame.png)\">x'></iframe></div>",
    )


def _kind_cases() -> Iterator[Case]:
    """What each kind of image loads, and where a url() can stand."""
    yield Case(
        "kinds-image-set",
        _styled(
            "#a { background: image-set(url(a-1.png) 1x, url(a-2.png) 2x) }"
            "#b { background: image-set(url(b-2.png) 2x, url(b-3.png) 3x) }"
            "#c { background: image-set('c-half.png' 0.5x, 'c-1.png' 1x) }"
            "#d { background: image-set(url(d-none.png) type('image/none'), url(d.png) type('image/png')) }"
            "#e { background: -webkit-image-set(url(e-1.png) 1x, url(e-again.png) 1x) }"
            "#g { background: image-set(url(g.png) type('image/none')) }",
            "".join(f"<div id={name}>x</div>" for name in "abcdeg"),
        ),
    )
    # An image-set() takes a url() or a gradient alone, though it parses with others.
    yield Case(
        "kinds-image-set-of-generated",
        _styled(
            "#a { background: image-set(-webkit-cross-fade(url(from.png), url(to.png), 50%) 1x) }"
            "#b { background: image-set(cross-fade(url(new-from.png), url(new-to.png)) 1x) }"
            "#c { background: image-set(linear-gradient(red, blue) 1x, url(two.png) 2x) }"
            "#d { background: -webkit-cross-fade(url(outer-from.png), image-set(url(inner.png) 1x), 50%) }",
            "".join(f"<div id={name}>x</div>" for name in "abcd"),
        ),
    )
    yield Case(
        "kinds-cross-fade-and-gradient",
        _styled(
            "#a { background: -webkit-cross-fade(url(from.png), url(to.png), 50%) }"
            "#b { background: linear-gradient(red, blue), url(under.png) }",
            "<div id=a>x</div><div id=b>x</div>",
        ),
    )
    yield Case(
        "kinds-cursors",
        _styled("#x { cursor: url(first.png) 1 1, url(second.png), image-set(url(third.png) 1x), pointer }"),
    )
    yield Case(
        "kinds-var",
        _styled(
            ":root { --image: url(var.png); --unused: url(unused.png) }"
            "#x { background: var(--image) } #y { background: var(--nothing, url(fallback.png)) }",
            "<div id=x>x</div><div id=y>x</div>",
        ),
    )
    # The only image that each page names is an initial value.
    for syntax in ("<image>", "<url>", "*"):
        name = syntax.strip("<>").replace("*", "anything")
        register = f"CSS.registerProperty({{name: '--image', syntax: '{syntax}', inherits: false,"
        yield Case(
            f"kinds-registered-{name}",
            _styled("#x { background-image: var(--image) }"),
            f"{register} initialValue: 'url(registered.png)'}}); await frames2(); return null;",
        )
        yield Case(
            f"kinds-registered-{name}-unused",
            _styled("#x { color: red }"),
            f"{register} initialValue: 'url(registered.png)'}}); await frames2(); return null;",
        )
        yield Case(
            f"kinds-property-rule-{name}",
            _styled(
                f"@property --image {{ syntax: '{syntax}'; inherits: false; initial-value: url(declared.png) }}"
                "#x { background-image: var(--image) }"
            ),
        )
    yield Case(
        "kinds-inline-styles",
        "<div id=x style='background: url(inline.png)'>x</div><div id=y>x</div><div id=z>x</div>",
        "y.style.backgroundImage = 'url(object.png)'; z.setAttribute('style', 'background: url(attribute.png)');"
        "return null;",
    )
    yield Case(
        "kinds-attributes",
        "<body background=body.png><table background=table.png><tr background=row.png><td background=cell.png>x</table>"
        "<div background=div.png>x</div>"
        "<svg><rect width=9 height=9 filter='url(filter.svg#f)' cursor='url(cursor.png), auto'"
        " mask='url(mask.svg#f)'/></svg>",
    )
    # Each is the only image that its page names.
    for name, attribute in {
        "in-capitals": "cursor='URL(cursor.png), auto'",
        "image-set": "cursor='image-set(\"cursor.png\" 1x), auto'",
        "after-a-local-one": "filter='url(#f) url(filter.svg#f)'",
    }.items():
        yield Case(f"kinds-attribute-{name}", f"<svg><rect id=x width=9 height=9 {attribute} /></svg>")
    for name, script in {
        "text": "x.attributeStyleMap.set('background-image', 'url(typed.png)');",
        "value": "const value = CSSStyleValue.parse('background-image', 'url(typed.png)');"
        "x.attributeStyleMap.set('background-image', value);",
        "custom-property": "x.attributeStyleMap.set('--image', 'url(typed.png)');",
        "rule": "document.styleSheets[0].cssRules[0].styleMap.set('background-image', 'url(typed.png)');",
    }.items():
        yield Case(f"kinds-typed-{name}", _styled("#x { background-image: var(--image) }"), f"{script} return null;")
    yield Case(
        "kinds-typed-filter",
        "<div id=x>x</div>",
        "x.attributeStyleMap.set('filter', 'url(typed.svg#f)'); return null;",
    )
    yield Case(
        "kinds-typed-shared-by-properties",
        "<div id=x style='float: left'>x</div>",
        "const value = CSSStyleValue.parse('background-image', 'url(//{B}/typed.png)');"
        "x.attributeStyleMap.set('background-image', value); x.attributeStyleMap.set('shape-outside', value);"
        "return null;",
    )
    yield Case(
        "kinds-filter-of-a-far-sheet",
        "<link rel=stylesheet href=//{B}/sheets/far.css><div id=x>x</div><div id=y>x</div>",
        sheets={"/sheets/far.css": "#x { filter: url(//{A}/far.svg#f) } #y { background: url(//{A}/far.png) }"},
    )
    yield Case(
        "kinds-sheets",
        "<link rel=stylesheet href=sheets/linked.css><style>@import 'sheets/imported.css'; #x { color: red }</style>"
        "<link rel=stylesheet href=sheets/print.css media=print><link rel='alternate stylesheet' title=t"
        " href=sheets/alternate.css><div id=x>x</div><div id=y>x</div><div id=z>x</div>",
        sheets={
            "/sheets/linked.css": "#x { background: url(../linked.png) }",
            "/sheets/imported.css": "#y { background: url(../imported.png) }",
            "/sheets/print.css": "#z { background: url(../print.png) }",
            "/sheets/alternate.css": "#z { background: url(../alternate.png) }",
        },
    )
    yield Case(
        "kinds-constructed-sheet",
        "<div id=x>x</div>",
        "const sheet = new CSSStyleSheet(); sheet.replaceSync('#x { background: url(constructed.png) }');"
        "document.adoptedStyleSheets = [sheet]; return null;",
    )
    yield Case(
        "kinds-inserted-rule",
        _styled("#x { color: red }"),
        "document.styleSheets[0].insertRule('#x { background: url(inserted.png) }'); await frames2();"
        "document.styleSheets[0].cssRules[0].style.backgroundImage = 'url(changed.png)'; return null;",
    )


def _fallback(value: str) -> str:
    return re.sub(r"([a-z0-9-]+)\.(png|svg)", r"\1-fallback.\2", value)


def _container_cases() -> Iterator[Case]:
    """What loads of the styles in a size container, whose size only layout tells."""
    sized = (
        ".c { container-type: inline-size; width: 200px } .e { background: url(fallback.png) }"
        "@container (min-width: 100px) { .e { background: url(wide.png) } }"
        "@container (min-width: 300px) { .e { background: url(wider.png) } }"
    )
    inside = "<div id=x class=c><div class=e>x</div></div>"
    properties = list(_IMAGE_PROPERTIES.items())
    yield Case("containers-wide", _styled(sized, inside))
    yield Case("containers-narrow", _styled(f"{sized} #x {{ width: 50px }}", inside))
    yield Case(
        "containers-only-in-query",
        _styled(
            ".c { container-type: inline-size; width: 200px }"
            "@container (min-width: 100px) { .e { background: url(wide.png) } }"
            "@container (min-width: 300px) { .e { background: url(wider.png) } }",
            inside,
        ),
    )
    yield Case(
        "containers-each-property",
        _styled(
            ".c { container-type: inline-size; width: 200px }"
            + "".join(f".p{i} {{ {name}: {_fallback(value)} }}" for i, (name, value) in enumerate(properties))
            + "@container (min-width: 100px) {"
            + "".join(f".p{i} {{ {name}: {value} }}" for i, (name, value) in enumerate(properties))
            + "}",
            "<div class=c>" + "".join(f"<div class=p{i}>x</div>" for i in range(len(properties))) + "</div>",
        ),
    )
    yield Case(
        "containers-starts-to-match",
        _styled(f"{sized} #x {{ width: 50px }}", inside),
        "const before = [started('fallback.png') !== null, started('wide.png')]; x.style.width = '200px'; await frames2();"
        "x.style.width = '50px'; await frames2(); x.style.width = '200px'; await frames2(); return before;",
        ordered=True,
    )
    yield Case(
        "containers-resized",
        _styled(sized, inside),
        "x.style.width = '400px'; await frames2(); x.style.width = '50px'; await frames2(); return null;",
    )
    yield Case(
        "containers-resized-by-another-box",
        _styled(
            f"{sized} #x {{ width: auto; flex: 1 }} #row {{ display: flex; width: 400px }} #y {{ width: 250px }}",
            f"<div id=row>{inside}<div id=y></div></div>",
        ),
        "y.style.width = '10px'; await frames2(); return null;",
    )
    yield Case(
        "containers-pseudo-elements",
        _styled(
            "#x { container-type: inline-size; width: 200px; display: list-item }"
            + "".join(
                f"#x::{name} {{ content: url({name}.png) }}"
                f"@container (min-width: 100px) {{ #x::{name} {{ content: url({name}-wide.png) }} }}"
                for name in ("before", "after", "marker")
            )
        ),
    )
    yield Case(
        "containers-nested",
        _styled(
            f"{sized} #y {{ width: 50px }} @container (min-width: 150px) {{ #y {{ width: 120px }} }}",
            "<div id=x class=c><div id=y class=c><div class=e>x</div></div></div>",
        ),
    )
    yield Case(
        "containers-nested-between",
        _styled(
            ".c { container-type: inline-size; width: 200px } #y { width: 50px }"
            "#in { background: url(in.png) } #first { background: url(first.png) } #last { background: url(last.png) }"
            "@container (min-width: 100px) { #in { background: url(in-wide.png) }"
            "#first { background: url(first-wide.png) } #last { background: url(last-wide.png) } }",
            "<div class=c><div id=first>x</div><div id=y class=c><div id=in>x</div></div><div id=last>x</div></div>",
        ),
    )
    for name, style in {
        "inline": "display: inline",
        "contents": "display: contents",
        "table": "display: table",
        "hidden": "content-visibility: hidden",
        "none": "display: none",
    }.items():
        yield Case(f"containers-{name}", _styled(f"{sized} #x {{ {style} }}", inside))
    # Blink makes the styles in these two before layout, too.
    yield Case(
        "containers-dialog",
        _styled(sized, "<dialog id=x class=c><div class=e>x</div></dialog>"),
        "x.showModal(); await frames2(); return null;",
    )
    yield Case(
        "containers-fieldset",
        _styled(sized, "<fieldset id=x class=c><div class=e>x</div></fieldset>"),
    )
    yield Case(
        "containers-read",
        _styled(sized),
        "x.innerHTML = '<div class=c><div class=e>x</div></div>';"
        "const color = getComputedStyle(x.firstChild.firstChild).color; tick(); window.own = fetch('own.png'); tick();"
        "const image = await appeared('wide.png'); return [color, image && image < await appeared('own.png')];",
    )
    yield Case(
        "containers-order",
        f"<script>{_TAKE_CONNECTIONS}</script>"
        + _styled(
            f"{_BELOW} .c {{ container-type: inline-size; width: 200px }}"
            "#first { background: url(first.png) } #first::after { content: ''; background: url(first-after.png) }"
            "#c { background: url(c.png) } #c::before { content: ''; background: url(c-before.png) }"
            "#c::after { content: ''; background: url(c-after.png) } #in { background: url(in.png) }"
            "@container (min-width: 100px) { #in { background: url(in-wide.png) } }"
            "#plain { background: url(plain.png) } #in-plain { background: url(in-plain.png) }"
            "#last { background: url(last.png) }",
            "<div class=x><div id=first><div id=c class=c><b id=in>x</b></div></div>"
            "<div id=plain class=c><b id=in-plain>x</b></div><div id=last>x</div></div>",
        ),
        ordered=True,
    )


def _url_cases() -> Iterator[Case]:
    """How often one URL is asked for, and what comes of one that names nothing."""
    yield Case(
        "urls-shared",
        _styled(
            "#a { background: url(same.png) } #b { background: url(same.png#part) }"
            "#c { list-style-image: url(same.png) } #d { mask-image: url(masked.png); background: url(masked.png) }"
            "#e { mask-image: url(//{B}/crossed.png); background: url(//{B}/crossed.png) }",
            "".join(f"<div id={name}>x</div>" for name in "abcde"),
        ),
    )
    yield Case(
        "urls-shared-with-img",
        _styled("#x { background: url(same.png) }", "<div id=x>x</div><img src=same.png>"),
    )
    yield Case(
        "urls-failed-again",
        _styled("#x { background: url(missing.png) }", "<div id=x>x</div><div id=y>x</div>"),
        "y.style.background = 'url(missing.png)'; await frames2(); x.style.color = 'red'; return null;",
    )
    yield Case(
        "urls-same-value-again",
        _styled(".x { background: url(a.png) }", "<div id=x class=x>x</div>"),
        "x.className = ''; await frames2(); x.className = 'x'; await frames2(); return null;",
    )
    yield Case(
        "urls-failed-copy",
        "<div id=x style='background-image: url(missing.png)'>x</div><div id=y>x</div>",
        "await frames2(); await new Promise((resolve) => setTimeout(resolve, 200));"
        "y.attributeStyleMap.set('background-image', x.attributeStyleMap.get('background-image'));"
        "await frames2(); return null;",
    )
    yield Case(
        "urls-moved-and-back",
        "<base id=base href=/><div id=x style='background: url(moved.png)'>x</div><iframe id=f srcdoc='y'></iframe>",
        "const moved = x; await frames2();"
        "f.contentDocument.body.append(moved); await frames2(); base.href = '//{B}/';"
        "document.body.append(moved); await frames2(); return null;",
    )
    # The frame's document has another base URL, so each move changes the URL in place. The last one asks for nothing.
    yield Case(
        "urls-moved-to-another-base",
        "<base id=base href=/><div id=x style='background: url(moved.png)'>x</div>"
        "<iframe id=f srcdoc='<base href=/in/>y'></iframe>",
        "const moved = x; const frame = f.contentDocument.body;"
        "const move = async (parent) => { parent.append(moved); await frames2(); };"
        "await frames2(); await move(frame); await move(document.body); await move(frame); base.href = '/other/';"
        "await move(document.body); return null;",
    )
    yield Case(
        "urls-unresolved",
        "<link rel=stylesheet href='data:text/css,%23x{background:url(image.png)}%23y{filter:url(filter.svg%23f)}"
        "%23z{backdrop-filter:url(backdrop.svg%23f)}'><div id=x>x</div><div id=y>x</div><div id=z>x</div>",
    )
    # So many that a Page looks for those that are not used any more.
    many = 600
    yield Case(
        "urls-many",
        _styled(
            "#x.on { background: url(missing.png) } #y.on { background: url(a.png) }"
            + "".join(f".i{i} {{ background: url('data:,{i}') }}" for i in range(many)),
            "<div id=x class=on>x</div><div id=y class=on>x</div>"
            + "".join(f"<div class='many i{i}'>x</div>" for i in range(many // 2)),
        ),
        f"const change = async (element, name) => {{ element.className = name; await frames2(); }};"
        f"document.querySelectorAll('.many').forEach((element, i) => {{ element.className = `i${{i + {many // 2}}}`; }});"
        "await frames2(); document.querySelectorAll('[class^=i]').forEach((element) => element.remove());"
        "await frames2(); await change(x, ''); await change(y, ''); await change(x, 'on'); await change(y, 'on');"
        "return null;",
    )
    yield Case(
        "urls-of-nothing",
        _styled(
            "#a { background: url('') } #b { background: url(#part) } #c { background: url(http://a:b:c/) }"
            "#d { mask-image: url(#part) } #e { mask-image: url('page.html?q=1#part') } #g { filter: url(#part) }",
            "".join(f"<div id={name}>x</div>" for name in "abcdeg"),
        ),
    )
    yield Case(
        "urls-dangling-markup",
        _styled("#x { background: url('dangling.png?\\a <b') }"),
    )
    yield Case(
        "urls-data",
        _styled("#x { background: url('data:image/png;base64,iVBORw0KGgo='), url(a.png) }"),
    )


def _csp_cases() -> Iterator[Case]:
    """What img-src holds."""
    listen = (
        "<script>window.violations = []; addEventListener('securitypolicyviolation', (event) =>"
        " violations.push([event.effectiveDirective, event.blockedURI.replace(location.origin, ''), event.disposition]));"
        "</script>"
    )
    rules = (
        "#x { background: url(blocked.png) } #y { filter: url(blocked.svg#f) } #z { background: url(http://a:b:c/) }"
    )
    body = "<div id=x>x</div><div id=y>x</div><div id=z>x</div>"
    wait = "await frames2(); return violations;"
    allowed = "img-src data: http://127.0.0.1:*/end.png"
    yield Case(
        "csp-enforced",
        listen + _styled(rules, body),
        wait,
        headers=(("Content-Security-Policy", allowed),),
    )
    yield Case(
        "csp-report-only",
        listen + _styled(rules, body),
        wait,
        headers=(("Content-Security-Policy-Report-Only", allowed),),
    )
    # Two URLs that differ in the fragment alone are one image for HTTP, but not for others.
    yield Case(
        "csp-fragments",
        listen + "<div id=x>x</div><div id=y>x</div><div id=z>x</div><div id=w>x</div>",
        "const blob = URL.createObjectURL(new Blob(['x']));"
        "x.style.background = `url(${blob}#a)`; y.style.background = `url(${blob}#b)`;"
        "z.style.background = 'url(blocked.png#a)'; w.style.background = 'url(blocked.png#b)';" + wait,
        headers=(("Content-Security-Policy-Report-Only", allowed),),
    )


def _referrer_cases() -> Iterator[Case]:
    """Whose referrer and policy an image goes with. Each page names one of its own origin and one of another."""

    def rule(name: str, element: str = "#x", base: str = "") -> str:
        return f"{element} {{ background: url({base}{name}.png), url(//{{B}}/{name}-cross.png) }}"

    for policy in ("no-referrer", "unsafe-url", "origin"):
        headers = (("Referrer-Policy", policy),)
        yield Case(f"referrers-inline-sheet-{policy}", _styled(rule("inline")), headers=headers)
        yield Case(
            f"referrers-inline-style-{policy}",
            "<div style='background: url(style.png), url(//{B}/style-cross.png)'>x</div>",
            headers=headers,
        )
        yield Case(
            f"referrers-attributes-{policy}",
            "<body background=body.png><table background=//{B}/table-cross.png><tr><td>x</table>"
            "<svg><rect width=9 height=9 cursor='url(cursor.png), url(//{B}/cursor-cross.png), auto'/></svg>",
            headers=headers,
        )
        yield Case(
            f"referrers-constructed-{policy}",
            "<div id=x>x</div>",
            f"const sheet = new CSSStyleSheet(); sheet.replaceSync('{rule('constructed')}');"
            "document.adoptedStyleSheets = [sheet]; return null;",
            headers=headers,
        )
        yield Case(
            f"referrers-linked-sheet-{policy}",
            "<link rel=stylesheet href=sheets/linked.css><div id=x>x</div>",
            headers=headers,
            sheets={"/sheets/linked.css": rule("linked", base="../")},
        )
        yield Case(
            f"referrers-sheet-with-{policy}",
            "<link rel=stylesheet href=sheets/linked.css><div id=x>x</div><div id=y>x</div>",
            sheets={
                "/sheets/linked.css": "@import 'imported.css';" + rule("linked", base="../"),
                "/sheets/imported.css": rule("imported", "#y", "../"),
            },
            sheet_headers=headers,
        )
    # A sheet of another scheme than HTTP's is no referrer.
    yield Case(
        "referrers-data-sheet",
        "<link rel=stylesheet href='data:text/css,%23x{background:url(http://{B}/linked.png)}'>"
        "<style>@import 'data:text/css,%23y{background:url(http://{B}/imported.png)}';</style>"
        "<div id=x>x</div><div id=y>x</div>",
    )
    yield Case(
        "referrers-blob-sheet",
        "<div id=x>x</div>",
        "const link = document.createElement('link'); link.rel = 'stylesheet';"
        "link.href = URL.createObjectURL(new Blob(['#x { background: url(http://{B}/blob.png) }'], {type: 'text/css'}));"
        "const loaded = new Promise((resolve) => { link.onload = resolve; }); document.head.append(link); await loaded;"
        "return null;",
    )
    yield Case(
        "referrers-policy-changed",
        "<div id=x>x</div><div id=y>x</div><div id=z>x</div>",
        "const early = new CSSStyleSheet(); early.replaceSync('#x { background: url(early.png) }');"
        "document.head.insertAdjacentHTML('beforeend', '<meta name=referrer content=no-referrer>');"
        "const late = new CSSStyleSheet(); late.replaceSync('#y { background: url(late.png) }');"
        "document.adoptedStyleSheets = [early, late]; z.style.background = 'url(style.png)'; return null;",
    )
    yield Case(
        "referrers-url-changed",
        "<div id=x>x</div><div id=y>x</div>",
        "const early = new CSSStyleSheet(); early.replaceSync('#x { background: url(/early.png) }');"
        "history.replaceState(null, '', '/other.html'); document.adoptedStyleSheets = [early];"
        "y.style.background = 'url(/style.png)'; return null;",
    )
    yield Case(
        "referrers-typed-values",
        _styled("#x { background-image: url(typed.png) }", "<div id=x>x</div><div id=y>x</div><div id=z>x</div>"),
        "await frames2();"
        "const computed = x.computedStyleMap().get('background-image');"
        "y.style.backgroundImage = 'url(declared.png)';"
        "const declared = y.attributeStyleMap.get('background-image'); y.style.backgroundImage = '';"
        "z.attributeStyleMap.set('background-image', declared); await frames2();"
        "return [String(computed), String(declared)].map((text) => text.replaceAll(location.origin, ''));",
    )
    yield Case(
        "referrers-modifiers",
        _styled(
            "#a { background: url('a.png' referrer-policy(no-referrer)) }"
            "#b { background: url('//{B}/b.png' referrer-policy(unsafe-url)) }"
            "#c { background: url('//{B}/c.png' cross-origin(anonymous)) }"
            "#d { background: url('//{B}/d.png' cross-origin(use-credentials)) }"
            "#e { filter: url('//{B}/e.svg#f' cross-origin(anonymous)) }"
            "#g { background: url('g.png' integrity('sha256-AAAA')) }",
            "".join(f"<div id={name}>x</div>" for name in "abcdeg"),
        ),
    )
    yield Case(
        "referrers-modes",
        _styled(
            "#a { background: url(//{B}/background.png) } #b { mask-image: url(//{B}/mask.png) }"
            "#c { shape-outside: url(//{B}/shape.png); float: left } #d { filter: url(//{B}/filter.svg#f) }"
            "#e { border-image: url(//{B}/border.png) 1 } #g { cursor: url(//{B}/cursor.png), auto }",
            "".join(f"<div id={name}>x</div>" for name in "abcdeg"),
        ),
    )


def _order_cases() -> Iterator[Case]:
    """In which order the images are asked for."""
    take = f"<script>{_TAKE_CONNECTIONS}</script>"
    names = list(_IMAGE_PROPERTIES)
    declarations = "; ".join(f"{name}: {value}" for name, value in _IMAGE_PROPERTIES.items())
    backwards = "; ".join(f"{name}: {_IMAGE_PROPERTIES[name]}" for name in reversed(names))
    yield Case("order-properties", take + _styled(f"{_BELOW} #x {{ {declarations} }}"), ordered=True)
    yield Case("order-properties-backwards", take + _styled(f"{_BELOW} #x {{ {backwards} }}"), ordered=True)
    for first, second in (
        ("list-style-image", "background-image"),
        ("mask-image", "background-image"),
        ("border-image-source", "background-image"),
        ("cursor", "content"),
        ("cursor", "background-image"),
        ("background-image", "cursor"),
        ("shape-outside", "mask-image"),
    ):
        yield Case(
            f"order-{first}-{second}",
            take
            + _styled(f"{_BELOW} #x {{ {first}: {_IMAGE_PROPERTIES[first]}; {second}: {_IMAGE_PROPERTIES[second]} }}"),
            ordered=True,
        )
    yield Case(
        "order-elements",
        take
        + _styled(
            f"{_BELOW} #last {{ background: url(last.png) }} #x {{ background: url(x.png) }}"
            "#x::after { content: ''; background: url(x-after.png) }"
            "#x::before { content: ''; background: url(x-before.png) }"
            "#x::marker { content: url(x-marker.png) } #x { display: list-item }"
            "#child { background: url(child.png) } #child::after { content: ''; background: url(child-after.png) }"
            "#child::before { content: ''; background: url(child-before.png) }"
            "#next { background: url(next.png) }",
            "<div id=x><b id=child>x</b><b id=next>x</b></div><div id=last class=x>x</div>",
        ),
        ordered=True,
    )

    yield Case(
        "order-shared-with-after",
        take
        + _styled(
            f"{_BELOW} #x::after, #child {{ background-image: url(shared.png) }} #x::after {{ content: '' }}"
            "#next { background: url(next.png) }",
            "<div id=x><b id=child>x</b><b id=next>x</b></div>",
        ),
        ordered=True,
    )
    yield Case(
        "order-with-a-local-mask",
        take
        + _styled(
            f"{_BELOW} #x {{ background-image: url(background.png); border-image-source: url(border.png);"
            " content: url(content.png); mask-image: url(#m) }"
        ),
        ordered=True,
    )


def _when_cases() -> Iterator[Case]:
    """When an image is asked for, against the page's own requests and its load event. The page compares when they
    started, as Chrome sends an image's on another thread, so that they reach the server in either order."""
    own = "tick(); window.own = fetch('own.png'); tick();"
    named = _styled(".image { background: url(image.png) }")
    for name, script in {
        "no-read": f"x.className = 'image'; {own}",
        "computed-style": f"x.className = 'image'; getComputedStyle(x).color; {own}",
        "computed-style-of-another": f"x.className = 'image'; getComputedStyle(document.body).color; {own}",
        "layout": f"x.className = 'image'; x.offsetWidth; {own}",
        "inner-text": f"x.className = 'image'; x.innerText; {own}",
        "client-rects": f"x.className = 'image'; x.getClientRects(); {own}",
        "microtask": f"x.className = 'image'; await null; {own}",
        "animation-frame": f"x.className = 'image'; await new Promise(requestAnimationFrame); {own}",
        "two-animation-frames": f"x.className = 'image'; await frames2(); {own}",
        "new-inline-style": f"x.style.background = 'url(image.png)'; getComputedStyle(x).color; {own}",
        "hidden-then-shown": f"x.hidden = true; x.className = 'image'; x.offsetWidth; x.hidden = false; {own}",
        "changed-back": f"x.className = 'image'; x.className = ''; {own}",
    }.items():
        yield Case(
            f"when-{name}",
            named,
            f"{script} const image = await appeared('image.png'); return image && image < await appeared('own.png');",
        )
    # On a slow machine a frame can come before the timer's task, and then loads the image. So this asks whether the image
    # came first without a frame, or did not come first although there was one: neither may be.
    yield Case(
        "when-task",
        named,
        "x.className = 'image'; let frames = 0; requestAnimationFrame(() => { ++frames; });"
        f"await new Promise((resolve) => setTimeout(resolve)); const framed = frames > 0; {own}"
        "const image = await appeared('image.png');"
        "return image && (image < await appeared('own.png')) !== framed;",
    )

    loaded = (
        "await appeared('image.png'); const [page] = performance.getEntriesByType('navigation');"
        "const [image] = performance.getEntriesByName(new URL('image.png', location).href);"
        "return image ? [image.startTime < page.domContentLoadedEventStart, image.startTime < page.loadEventStart,"
        " image.responseEnd <= page.loadEventStart] : null;"
    )
    # A parser that takes long pauses for other tasks, and the image can be asked for then. So the first value of these two
    # is whether that happened before DOMContentLoaded although the parser never paused, by a timer of the first script.
    timer = "<script>setTimeout(() => { window.paused = document.readyState === 'loading'; });</script>"
    unless_paused = loaded.replace("[image.startTime <", "[!window.paused && image.startTime <")
    yield Case("when-parsed", timer + _styled("#x { background: url(image.png) }"), unless_paused)
    yield Case(
        "when-load-waits",
        timer
        + _styled("#x { background: url(image.png) }")
        + "<script>addEventListener('DOMContentLoaded', () => requestAnimationFrame(() =>"
        " setTimeout(() => fetch('/release'), 200)));</script>",
        unless_paused,
        held_path="/image.png",
        released_by="/release",
    )
    late = "<script>addEventListener('DOMContentLoaded', () => fetch('/release'));</script>"
    yield Case(
        "when-late-sheet-in-head",
        late + "<link rel=stylesheet href=sheets/late.css><div id=x>x</div>",
        # The frame that starts the image and the link's load event, which the page's waits for, are two tasks, and either
        # can run first. The page's load event waits for the image only if the frame did.
        loaded.replace("page.loadEventStart, image.responseEnd", "page.loadEventStart === image.responseEnd"),
        sheets={"/sheets/late.css": "#x { background: url(../image.png) }"},
        held_path="/sheets/late.css",
        released_by="/release",
    )
    yield Case(
        "when-late-sheet-in-body",
        # The parser waits for a sheet in the body, so DOMContentLoaded cannot be what releases it.
        "<script>requestAnimationFrame(() => fetch('/release'));</script>"
        "<div id=x>x</div><link rel=stylesheet href=sheets/late.css>",
        # The sheet comes as the parser ends, so the image can start on either side of DOMContentLoaded.
        loaded.replace("image.startTime < page.domContentLoadedEventStart, ", ""),
        sheets={"/sheets/late.css": "#x { background: url(../image.png) }"},
        held_path="/sheets/late.css",
        released_by="/release",
    )
    yield Case(
        "when-named-in-load-event",
        "<div id=x>x</div><script>addEventListener('load', () => { x.style.background = 'url(image.png)'; });</script>",
        loaded,
    )


CASES = [
    *_which_cases(),
    *_kind_cases(),
    *_container_cases(),
    *_url_cases(),
    *_csp_cases(),
    *_referrer_cases(),
    *_order_cases(),
    *_when_cases(),
]


def run_case(
    case: Case,
    server: RecordingServer,
    evaluate: Callable[[str], Any],
    open_page: Callable[[str], None],
    expected: int | None = None,
) -> dict[str, Any]:
    """Run `case` against `server` in a page that `open_page` opens and `evaluate` runs scripts in, and return what
    came of it.

    Once the page has loaded and its script has run, two frames pass, and an image of an img element ends the case, so
    that every image that a style names has been asked for. Its request can pass theirs on another connection, so the
    server waits for `expected` of them, or, for a recording, until no other has come for a second. The requests come in
    the order that they reached the server where the case keeps it, and sorted where it does not.
    """
    origins = {
        # localhost is another origin than 127.0.0.1, and resolves to it.
        server.origin.replace("127.0.0.1", "localhost"): "{B}",
        server.origin: "{A}",
    }
    own_host = server.origin.removeprefix("http://")
    other_host = own_host.replace("127.0.0.1", "localhost")

    def fill(text: str) -> str:
        return text.replace("{A}", own_host).replace("{B}", other_host)

    def as_recorded(text: str) -> str:
        for origin, placeholder in origins.items():
            text = text.replace(origin, placeholder)
        return text

    texts = [case.markup, case.script, *case.sheets.values(), _END_PATH]
    for name in {name for text in texts for name in _NAMED.findall(text)}:
        if name.endswith(".svg"):
            server.route(f"/{name}", _SVG, "image/svg+xml")
        elif not name.startswith(_MISSING):
            server.image(f"/{name}", png(1, 1))
    for path, text in case.sheets.items():
        server.route(path, fill(text).encode(), "text/css", list(case.sheet_headers))
    finished = threading.Event()
    for path in _TAKEN_PATHS:
        server.routes[path] = Route(b"x", headers=[("Content-Type", "text/plain")], hold=finished)
    server.route("/release", b"x", "text/plain")
    if case.held_path is not None:
        assert case.released_by is not None
        server.routes[case.held_path].hold = release = threading.Event()
        threading.Thread(target=_release, args=(server, case.released_by, release), daemon=True).start()
    markup = f"<!doctype html><link rel=icon href='data:,'><script>{_HELPERS}</script>{fill(case.markup)}"

    open_page(server.page(_PAGE_PATH, markup, list(case.headers)))
    try:
        value = evaluate(f"(async () => {{ {fill(case.script)} }})()")
        evaluate(
            "frames2().then(() => new Promise((resolve) => { const end = new Image();"
            f" end.onload = end.onerror = () => resolve(null); end.src = '{_END_PATH}'; }}))"
        )
        _wait_for_styles(server, expected)
        entries = _entries_of_all(server, evaluate)
    finally:
        finished.set()

    with server.requested:
        requests = [
            [path, {name: as_recorded(value) for name, value in lines if name in _LINES}]
            for path, lines in server.requests
            if _is_of_style(path)
        ]
    entries = [[as_recorded(url), initiator] for url, initiator in entries if _is_of_style(_path_of(url))]
    return {
        "requests": requests if case.ordered else sorted(requests, key=json.dumps),
        "entries": sorted(entries),
        "value": value,
    }


def _release(server: RecordingServer, path: str, release: threading.Event) -> None:
    server.wait_for_path(path)
    release.set()


def _path_of(url: str) -> str:
    return "/" + url.split("/", 3)[3].split("#")[0]


def _is_of_style(path: str) -> bool:
    """Whether a request for `path` can be a style's, and not one of the test's own."""
    return path not in (_PAGE_PATH, _END_PATH, "/release", *_TAKEN_PATHS)


def _wait_for_styles(server: RecordingServer, expected: int | None) -> None:
    def has(count: int) -> bool:
        return sum(_is_of_style(path) for path, _ in server.requests) >= count

    with server.requested:
        if expected is not None:
            server.requested.wait_for(partial(has, expected), TIMEOUT_SECONDS)
            return
        seen = 0
        while server.requested.wait_for(partial(has, seen + 1), 1):
            seen += 1


def _entries_of_all(server: RecordingServer, evaluate: Callable[[str], Any]) -> list[tuple[str, str]]:
    """Return the resource entries once there is one for each request that reached the server, but for the page's own
    and for those that the server still holds."""
    deadline = time.monotonic() + TIMEOUT_SECONDS
    while True:
        entries: list[tuple[str, str]] = [(url, initiator) for url, initiator in evaluate(_ENTRIES)]
        found = {_path_of(url) for url, _ in entries}
        missing = {path for path in server.paths() if path not in (_PAGE_PATH, *_TAKEN_PATHS)} - found
        if not missing or time.monotonic() > deadline:
            return entries
        time.sleep(0.05)


# What a Page does otherwise than Chrome, each a Known Gap that docs/runtime.md names.
_KNOWN_GAPS = {
    "urls-failed-copy": "a copy that the Typed OM makes of a value does not know that its image failed",
    "which-svg-references": "clip-path, fill, stroke and the markers load no SVG document",
    "which-first-letter-and-line": "the images of ::first-letter and ::first-line do not load",
}

_RECORDED = Path(__file__).parent / "data" / "style_images_cases.json"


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


def _recorded(case_id: str) -> dict[str, Any]:
    return json.loads(_RECORDED.read_text(encoding="utf-8"))["cases"][case_id]


def _run_in_page(
    case: Case, session: mitto.Session, server: RecordingServer, expected: int | None = None
) -> dict[str, Any]:
    pages: list[Any] = []

    def open_page(url: str) -> None:
        pages.append(session._open_page(url, timeout=TIMEOUT_SECONDS))  # pyright: ignore[reportPrivateUsage]

    def evaluate(script: str) -> Any:
        return pages[0].evaluate(script, timeout=TIMEOUT_SECONDS)

    try:
        return run_case(case, server, evaluate, open_page, expected)
    finally:
        for page in pages:
            page.close()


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
def test_a_style_loads_its_images_as_in_chrome(session: mitto.Session, server: RecordingServer, case: Case) -> None:
    recorded = _recorded(case.id)

    # A gap is not worth the wait for requests that never come.
    expected = None if case.id in _KNOWN_GAPS else len(recorded["requests"])
    result = _run_in_page(case, session, server, expected)

    assert result == recorded


@pytest.mark.parametrize(
    ("script", "recorded_case"),
    [
        pytest.param("return null;", "which-hidden-frame-read", id="hidden"),
        pytest.param("x.style.display = 'block'; await frames2(); return null;", "which-frame-shown-later", id="shown"),
    ],
)
def test_a_read_of_layout_in_a_hidden_frame_loads_nothing(
    session: mitto.Session, server: RecordingServer, script: str, recorded_case: str
) -> None:
    """Such a read makes no boxes there, as in Chrome, so the images wait for the frame's own box, and come once it has
    one."""
    case = next(case for case in CASES if case.id == recorded_case)
    read = "const p = x.contentDocument.querySelector('p'); x.contentWindow.getComputedStyle(p).width; await frames2();"

    result = _run_in_page(replace(case, script=f"{read} {script}"), session, server)

    assert result["requests"] == _recorded(recorded_case)["requests"]
