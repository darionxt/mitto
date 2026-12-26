"""Tests of CSS.paintWorklet and its addModule(), through Session._open_page(), which stays private until M10: what each
module's request looks like, what comes of the promise, and what the console says, as docs/runtime.md, "Paint worklets",
says.

Each case is a page, the modules it adds and a script whose value the case keeps. tests/data/paint_worklet_modules_cases.json
keeps what headless Chrome for Testing 157.0.8103.79 gave for each case, each in a profile of its own, through the same
server and scripts. {A} is the page's origin and {B} another. Chrome's main thread runs each module in two global scopes,
so the console says twice what a module says, and the record leaves out what the two of its compositor's thread say again.
tests/test_page_paint_worklet.py tests what a scope has in it.
"""

import json
import re
import threading
import time
from collections.abc import Callable, Iterator, Mapping
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route, png

_RECORDED = Path(__file__).parent / "data" / "paint_worklet_modules_cases.json"
# How long the console is given to say what the record has.
_SETTLE_SECONDS = 3.0
_PAGE_PATH = "/page.html?q=1"
_LINES = ("Accept", "Cookie", "Origin", "Referer", "Sec-Fetch-Dest", "Sec-Fetch-Mode", "Sec-Fetch-Site")
_JS = "text/javascript"
_CORS = ("Access-Control-Allow-Origin", "*")

_HELPERS = """
window.log = [];
window.told = (e) => e instanceof DOMException
  ? ['DOMException', e.name, e.message, e.code]
  : e instanceof Error ? [e.constructor === window[e.name] ? 'own ' + e.name : 'other ' + e.name, e.message] : ['value', String(e)];
window.add = (...args) => {
  let promise;
  try { promise = CSS.paintWorklet.addModule(...args); } catch (e) { return Promise.resolve(['threw', ...told(e)]); }
  return Promise.race([promise.then((value) => ['resolved', String(value)], (e) => ['rejected', ...told(e)]),
    new Promise((resolve) => setTimeout(resolve, 4000, ['pending']))]);
};
window.addAs = (name, ...args) => add(...args).then((result) => { log.push([name, ...result]); });
addEventListener('securitypolicyviolation', (e) => log.push(['violation', e.blockedURI, e.effectiveDirective,
  e.violatedDirective, e.disposition, e.sourceFile, e.lineNumber > 0, e.sample, e.statusCode, e.target.nodeName]));
addEventListener('error', (e) => log.push(['error', e.message]));
addEventListener('unhandledrejection', (e) => log.push(['unhandledrejection', String(e.reason)]));
"""

# Those of a frame that the page may not read are left out.
_ENTRIES = """[window, ...Array.from(window)].flatMap((w) => {
    try { return w.performance.getEntriesByType('resource'); } catch { return []; } })
  .filter((e) => e.name.startsWith('http')).map((e) => [e.name, e.initiatorType])"""


@dataclass(frozen=True)
class Module:
    body: str = ""
    type: str | None = _JS
    status: int = 200
    headers: tuple[tuple[str, str], ...] = ()
    # The path whose request lets the server answer this one.
    released_by: str | None = None


@dataclass(frozen=True)
class Case:
    id: str
    script: str
    modules: Mapping[str, Module | str] = field(default_factory=dict[str, "Module | str"])
    headers: tuple[tuple[str, str], ...] = ()
    markup: str = ""
    # How many entries at the end of the value come of modules that the server lets go at once, so that the network alone
    # says which comes first.
    racing: int = 0


def _module(module: Module | str) -> Module:
    return module if isinstance(module, Module) else Module(module)


# Inside a worklet: say(name, value) writes one line of JSON to the console.
_SAY = "const say = (...what) => console.log(JSON.stringify(what));\n"
_TRY = (
    _SAY + "const attempt = (name, run) => { try { say(name, 'fine', String(run())); }"
    " catch (e) { say(name, e.name, e.message, e instanceof Error, e.constructor.name); } };\n"
)


