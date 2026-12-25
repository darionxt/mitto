"""Tests of how a Page runs module scripts: their order beside classic scripts, their graphs and errors, import(),
import.meta, top-level await, import maps, and JSON, CSS and text modules.

Each case is a page that logs what runs, in order, and the local server of `tests.script_pages`, which holds a response
until the page sends a mark, so that an order does not hang on the network's timing. The orders are what Chrome
157.0.8103.51 and Chrome for Testing 157.0.8103.79 gave, headless on macOS against the same pages and server. Each test goes through both APIs, and needs a
native library with the Page program beside it, as CI's native job installs it on every Host.
"""

from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.script_pages import Case, Route, ScriptServer

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 30.0

_JAVASCRIPT = "text/javascript"
_JSON = "application/json"
_CSS = "text/css"
_HTML = "text/html; charset=utf-8"

# What every case's page starts with: `log()` and `finish()`, which settles `done` with what was logged, a mark that
# releases what the server holds, `state()`, the ready state and the current script, and `path()`, a URL without the
# origin.
_PRELUDE = (
    "<!doctype html><script>"
    "window.logged = [];"
    "function log(x) { logged.push(String(x)); }"
    "window.done = new Promise(resolve => { window.finish = resolve; });"
    "done.then(l => fetch('/result', {method: 'POST', body: JSON.stringify(l)}));"
    "setTimeout(() => { log('gave up'); finish(logged); }, 5000);"
    "function mark(name) { fetch('/mark/' + name); }"
    "function current() { const s = document.currentScript; return s === null ? 'null' : s.id || 'anonymous'; }"
    "function state() { return document.readyState + ' ' + current(); }"
    "function path(url) { return String(url).replace(location.origin, ''); }"
    "addEventListener('error', e => log('window error ' + e.message + ' at ' + path(e.filename) + ':' + e.lineno));"
    "</script>"
)

# A listener that ends the case a moment after the window's load event.
_FINISH_AFTER_LOAD = (
    "<script>addEventListener('load', () => { log('load ' + state()); setTimeout(() => finish(logged), 200); });"
    "</script>"
)


def _page(markup: str) -> Route:
    return Route(_PRELUDE + markup, _HTML)


def _js(source: str, hold: str | None = None, status: int = 200, content_type: str = _JAVASCRIPT) -> Route:
    return Route(source, content_type, status, hold=hold)


_CASES: dict[str, Case] = {}

# Module scripts are deferred, in document order with the deferred classic ones, and run before DOMContentLoaded with
# no current script; an async one runs once it is ready, and holds the load event back until it has run.
_CASES["order"] = Case(
    {
        "/": _page(
            _FINISH_AFTER_LOAD + "<script>"
            "document.addEventListener('DOMContentLoaded', () => { log('DOMContentLoaded ' + state()); mark('dcl'); });"
            "</script>"
            "<script type=module id=m1 src=/m1.js></script>"
            "<script defer id=d1 src=/d1.js></script>"
            "<script type=module id=i1>log('i1 ' + state()); log('i1 meta ' + path(import.meta.url));</script>"
            "<script type=module async id=a1 src=/a1.js></script>"
            "<script id=c1>log('c1 ' + state())</script>"
            "<p>end</p>"
        ),
        "/m1.js": _js("import './dep.js'; log('m1 ' + state()); log('m1 meta ' + path(import.meta.url));"),
        "/dep.js": _js("log('dep ' + state());"),
        "/d1.js": _js("log('d1 ' + state());"),
        "/a1.js": _js("log('a1 ' + state());", hold="dcl"),
    }
)

# A graph: each module once, after what it imports, in the order of its imports, a cycle included; load at an external
# module's element once its graph has run, and none at an inline one's.
_CASES["graph"] = Case(
    {
        "/": _page(
            _FINISH_AFTER_LOAD + "<script type=module id=root src=/root.js onload=\"log('root load')\"></script>"
            "<script type=module id=inline onload=\"log('inline load')\">"
            "import {value} from '/b.js'; log('inline ' + value);</script>"
        ),
        "/root.js": _js("import '/a.js'; import {value} from '/b.js'; log('root ' + value);"),
        "/a.js": _js("import '/c.js'; log('a');"),
        "/b.js": _js("import '/c.js'; export const value = 'b'; log('b');"),
        "/c.js": _js("import '/a.js'; log('c');"),
    }
)