def _interface_cases() -> Iterator[Case]:
    yield Case(
        "interface",
        """
        const describe = (o, name) => { const d = Object.getOwnPropertyDescriptor(o, name);
          return d && [Object.keys(d).sort().join(), d.enumerable, d.configurable, d.writable ?? null,
            typeof d.get, typeof d.set, d.get?.name ?? null]; };
        const worklet = CSS.paintWorklet;
        const attempt = (run) => { try { return ['fine', String(run())]; } catch (e) { return told(e); } };
        return {
          css: Object.getOwnPropertyNames(CSS).includes('paintWorklet'), descriptor: describe(CSS, 'paintWorklet'),
          text: String(worklet), same: CSS.paintWorklet === worklet, type: typeof worklet,
          prototype: Object.getOwnPropertyNames(Worklet.prototype),
          addModule: describe(Worklet.prototype, 'addModule'), length: Worklet.prototype.addModule.length,
          worklet: [Worklet.length, Worklet.name, describe(window, 'Worklet')],
          own: Object.getOwnPropertyNames(worklet), parent: Object.getPrototypeOf(Worklet) === Function.prototype,
          construct: attempt(() => new Worklet()), call: attempt(() => Worklet()),
          assign: attempt(() => { CSS.paintWorklet = 1; return CSS.paintWorklet; }),
          strict: attempt(() => { 'use strict'; CSS.paintWorklet = 1; return CSS.paintWorklet; }),
          get: attempt(() => Object.getOwnPropertyDescriptor(CSS, 'paintWorklet').get.call({})),
          promise: worklet.addModule('empty.js') instanceof Promise,
          wrongThis: await Worklet.prototype.addModule.call({}, 'empty.js').then(String, told),
          names: ['PaintWorkletGlobalScope', 'WorkletGlobalScope', 'registerPaint', 'AudioWorklet', 'AnimationWorklet',
            'CSSPaintValue', 'PaintSize', 'PaintRenderingContext2D', 'LayoutWorklet'].map((n) => [n, typeof window[n]]),
          supports: ['paint(x)', 'paint(x, 1px)', 'paint()', 'paint("x")'].map((v) => CSS.supports('background-image', v)),
          others: ['layoutWorklet', 'animationWorklet'].map((n) => n in CSS),
        };""",
        {"/empty.js": ""},
    )
    yield Case(
        "arguments",
        """
        const results = {};
        for (const [name, args] of Object.entries({
          none: [], number: [1], null: [null], undefined: [undefined], empty: [''], bad: ['http://'],
          badPort: ['http://a:99999/'], space: [' /empty.js '], object: [{toString() { return 'empty.js'; }}],
          throwing: [{toString() { throw new RangeError('mine'); }}], symbol: [Symbol('s')], surrogate: ['\\ud800.js'],
          optionsNull: ['empty.js', null], optionsUndefined: ['empty.js', undefined], optionsNumber: ['empty.js', 1],
          optionsEmpty: ['empty.js', {}], badCredentials: ['empty.js', {credentials: 'x'}],
          undefinedCredentials: ['empty.js', {credentials: undefined}],
          nullCredentials: ['empty.js', {credentials: null}],
          throwingCredentials: ['empty.js', {get credentials() { throw new RangeError('mine'); }}],
          extra: ['empty.js', {}, 1],
        })) results[name] = await add(...args);
        return results;""",
        {"/empty.js": ""},
    )
    yield Case(
        "scope",
        "return await add('scope.js');",
        {
            "/scope.js": _SAY
            + """
const builtins = new Set(['Object','Function','Array','Number','parseFloat','parseInt','Infinity','NaN','undefined',
  'Boolean','String','Symbol','Date','Promise','RegExp','Error','AggregateError','EvalError','RangeError','ReferenceError',
  'SyntaxError','TypeError','URIError','globalThis','JSON','Math','Intl','ArrayBuffer','Atomics','Uint8Array','Int8Array',
  'Uint16Array','Int16Array','Uint32Array','Int32Array','Float32Array','Float64Array','Uint8ClampedArray','BigUint64Array',
  'BigInt64Array','DataView','Map','BigInt','Set','WeakMap','WeakSet','WeakRef','Proxy','Reflect','FinalizationRegistry',
  'decodeURI','decodeURIComponent','encodeURI','encodeURIComponent','escape','unescape','eval','isFinite','isNaN']);
const names = Object.getOwnPropertyNames(globalThis);
say('names', names.filter((n) => !builtins.has(n)));
say('missing', [...builtins].filter((n) => !names.includes(n)));
say('chain', (() => { const chain = []; for (let o = globalThis; o; o = Object.getPrototypeOf(o))
  chain.push([Object.prototype.toString.call(o), o.constructor?.name, Object.getOwnPropertyNames(o).slice(0, 5)]); return chain; })());
say('string', String(globalThis), typeof self, typeof window, typeof globalThis.registerPaint, registerPaint.length, registerPaint.name);
say('ratio', devicePixelRatio, typeof Object.getOwnPropertyDescriptor(globalThis, 'devicePixelRatio')?.set);
say('own', ['registerPaint', 'devicePixelRatio'].map((n) => [n, Object.hasOwn(globalThis, n),
  Object.hasOwn(PaintWorkletGlobalScope.prototype, n)]));
say('meta', import.meta.url, Object.keys(import.meta), typeof import.meta.resolve);
say('this', typeof this);
"""
        },
    )
    yield Case(
        "scope-calls",
        "return await add('calls.js');",
        {
            "/calls.js": _TRY
            + """
attempt('constructor', () => new PaintWorkletGlobalScope());
attempt('eval', () => eval('1 + 1'));
attempt('Function', () => new Function('return 1')());
attempt('Date', () => typeof Date.now());
attempt('random', () => typeof Math.random());
attempt('ratio', () => { devicePixelRatio = 7; return devicePixelRatio === 7; });
attempt('microtask', () => { Promise.resolve().then(() => say('in a microtask')); return 1; });
attempt('buffer', () => new SharedArrayBuffer(1).byteLength);
import('./other.js').then(() => say('import', 'resolved'), (e) => say('import', e.name, e.message));
""",
            "/other.js": "",
        },
    )
    yield Case(
        "register-paint",
        "return await add('register.js');",
        {
            "/register.js": _TRY
            + """
class Paint { paint() {} }
const having = (statics) => Object.assign(class { paint() {} }, statics);
attempt('none', () => registerPaint());
attempt('one', () => registerPaint('a1'));
attempt('null', () => registerPaint('a2', null));
attempt('object', () => registerPaint('a3', {}));
attempt('empty', () => registerPaint('', Paint));
attempt('empty and no function', () => registerPaint('', 1));
attempt('fine', () => registerPaint('b1', Paint));
attempt('twice', () => registerPaint('b1', Paint));
attempt('same class', () => registerPaint('b2', Paint));
attempt('number', () => registerPaint(1, class { paint() {} }));
attempt('symbol', () => registerPaint(Symbol('s'), Paint));
attempt('arrow', () => registerPaint('c1', () => {}));
attempt('method', () => registerPaint('c2', { m() {} }.m));
attempt('bound', () => registerPaint('c3', Paint.bind(null)));
attempt('function', () => registerPaint('c4', function () {}));
attempt('no paint', () => registerPaint('c5', class {}));
attempt('paint number', () => { class X {} X.prototype.paint = 1; registerPaint('c6', X); });
attempt('paint undefined', () => { class X {} X.prototype.paint = undefined; registerPaint('c7', X); });
attempt('prototype null', () => { function X() {} X.prototype = null; registerPaint('c8', X); });
attempt('prototype number', () => { function X() {} X.prototype = 1; registerPaint('c9', X); });
attempt('prototype function', () => { function X() {} X.prototype = Object.assign(() => {}, {paint() {}}); registerPaint('c10', X); });
attempt('static paint', () => registerPaint('c11', class { static paint() {} }));
for (const [name, value] of Object.entries({
  undefined: undefined, null: null, number: 1, string: 'color', empty: [], names: ['color', '--x', 'colour', 'all'],
  numbers: [1, 2], symbols: [Symbol('s')], object: {}, set: new Set(['color']), dashes: ['--'], aliases: ['-webkit-mask', 'word-wrap'],
  nested: [['color']], nulls: [null],
})) attempt('inputProperties ' + name, () => registerPaint('d-' + name, having({ inputProperties: value })));
for (const [name, value] of Object.entries({
  undefined: undefined, null: null, number: 1, string: '*', empty: [], one: ['<length>'], many: ['*', '<color>#', 'a | b'],
  bad: ['<nothing>'], blank: [''], numbers: [1],
})) attempt('inputArguments ' + name, () => registerPaint('e-' + name, having({ inputArguments: value })));
for (const [name, value] of Object.entries({
  undefined: undefined, null: null, number: 1, string: 'x', empty: {}, opaque: { alpha: false }, truthy: { alpha: 'x' }, array: [],
})) attempt('contextOptions ' + name, () => registerPaint('f-' + name, having({ contextOptions: value })));
const read = [];
const watched = new Proxy(class { paint() {} }, {
  get(target, key) { read.push(String(key)); const value = target[key];
    return key === 'prototype' ? new Proxy(value, { get(t, k) { read.push('prototype.' + String(k)); return t[k]; } }) : value; },
  has(target, key) { read.push('has ' + String(key)); return key in target; },
});
attempt('order', () => { registerPaint('g1', watched); return read; });
for (const key of ['inputProperties', 'inputArguments', 'contextOptions'])
  attempt('throwing ' + key, () => { const X = class { paint() {} };
    Object.defineProperty(X, key, { get() { throw new RangeError('mine ' + key); } }); registerPaint('h-' + key, X); });
attempt('name after error', () => registerPaint('c5', Paint));
attempt('name of a duplicate, no constructor', () => registerPaint('b1', () => {}));
"""
        },
    )
    yield Case(
        "register-paint-differs",
        "return await add('differs.js');",
        {
            "/differs.js": _TRY + "attempt('random', () => { const X = class { paint() {} };"
            " X.inputProperties = ['--' + Math.random()]; registerPaint('x', X); });\n"
        },
    )


def _outcome_cases() -> Iterator[Case]:
    one = "const result = await add('m.js'); return [result, log];"
    fine = "console.log('ran m');"
    for name, module in {
        "empty": "",
        "runs": fine,
        "syntax-error": "\n  let = ;",
        "early-error": "let a; let a;",
        "throws": "console.log('before'); throw new Error('mine');",
        "throws-value": "throw 7;",
        "await": "await null; console.log('after');",
        "await-forever": "await new Promise(() => {}); console.log('after');",
        "await-rejects": "await Promise.reject(new Error('mine'));",
        "missing": Module(fine, status=404),
        "server-error": Module(fine, status=500),
        "no-content": Module("", status=204),
        "html": Module(fine, "text/html"),
        "plain": Module(fine, "text/plain"),
        "json": Module("{}", "application/json"),
        "css": Module("a {}", "text/css"),
        "no-type": Module(fine, None),
        "bad-type": Module(fine, "x"),
        "old-type": Module(fine, "text/jscript"),
        "type-parameters": Module(fine, "Text/JavaScript;charset=x"),
        "wasm": Module("", "application/wasm"),
        "rejection": "Promise.reject(new Error('mine'));",
    }.items():
        yield Case(f"outcome-{name}", one, {"/m.js": module})
    for name, imported in {
        "fine": "console.log('ran n'); export default 1;",
        "missing": Module("", status=404),
        "syntax-error": "\n let = ;",
        "throws": "throw new Error('mine');",
        "html": Module("", "text/html"),
        "no-export": "",
    }.items():
        yield Case(
            f"import-{name}",
            one,
            {"/m.js": "import x from './n.js'; console.log('ran m', x);", "/n.js": imported},
        )
    yield Case("import-bare", one, {"/m.js": "import 'n';"})
    yield Case("import-invalid", one, {"/m.js": "import 'http://';"})
    yield Case(
        "import-map",
        one,
        {"/m.js": "import 'n';", "/n.js": "console.log('ran n');"},
        markup='<script type=importmap>{"imports": {"n": "/n.js"}}</script>',
    )
    yield Case(
        "import-cycle",
        one,
        {"/m.js": "import './n.js'; console.log('m');", "/n.js": "import './m.js'; console.log('n');"},
    )
    yield Case(
        "import-shared",
        one,
        {
            "/m.js": "import './n.js'; import './o.js'; import './n.js'; console.log('m');",
            "/n.js": "import './o.js'; console.log('n');",
            "/o.js": "console.log('o');",
        },
    )
    for kind, body, content_type in (
        ("json", '{"a": 1}', "application/json"),
        ("css", "a { color: red }", "text/css"),
        ("text", "words", "text/plain"),
        ("other", "", _JS),
    ):
        yield Case(
            f"import-with-{kind}",
            one,
            {
                "/m.js": f"import x from './n' with {{ type: '{kind}' }}; console.log(typeof x, String(x));",
                "/n": Module(body, content_type),
            },
        )
    yield Case(
        "urls",
        """
        const blob = URL.createObjectURL(new Blob(["console.log('blob')"], {type: 'text/javascript'}));
        const plain = URL.createObjectURL(new Blob(["console.log('blob')"]));
        const revoked = URL.createObjectURL(new Blob([''], {type: 'text/javascript'})); URL.revokeObjectURL(revoked);
        const revokedAfter = URL.createObjectURL(new Blob([''], {type: 'text/javascript'}));
        const late = add(revokedAfter); URL.revokeObjectURL(revokedAfter);
        return { data: await add("data:text/javascript,console.log('data')"), dataPlain: await add('data:,1'),
          dataImport: await add("data:text/javascript,import '/n.js'"),
          dataImportWhole: await add("data:text/javascript,import '" + new URL('n.js', location) + "'"),
          blob: await add(blob), plain: await add(plain), revoked: await add(revoked), revokedAfter: await late,
          about: await add('about:blank'), script: await add('javascript:1'), file: await add('file:///x.js'),
          unknown: await add('unknown:x'), fragment: await add('n.js#a'), user: await add('http://u:p@' + location.host + '/n.js') };
        """,
        {"/n.js": Module("", headers=(_CORS,))},
    )
    yield Case(
        "origins",
        """
        return { plain: await add('http://{B}/plain.js'), cors: await add('http://{B}/cors.js'),
          status: await add('http://{B}/status.js'), syntax: await add('http://{B}/syntax.js'),
          redirect: await add('redirect.js'), away: await add('away.js'), awayCors: await add('away-cors.js'),
          back: await add('http://{B}/back.js'), importing: await add('importing.js'),
          importingCors: await add('importing-cors.js'), importedHome: await add('http://{B}/home.js') };""",
        {
            "/plain.js": "",
            "/cors.js": Module("", headers=(_CORS,)),
            "/status.js": Module("", status=404, headers=(_CORS,)),
            "/syntax.js": Module("let = ;", headers=(_CORS,)),
            "/redirect.js": Module("", status=302, headers=(("Location", "/empty.js"),)),
            "/away.js": Module("", status=302, headers=(("Location", "http://{B}/plain-2.js"),)),
            "/away-cors.js": Module("", status=302, headers=(("Location", "http://{B}/cors-2.js"),)),
            "/back.js": Module("", status=302, headers=(("Location", "{A}/cors-3.js"), _CORS)),
            "/importing.js": "import 'http://{B}/plain-4.js';",
            "/importing-cors.js": "import 'http://{B}/cors-4.js';",
            "/home.js": Module("import '{A}/plain-5.js';", headers=(_CORS,)),
            "/empty.js": "",
            "/plain-2.js": "",
            "/cors-2.js": Module("", headers=(_CORS,)),
            "/cors-3.js": Module("", headers=(_CORS,)),
            "/plain-4.js": "",
            "/cors-4.js": Module("", headers=(_CORS,)),
            "/plain-5.js": "",
        },
    )