# import() from a classic script, a module and a string that a timer runs, against the document's base URL or the
# script's, with JSON and text modules, and how each failure rejects. The timer and the deferred module race, so the
# page logs them in a fixed order.
_CASES["dynamic_import"] = Case(
    {
        "/": _page(
            "<base href=/sub/>"
            "<script>"
            "const show = r => r.status === 'fulfilled' ? 'ok ' + JSON.stringify(r.value.default)"
            " : r.reason.name + ': ' + path(r.reason.message);"
            "window.later = {};"
            "window.cases = ["
            " ['relative', import('./x.js')],"
            " ['missing', import('./missing.js')],"
            " ['bare', import('bare')],"
            " ['json', import('./j.json', {with: {type: 'json'}})],"
            " ['text', import('./t.txt', {with: {type: 'text'}})],"
            " ['bad type', import('./j.json', {with: {type: 'xml'}})],"
            " ['bad key', import('./j.json', {with: {foo: 'x'}})],"
            " ['json as script', import('./j.json')],"
            " ['script as json', import('./x.js', {with: {type: 'json'}})],"
            " ['bad json', import('./bad.json', {with: {type: 'json'}})],"
            " ['throws', import('./throws.js')],"
            " ['syntax', import('./syntax.js')],"
            "];"
            "</script>"
            "<script type=module>"
            "window.later['from module'] = import('./x.js');"
            "window.later['meta resolve'] = Promise.resolve({default: import.meta.resolve('./y.js')});"
            "</script>"
            "<script>"
            "setTimeout(\"window.later['from timer'] = import('./x.js')\");"
            "addEventListener('load', () => setTimeout(async () => {"
            " for (const name of ['from module', 'meta resolve', 'from timer']) {"
            "  window.cases.push([name, window.later[name]]); }"
            " for (const [name, promise] of window.cases) {"
            "  const [result] = await Promise.allSettled([promise]); log(name + ' ' + show(result)); }"
            " finish(logged); }, 100));"
            "</script>"
        ),
        "/sub/x.js": _js("export default 'x';"),
        "/sub/j.json": Route('{"a": [1, 2]}', _JSON),
        "/sub/t.txt": Route("some text", "text/plain"),
        "/sub/bad.json": Route("{a: 1}", _JSON),
        "/sub/throws.js": _js("throw new Error('thrown');"),
        "/sub/syntax.js": _js("export default ;"),
    }
)

# What fails: a module that does not parse, throws, or whose graph fails to fetch or to link, and the events that each
# gives, at the window or at its element.
_CASES["errors"] = Case(
    {
        "/": _page(
            _FINISH_AFTER_LOAD + "<script>"
            "function events(id) { const s = document.getElementById(id);"
            " s.onload = () => log(id + ' load'); s.onerror = () => log(id + ' error'); }"
            "</script>"
            "<script type=module id=syntax src=/syntax.js></script><script>events('syntax')</script>"
            "<script type=module id=missing src=/missing.js></script><script>events('missing')</script>"
            "<script type=module id=plain src=/plain.js></script><script>events('plain')</script>"
            "<script type=module id=throws src=/throws.js></script><script>events('throws')</script>"
            "<script type=module id=deep src=/deep.js></script><script>events('deep')</script>"
            "<script type=module id=link src=/link.js></script><script>events('link')</script>"
            "<script type=module id=bare src=/bare.js></script><script>events('bare')</script>"
            "<script type=module id=inline>import '/missing.js'; log('inline ran');</script>"
            "<script>events('inline')</script>"
        ),
        "/syntax.js": _js("log('syntax ran'); export default ;"),
        "/plain.js": _js("log('plain ran');", content_type="text/plain"),
        "/throws.js": _js("log('throws ran'); throw new TypeError('thrown');"),
        "/deep.js": _js("import '/missing.js'; log('deep ran');"),
        "/link.js": _js("import {nothing} from '/empty.js'; log('link ran');"),
        "/empty.js": _js("log('empty ran');"),
        "/bare.js": _js("import 'lib'; log('bare ran');"),
    }
)

# Top-level await: the next deferred script and DOMContentLoaded do not wait for it, what imports it does, and a
# rejection is an error at the window.
_CASES["top_level_await"] = Case(
    {
        "/": _page(
            _FINISH_AFTER_LOAD + "<script>"
            "document.addEventListener('DOMContentLoaded', () => log('DOMContentLoaded ' + state()));"
            "</script>"
            "<script type=module id=m1 src=/importer.js></script>"
            "<script type=module id=m2>log('m2');</script>"
            "<script type=module id=m3>await Promise.resolve(); throw new Error('rejected');</script>"
        ),
        "/importer.js": _js("import '/waits.js'; log('importer');"),
        "/waits.js": _js(
            "log('waits start'); await new Promise(resolve => setTimeout(resolve, 50)); log('waits end');"
        ),
    }
)

# Import maps: bare specifiers, prefixes and scopes, a second map whose rule for a resolved specifier goes, one that
# does not parse, and one with src, which fires error.
_CASES["import_maps"] = Case(
    {
        "/": _page(
            _FINISH_AFTER_LOAD + '<script type=importmap>{"imports": {"lib": "/lib.js", "lib/": "/libdir/"},'
            ' "scopes": {"/scoped/": {"lib": "/lib2.js"}}}</script>'
            "<script type=module>"
            "import lib from 'lib'; import x from 'lib/x.js'; import scoped from '/scoped/s.js';"
            "log('lib ' + lib + ' ' + x + ' ' + scoped);"
            "log('resolve ' + path(import.meta.resolve('lib/y.js')));"
            "</script>"
            '<script type=importmap>{"imports": {"other": "/other.js", "lib": "/nope.js"}}</script>'
            "<script type=module>import other from 'other'; import lib from 'lib'; log('later ' + other + ' ' + lib);"
            "</script>"
            "<script type=importmap>{not json}</script>"
            "<script type=importmap src=/map.json onerror=\"log('src error')\"></script>"
        ),
        "/lib.js": _js("export default 'lib';"),
        "/lib2.js": _js("export default 'lib2';"),
        "/libdir/x.js": _js("export default 'x';"),
        "/scoped/s.js": _js("import lib from 'lib'; export default 'scoped ' + lib;"),
        "/other.js": _js("export default 'other';"),
        "/nope.js": _js("export default 'nope';"),
    }
)