def _request_cases() -> Iterator[Case]:
    yield Case(
        "twice",
        """
        const first = await Promise.all([add('a.js'), add('a.js'), add('a.js?b')]); const again = await add('a.js');
        return [first, again, await add('a.js#c'), await add('a.js', {credentials: 'omit'}), await add('b.js'), await add('c.js')];""",
        {
            "/a.js": "console.log('ran a');",
            "/a.js?b": "console.log('ran a?b');",
            "/b.js": "import './a.js'; console.log('ran b');",
            "/c.js": "import './b.js'; import './a.js#d'; console.log('ran c');",
        },
    )
    yield Case(
        "failed-again",
        "return [await add('a.js'), await add('a.js'), await add('b.js'), await add('c.js'), await add('c.js')];",
        {"/a.js": Module("", status=404), "/b.js": "import './a.js';", "/c.js": "let = ;"},
    )
    yield Case(
        "document-module-apart",
        "return [await add('a.js'), await import('/a.js').then(() => 'imported')];",
        {"/a.js": "console.log(typeof window);"},
        markup="<script type=module src=a.js></script>",
    )
    yield Case(
        "frame-apart",
        """
        const frame = document.body.appendChild(document.createElement('iframe'));
        const of = (promise) => promise.then(String, (e) => [e.name, e.message, e instanceof frame.contentWindow.DOMException]);
        const here = await add('a.js'); const there = frame.contentWindow.CSS.paintWorklet;
        const results = [here, there !== CSS.paintWorklet, await of(there.addModule('a.js')), await of(there.addModule('no.js'))];
        const pending = there.addModule('a.js').then(() => log.push('settled'), () => log.push('failed'));
        const method = there.addModule; frame.remove();
        let after; try { after = await there.addModule('a.js').then(String, (e) => ['rejected', e.name, e.message]); }
        catch (e) { after = ['threw', e.name, e.message]; }
        await new Promise((resolve) => setTimeout(resolve, 300));
        return [...results, after, log, typeof frame.contentWindow];""",
        {"/a.js": ""},
    )
    yield Case(
        "sandboxed-frame",
        """
        const said = new Promise((resolve) => addEventListener('message', (e) => resolve(e.data)));
        const frame = document.createElement('iframe'); frame.sandbox = 'allow-scripts'; frame.src = 'frame.html';
        document.body.append(frame); return await said;""",
        {
            "/frame.html": Module(
                "<script>(async () => { const of = (u) => CSS.paintWorklet ? CSS.paintWorklet.addModule(u).then(String,"
                " (e) => [e.name, e.message]) : 'no worklet'; parent.postMessage([isSecureContext, await of('plain.js'),"
                " await of('cors.js')], '*'); })();</script>",
                "text/html",
            ),
            "/plain.js": "",
            "/cors.js": Module("", headers=(("Access-Control-Allow-Origin", "null"),)),
        },
    )
    yield Case(
        "credentials",
        """
        document.cookie = 'c=1';
        return [await add('default.js'), await add('omit.js', {credentials: 'omit'}),
          await add('same.js', {credentials: 'same-origin'}), await add('include.js', {credentials: 'include'}),
          await add('http://{B}/far.js'), await add('http://{B}/far-include.js', {credentials: 'include'}),
          await add('http://{B}/far-allowed.js', {credentials: 'include'})];""",
        {
            "/default.js": "import './default-2.js';",
            "/default-2.js": "",
            "/omit.js": "import './omit-2.js';",
            "/omit-2.js": "",
            "/same.js": "",
            "/include.js": "import './include-2.js';",
            "/include-2.js": "",
            "/far.js": Module("", headers=(_CORS,)),
            "/far-include.js": Module("", headers=(_CORS,)),
            "/far-allowed.js": Module(
                "", headers=(("Access-Control-Allow-Origin", "{A}"), ("Access-Control-Allow-Credentials", "true"))
            ),
        },
    )
    modules: dict[str, Module | str] = {
        "/a/m.js": "import './n.js'; import 'http://{B}/far.js';",
        "/a/n.js": "import './o.js';",
        "/a/o.js": "",
        "/a/p.js": Module("import './q.js';", headers=(("Referrer-Policy", "no-referrer"),)),
        "/a/q.js": "",
        "/far.js": Module("import './far-2.js';", headers=(_CORS,)),
        "/far-2.js": Module("", headers=(_CORS,)),
    }
    for policy in (None, "no-referrer", "origin", "unsafe-url", "same-origin"):
        yield Case(
            f"referrer-{policy or 'default'}",
            "return [await add('a/m.js'), await add('a/p.js')];",
            modules,
            headers=() if policy is None else (("Referrer-Policy", policy),),
        )
    yield Case(
        "referrer-meta-later",
        """
        const first = add('a/o.js'); const meta = document.createElement('meta'); meta.name = 'referrer';
        meta.content = 'no-referrer'; document.head.append(meta);
        return [await first, await add('a/m.js')];""",
        modules,
    )
    # A graph keeps the policy that it started with, whatever the page has by the time that an import is fetched.
    yield Case(
        "referrer-meta-during",
        """
        const first = add('a/held.js'); await fetch('/asked'); const meta = document.createElement('meta');
        meta.name = 'referrer'; meta.content = 'no-referrer'; document.head.append(meta); await fetch('/release');
        return [await first, await add('a/after.js')];""",
        {
            "/a/held.js": Module("import './held-2.js';", released_by="/release"),
            "/a/held-2.js": "import './held-3.js';",
            "/a/held-3.js": "",
            "/a/after.js": "import './after-2.js';",
            "/a/after-2.js": "",
            "/asked": Module("", "text/plain", released_by="/a/held.js"),
            "/release": Module("", "text/plain"),
        },
    )
    yield Case(
        "base-later",
        """
        const base = document.createElement('base'); base.href = '/a/'; const first = add('o.js');
        document.head.append(base); const second = add('o.js'); base.href = '/b/'; return [await first, await second];""",
        modules,
    )