# A module and a classic script of another origin, each of which imports more: what they import names them as its
# referrer, as Chrome sends it. The server's other name, localhost, is the other origin.
_CORS = [("Access-Control-Allow-Origin", "*")]
# A JSON module and a text module, each fetched once.
_CASES["module_lines"] = Case(
    {
        "/": _page(
            "<script type=module>"
            "import './m.json' with {type: 'json'};"
            "await import('./t.txt', {with: {type: 'text'}});"
            "log('imported'); finish(logged);"
            "</script>"
        ),
        "/m.json": Route("{}", _JSON),
        "/t.txt": Route("some text", "text/plain"),
    }
)

# A CSS module's default export is a constructed style sheet of the window's document, the same for each import of its
# URL. Text that does not parse is no error, and an @import in it is left out. A module of another type is refused, and
# so is a CSS module that a worker imports, which fetches nothing.
_CASES["css_modules"] = Case(
    {
        "/": _page(
            "<body><script type=module>"
            "import sheet, * as first from './sub/a.css' with {type: 'css'};"
            "import again from './sub/a.css' with {type: 'css'};"
            "const text = sheet => [...sheet.cssRules].map(rule => rule.cssText).join(' ');"
            "const attempt = async (name, f) => {"
            "  try { log(name + ' ' + await f()); } catch (e) { log(name + ' ' + e.name + ': ' + path(e.message)); }"
            "};"
            "const get = async url => (await import(url, {with: {type: 'css'}})).default;"
            "log([sheet instanceof CSSStyleSheet, sheet === again, Object.keys(first), text(sheet), sheet.href,"
            "  sheet.ownerNode, sheet.title, sheet.media.length, sheet.disabled].join(' | '));"
            "sheet.insertRule('b { }', 1);"
            "await attempt('dynamic', async () => [await get('./sub/a.css') === sheet, text(sheet)]);"
            "await attempt('fragment', async () => [await get('./sub/a.css#f') === sheet]);"
            "await attempt('adopted', () => {"
            "  document.adoptedStyleSheets = [sheet]; return document.adoptedStyleSheets[0] === sheet; });"
            "await attempt('a frame', () => {"
            "  const frame = document.body.appendChild(document.createElement('iframe'));"
            "  frame.contentDocument.adoptedStyleSheets = [sheet]; });"
            "await attempt('replaced', async () => { await sheet.replace('c { }'); return text(await get('./sub/a.css')); });"
            "await attempt('malformed', async () => text(await get('./malformed.css')));"
            "await attempt('empty', async () => (await get('./empty.css')).cssRules.length);"
            "await attempt('imports', async () => text(await get('./imports.css')));"
            "await attempt('charset', async () => text(await get('./charset.css')));"
            "await attempt('data', async () => text(await get('data:text/css,d{}')));"
            "await attempt('redirect', async () => text(await get('./redirect.css')));"
            "await attempt('plain', () => get('./plain.txt'));"
            "await attempt('missing', () => get('./missing.css'));"
            "await attempt('script', () => import('./sub/a.css'));"
            "await attempt('as css', () => get('./script.js'));"
            "await attempt('a worker', () => new Promise(resolve => {"
            "  new Worker('./worker.js', {type: 'module'}).onmessage = e => resolve(e.data); }));"
            "finish(logged);"
            "</script>"
        ),
        "/sub/a.css": Route("@namespace url(x); a { color: red }", _CSS),
        "/malformed.css": Route("a { } } b { } c { color: } } @nonsense { } d { ", _CSS),
        "/empty.css": Route("", _CSS),
        "/imports.css": Route("@import './imported.css'; a { }", _CSS),
        "/charset.css": Route(
            '@charset "windows-1252"; a::after { content: "\u00e9" }', "text/css; charset=windows-1252"
        ),
        "/redirect.css": Route("", "", 302, [("Location", "/sub/b.css")]),
        "/sub/b.css": Route("b { }", "TEXT/CSS"),
        "/plain.txt": Route("a { }", "text/plain"),
        "/script.js": _js(""),
        "/worker.js": _js(
            "import('./sub/worker.css', {with: {type: 'css'}})"
            ".then(() => postMessage('imported'), e => postMessage(e.name + ': ' + e.message));"
        ),
        "/sub/worker.css": Route("a { }", _CSS),
    }
)