def _policy_cases() -> Iterator[Case]:
    modules: dict[str, Module | str] = {
        "/m.js": "import './n.js';",
        "/n.js": "",
        "/far.js": Module("", headers=(_CORS,)),
        "/importing.js": "import 'http://{B}/far.js';",
        "/eval.js": _TRY + "attempt('eval', () => eval('1')); attempt('Function', () => Function('return 1')());",
    }
    script = """
        const results = [await add('m.js'), await add('http://{B}/far.js'), await add('importing.js'),
          await add("data:text/javascript,"), await add('eval.js')];
        await new Promise((resolve) => setTimeout(resolve)); return [results, log];"""
    for name, policy in {
        "script-self": "script-src 'self' 'nonce-n'",
        "script-none": "script-src 'nonce-n'",
        "script-elem": "script-src * 'nonce-n'; script-src-elem 'nonce-n'",
        "strict-dynamic": "script-src 'nonce-n' 'strict-dynamic'",
        "worker-none": "worker-src 'none'",
        "worker-self": "script-src 'nonce-n'; worker-src 'self'",
        "default-none": "default-src 'none'; script-src-elem 'nonce-n'; connect-src *",
        "trusted-types": "require-trusted-types-for 'script'",
        "sandbox": "sandbox allow-scripts",
    }.items():
        yield Case(f"csp-{name}", script, modules, headers=(("Content-Security-Policy", policy),))
    yield Case(
        "csp-report-only",
        script,
        modules,
        headers=(("Content-Security-Policy-Report-Only", "script-src 'nonce-n'"),),
    )
    for name, value in (("coep", "require-corp"), ("coep-credentialless", "credentialless")):
        yield Case(f"{name}", script, modules, headers=(("Cross-Origin-Embedder-Policy", value),))