# A link with rel=modulepreload fetches a single module script into the module map, without running it, and fires load,
# or error where the fetch, its as or its integrity fails, whether from the integrity attribute or the import map's. One
# with no href, or whose media does not match, fetches nothing and fires nothing. What imports the module later takes it
# from the module map. The page logs each link's outcome in document order once they have come.
_MODULE_PRELOADS = ("js", "json", "missing", "invalid_as", "no_href", "integrity", "map_integrity", "media")
_CASES["modulepreload"] = Case(
    {
        "/": _page(
            '<script type=importmap>{"integrity": {"/map-integrity.js": "sha384-foobar"}}</script>'
            "<script>window.outcomes = {}; function outcome(link, x) { outcomes[link.id] = x; }</script>"
            + "".join(
                f"<link rel=modulepreload id={name} {attributes} onload=\"outcome(this, 'load')\""
                f" onerror=\"outcome(this, 'error')\">"
                for name, attributes in (
                    ("js", "href=/preloaded.js"),
                    ("json", "href=/preloaded.json as=json"),
                    ("missing", "href=/missing.js"),
                    ("invalid_as", "href=/invalid-as.js as=image"),
                    ("no_href", 'href=""'),
                    ("integrity", "href=/integrity.js integrity=sha384-foobar"),
                    ("map_integrity", "href=/map-integrity.js"),
                    ("media", 'href=/media.js media="(max-width: 1px)"'),
                )
            )
            + "<script>addEventListener('load', async () => {"
            "  for (let i = 0; i < 100 && Object.keys(outcomes).length < 6; ++i) {"
            "    await new Promise(resolve => setTimeout(resolve, 20));"
            "  }"
            f"  for (const name of {list(_MODULE_PRELOADS)}) log(name + ' ' + (outcomes[name] || 'none'));"
            "  await import('/preloaded.js');"
            "  const json = await import('/preloaded.json', {with: {type: 'json'}});"
            "  log('json ' + JSON.stringify(json.default));"
            "  finish(logged);"
            "});</script>"
        ),
        "/preloaded.js": _js("log('preloaded ran');"),
        "/preloaded.json": Route('{"a": 1}', _JSON),
        "/missing.js": _js("", status=404),
        "/invalid-as.js": _js("log('invalid as ran');"),
        "/integrity.js": _js("log('integrity ran');"),
        "/map-integrity.js": _js("log('map integrity ran');"),
        "/media.js": _js("log('media ran');"),
    }
)

# Module preloads that a script inserts, which Chrome's preload scanner never sees, so that the requests are the links'
# own: a JavaScript module's, and a JSON module's by its as.
_CASES["modulepreload_lines"] = Case(
    {
        "/": _page(
            "<script>"
            "Promise.all(["
            "  ['/inserted.js', 'script'], ['/inserted.json', 'json'], ['/inserted.css', 'style']"
            "].map(([href, as]) => new Promise(resolve => {"
            "  const link = Object.assign(document.createElement('link'), {rel: 'modulepreload', href, as});"
            "  link.onload = () => resolve(as + ' load'); link.onerror = () => resolve(as + ' error');"
            "  document.head.append(link);"
            "}))).then(outcomes => { outcomes.forEach(log); finish(logged); });"
            "</script>"
        ),
        "/inserted.js": _js("log('inserted ran');"),
        "/inserted.json": Route("{}", _JSON),
        "/inserted.css": Route("a { }", _CSS),
    }
)

# What Chrome's preload scanner makes of a module script's type and a link's two relations: it reads type="MODULE" as a
# classic script's, whose preload the module does not take, fetches nothing for a type with a space before module, and
# gives a link of both preload and modulepreload the type of its as, in a module's modes.
_CASES["preload_classification"] = Case(
    {
        "/": _page(
            "<link rel='preload modulepreload' as=image href=/classified/both.png>"
            "<script type=MODULE src=/classified/upper.js></script>"
            "<script type=' module' src=/classified/space.js></script>"
            "<script type=module src=/classified/lower.js></script>" + _FINISH_AFTER_LOAD
        ),
        "/classified/both.png": Route("", "image/png"),
        "/classified/upper.js": _js("log('upper');"),
        "/classified/space.js": _js("log('space');"),
        "/classified/lower.js": _js("log('lower');"),
    }
)

# The document's referrer policy, from a meta element, which a module script, what it imports and a module preload go
# with where their own policy is the empty string.
_CASES["module_document_policy"] = Case(
    {
        "/": _page(
            "<meta name=referrer content=origin>"
            "<link rel=modulepreload href=/policy/preloaded.js>"
            "<script type=module src=/policy/root.js></script>" + _FINISH_AFTER_LOAD
        ),
        "/policy/root.js": _js("import './imported.js'; await import('./preloaded.js'); log('root');"),
        "/policy/imported.js": _js("log('imported');"),
        "/policy/preloaded.js": _js("log('preloaded');"),
    }
)

_CASES["referrers"] = Case(
    {
        "/": _page(
            "<script>"
            "window.pending = 2;"
            "function settled(x) { log(x); if (--pending === 0) finish(logged); }"
            "const remote = 'http://localhost:' + location.port + '/remote/';"
            "document.head.append(Object.assign(document.createElement('script'),"
            " {type: 'module', src: remote + 'root.js'}));"
            "document.head.append(Object.assign(document.createElement('script'),"
            " {crossOrigin: 'anonymous', src: remote + 'classic.js'}));"
            "</script>"
        ),
        "/remote/root.js": Route(
            "import './static.js'; await import('./dynamic.js'); settled('module');", _JAVASCRIPT, headers=_CORS
        ),
        "/remote/static.js": Route("", _JAVASCRIPT, headers=_CORS),
        "/remote/dynamic.js": Route("", _JAVASCRIPT, headers=_CORS),
        "/remote/classic.js": Route(
            "import('./from-classic.js').then(() => settled('classic'));", _JAVASCRIPT, headers=_CORS
        ),
        "/remote/from-classic.js": Route("", _JAVASCRIPT, headers=_CORS),
    }
)