def _order_cases() -> Iterator[Case]:
    yield Case(
        "order-settles",
        """
        const all = [addAs('slow', 'slow.js'), addAs('fast', 'fast.js'), addAs('bad', 'http://'), addAs('none', 'none.js')];
        log.push('called'); Promise.resolve().then(() => log.push('microtask')); setTimeout(() => log.push('timeout'));
        all[1].then(() => fetch('/release')); await Promise.all(all); return log;""",
        {
            "/slow.js": Module("console.log('ran slow');", released_by="/release"),
            "/fast.js": "console.log('ran fast');",
            "/none.js": Module("", status=404, released_by="/release"),
            "/release": Module("", "text/plain"),
        },
        racing=2,
    )
    yield Case(
        "order-cached",
        """
        await add('a.js'); const all = [addAs('a', 'a.js'), addAs('b', 'b.js'), addAs('a again', 'a.js')];
        const channel = new MessageChannel(); channel.port1.onmessage = () => log.push('message'); channel.port2.postMessage(1);
        setTimeout(() => log.push('timeout')); requestAnimationFrame(() => log.push('frame'));
        await Promise.all(all); return log.filter((l) => l !== 'frame');""",
        {"/a.js": "", "/b.js": "import './a.js';"},
    )
    yield Case(
        "order-load-event",
        "return [await window.done, log];",
        {"/a.js": Module("", released_by="/release"), "/release": Module("", "text/plain")},
        markup="""<script>
          window.done = addAs('added', 'a.js');
          addEventListener('load', () => { log.push('load'); fetch('/release'); });
          setTimeout(() => fetch('/release'), 1500);
        </script>""",
    )
    yield Case(
        "keeps-going-after-navigation-of-hash",
        "const all = add('a.js'); location.hash = 'x'; return await all;",
        {"/a.js": ""},
    )
    # window.stop() ends the page's own requests, not those of a worklet's modules.
    yield Case(
        "keeps-going-after-stop",
        """
        const added = add('held.js');
        const fetched = fetch('/held.txt').then((response) => response.status, (e) => [e.name, e.message]);
        await Promise.all([fetch('/asked-module'), fetch('/asked-text')]); window.stop();
        const stopped = await fetched; await fetch('/release'); return [stopped, await added];""",
        {
            "/held.js": Module("import './next.js'; console.log('ran held');", released_by="/release"),
            "/next.js": "console.log('ran next');",
            "/held.txt": Module("", "text/plain", released_by="/release"),
            "/asked-module": Module("", "text/plain", released_by="/held.js"),
            "/asked-text": Module("", "text/plain", released_by="/held.txt"),
            "/release": Module("", "text/plain"),
        },
    )
    yield Case(
        "paint-value",
        """
        const x = document.body.appendChild(document.createElement('div')); x.style.background = 'paint(p)';
        const before = getComputedStyle(x).backgroundImage; await add('p.js');
        await new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)));
        return [before, getComputedStyle(x).backgroundImage, x.style.background];""",
        {
            "/p.js": "registerPaint('p', class { constructor() { console.log('constructed'); }"
            " paint(c, s, p) { console.log('painted', String(c), String(s), String(p)); } });"
        },
    )


CASES = [*_interface_cases(), *_outcome_cases(), *_request_cases(), *_policy_cases(), *_order_cases()]


def _run_case(
    case: Case, server: RecordingServer, evaluate: Callable[[str], Any], open_page: Callable[[str], None]
) -> Any:
    """Run `case` against `server` in a page that `open_page` opens and `evaluate` runs scripts in, and return the value
    of its script."""
    # localhost is another origin than 127.0.0.1, and resolves to it.
    far = server.origin.replace("127.0.0.1", "localhost")

    def fill(text: str) -> str:
        return text.replace("http://{B}", far).replace("{A}", server.origin)

    for path, given in case.modules.items():
        module = _module(given)
        headers = [(name, fill(value)) for name, value in module.headers]
        if module.type is not None:
            headers.insert(0, ("Content-Type", module.type))
        route = Route(fill(module.body).encode(), module.status, headers)
        if module.released_by is not None:
            route.hold = hold = threading.Event()
            threading.Thread(target=_release, args=(server, module.released_by, hold), daemon=True).start()
        server.routes[path] = route
    markup = f"<!doctype html><link rel=icon href='data:,'><body><script nonce=n>{_HELPERS}</script>{fill(case.markup)}"
    open_page(server.page(_PAGE_PATH, markup, list(case.headers)))
    value = evaluate(
        f"Promise.race([(async () => {{ {fill(case.script)} }})(),"
        " new Promise((resolve) => setTimeout(resolve, 12000, 'no answer'))])"
    )
    return _as_recorded(value, server)


def _requests(server: RecordingServer) -> list[Any]:
    """Return the requests that `server` has had but the page's own, sorted, each with those of its lines that say what
    asked for it and how."""
    with server.requested:
        requests = [
            [path, {name: text for name, text in lines if name in _LINES}]
            for path, lines in server.requests
            if path != _PAGE_PATH
        ]
    return sorted(_as_recorded(requests, server), key=json.dumps)


def _sent_by_a_page(request: Any) -> Any:
    """Return a recorded request as a Page sends it: a text module goes as a module, a Known Gap, until Chrome 155, which
    has no text modules, leaves the Supported Window."""
    path, lines = request
    if lines.get("Sec-Fetch-Dest") == "text":
        lines = {**lines, "Accept": "*/*", "Sec-Fetch-Dest": "script"}
    return [path, lines]


def _with_racing_last(value: Any, racing: int) -> Any:
    """Return `value` with its last `racing` entries sorted."""
    return [*value[:-racing], *sorted(value[-racing:], key=json.dumps)] if racing else value


def _as_recorded(value: Any, server: RecordingServer) -> Any:
    """Return `value` with the names of the origins, and of every blob: URL, that the records have."""
    text = json.dumps(value)
    text = text.replace(server.origin.replace("127.0.0.1", "localhost"), "{B}").replace(server.origin, "{A}")
    return json.loads(re.sub(r"(blob:\{A\}/)[0-9a-f-]{36}", r"\1ID", text))


def _release(server: RecordingServer, path: str, release: threading.Event) -> None:
    server.wait_for_path(path)
    release.set()


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        yield page_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session:
        yield session