# Module scripts and imports of data: URLs, which a page answers itself, with no request.
_CASES["data_urls"] = Case(
    {
        "/": _page(
            "<script type=module src=\"data:text/javascript,log('static ' + document.readyState)\"></script>"
            "<script>"
            "const show = r => r.status === 'fulfilled' ? 'ok ' + JSON.stringify(r.value.default) : r.reason.name;"
            "addEventListener('load', () => setTimeout(async () => {"
            " for (const [name, promise] of ["
            "  ['javascript', import('data:text/javascript,export default 42')],"
            "  ['json', import('data:application/json,{\"a\":1}', {with: {type: 'json'}})],"
            "  ['base64', import('data:text/javascript;base64,ZXhwb3J0IGRlZmF1bHQgJ2I2NCc7')],"
            "  ['wrong type', import('data:text/plain,export default 1')],"
            "  ['relative', import('data:text/javascript,import \"./x.js\"')],"
            "  ['no comma', import('data:text/javascript')],"
            " ]) { const [result] = await Promise.allSettled([promise]); log(name + ' ' + show(result)); }"
            " finish(logged); }, 100));"
            "</script>"
        ),
    }
)

# Modules whose URLs differ only in their fragments. While the document loads, Chrome fetches root.js once for all three,
# as its document's resources do, and each module takes the first response's URL. late.js answers only after the load
# event, so its second import comes after it and fetches again, with its own URL.
_CASES["fragments"] = Case(
    {
        "/": _page(
            "<script type=module src=/fragments/main.js></script>"
            "<script>addEventListener('load', () => { log('load'); mark('after-load'); });</script>"
        ),
        "/fragments/main.js": _js(
            "import {m as a} from './root.js'; import {m as b} from './root.js#1';"
            "import {m as c} from './root.js#2';"
            "for (const m of [a, b, c]) log(path(m.url));"
            "const d = await import('./late.js#x'); log(path(d.m.url));"
            "const e = await import('./late.js'); log(path(e.m.url)); finish(logged);"
        ),
        "/fragments/root.js": _js("export const m = import.meta;"),
        "/fragments/late.js": _js("export const m = import.meta;", hold="after-load"),
    }
)

# A module that imports what the document has fetched while it loads: a link preload and a classic script of mode cors,
# which it takes, and a classic script of mode no-cors, which it fetches again.
_CASES["module_takes_resources"] = Case(
    {
        "/": _page(
            "<link rel=preload as=script crossorigin href=/taken/preloaded.js>"
            "<script crossorigin src=/taken/classic.js></script>"
            "<script src=/taken/no-cors.js></script>"
            "<script type=module src=/taken/main.js></script>" + _FINISH_AFTER_LOAD
        ),
        "/taken/preloaded.js": _js("log('preloaded ran');"),
        "/taken/classic.js": _js("log('classic ran');"),
        "/taken/no-cors.js": _js("log('no-cors ran');"),
        "/taken/main.js": _js("import './preloaded.js'; import './classic.js'; import './no-cors.js'; log('main');"),
    }
)

# A module whose fetch failed while the document loads, which an image holds back, imported again. The failed resource
# left the document's resources, as Blink's memory cache drops it, so Chrome fetches it again.
_CASES["failed_again"] = Case(
    {
        "/": _page(
            "<img src=/failed/held.gif>"
            "<script type=module src=/failed/main.js></script>"
            "<script>addEventListener('load', () => { log('load ' + document.readyState); finish(logged); });</script>"
        ),
        "/failed/main.js": _js(
            "const outcome = (p) => p.then(() => 'loaded', (e) => e.name);"
            "log('first ' + await outcome(import('./missing.js')) + ' ' + document.readyState);"
            "log('again ' + await outcome(import('./missing.js')) + ' ' + document.readyState);"
            "mark('imported');"
        ),
        "/failed/missing.js": Route("not found", "text/plain", 404),
        "/failed/held.gif": Route("GIF89a", "image/gif", hold="imported"),
    }
)

# A module that a frame's link preloads is of the frame's realm, though a script of another window has the link fetch it,
# from a data: URL at once. One that a link of the page preloads is of the page's, though a frame made the link.
_CASES["frame_preload"] = Case(
    {
        "/": _page(
            "<body><script type=module>"
            "const attempt = f => { try { return f(); } catch (e) { return e.name; } };"
            "for (const [type, as, href] of [['css', 'style', 'data:text/css,d{}'], ['css', 'style', '/d.css'],"
            "  ['json', 'json', 'data:application/json,{}']]) {"
            "  const frame = document.createElement('iframe');"
            "  frame.src = '/frame.html';"
            "  const loaded = new Promise(resolve => { frame.onload = resolve; });"
            "  document.body.append(frame);"
            "  await loaded;"
            "  const {contentWindow, contentDocument} = frame;"
            "  const link = contentDocument.createElement('link');"
            "  link.rel = 'modulepreload';"
            "  link.as = as;"
            "  const preloaded = new Promise(resolve => { link.onload = link.onerror = e => resolve(e.type); });"
            "  contentDocument.head.append(link);"
            "  link.href = href;"
            "  log(href + ' ' + await preloaded);"
            "  const value = (await contentWindow.load(href, type)).default;"
            "  log([value instanceof contentWindow.Object, value instanceof Object].join(' '));"
            "  if (type === 'css') {"
            "    log([contentDocument, document].map(d =>"
            "      attempt(() => { d.adoptedStyleSheets = [value]; return d.adoptedStyleSheets.length; })).join(' '));"
            "  }"
            "}"
            "const link = document.querySelector('iframe').contentDocument.createElement('link');"
            "link.rel = 'modulepreload';"
            "link.as = 'style';"
            "document.head.append(link);"
            "Object.getOwnPropertyDescriptor(HTMLLinkElement.prototype, 'href').set.call(link, 'data:text/css,e{}');"
            "const {default: sheet} = await import('data:text/css,e{}', {with: {type: 'css'}});"
            "document.adoptedStyleSheets = [sheet];"
            "log([link instanceof HTMLLinkElement, sheet instanceof CSSStyleSheet].join(' '));"
            "finish(logged);"
            "</script>"
        ),
        "/frame.html": Route(
            "<!doctype html><script>window.load = (url, type) => import(url, {with: {type}});</script>", "text/html"
        ),
        "/d.css": Route("d { }", _CSS),
    }
)