@pytest.mark.parametrize("case", [pytest.param(case, id=case.id) for case in CASES])
def test_a_worklets_modules_do_as_in_chrome(session: mitto.Session, server: RecordingServer, case: Case) -> None:
    recorded = json.loads(_RECORDED.read_text(encoding="utf-8"))["cases"][case.id]
    pages: list[Any] = []

    def open_page(url: str) -> None:
        pages.append(session._open_page(url, timeout=TIMEOUT_SECONDS))  # pyright: ignore[reportPrivateUsage]

    def evaluate(script: str) -> Any:
        return pages[0].evaluate(script, timeout=TIMEOUT_SECONDS)

    def said() -> tuple[list[list[str]], list[str]]:
        console = [[message.level, message.text] for message in pages[0].console_messages]
        uncaught = [error.split("\n", 1)[0] for error in pages[0].uncaught_errors]
        return sorted(_as_recorded(console, server)), sorted(_as_recorded(uncaught, server))

    def happened() -> tuple[Any, ...]:
        return *said(), _requests(server), {tuple(entry) for entry in _as_recorded(evaluate(_ENTRIES), server)}

    requests = sorted(map(_sent_by_a_page, recorded["requests"]), key=json.dumps)
    # A frame's navigation has no entry in its parent's timeline, a Known Gap.
    recorded_entries = {(url, initiator) for url, initiator in recorded["entries"] if initiator != "iframe"}
    try:
        value = _run_case(case, server, evaluate, open_page)
        # The second scope may still run a module once the promise has settled, and a script may add one and not wait.
        deadline = time.monotonic() + _SETTLE_SECONDS
        while True:
            console, uncaught, asked, entries = happened()
            all_came = (console, uncaught, asked) == (recorded["console"], recorded["uncaught"], requests)
            if (all_came and recorded_entries <= entries) or time.monotonic() >= deadline:
                break
            time.sleep(0.05)
    finally:
        for page in pages:
            page.close()

    assert asked == requests
    assert _with_racing_last(value, case.racing) == _with_racing_last(recorded["value"], case.racing)
    assert (console, uncaught) == (recorded["console"], recorded["uncaught"])
    # Chrome loses the entry of an imported module in some runs, so the record has those that every run had, one of a
    # module that a policy blocked among them.
    assert recorded_entries <= entries
    others = {"/" + url.partition("/")[2].partition("#")[0] for url, _ in entries - recorded_entries}
    assert others <= {path for path, _ in asked}


def test_an_audio_worklet_stays_a_known_gap(session: mitto.Session, server: RecordingServer) -> None:
    with session._open_page(server.page("/", ""), timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        added = page.evaluate(
            "new OfflineAudioContext(1, 1, 8000).audioWorklet.addModule('/m.js').then(String)", timeout=TIMEOUT_SECONDS
        )
        gaps = page.known_gaps

    assert added == "undefined"
    assert "Worklet.prototype.addModule" in gaps
    assert "/m.js" not in server.paths()


def test_a_document_that_a_traversal_loads_adds_a_module(session: mitto.Session, server: RecordingServer) -> None:
    # A traversal's document takes its own subresources from the cache until its load event, a mode that a worklet's
    # module never has. The image holds that event back until the module has come.
    no_store = [("Cache-Control", "no-store")]
    held = threading.Event()

    def release_once_asked(count: int) -> None:
        with server.requested:
            server.requested.wait_for(lambda: len(server.headers_of("/release")) >= count, TIMEOUT_SECONDS)
        held.set()

    server.page(
        "/added",
        "<img src=held.png><script>window.added = CSS.paintWorklet.addModule('m.js').then(String, String);"
        "window.released = added.then(() => fetch('/release'));</script>",
        no_store,
    )
    server.page("/next", "", no_store)
    server.route("/m.js", b"", _JS, [("Cache-Control", "max-age=0")])
    server.route("/release", b"", "text/plain", no_store)
    server.image("/held.png", png(1, 1), headers=no_store)
    server.routes["/held.png"].hold = held
    releasing = threading.Thread(target=release_once_asked, args=(1,), daemon=True)
    releasing.start()
    with session._open_page(server.url("/added"), timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        first = page.evaluate("added", timeout=TIMEOUT_SECONDS)
        releasing.join()
        page.evaluate(
            """(async () => {
              const frame = document.createElement('iframe');
              const loaded = () => new Promise((resolve) => frame.addEventListener('load', resolve, { once: true }));
              window.frame = frame; window.loaded = loaded; frame.src = '/added';
              document.body.append(frame); await loaded(); await frame.contentWindow.released;
              frame.contentWindow.location.href = '/next'; await loaded();
            })()""",
            timeout=TIMEOUT_SECONDS,
        )
        held.clear()
        releasing = threading.Thread(target=release_once_asked, args=(3,), daemon=True)
        releasing.start()
        page.evaluate("(() => { const done = loaded(); history.back(); return done; })()", timeout=TIMEOUT_SECONDS)
        releasing.join()
        again = page.evaluate(
            "frame.contentWindow.added.then((added) => [frame.contentWindow.location.pathname, added])",
            timeout=TIMEOUT_SECONDS,
        )

    assert first == "undefined"
    assert again == ["/added", "undefined"]