# What Chrome 157 logged for each case.
_CHROME: dict[str, list[str]] = {
    "css_modules": [
        'true | true | default | @namespace url("x"); a { color: red; } |  |  |  | 0 | false',
        'dynamic true,@namespace url("x"); b { } a { color: red; }',
        "fragment false",
        "adopted true",
        "a frame NotAllowedError: Failed to set the 'adoptedStyleSheets' property on 'Document': "
        "Sharing constructed stylesheets in multiple documents is not allowed",
        "replaced c { }",
        "malformed a { } c { } d { }",
        "empty 0",
        "imports a { }",
        'charset a::after { content: "\u00e9"; }',
        "data d { }",
        "redirect b { }",
        "plain TypeError: Failed to fetch dynamically imported module: /plain.txt",
        "missing TypeError: Failed to fetch dynamically imported module: /missing.css",
        "script TypeError: Failed to fetch dynamically imported module: /sub/a.css",
        "as css TypeError: Failed to fetch dynamically imported module: /script.js",
        'a worker TypeError: "css" is not a valid module type.',
    ],
    "frame_preload": [
        "data:text/css,d{} load",
        "true false",
        "1 NotAllowedError",
        "/d.css load",
        "true false",
        "1 NotAllowedError",
        "data:application/json,{} load",
        "true false",
        "false true",
    ],
    "data_urls": [
        "static interactive",
        "javascript ok 42",
        'json ok {"a":1}',
        'base64 ok "b64"',
        "wrong type TypeError",
        "relative TypeError",
        "no comma TypeError",
    ],
    "dynamic_import": [
        'relative ok "x"',
        "missing TypeError: Failed to fetch dynamically imported module: /sub/missing.js",
        "bare TypeError: Failed to resolve module specifier 'bare'",
        'json ok {"a":[1,2]}',
        'text ok "some text"',
        'bad type TypeError: "xml" is not a valid module type.',
        'bad key TypeError: Invalid attribute key "foo".',
        "json as script TypeError: Failed to fetch dynamically imported module: /sub/j.json",
        "script as json TypeError: Failed to fetch dynamically imported module: /sub/x.js",
        "bad json SyntaxError: Expected property name or '}' in JSON at position 1 (line 1 column 2)",
        "throws Error: thrown",
        "syntax SyntaxError: Unexpected token ';'",
        'from module ok "x"',
        'meta resolve ok "{origin}/sub/y.js"',
        'from timer ok "x"',
    ],
    "errors": [
        "window error Uncaught SyntaxError: Unexpected token ';' at /syntax.js:1",
        "syntax load",
        "missing error",
        "plain error",
        "throws ran",
        "window error Uncaught TypeError: thrown at /throws.js:1",
        "throws load",
        "deep error",
        "window error Uncaught SyntaxError: The requested module '/empty.js' does not provide an export named 'nothing' at /link.js:1",
        "link load",
        'window error Uncaught TypeError: Failed to resolve module specifier "lib". Relative references must start with either "/", "./", or "../". at /:0',
        "bare load",
        "inline error",
        "load complete null",
    ],
    "failed_again": ["first TypeError interactive", "again TypeError interactive", "load complete"],
    "fragments": [
        "/fragments/root.js",
        "/fragments/root.js",
        "/fragments/root.js",
        "load",
        "/fragments/late.js#x",
        "/fragments/late.js",
    ],
    "graph": [
        "c",
        "a",
        "b",
        "root b",
        "root load",
        "inline b",
        "load complete null",
    ],
    "import_maps": [
        "window error Uncaught SyntaxError: Failed to parse import map: invalid JSON at /:0",
        "src error",
        "lib lib x scoped lib2",
        "resolve /libdir/y.js",
        "later other lib",
        "load complete null",
    ],
    "module_document_policy": ["imported", "load complete null", "preloaded", "root"],
    "module_takes_resources": [
        "classic ran",
        "no-cors ran",
        "preloaded ran",
        "classic ran",
        "no-cors ran",
        "main",
        "load complete null",
    ],
    "modulepreload": [
        "js load",
        "json load",
        "missing error",
        "invalid_as error",
        "no_href none",
        "integrity error",
        "map_integrity error",
        "media none",
        "preloaded ran",
        'json {"a":1}',
    ],
    "modulepreload_lines": ["script load", "json load", "style load"],
    "order": [
        "c1 loading c1",
        "dep interactive null",
        "m1 interactive null",
        "m1 meta /m1.js",
        "d1 interactive d1",
        "i1 interactive null",
        "i1 meta /",
        "DOMContentLoaded interactive null",
        "a1 interactive null",
        "load complete null",
    ],
    "top_level_await": [
        "waits start",
        "m2",
        "window error Uncaught Error: rejected at /:1",
        "DOMContentLoaded interactive null",
        "load complete null",
        "waits end",
        "importer",
    ],
}


def _session(memory: int) -> mitto.Session:
    """Return a Session whose Machine has `memory` GiB, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    return mitto.Session(machine=mitto.Machine.draw(memory=memory))


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    with _session(8) as session:
        yield session


@pytest.fixture
def server() -> Iterator[ScriptServer]:
    with ScriptServer() as server:
        yield server


def _run(session: mitto.Session, server: ScriptServer, name: str) -> tuple[Page, list[str]]:
    """Open case `name`'s page and return the Page and what the page logged, with the server's origin as {origin}."""
    server.case = _CASES[name]
    page = session._open_page(server.url(), timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
    logged: list[str] = page.evaluate("done", timeout=_TIMEOUT_SECONDS)
    origin = server.url("").rstrip("/")
    return page, [line.replace(origin, "{origin}") for line in logged]


# The cases that a test of their own below runs, with more checks.
_CASES_WITH_A_TEST = {
    "failed_again",
    "fragments",
    "module_document_policy",
    "module_takes_resources",
    "modulepreload_lines",
}


@pytest.mark.parametrize("name", sorted(_CHROME))
def test_module_scripts_run_as_chrome_runs_them(session: mitto.Session, server: ScriptServer, name: str) -> None:
    page, logged = _run(session, server, name)
    with page:
        assert logged == _CHROME[name]


# The Referer that Chrome 157 sent for each request of the referrers case, with the server's origins written short.
_CHROME_REFERERS = {
    "/remote/root.js": "{origin}/",
    "/remote/classic.js": "{origin}/",
    "/remote/static.js": "{other}/remote/root.js",
    "/remote/dynamic.js": "{other}/remote/root.js",
    "/remote/from-classic.js": "{other}/remote/classic.js",
}


def test_what_a_script_of_another_origin_imports_names_it_as_the_referrer(
    session: mitto.Session, server: ScriptServer
) -> None:
    # The Session takes such a referrer as the final URL of a response that came whole to the document.
    page, logged = _run(session, server, "referrers")
    origin = server.url("").rstrip("/")
    other = origin.replace("127.0.0.1", "localhost")
    with page:
        assert sorted(logged) == ["classic", "module"]
        assert {
            path: (referer or "").replace(origin, "{origin}").replace(other, "{other}")
            for path, referer in server.referers.items()
            if path.startswith("/remote/")
        } == _CHROME_REFERERS


def test_a_json_module_sends_the_accept_and_sec_fetch_dest_of_its_destination(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, logged = _run(session, server, "module_lines")
    with page:
        assert logged == ["imported"]
        lines = {path: (h.get("accept"), h.get("sec-fetch-dest")) for path, h in server.request_headers.items()}
        # As Windows Chrome's Baselines have module_json.
        assert lines["/m.json"] == ("application/json,*/*;q=0.5", "json")
        # Chrome sends text/plain,*/*;q=0.5 and text, which a text module gets once Chrome 155, which has no text
        # modules, leaves the Supported Window: until then it goes as a module, a Known Gap.
        assert lines["/t.txt"] == ("*/*", "script")


# The console messages that Chrome 157 gave for the css_modules case, with its page's address left out.
_CHROME_CSS_MODULES_CONSOLE = [
    "@import rules are not allowed here. See "
    "https://github.com/WICG/construct-stylesheets/issues/119#issuecomment-588352418.",
    'Failed to load module script: Expected a CSS module script but the server responded with a MIME type of "text/plain'
    '". Strict MIME type checking is enforced for module scripts per HTML spec.',
    "Failed to load module script: Expected a JavaScript-or-Wasm module script but the server responded with a MIME "
    'type of "text/css". Strict MIME type checking is enforced for module scripts per HTML spec.',
    'Failed to load module script: Expected a CSS module script but the server responded with a MIME type of "text/java'
    'script". Strict MIME type checking is enforced for module scripts per HTML spec.',
]


def test_a_css_module_sends_the_accept_and_sec_fetch_dest_of_its_destination(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, _ = _run(session, server, "css_modules")
    with page:
        lines = {path: (h.get("accept"), h.get("sec-fetch-dest")) for path, h in server.request_headers.items()}
        # As Windows Chrome's Baselines have css_module.
        asked = {"/malformed.css", "/redirect.css", "/sub/b.css", "/plain.txt", "/missing.css", "/script.js"}
        assert {lines[path] for path in asked} == {("text/css,*/*;q=0.1", "style")}
        # An import that names no type goes as a JavaScript module, though the URL has been a CSS module's.
        assert lines["/sub/a.css"] == ("*/*", "script")
        assert "/imported.css" not in lines
        assert "/sub/worker.css" not in lines
        assert [message.text for message in page.console_messages] == _CHROME_CSS_MODULES_CONSOLE


def test_a_module_preload_sends_the_lines_of_its_module_type_and_runs_nothing(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, logged = _run(session, server, "modulepreload_lines")
    with page:
        assert logged == _CHROME["modulepreload_lines"]
        lines = {
            path: (h.get("accept"), h.get("sec-fetch-dest"), h.get("sec-fetch-mode"), h.get("referer"))
            for path, h in server.request_headers.items()
        }
        # What Chrome 157 sent for links that a script inserted, with the document as the referrer.
        page_url = server.url()
        assert lines["/inserted.js"] == ("*/*", "script", "cors", page_url)
        assert lines["/inserted.json"] == ("application/json,*/*;q=0.5", "json", "cors", page_url)
        assert lines["/inserted.css"] == ("text/css,*/*;q=0.1", "style", "cors", page_url)


def test_a_module_preload_fetches_each_module_once_for_what_imports_it_later(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, _ = _run(session, server, "modulepreload")
    with page:
        requested = [path for path in server.requests if not path.startswith(("/mark/", "/result"))]
        assert requested.count("/preloaded.js") == 1
        assert requested.count("/preloaded.json") == 1
        # As Chrome's preload scanner fetches a link in the markup: as a JavaScript module whatever its as, so a link
        # whose as names no module type is fetched though it fires error, and without the import map's integrity, so
        # the link fetches its module again with that integrity. A media that does not match fetches nothing.
        assert requested.count("/invalid-as.js") == 1
        assert requested.count("/map-integrity.js") == 2
        assert "/media.js" not in requested


def test_the_preload_scanner_classifies_module_scripts_and_links_as_chrome_s_does(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, _ = _run(session, server, "preload_classification")
    with page:
        lines = sorted(
            (path, h.get("sec-fetch-dest"), h.get("sec-fetch-mode"))
            for path, h in server.request_log
            if path.startswith("/classified/")
        )
        # As Chrome 157 sent them: upper.js twice, the scanner's classic script of mode no-cors and the module's request
        # of mode cors, space.js never, and the link's image once, in mode cors.
        assert lines == [
            ("/classified/both.png", "image", "cors"),
            ("/classified/lower.js", "script", "cors"),
            ("/classified/upper.js", "script", "cors"),
            ("/classified/upper.js", "script", "no-cors"),
        ]


def test_modules_whose_urls_differ_in_fragments_take_one_fetch_while_the_document_loads(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, logged = _run(session, server, "fragments")
    with page:
        assert logged == _CHROME["fragments"]
        # As Chrome 157 sent them: root.js once for its three imports, and late.js twice, once before the load event
        # and once after it.
        requested = [path for path in server.requests if path.startswith("/fragments/")]
        assert requested.count("/fragments/root.js") == 1
        assert requested.count("/fragments/late.js") == 2


def test_a_module_whose_fetch_failed_is_fetched_again_while_the_document_loads(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, logged = _run(session, server, "failed_again")
    with page:
        assert logged == _CHROME["failed_again"]
        # As Chrome 157 sent it: once for each import, though the document still loads.
        assert server.requests.count("/failed/missing.js") == 2


def test_a_module_takes_a_preload_and_a_classic_script_of_its_modes_while_the_document_loads(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, logged = _run(session, server, "module_takes_resources")
    with page:
        assert logged == _CHROME["module_takes_resources"]
        # As Chrome 157 sent them: the preload and the classic script of mode cors once, and the classic script of mode
        # no-cors once for itself and once for the module.
        requested = [path for path in server.requests if path.startswith("/taken/")]
        assert requested.count("/taken/preloaded.js") == 1
        assert requested.count("/taken/classic.js") == 1
        assert requested.count("/taken/no-cors.js") == 2


def test_a_module_script_its_imports_and_a_module_preload_go_with_the_documents_referrer_policy(
    session: mitto.Session, server: ScriptServer
) -> None:
    page, logged = _run(session, server, "module_document_policy")
    with page:
        assert logged == _CHROME["module_document_policy"]
        # As Chrome 157 sent them, by the meta element's origin policy: what root.js imports names the origin, where
        # the default policy names root.js.
        assert {
            path: referer for path, referer in server.referers.items() if path.startswith("/policy/")
        } == dict.fromkeys(("/policy/preloaded.js", "/policy/root.js", "/policy/imported.js"), server.url())


def test_a_blob_modules_import_meta_url_keeps_its_fragment(session: mitto.Session, server: ScriptServer) -> None:
    # As in Chrome 157: the response of a blob: URL keeps the fragment that Response's url getter leaves out.
    server.case = Case({"/": _page("<p>blob</p>")})
    page = session._open_page(server.url(), timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
    with page:
        meta = page.evaluate(
            """(async () => {
              const url = URL.createObjectURL(new Blob(['export const u = import.meta.url;'], {type: 'text/javascript'}));
              const fetched = await fetch(url + '#variant');
              return [(await import(url + '#variant')).u === url + '#variant', fetched.url === url];
            })()""",
            timeout=_TIMEOUT_SECONDS,
        )

    assert meta == [True, True]
