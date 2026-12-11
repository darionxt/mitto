"""Tests of Observable and Subscriber in the Page program: docs/runtime.md, "Observables".

Both have behaviour, Blink's, in native/dom: the constructor, subscribe() with an observer or a function and a signal,
a Subscriber's next(), error(), complete(), addTeardown(), active and signal, errors reported to the window, a
subscription that later subscribe() calls join while it is active, Observable.from() of an Observable, an async
iterable, an iterable and a promise, and the operators takeUntil(), map(), filter(), take(), drop(), flatMap(), switchMap(),
inspect(), catch() and finally(), the promise operators toArray(), forEach(), first(), last(), some(), every(),
find() and reduce(), and EventTarget's when(), whose listener no page path sees. Each expected value is what Chrome for Testing 157.0.8103.79 gave for the same
script. These run where MITTO_PAGE_PROGRAM names the Page program, as
tests/test_page_program.py does, but for those across realms and those that the window reports, which run on a Page
that a Session opens and so need the native library beside the Page program.
"""

import http.server
import os
import subprocess
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60

# What the scripts share: a log, the messages of the errors reported to the window, which reach no console, and a
# task's wait, after which an error reported meanwhile has been heard.
_PRELUDE = """
const log = [];
const reported = [];
addEventListener("error", (event) => { reported.push(event.message); event.preventDefault(); });
const tick = () => new Promise((resolve) => setTimeout(resolve, 0));
"""


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def wrap(script: str) -> str:
    """Return `script` as a page evaluates it: the outcome as a string, or what it threw.

    The recording of the expected values in Chrome evaluates the same expression.
    """
    return f"""(async () => {{
        try {{
            const value = await (async () => {{ {_PRELUDE} {script} }})();
            return "value: " + (typeof value === "object" && value !== null
                ? Object.prototype.toString.call(value) : String(value));
        }} catch (error) {{
            return "threw: " + error;
        }}
    }})()"""


def _evaluate(program: Path, script: str, *flags: str) -> str:
    result = subprocess.run(
        [program, *flags, "-"],
        input=wrap(script),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout.removesuffix("\n")


# What Chrome for Testing 157.0.8103.79 gave for each script.
AS_CHROME = {
    "subscribe() runs the producer with a Subscriber": (
        "let seen; const o = new Observable((s) => { seen = s; log.push('subscribe'); }); log.push('made');"
        " o.subscribe();"
        " return [log, Object.prototype.toString.call(seen), seen instanceof Subscriber, seen.active,"
        " seen.signal instanceof AbortSignal, seen.signal.aborted].join()",
        "value: made,subscribe,[object Subscriber],true,true,true,false",
    ),
    "the constructor takes a function, with new": (
        "const message = (f) => { try { f(); return 'none'; } catch (e) { return e.name + ': ' + e.message; } };"
        " return [message(() => new Observable(5)), message(() => new Observable()),"
        " message(() => Observable(() => {})), message(() => new Subscriber())].join('|')",
        (
            "value: TypeError: Failed to construct 'Observable': parameter 1 is not of type 'Function'.|"
            "TypeError: Failed to construct 'Observable': 1 argument required, but only 0 present.|"
            "TypeError: Failed to construct 'Observable': Please use the 'new' operator, this DOM object constructor cannot be called as a function.|"
            "TypeError: Failed to construct 'Subscriber': Illegal constructor"
        ),
    ),
    "values reach an observer's callbacks in order, and nothing after complete()": (
        "new Observable((s) => { s.next(1); s.next(2); s.complete(); s.next(3); s.error(4); }).subscribe({"
        " next: (v) => log.push('next ' + v), error: (e) => log.push('error ' + e),"
        " complete: () => log.push('complete') });"
        " await tick(); return [log, reported].join('|')",
        "value: next 1,next 2,complete|Uncaught 4",
    ),
    "a function is the next callback, and an error without a callback is reported": (
        "new Observable((s) => { s.next('a'); s.error(new Error('e')); }).subscribe((v) => log.push(v));"
        " await tick(); return [log, reported].join('|')",
        "value: a|Uncaught Error: e",
    ),
    "subscribe() reads an observer's callbacks in the dictionary's order": (
        "new Observable((s) => s.complete()).subscribe({"
        " get next() { log.push('next'); }, get error() { log.push('error'); },"
        " get complete() { log.push('complete'); return () => log.push('called'); } });"
        " return log.join()",
        "value: complete,error,next,called",
    ),
    "subscribe() takes null, and refuses what is neither a function nor a dictionary": (
        "const message = (f) => { try { f(); return 'none'; } catch (e) { return e.name + ': ' + e.message; } };"
        " const o = new Observable(() => log.push('ran'));"
        " return [message(() => o.subscribe(null)), message(() => o.subscribe(5)),"
        " message(() => o.subscribe({next: 5})), message(() => o.subscribe({}, {signal: 5})), log].join('|')",
        (
            "value: none|"
            "TypeError: Failed to execute 'subscribe' on 'Observable': The provided value is not of type '(Observer or ObserverCallback)'.|"
            "TypeError: Failed to execute 'subscribe' on 'Observable': Failed to read the 'next' property from 'Observer': The given value is not a function.|"
            "TypeError: Failed to execute 'subscribe' on 'Observable': Failed to read the 'signal' property from 'SubscribeOptions': Failed to convert value to 'AbortSignal'.|"
            "ran"
        ),
    ),
    "error() closes the subscription before the error callback runs": (
        "let sub; new Observable((s) => { sub = s;"
        " s.signal.addEventListener('abort', () => log.push('abort ' + s.active));"
        " s.addTeardown(() => log.push('teardown')); s.error('bad'); log.push('after ' + s.active); })"
        ".subscribe({ error: (e) => log.push('error ' + e + ' ' + sub.active) });"
        " return [log, sub.signal.reason].join()",
        "value: abort false,teardown,error bad false,after false,bad",
    ),
    "complete() aborts the signal with an AbortError": (
        "let sub; new Observable((s) => { sub = s; s.complete(); }).subscribe(); const r = sub.signal.reason;"
        " return [sub.active, sub.signal.aborted, r instanceof DOMException, r.name, r.message].join()",
        "value: false,true,true,AbortError,signal is aborted without reason",
    ),
    "teardowns run last added first, and at once once the subscription has closed": (
        "let sub; new Observable((s) => { sub = s; s.addTeardown(() => log.push('one'));"
        " s.addTeardown(() => { log.push('two'); s.addTeardown(() => log.push('inner')); }); }).subscribe();"
        " log.push('subscribed'); sub.complete(); sub.addTeardown(() => log.push('late')); return log.join()",
        "value: subscribed,two,inner,one,late",
    ),
    "what the producer throws goes to the error callback, or is reported": (
        "new Observable(() => { throw new Error('thrown'); }).subscribe({ error: (e) => log.push(e.message) });"
        " new Observable(() => { throw new Error('unhandled'); }).subscribe();"
        " new Observable((s) => { s.complete(); throw new Error('after'); })"
        ".subscribe({ error: (e) => log.push('not ' + e.message) });"
        " await tick(); return [log, reported].join('|')",
        "value: thrown|Uncaught Error: unhandled,Uncaught Error: after",
    ),
    "a callback that throws is reported, and the subscription goes on": (
        "new Observable((s) => { s.next(1); log.push('after next'); s.complete(); })"
        ".subscribe({ next: () => { throw new Error('in next'); }, complete: () => log.push('complete') });"
        " await tick(); return [log, reported].join('|')",
        "value: after next,complete|Uncaught Error: in next",
    ),
    "a teardown that throws is reported, and the others run": (
        "new Observable((s) => { s.addTeardown(() => log.push('first'));"
        " s.addTeardown(() => { throw new Error('in teardown'); }); s.complete(); }).subscribe();"
        " await tick(); return [log, reported].join('|')",
        "value: first|Uncaught Error: in teardown",
    ),
    "the signal of subscribe() unsubscribes as it aborts": (
        "const c = new AbortController(); let sub;"
        " new Observable((s) => { sub = s; s.addTeardown(() => log.push('teardown'));"
        " s.signal.addEventListener('abort', () => log.push('abort')); })"
        ".subscribe({ next: (v) => log.push('next ' + v) }, { signal: c.signal });"
        " sub.next(1); c.abort('why'); sub.next(2); return [log, sub.active, sub.signal.reason].join('|')",
        "value: next 1,abort,teardown|false|why",
    ),
    "an aborted signal closes the subscription before the producer runs": (
        "let state; new Observable((s) => { state = [s.active, s.signal.aborted, s.signal.reason]; s.next(1); })"
        ".subscribe({ next: () => log.push('next') }, { signal: AbortSignal.abort('early') });"
        " return [state, log.length].join('|')",
        "value: false,true,early|0",
    ),
    "a later subscribe() joins an active subscription": (
        "let runs = 0; let sub; const o = new Observable((s) => { runs++; sub = s; });"
        " o.subscribe((v) => log.push('a' + v)); o.subscribe((v) => log.push('b' + v));"
        " sub.next(1); sub.complete(); o.subscribe((v) => log.push('c' + v)); sub.next(2);"
        " return [runs, log].join('|')",
        "value: 2|a1,b1,c2",
    ),
    "each observer's signal unsubscribes it alone": (
        "const a = new AbortController(); const b = new AbortController(); let sub;"
        " const o = new Observable((s) => { sub = s; s.addTeardown(() => log.push('teardown')); });"
        " o.subscribe((v) => log.push('a' + v), { signal: a.signal });"
        " o.subscribe((v) => log.push('b' + v), { signal: b.signal });"
        " sub.next(1); a.abort(); sub.next(2); log.push(String(sub.active)); b.abort('last'); sub.next(3);"
        " return [log, sub.active, sub.signal.reason].join('|')",
        "value: a1,b1,b2,true,teardown|false|last",
    ),
    "an observer that another unsubscribes still gets the value being given": (
        "const b = new AbortController(); let sub; const o = new Observable((s) => { sub = s; });"
        " o.subscribe((v) => { log.push('a' + v); b.abort(); });"
        " o.subscribe((v) => log.push('b' + v), { signal: b.signal }); sub.next(1); sub.next(2);"
        " return log.join()",
        "value: a1,b1,a2",
    ),
    "a joining observer with an aborted signal is not added": (
        "let sub; const o = new Observable((s) => { sub = s; }); o.subscribe((v) => log.push('a' + v));"
        " o.subscribe((v) => log.push('b' + v), { signal: AbortSignal.abort() }); sub.next(1);"
        " return [log, sub.active].join('|')",
        "value: a1|true",
    ),
    "the producer's microtasks run once it returns": (
        "new Observable((s) => { Promise.resolve().then(() => log.push('microtask')); log.push('producer'); })"
        ".subscribe(); log.push('subscribed'); return log.join()",
        "value: producer,subscribed",
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(AS_CHROME.values()), ids=list(AS_CHROME))
def test_an_observable_does_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script) == chrome


# Observable.from() as Chrome 157 gave it: an Observable back as it is, an async iterable, an iterable or a promise
# converted on each subscription, with ScriptIterator's errors, and return() when the subscription aborts.
_MESSAGE = "const message = (f) => { try { f(); return 'none'; } catch (e) { return e.name + ': ' + e.message; } };"
FROM = {
    "from() gives an Observable back, and refuses what it cannot convert": (
        _MESSAGE + " const o = new Observable(() => {});"
        " return [Observable.from(o) === o, typeof Observable.from, Observable.from.length,"
        " message(() => Observable.from()), message(() => Observable.from(5)), message(() => Observable.from('abc')),"
        " message(() => Observable.from({})), message(() => Observable.from(null)),"
        " message(() => Observable.from({ [Symbol.iterator]: 5 })),"
        " message(() => Observable.from({ [Symbol.asyncIterator]: 5 })),"
        " message(() => Observable.from({ [Symbol.asyncIterator]: null, [Symbol.iterator]: 'x' }))].join('|')",
        (
            "value: true|function|1|TypeError: Failed to execute 'from' on 'Observable': 1 argument required"
            ", but only 0 present.|TypeError: Failed to execute 'from' on 'Observable': Cannot convert value"
            " to an Observable. Input value must be an Observable, async iterable, iterable, or Promise.|Typ"
            "eError: Failed to execute 'from' on 'Observable': Cannot convert value to an Observable. Input "
            "value must be an Observable, async iterable, iterable, or Promise.|TypeError: Failed to execute"
            " 'from' on 'Observable': Cannot convert value to an Observable. Input value must be an Observab"
            "le, async iterable, iterable, or Promise.|TypeError: Failed to execute 'from' on 'Observable': "
            "Cannot convert value to an Observable. Input value must be an Observable, async iterable, itera"
            "ble, or Promise.|TypeError: Failed to execute 'from' on 'Observable': @@iterator must be a call"
            "able.|TypeError: Failed to execute 'from' on 'Observable': @@asyncIterator must be a callable.|"
            "TypeError: Failed to execute 'from' on 'Observable': @@iterator must be a callable."
        ),
    ),
    "from() reads @@asyncIterator, then @@iterator, and rethrows what a getter throws": (
        _MESSAGE + " log.push(message(() => Observable.from({"
        " get [Symbol.asyncIterator]() { log.push('async'); return undefined; },"
        " get [Symbol.iterator]() { log.push('sync'); return null; } })));"
        " log.push(message(() => Observable.from({ get [Symbol.asyncIterator]() { throw new Error('getter'); } })));"
        " const p = Promise.resolve(1); p[Symbol.iterator] = null; log.push(Observable.from(p) instanceof Observable);"
        " return log.join('|')",
        (
            "value: async|sync|TypeError: Failed to execute 'from' on 'Observable': Cannot convert value to "
            "an Observable. Input value must be an Observable, async iterable, iterable, or Promise.|Error: "
            "getter|true"
        ),
    ),
    "an array's values come within subscribe(), then complete()": (
        "Observable.from([1, 2, 3]).subscribe({ next: (v) => log.push(v), complete: () => log.push('complete') });"
        " log.push('after'); return log.join()",
        "value: 1,2,3,complete,after",
    ),
    "each subscription reads @@iterator again and gets a new iterator": (
        "let gets = 0; const iterable = { get [Symbol.iterator]() { gets++; log.push('get');"
        " return function* () { log.push('iterate'); yield gets; }; } };"
        " const o = Observable.from(iterable); log.push('made');"
        " o.subscribe((v) => log.push('a' + v)); o.subscribe((v) => log.push('b' + v)); return log.join()",
        "value: get,made,get,iterate,a2,get,iterate,b3",
    ),
    "an iterator's value is read before done, and a bad iterator errors the subscription": (
        "const order = []; const errors = [];"
        " Observable.from({ [Symbol.iterator]() { let i = 0; return { next() { i++; return {"
        " get value() { order.push('value' + i); return i; }, get done() { order.push('done' + i); return i > 2; } };"
        " } }; } }).subscribe((v) => order.push('next' + v));"
        " const sub = (iterable) => Observable.from(iterable).subscribe({"
        " error: (e) => errors.push(e.name + ': ' + e.message) });"
        " sub({ [Symbol.iterator]() { return 5; } }); sub({ [Symbol.iterator]() { return { next: 5 }; } });"
        " sub({ [Symbol.iterator]() { return { next() { return 5; } }; } });"
        " sub({ [Symbol.iterator]() { return { next() { throw new Error('next'); } }; } });"
        " return [order.join(), errors.join(';')].join('|')",
        (
            "value: value1,done1,next1,value2,done2,next2,value3,done3|TypeError: Failed to execute 'subscri"
            "be' on 'Observable': Iterator object must be an object.;TypeError: Failed to execute 'subscribe"
            "' on 'Observable': Expected next() function on iterator.;TypeError: Failed to execute 'subscrib"
            "e' on 'Observable': Expected iterator.next() to return an Object.;Error: next"
        ),
    ),
    "an @@iterator that changes after from() errors the subscription": (
        "const iterable = { [Symbol.iterator]: function* () { yield 1; } }; const o = Observable.from(iterable);"
        " const error = (e) => log.push(e.name + ': ' + e.message);"
        " iterable[Symbol.iterator] = 5; o.subscribe({ error });"
        " iterable[Symbol.iterator] = null; o.subscribe({ error });"
        " iterable[Symbol.iterator] = () => { throw new Error('thrown'); }; o.subscribe({ error });"
        " return log.join('|')",
        (
            "value: TypeError: Failed to execute 'subscribe' on 'Observable': @@iterator must be a callable."
            "|TypeError: Failed to execute 'subscribe' on 'Observable': @@iterator must not be undefined or "
            "null|Error: thrown"
        ),
    ),
    "aborting an iterable's subscription calls return() with the reason, and stops": (
        "const c = new AbortController();"
        " const iterable = { [Symbol.iterator]() { let i = 0; return { next() { i++; return { value: i, done: i > 5 }; },"
        " return(reason) { log.push('return ' + reason + ' ' + arguments.length); return {}; } }; } };"
        " Observable.from(iterable).subscribe({ next: (v) => { log.push(v); if (v === 2) c.abort('why'); },"
        " complete: () => log.push('complete') }, { signal: c.signal });"
        " c.abort(); return log.join()",
        "value: 1,2,return why 1",
    ),
    "what an iterable's return() throws comes out of abort()": (
        "const run = (ret) => { const c = new AbortController(); let thrown = 'none';"
        " Observable.from({ [Symbol.iterator]() { return { next() { return { value: 1, done: false }; }, return: ret }; } })"
        ".subscribe(() => { try { c.abort(); } catch (e) { thrown = e.name + ': ' + e.message; } }, { signal: c.signal });"
        " return thrown; };"
        " return [run(() => { throw new Error('return'); }), run(() => 5), run(5), run(undefined)].join('|')",
        (
            "value: Error: return|TypeError: Failed to execute 'abort' on 'AbortController': Expected return"
            "() to return an Object.|TypeError: Failed to execute 'abort' on 'AbortController': return() fun"
            "ction must be callable.|none"
        ),
    ),
    "a generator's finally block runs when the subscription aborts or completes": (
        "const c = new AbortController(); function* gen() { try { yield 1; yield 2; } finally { log.push('finally'); } }"
        " Observable.from(gen()).subscribe((v) => { log.push(v); if (v === 1) c.abort(); }, { signal: c.signal });"
        " Observable.from(gen()).subscribe({ next: (v) => log.push(v), complete: () => log.push('complete') });"
        " return log.join()",
        "value: 1,finally,1,2,finally,complete",
    ),
    "an abort after complete() calls no return(), and an aborted signal iterates nothing": (
        "const c = new AbortController();"
        " const iterable = { [Symbol.iterator]() { let i = 0; log.push('iterator');"
        " return { next() { return { value: i, done: i++ > 1 }; }, return() { log.push('return'); return {}; } }; } };"
        " Observable.from(iterable).subscribe({ next: (v) => log.push(v), complete: () => log.push('complete') },"
        " { signal: c.signal }); c.abort();"
        " Observable.from(iterable).subscribe((v) => log.push(v), { signal: AbortSignal.abort() });"
        " const d = new AbortController();"
        " Observable.from({ [Symbol.iterator]() { d.abort(); log.push('aborted');"
        " return { next() { log.push('next'); return { done: true }; }, return() { log.push('return'); return {}; } }; } })"
        ".subscribe({ complete: () => log.push('complete') }, { signal: d.signal });"
        " return log.join()",
        "value: iterator,0,1,complete,aborted",
    ),
    "a promise's value comes in a microtask, then complete()": (
        "Observable.from(Promise.resolve('v')).subscribe({ next: (v) => log.push(v), complete: () => log.push('complete') });"
        " log.push('sync'); await Promise.resolve(); log.push('one'); return log.join()",
        "value: sync,v,complete,one",
    ),
    "a promise with an @@iterator converts as an iterable, and one whose @@iterator is null as a promise": (
        "const p = Promise.resolve('promise'); p[Symbol.iterator] = function* () { yield 'iterable'; };"
        " Observable.from(p).subscribe((v) => log.push(v));"
        " const q = Promise.resolve('promise'); q[Symbol.iterator] = null;"
        " Observable.from(q).subscribe((v) => log.push(v)); await tick(); return log.join()",
        "value: iterable,promise",
    ),
    "an async generator's values come as its promises settle": (
        "async function* gen() { log.push('start'); yield 1; yield 2; }"
        " Observable.from(gen()).subscribe({ next: (v) => log.push(v), complete: () => log.push('complete') });"
        " log.push('sync'); await tick(); return log.join()",
        "value: start,sync,1,2,complete",
    ),
    "an async iterator's results come in the microtasks that Chrome takes": (
        "const iterable = { [Symbol.asyncIterator]() { let i = 0; return { next() { i++;"
        " return i === 1 ? Promise.resolve({ value: i, done: false }) : i === 2 ? { value: i, done: false }"
        " : i === 3 ? { value: Promise.resolve(i), done: false } : { done: true }; } }; } };"
        " Observable.from(iterable).subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " for (let i = 1; i <= 8; i++) { await null; log.push('m' + i); } return log.join()",
        "value: next 1,m1,next 2,m2,next [object Promise],m3,complete,m4,m5,m6,m7,m8",
    ),
    "an async iterator's bad results error the subscription": (
        "const errors = []; const sub = (iterator) => Observable.from({ [Symbol.asyncIterator]() { return iterator; } })"
        ".subscribe({ error: (e) => errors.push(e.name + ': ' + e.message) });"
        " sub({ next() { return 5; } }); sub({ next() { return Promise.resolve(5); } });"
        " sub({ next() { throw new Error('thrown'); } }); sub({ get next() { throw new Error('getter'); } });"
        " sub({ next: 5 }); sub({ next() { return { get done() { throw new Error('done'); } }; } });"
        " sub({ next() { return Promise.reject(new Error('rejected')); } });"
        " sub({ next() { return { done: false, get value() { throw new Error('value'); } }; } });"
        " sub(5); Observable.from({ [Symbol.asyncIterator]() { return null; } }).subscribe({"
        " error: (e) => errors.push(e.name + ': ' + e.message) });"
        " log.push(errors.length); await tick(); return [log, errors.join(';')].join('|')",
        (
            "value: 3|Error: getter;TypeError: Failed to execute 'subscribe' on 'Observable': Iterator objec"
            "t must be an object.;TypeError: Failed to execute 'subscribe' on 'Observable': Iterator object "
            "must be an object.;TypeError: Failed to execute 'from' on 'Observable': Failed to execute 'subs"
            "cribe' on 'Observable': Expected iterator.next() to return an Object.;TypeError: Expected next("
            ") Promise to resolve to an Object;Error: Failed to execute 'from' on 'Observable': thrown;TypeE"
            "rror: Failed to execute 'from' on 'Observable': Failed to execute 'subscribe' on 'Observable': "
            "Expected next() function on iterator.;Error: done;Error: rejected;Error: value"
        ),
    ),
    "an async iterable whose @@asyncIterator goes falls back to @@iterator, whose values are awaited": (
        "const iterable = { [Symbol.asyncIterator]() {} }; const o = Observable.from(iterable);"
        " delete iterable[Symbol.asyncIterator];"
        " iterable[Symbol.iterator] = function* () { yield Promise.resolve('a'); yield 'b'; };"
        " o.subscribe({ next: (v) => log.push(v), complete: () => log.push('complete') });"
        " delete iterable[Symbol.iterator];"
        " o.subscribe({ error: (e) => log.push(e.name + ': ' + e.message) });"
        " await tick(); return log.join()",
        "value: a,b,complete",
    ),
    "a sync iterator driven asynchronously is closed when a value rejects": (
        "const iterable = { [Symbol.asyncIterator]() {} }; const o = Observable.from(iterable);"
        " delete iterable[Symbol.asyncIterator];"
        " iterable[Symbol.iterator] = () => ({ next() { return { value: Promise.reject(new Error('value')), done: false }; },"
        " return() { log.push('return ' + arguments.length); return {}; } });"
        " o.subscribe({ error: (e) => log.push('error ' + e.message) }); await tick(); return log.join()",
        "value: return 0,error value",
    ),
    "aborting an async iterable's subscription calls return() with the reason": (
        "const c = new AbortController();"
        " const iterable = { [Symbol.asyncIterator]() { let i = 0; return {"
        " next() { i++; log.push('next ' + i); return Promise.resolve({ value: i, done: false }); },"
        " return(reason) { log.push('return ' + reason); return Promise.resolve({}); } }; } };"
        " Observable.from(iterable).subscribe((v) => { log.push(v); if (v === 2) { c.abort('why'); log.push('aborted'); } },"
        " { signal: c.signal }); await tick(); c.abort(); return log.join()",
        "value: next 1,1,next 2,2,return why,aborted",
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(FROM.values()), ids=list(FROM))
def test_observable_from_does_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script) == chrome


# The operators that give an Observable and need no inner subscription: takeUntil(), map(), filter(), take(), drop(),
# inspect() and finally(). Each subscribes to its source on each subscription, unsubscribed by the new subscriber's
# signal, and gives on what the source gives, as it changes it.
OPERATORS = {
    "the operators are the prototype's, and take what Blink's bindings take": (
        _MESSAGE + " const o = new Observable(() => {});"
        " const names = ['takeUntil', 'map', 'filter', 'take', 'drop', 'inspect', 'finally'];"
        " log.push(names.map((n) => typeof o[n] + o[n].length).join());"
        " log.push([o.map((x) => x), o.filter(() => true), o.take(1), o.drop(1), o.inspect(), o.inspect(null),"
        " o.finally(() => {}), o.takeUntil(o)].every((r) => r instanceof Observable && r !== o));"
        " log.push(message(() => o.map()), message(() => o.map(5)), message(() => o.filter({})),"
        " message(() => o.finally('x')), message(() => o.takeUntil(5)), message(() => o.takeUntil({})),"
        " message(() => o.take()), message(() => o.drop()), message(() => o.inspect(5)), message(() => o.inspect('x')),"
        " message(() => o.inspect({ next: 5 })));"
        " return log.join('|')",
        (
            "value: function1,function1,function1,function1,function1,function0,function1|true|TypeError: Fai"
            "led to execute 'map' on 'Observable': 1 argument required, but only 0 present.|TypeError: Failed"
            " to execute 'map' on 'Observable': parameter 1 is not of type 'Function'.|TypeError: Failed to e"
            "xecute 'filter' on 'Observable': parameter 1 is not of type 'Function'.|TypeError: Failed to exe"
            "cute 'finally' on 'Observable': parameter 1 is not of type 'Function'.|TypeError: Failed to exec"
            "ute 'takeUntil' on 'Observable': parameter 1 is not of type 'Observable'.|TypeError: Failed to e"
            "xecute 'takeUntil' on 'Observable': parameter 1 is not of type 'Observable'.|TypeError: Failed t"
            "o execute 'take' on 'Observable': 1 argument required, but only 0 present.|TypeError: Failed to "
            "execute 'drop' on 'Observable': 1 argument required, but only 0 present.|TypeError: Failed to ex"
            "ecute 'inspect' on 'Observable': The provided value is not of type '(ObservableInspector or Obse"
            "rverCallback)'.|TypeError: Failed to execute 'inspect' on 'Observable': The provided value is no"
            "t of type '(ObservableInspector or ObserverCallback)'.|TypeError: Failed to execute 'inspect' on"
            " 'Observable': Failed to read the 'next' property from 'ObservableInspector': The given value is"
            " not a function."
        ),
    ),
    "take() and drop() convert their counts as unsigned long longs": (
        "const counts = [0, 1, 1.9, -1, NaN, '2', true, 2 ** 64, 2 ** 64 + 4096, -0.5, Infinity, -Infinity];"
        " const run = (op) => counts.map((n) => { const got = [];"
        " Observable.from([1, 2, 3])[op](n).subscribe({ next: (v) => got.push(v), complete: () => got.push('c') });"
        " return got.join(''); }).join(',');"
        " return [run('take'), run('drop')].join('|')",
        "value: c,1c,1c,123c,c,12c,1c,c,123c,c,c,c|123c,23c,23c,c,123c,3c,23c,123c,c,123c,123c,123c",
    ),
    "map() gives the mapper each value and its index, and errors with what it throws": (
        "const o = new Observable((s) => { s.addTeardown(() => log.push('teardown'));"
        " for (const v of ['a', 'b', 'c']) { log.push('give ' + v); s.next(v); } s.complete(); });"
        " o.map(function (v, i) { 'use strict'; log.push(typeof this + ' ' + v + i + ' ' + arguments.length + ' '"
        " + typeof i); if (v === 'b') throw new Error('mapper'); return v.toUpperCase(); })"
        ".subscribe({ next: (v) => log.push('next ' + v), error: (e) => log.push('error ' + e.message),"
        " complete: () => log.push('complete') });"
        " log.push('-'); Observable.from([1, 2]).map((v, i) => [v, i]).subscribe((v) => log.push(v.join(':')));"
        " return log.join('|')",
        (
            "value: give a|undefined a0 2 number|next A|give b|undefined b1 2 number|teardown|error mapper|gi"
            "ve c|-|1:0|2:1"
        ),
    ),
    "filter() gives on what its predicate returns truthy for, and errors with what it throws": (
        "const values = [0, 1, '', 'x', null, {}, NaN, [], -0, 0n, 2];"
        " Observable.from(values).filter((v, i) => { log.push(i); return v; })"
        ".subscribe({ next: (v) => log.push('next ' + (typeof v === 'object' ? JSON.stringify(v) : String(v))),"
        " complete: () => log.push('complete') });"
        " log.push('-'); Observable.from([1, 2, 3]).filter((v) => { if (v === 2) throw new Error('predicate');"
        " return { valueOf: () => false }; }).subscribe({ next: (v) => log.push('next ' + v),"
        " error: (e) => log.push('error ' + e.message) });"
        " return log.join('|')",
        "value: 0|1|next 1|2|3|next x|4|5|next {}|6|7|next []|8|9|10|next 2|complete|-|next 1|error predicate",
    ),
    "take() completes after its count and unsubscribes from the source": (
        "const o = new Observable((s) => { log.push('subscribed'); s.addTeardown(() => log.push('teardown'));"
        " s.signal.addEventListener('abort', () => log.push('abort ' + s.signal.reason.name));"
        " for (let i = 1; i <= 3; i++) { log.push('give ' + i); s.next(i); } s.complete(); });"
        " o.take(2).subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " log.push('-'); o.take(0).subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete 0') });"
        " log.push('-'); o.take(5).subscribe({ complete: () => log.push('complete 5') });"
        " log.push('-'); new Observable((s) => { s.next(1); s.error(new Error('source')); }).take(3)"
        ".subscribe({ next: (v) => log.push('next ' + v), error: (e) => log.push('error ' + e.message) });"
        " return log.join('|')",
        (
            "value: subscribed|give 1|next 1|give 2|next 2|abort AbortError|teardown|complete|give 3|-|comple"
            "te 0|-|subscribed|give 1|give 2|give 3|abort AbortError|teardown|complete 5|-|next 1|error sourc"
            "e"
        ),
    ),
    "drop() skips its count and gives on errors and completion": (
        "new Observable((s) => { for (let i = 1; i <= 4; i++) s.next(i); s.error(new Error('source')); }).drop(2)"
        ".subscribe({ next: (v) => log.push('next ' + v), error: (e) => log.push('error ' + e.message) });"
        " Observable.from([1]).drop(5).subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " return log.join('|')",
        "value: next 3|next 4|error source|complete",
    ),
    "takeUntil() mirrors the source until the notifier gives a value or an error": (
        "let give; const source = new Observable((s) => { log.push('source subscribed');"
        " s.addTeardown(() => log.push('source teardown')); give = (v) => s.next(v); });"
        " let notify; const notifier = new Observable((s) => { log.push('notifier subscribed');"
        " s.addTeardown(() => log.push('notifier teardown')); notify = s; });"
        " source.takeUntil(notifier).subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " give(1); notify.next('stop'); give(2); log.push('-');"
        " new Observable(() => log.push('never')).takeUntil(new Observable((s) => s.next(0)))"
        ".subscribe({ complete: () => log.push('at once') }); log.push('-');"
        " source.takeUntil(new Observable((s) => s.error(new Error('notifier'))))"
        ".subscribe({ complete: () => log.push('error completes'), error: () => log.push('error') }); log.push('-');"
        " let done; source.takeUntil(new Observable((s) => { done = s; s.addTeardown(() => log.push('notifier 2 teardown')); }))"
        ".subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete 2') });"
        " done.complete(); give(3); log.push('-');"
        " Observable.from([1, 2]).takeUntil(notifier).subscribe({ next: (v) => log.push('from ' + v),"
        " complete: () => log.push('from complete') });"
        " return log.join('|')",
        (
            "value: notifier subscribed|source subscribed|next 1|notifier teardown|source teardown|complete|-"
            "|at once|-|error completes|-|source subscribed|notifier 2 teardown|next 3|-|notifier subscribed|"
            "from 1|from 2|notifier teardown|from complete"
        ),
    ),
    "inspect() taps what the source gives, and its abort callback runs only when the consumer unsubscribes": (
        "let end; const source = new Observable((s) => { log.push('source subscribed');"
        " s.addTeardown(() => log.push('source teardown')); s.next(1); end = () => s.complete(); });"
        " const c = new AbortController();"
        " source.inspect({ subscribe: () => log.push('inspect subscribe'), next: (v) => log.push('inspect next ' + v),"
        " error: () => log.push('inspect error'), complete: () => log.push('inspect complete'),"
        " abort: (r) => log.push('inspect abort ' + r) })"
        ".subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') }, { signal: c.signal });"
        " c.abort('why'); log.push('-');"
        " source.inspect({ complete: () => log.push('inspect complete'), abort: (r) => log.push('inspect abort ' + r) })"
        ".subscribe({ complete: () => log.push('complete') }); end(); log.push('-');"
        " source.inspect((v) => log.push('callback ' + v)).subscribe(); end();"
        " return log.join('|')",
        (
            "value: inspect subscribe|source subscribed|inspect next 1|next 1|inspect abort why|source teardo"
            "wn|-|source subscribed|source teardown|inspect complete|complete|-|source subscribed|callback 1|"
            "source teardown"
        ),
    ),
    "what inspect()'s callbacks throw errors the subscription, and the source's error is then reported": (
        "const source = new Observable((s) => { log.push('source subscribed'); s.next(1); s.next(2);"
        " s.error(new Error('source')); });"
        " source.inspect({ subscribe: () => { throw new Error('subscribe'); } })"
        ".subscribe({ error: (e) => log.push('error ' + e.message) }); log.push('-');"
        " source.inspect({ next: (v) => { if (v === 1) throw new Error('next'); } })"
        ".subscribe({ next: (v) => log.push('next ' + v), error: (e) => log.push('error ' + e.message) }); log.push('-');"
        " source.inspect({ error: (e) => { throw new Error('inspect ' + e.message); } })"
        ".subscribe({ error: (e) => log.push('error ' + e.message) }); log.push('-');"
        " Observable.from([]).inspect({ complete: () => { throw new Error('complete'); } })"
        ".subscribe({ error: (e) => log.push('error ' + e.message), complete: () => log.push('complete') });"
        " await tick(); return [log.join('|'), reported.join('|')].join(' / ')",
        (
            "value: error subscribe|-|source subscribed|error next|-|source subscribed|error inspect source|-"
            "|error complete / Uncaught Error: source|Uncaught Error: source"
        ),
    ),
    "finally() runs its callback as each subscription closes, for whatever reason": (
        "const run = (label, make, abort) => { const c = new AbortController();"
        " make().finally(() => log.push(label + ' finally')).subscribe({ next: (v) => log.push(label + ' next ' + v),"
        " error: () => log.push(label + ' error'), complete: () => log.push(label + ' complete') },"
        " { signal: c.signal }); if (abort) c.abort(); };"
        " run('complete', () => Observable.from([1]));"
        " run('error', () => new Observable((s) => s.error(new Error('e'))));"
        " run('abort', () => new Observable((s) => s.addTeardown(() => log.push('abort source teardown'))), true);"
        " run('inactive', () => new Observable((s) => { s.complete(); s.next(5); }));"
        " const c = new AbortController(); c.abort(); Observable.from([1]).finally(() => log.push('aborted finally'))"
        ".subscribe({ next: () => log.push('aborted next') }, { signal: c.signal });"
        " new Observable((s) => { s.addTeardown(() => log.push('source teardown')); s.complete(); })"
        ".finally(() => { log.push('throws'); throw new Error('finally'); }).finally(() => log.push('outer finally'))"
        ".subscribe();"
        " await tick(); return [log.join('|'), reported.join('|')].join(' / ')",
        (
            "value: complete next 1|complete finally|complete complete|error finally|error error|abort source"
            " teardown|abort finally|inactive finally|inactive complete|aborted finally|source teardown|throw"
            "s|outer finally / Uncaught Error: finally"
        ),
    ),
    "a later subscribe() joins an operator's active subscription, as any Observable's": (
        "let runs = 0; let push; const o = new Observable((s) => { runs++; push = (v) => s.next(v); });"
        " const m = o.map((v) => v * 10).filter((v) => v > 10);"
        " m.subscribe((v) => log.push('a ' + v)); m.subscribe((v) => log.push('b ' + v)); push(1); push(2);"
        " return [runs, log.join()].join('|')",
        "value: 1|a 20,b 20",
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(OPERATORS.values()), ids=list(OPERATORS))
def test_the_operators_do_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script) == chrome


# A subscription's outcome as a string, once it completes or errors: its values, then "complete" or its error.
_OUTCOME = (
    "const outcome = (o) => new Promise((resolve) => { const got = []; o.subscribe({ next: (v) => got.push(v),"
    " error: (e) => { got.push('error ' + e); resolve(got.join()); },"
    " complete: () => { got.push('complete'); resolve(got.join()); } }); });"
)
FLATTENING = {
    "flatMap(), switchMap() and catch() are the prototype's, and take what Blink's bindings take": (
        _MESSAGE + " const o = new Observable(() => {}); const names = ['flatMap', 'switchMap', 'catch'];"
        " log.push(names.map((n) => typeof o[n] + o[n].length).join());"
        " log.push([o.flatMap((x) => x), o.switchMap((x) => x), o.catch(() => [])]"
        ".every((r) => r instanceof Observable && r !== o));"
        " log.push(message(() => o.flatMap()), message(() => o.switchMap(5)), message(() => o.catch({})),"
        " message(() => o.catch()));"
        " return log.join('|')",
        (
            "value: function1,function1,function1|true|TypeError: Failed to execute 'flatMap' on 'Observable': "
            "1 argument required, but only 0 present.|TypeError: Failed to execute 'switchMap' on 'Observable':"
            " parameter 1 is not of type 'Function'.|TypeError: Failed to execute 'catch' on 'Observable': para"
            "meter 1 is not of type 'Function'.|TypeError: Failed to execute 'catch' on 'Observable': 1 argumen"
            "t required, but only 0 present."
        ),
    ),
    "flatMap() subscribes to one inner Observable at a time, and queues the values that come meanwhile": (
        "let source; const inners = {};"
        " const inner = (name) => new Observable((s) => { inners[name] = s; log.push('sub ' + name);"
        " s.addTeardown(() => log.push('down ' + name)); });"
        " new Observable((s) => { source = s; }).flatMap((v, i) => { log.push('map ' + v + ' ' + i);"
        " if (v === 'b') source.next('d'); return inner(v); })"
        ".subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " source.next('a'); source.next('b'); source.next('c');"
        " inners.a.next('a1'); inners.a.complete(); inners.b.next('b1'); source.complete(); inners.b.complete();"
        " inners.c.next('c1'); inners.c.complete(); log.push('d done'); inners.d.complete();"
        " return log.join('|')",
        (
            "value: map a 1|sub a|next a1|down a|map b 2|sub b|next b1|down b|map c 3|sub c|next c1|down c|map "
            "d 4|sub d|d done|down d|complete"
        ),
    ),
    "flatMap() gives a queue of 300 values in order, once the inner Observable before them completes": (
        "let source; let first; const got = [];"
        " new Observable((s) => { source = s; }).flatMap((v) => (v === 0 ? new Observable((s) => { first = s; }) : [v]))"
        ".subscribe({ next: (v) => got.push(v), complete: () => got.push('complete') });"
        " source.next(0); for (let i = 1; i <= 300; i++) source.next(i); source.complete(); log.push(got.length);"
        " first.complete();"
        " return [log, got.length, got.slice(0, -1).every((v, i) => v === i + 1), got.at(-1)].join('|')",
        "value: 0|301|true|complete",
    ),
    "flatMap() and switchMap() convert what the mapper gives as from() does": (
        _OUTCOME + " const run = async (op) => [await outcome(Observable.from([1, 2])[op]((v, i) => [v, v * 10, i])),"
        " await outcome(Observable.from([1, 2])[op]((v) => Promise.resolve(v + 'p'))),"
        " await outcome(Observable.from([1, 2])[op]((v) => ({ *[Symbol.iterator]() { yield v; } }))),"
        " await outcome(Observable.from([1, 2])[op]((v) => new Observable((s) => s.error('inner ' + v)))),"
        " await outcome(Observable.from([1])[op](() => 5)),"
        " await outcome(Observable.from([1])[op](() => ({ [Symbol.iterator]: 5 }))),"
        " await outcome(Observable.from([1])[op](() => ({ get [Symbol.iterator]() { throw new Error('getter'); } }))),"
        " await outcome(Observable.from([1, 2])[op](() => { throw new Error('mapper'); }))].join(' / ');"
        " return [await run('flatMap'), await run('switchMap')].join(' || ')",
        (
            "value: 1,10,1,2,20,2,complete / 1p,2p,complete / 1,2,complete / error inner 1 / error TypeError: F"
            "ailed to execute 'flatMap' on 'Observable': Failed to execute 'subscribe' on 'Observable': Cannot "
            "convert value to an Observable. Input value must be an Observable, async iterable, iterable, or Pr"
            "omise. / error TypeError: Failed to execute 'flatMap' on 'Observable': Failed to execute 'subscrib"
            "e' on 'Observable': @@iterator must be a callable. / error Error: Failed to execute 'flatMap' on '"
            "Observable': getter / error Error: mapper || 1,10,1,2,20,2,complete / 2p,complete / 1,2,complete /"
            " error inner 1 / error TypeError: Failed to execute 'map' on 'Observable': Failed to execute 'subs"
            "cribe' on 'Observable': Cannot convert value to an Observable. Input value must be an Observable, "
            "async iterable, iterable, or Promise. / error TypeError: Failed to execute 'map' on 'Observable': "
            "Failed to execute 'subscribe' on 'Observable': @@iterator must be a callable. / error Error: Faile"
            "d to execute 'map' on 'Observable': getter / error Error: mapper"
        ),
    ),
    "switchMap() unsubscribes from the inner Observable of the value before as each value comes": (
        "let source; const inners = {};"
        " const inner = (name) => new Observable((s) => { inners[name] = s; log.push('sub ' + name);"
        " s.signal.addEventListener('abort', () => log.push('abort ' + name + ' ' + s.signal.reason.name + ' '"
        " + s.signal.reason.message)); s.addTeardown(() => log.push('down ' + name)); });"
        " new Observable((s) => { source = s; }).switchMap((v, i) => { log.push('map ' + v + ' ' + i); return inner(v); })"
        ".subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " source.next('a'); inners.a.next('a1'); source.next('b'); inners.a.next('a2'); inners.b.next('b1');"
        " inners.b.complete(); source.next('c'); source.complete(); inners.c.next('c1'); log.push('c done');"
        " inners.c.complete();"
        " let second; new Observable((s) => { second = s; }).switchMap(() => [])"
        ".subscribe({ complete: () => log.push('second complete') }); second.next(1); log.push('then');"
        " second.complete(); return log.join('|')",
        (
            "value: map a 1|sub a|next a1|abort a AbortError signal is aborted without reason|down a|map b 2|su"
            "b b|next b1|abort b AbortError signal is aborted without reason|down b|map c 3|sub c|next c1|c don"
            "e|abort c AbortError signal is aborted without reason|down c|complete|then|second complete"
        ),
    ),
    "switchMap() re-entered by its mapper subscribes to both inner Observables, under the later value's controller": (
        "let source; const inners = {}; const inner = (n) => new Observable((s) => { inners[n] = s; log.push('sub ' + n);"
        " s.addTeardown(() => log.push('down ' + n)); });"
        " new Observable((s) => { source = s; }).switchMap((v) => { log.push('map ' + v); if (v === 1) source.next(2);"
        " return inner(v); }).subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " source.next(1); inners[1].next('x1'); inners[2].next('x2'); source.next(3); inners[1].next('y1');"
        " inners[2].next('y2'); return log.join('|')",
        "value: map 1|map 2|sub 2|sub 1|next x1|next x2|down 2|down 1|map 3|sub 3",
    ),
    "catch() mirrors the Observable that its callback gives for the source's error": (
        _OUTCOME + " const failing = (v) => new Observable((s) => { s.next(v); s.error(new Error('source ' + v)); });"
        " log.push(await outcome(failing(1).catch((e) => { log.push('caught ' + e.message); return [2, 3]; })));"
        " log.push(await outcome(failing(1).catch(() => Promise.resolve('p'))));"
        " log.push(await outcome(failing(1).catch(() => { throw new Error('callback'); })));"
        " log.push(await outcome(failing(1).catch(() => 5)));"
        " log.push(await outcome(failing(1).catch(() => ({ get [Symbol.asyncIterator]() { throw new Error('getter'); } }))));"
        " log.push(await outcome(Observable.from([1, 2]).catch(() => { log.push('never'); return []; })));"
        " log.push(await outcome(failing(1).catch((e) => failing(2)).catch((e) => [e.message])));"
        " return log.join('|')",
        (
            "value: caught source 1|1,2,3,complete|1,p,complete|1,error Error: callback|1,error TypeError: Fail"
            "ed to execute 'catch' on 'Observable': Failed to execute 'error' on 'Subscriber': Cannot convert v"
            "alue to an Observable. Input value must be an Observable, async iterable, iterable, or Promise.|1,"
            "error Error: Failed to execute 'catch' on 'Observable': getter|1,2,complete|1,2,source 2,complete"
        ),
    ),
    "an inner subscription ends with the outer one": (
        "const c = new AbortController();"
        " const inner = (name) => new Observable((s) => { s.addTeardown(() => log.push('down ' + name + ' '"
        " + s.signal.reason.name + ' ' + (s.signal.reason === c.signal.reason))); });"
        " const source = (name) => new Observable((s) => { s.next(1); s.addTeardown(() => log.push('down ' + name)); });"
        " source('flatMap source').flatMap(() => inner('flatMap')).subscribe({}, { signal: c.signal });"
        " source('switchMap source').switchMap(() => inner('switchMap')).subscribe({}, { signal: c.signal });"
        " new Observable((s) => s.error(1)).catch(() => inner('catch')).subscribe({}, { signal: c.signal });"
        " c.abort(); return log.join('|')",
        (
            "value: down flatMap source|down flatMap AbortError true|down switchMap source|down switchMap Abort"
            "Error true|down catch AbortError true"
        ),
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(FLATTENING.values()), ids=list(FLATTENING))
def test_flat_map_switch_map_and_catch_do_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script) == chrome


def test_switch_map_subscribes_to_nothing_for_a_value_that_its_mapper_superseded(program: Path) -> None:
    # Chrome 157's renderer crashes here, as Blink reads the controller that the later value's inner Observable cleared
    # as it completed, within the earlier value's mapper. The Page goes on, and subscribes to nothing for the earlier
    # value, which the later one has superseded.
    script = (
        "let source;"
        " new Observable((s) => { source = s; }).switchMap((v) => { log.push('map ' + v); if (v === 1) source.next(2);"
        " return [v]; }).subscribe({ next: (v) => log.push('next ' + v), complete: () => log.push('complete') });"
        " source.next(1); log.push('after'); source.next(3); source.complete(); return log.join('|')"
    )
    assert _evaluate(program, script) == "value: map 1|map 2|next 2|after|map 3|next 3|complete"


# A promise's outcome as a string, once it settles.
_SETTLE = "const settle = (p) => p.then((v) => 'resolved ' + v, (e) => 'rejected ' + e);"
# Each promise operator with arguments that leave its source to decide its outcome, before its options.
_PROMISE_OPERATORS = (
    "const ops = { toArray: [], forEach: [() => {}], first: [], last: [], some: [() => false], every: [() => true],"
    " find: [() => false], reduce: [(a) => a, 0] };"
)
PROMISES = {
    "the promise operators are the prototype's, and reject what Blink's bindings reject": (
        _SETTLE + " const o = new Observable(() => {});"
        " const names = ['toArray', 'forEach', 'first', 'last', 'some', 'every', 'find', 'reduce'];"
        " log.push(names.map((n) => typeof o[n] + o[n].length).join(), o.toArray() instanceof Promise);"
        " log.push(await settle(o.forEach()), await settle(o.some(5)), await settle(o.reduce({})),"
        " await settle(o.find()), await settle(o.toArray({ signal: 5 })),"
        " await settle(Observable.prototype.first.call({})), await settle(Observable.prototype.every.call(5, () => 1)));"
        " return log.join('|')",
        (
            "value: function0,function1,function0,function0,function1,function1,function1,function1|true|rejec"
            "ted TypeError: Failed to execute 'forEach' on 'Observable': 1 argument required, but only 0 prese"
            "nt.|rejected TypeError: Failed to execute 'some' on 'Observable': parameter 1 is not of type 'Fun"
            "ction'.|rejected TypeError: Failed to execute 'reduce' on 'Observable': parameter 1 is not of typ"
            "e 'Function'.|rejected TypeError: Failed to execute 'find' on 'Observable': 1 argument required, "
            "but only 0 present.|rejected TypeError: Failed to execute 'toArray' on 'Observable': Failed to re"
            "ad the 'signal' property from 'SubscribeOptions': Failed to convert value to 'AbortSignal'.|rejec"
            "ted TypeError: Failed to execute 'first' on 'Observable': Illegal invocation|rejected TypeError: "
            "Failed to execute 'every' on 'Observable': Illegal invocation"
        ),
    ),
    "toArray() resolves with the values once the source completes, and rejects with its error": (
        _SETTLE + " let source; const p = new Observable((s) => { source = s; }).toArray();"
        " source.next(1); source.next('a'); source.next(undefined); source.next(null); log.push(source.active);"
        " source.complete(); const a = await p; log.push(Array.isArray(a), a.length, JSON.stringify(a), source.active);"
        " const e = new Error('boom');"
        " log.push(await new Observable((s) => { s.next(1); s.error(e); }).toArray().catch((x) => x === e));"
        " log.push(await settle(Observable.from([]).toArray().then((x) => x.length))); return log.join('|')",
        'value: true|true|4|[1,"a",null,null]|false|true|resolved 0',
    ),
    "forEach() calls its callback with each value and its index as it comes, and resolves with undefined": (
        _SETTLE + " let source; const p = new Observable((s) => { source = s; }).forEach(function (v, i) {"
        " 'use strict'; log.push(v + ':' + i + ':' + typeof this + ':' + arguments.length); });"
        " source.next('a'); log.push('then'); source.next('b'); source.complete(); log.push(await settle(p));"
        " return log.join('|')",
        "value: a:0:undefined:2|then|b:1:undefined:2|resolved undefined",
    ),
    "forEach() rejects with what its callback throws, and unsubscribes with it as the reason": (
        "const err = new Error('callback');"
        " const p = new Observable((s) => { s.addTeardown(() => log.push('down ' + (s.signal.reason === err)));"
        " s.next(1); s.next(2); log.push('active ' + s.active); s.next(3); s.complete(); })"
        ".forEach((v) => { log.push('value ' + v); if (v === 2) throw err; });"
        " log.push(await p.then(() => 'resolved', (e) => 'rejected ' + (e === err))); return log.join('|')",
        "value: value 1|value 2|down true|active false|rejected true",
    ),
    "first() resolves with the first value and unsubscribes, last() with the last, and both reject without one": (
        _SETTLE + " const p = new Observable((s) => { s.signal.addEventListener('abort', () => log.push('abort '"
        " + s.signal.reason.name + ': ' + s.signal.reason.message)); s.addTeardown(() => log.push('down'));"
        " s.next('x'); log.push('active ' + s.active); s.next('y'); s.complete(); }).first();"
        " log.push(await settle(p), await settle(Observable.from([1, 2, 3]).last()),"
        " await settle(Observable.from([]).first()), await settle(Observable.from([]).last()));"
        " let source; const q = new Observable((s) => { source = s; }).last(); source.next(1); source.next(undefined);"
        " source.complete(); log.push(await settle(q)); return log.join('|')",
        (
            "value: abort AbortError: signal is aborted without reason|down|active false|resolved x|resolved 3"
            "|rejected RangeError: No values in Observable|rejected RangeError: No values in Observable|resolv"
            "ed undefined"
        ),
    ),
    "some(), every() and find() give their predicate each value and its index, and stop at the answer": (
        _SETTLE + " const run = async (op, predicate) => { const seen = [];"
        " const r = await settle(new Observable((s) => { s.addTeardown(() => seen.push('down'));"
        " for (const v of [0, 1, 2, 3]) { if (!s.active) { seen.push('inactive'); break; } s.next(v); } s.complete(); })"
        "[op]((v, i) => { seen.push(v + '@' + i); return predicate(v); })); return op + ' ' + r + ' ' + seen.join(); };"
        " log.push(await run('some', (v) => (v === 2 ? 'yes' : 0)), await run('some', () => null),"
        " await run('every', (v) => (v < 2 ? {} : '')), await run('every', () => 1),"
        " await run('find', (v) => v === 1 && 1n), await run('find', () => NaN)); return log.join('|')",
        (
            "value: some resolved true 0@0,1@1,2@2,down,inactive|some resolved false 0@0,1@1,2@2,3@3,down|ever"
            "y resolved false 0@0,1@1,2@2,down,inactive|every resolved true 0@0,1@1,2@2,3@3,down|find resolved"
            " 1 0@0,1@1,down,inactive|find resolved undefined 0@0,1@1,2@2,3@3,down"
        ),
    ),
    "some(), every(), find() and reduce() reject with what their callback throws, and unsubscribe with it": (
        "const err = new Error('callback');"
        " const run = async (op, ...rest) => { const seen = [];"
        " const r = await new Observable((s) => { s.addTeardown(() => seen.push('down ' + (s.signal.reason === err)));"
        " s.next(1); s.next(2); seen.push('active ' + s.active); s.complete(); })"
        "[op]((...args) => { seen.push('called ' + args.length); throw err; }, ...rest)"
        ".then((v) => 'resolved ' + v, (e) => (e === err ? 'rejected with it' : 'rejected ' + e));"
        " return op + ' ' + r + ' ' + seen.join(); };"
        " log.push(await run('some'), await run('every'), await run('find'), await run('reduce'), await run('reduce', 0));"
        " return log.join('|')",
        (
            "value: some rejected with it called 2,down true,active false|every rejected with it called 2,down"
            " true,active false|find rejected with it called 2,down true,active false|reduce rejected with it "
            "called 3,down true,active false|reduce rejected with it called 3,down true,active false"
        ),
    ),
    "reduce() gives its reducer the accumulator, each value and its index, seeding with the first value": (
        _SETTLE + " const args = []; const sum = (a, v, i) => { args.push([a, v, i].join(':')); return a + v; };"
        " log.push(await settle(Observable.from([1, 2, 3]).reduce(sum)), args.join(' ')); args.length = 0;"
        " log.push(await settle(Observable.from([1, 2, 3]).reduce(sum, 10)), args.join(' '));"
        " log.push(await settle(Observable.from([]).reduce(sum)), await settle(Observable.from([]).reduce(sum, 'seed')));"
        " log.push(await settle(Observable.from([]).reduce(sum, undefined)),"
        " await settle(Observable.from([]).reduce(sum, undefined, {})),"
        " await settle(Observable.from(['x']).reduce((a, v, i) => a + ',' + v + ',' + i, undefined, {})));"
        " let source; const p = new Observable((s) => { source = s; }).reduce((a, v, i) => {"
        " log.push(a + '+' + v + '@' + i); if (v === 1) source.next(2); return a + v; }, 0);"
        " source.next(1); source.complete(); log.push(await settle(p)); return log.join('|')",
        (
            "value: resolved 6|1:2:1 3:3:2|resolved 16|10:1:0 11:2:1 13:3:2|rejected TypeError: Reduce of empt"
            "y array with no initial value|resolved seed|rejected TypeError: Reduce of empty array with no ini"
            "tial value|resolved undefined|resolved undefined,x,0|0+1@0|0+2@1|resolved 1"
        ),
    ),
    "an aborted signal rejects at once without subscribing, and aborting it later rejects and unsubscribes": (
        _PROMISE_OPERATORS + " const early = []; for (const [op, args] of Object.entries(ops)) { let ran = false;"
        " const p = new Observable(() => { ran = true; })[op](...args, { signal: AbortSignal.abort('why') });"
        " early.push(op + ' ' + (await p.then(() => 'resolved', (e) => 'rejected ' + e)) + ' ' + ran); }"
        " const later = []; for (const [op, args] of Object.entries(ops)) { const c = new AbortController(); let sub;"
        " const p = new Observable((s) => { sub = s; s.addTeardown(() => later.push('down ' + op)); })"
        "[op](...args, { signal: c.signal }); c.abort();"
        " later.push(op + ' ' + (await p.then(() => 'resolved', (e) => 'rejected ' + e.name)) + ' ' + sub.active); }"
        " return [early.join(), later.join()].join('|')",
        (
            "value: toArray rejected why false,forEach rejected why false,first rejected why false,last reject"
            "ed why false,some rejected why false,every rejected why false,find rejected why false,reduce reje"
            "cted why false|down toArray,toArray rejected AbortError false,down forEach,forEach rejected Abort"
            "Error false,down first,first rejected AbortError false,down last,last rejected AbortError false,d"
            "own some,some rejected AbortError false,down every,every rejected AbortError false,down find,find"
            " rejected AbortError false,down reduce,reduce rejected AbortError false"
        ),
    ),
    "a promise operator joins an active subscription, and first() leaves it to the others": (
        _SETTLE + " let source; let runs = 0; const o = new Observable((s) => { runs++; source = s;"
        " s.addTeardown(() => log.push('down')); });"
        " o.subscribe((v) => log.push('subscribe ' + v)); const all = o.toArray(); const first = o.first();"
        " const sum = o.reduce((a, v) => a + v); source.next(1); source.next(2); log.push(source.active); source.complete();"
        " log.push(runs, await settle(all), await settle(first), await settle(sum)); return log.join('|')",
        "value: subscribe 1|subscribe 2|true|down|1|resolved 1,2|resolved 1|resolved 3",
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(PROMISES.values()), ids=list(PROMISES))
def test_the_promise_operators_do_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script) == chrome


# EventTarget's when(): each subscription adds a listener of the Page's own, which no page path sees.
WHEN = {
    "each subscription hears the events of its type at the target": (
        "const t = new EventTarget(); const got = [];"
        " t.when('x').subscribe((e) => got.push([e.type, e instanceof Event, e.target === t, e.currentTarget === t,"
        " e.eventPhase].join(':')));"
        " t.dispatchEvent(new Event('x')); t.dispatchEvent(new Event('y')); t.dispatchEvent(new Event('x'));"
        " return got.join('|')",
        "value: x:true:true:true:2|x:true:true:true:2",
    ),
    "take() completes and removes the listener, as an error does": (
        "const t = new EventTarget();"
        " t.when('x').inspect({ next: () => log.push('source') }).take(2)"
        ".subscribe({ next: () => log.push('next'), complete: () => log.push('complete') });"
        " t.when('y').inspect({ next: () => log.push('y source') }).map(() => { throw new Error('mapped'); })"
        ".subscribe({ error: (e) => log.push('error ' + e.message) });"
        " for (let i = 0; i < 3; i++) { t.dispatchEvent(new Event('x')); t.dispatchEvent(new Event('y')); }"
        " return log.join()",
        "value: source,next,y source,error mapped,source,next,complete",
    ),
    "the subscription's signal removes the listener, and one that has aborted adds none": (
        "const t = new EventTarget(); const c = new AbortController();"
        " t.when('x').subscribe(() => log.push('heard'), { signal: c.signal });"
        " t.when('x').subscribe(() => log.push('aborted'), { signal: AbortSignal.abort() });"
        " t.dispatchEvent(new Event('x')); c.abort(); t.dispatchEvent(new Event('x')); return log.join()",
        "value: heard",
    ),
    "a later subscribe() joins the active subscription and its listener": (
        "const t = new EventTarget(); const o = t.when('x'); o.subscribe(() => log.push('a'));"
        " t.addEventListener('x', () => log.push('page')); o.subscribe(() => log.push('b'));"
        " t.dispatchEvent(new Event('x')); return log.join()",
        "value: a,b,page",
    ),
    "removeEventListener() and the check for the same listener never see it": (
        "const t = new EventTarget(); const f = () => log.push('f'); const g = () => log.push('g');"
        " t.when('x').subscribe(() => log.push('when'));"
        " t.addEventListener('x', f); t.addEventListener('x', f); t.addEventListener('x', f, true);"
        " const c = new AbortController(); t.addEventListener('x', g, { signal: c.signal });"
        " t.removeEventListener('x', f); t.removeEventListener('x', f, true); c.abort(); t.addEventListener('x', f);"
        " t.dispatchEvent(new Event('x')); return log.join()",
        "value: when,f",
    ),
    "event handler attributes never see it": (
        "window.when('click').subscribe(() => log.push('when'));"
        " window.onclick = () => log.push('handler'); window.dispatchEvent(new Event('click'));"
        " window.onclick = null; window.dispatchEvent(new Event('click')); return log.join()",
        "value: when,handler,when",
    ),
    "it runs in its place among the listeners, and stopImmediatePropagation() stops it": (
        "const t = new EventTarget(); t.addEventListener('x', () => log.push('first'));"
        " t.when('x').subscribe(() => log.push('when'));"
        " t.addEventListener('x', (e) => { log.push('stops'); e.stopImmediatePropagation(); });"
        " t.when('x').subscribe(() => log.push('after'));"
        " const u = new EventTarget(); u.when('y').subscribe((e) => { log.push('when stops'); e.stopImmediatePropagation(); });"
        " u.addEventListener('y', () => log.push('later'));"
        " t.dispatchEvent(new Event('x')); u.dispatchEvent(new Event('y')); return log.join()",
        "value: first,when,stops,when stops",
    ),
    "passive cancels nothing, and capture: false is a listener of its own": (
        "const t = new EventTarget(); const results = [];"
        " for (const options of [{ passive: true }, { passive: false }, {}, { capture: true, passive: true }]) {"
        " const sub = new AbortController();"
        " t.when('x', options).subscribe((e) => { e.preventDefault(); }, { signal: sub.signal });"
        " const e = new Event('x', { cancelable: true }); const r = t.dispatchEvent(e);"
        " results.push([r, e.defaultPrevented].join(':')); sub.abort(); }"
        " return results.join('|')",
        "value: true:false|false:true|false:true|true:false",
    ),
    "touch and wheel at the window are passive unless it says passive: false": (
        "const results = [];"
        " for (const [type, options] of [['touchstart', {}], ['wheel', {}], ['wheel', { passive: false }], ['keydown', {}]]) {"
        " const sub = new AbortController();"
        " window.when(type, options).subscribe((e) => { e.preventDefault(); }, { signal: sub.signal });"
        " const e = new Event(type, { cancelable: true }); window.dispatchEvent(e);"
        " results.push(type + ':' + e.defaultPrevented); sub.abort(); }"
        " return results.join('|')",
        "value: touchstart:false|wheel:false|wheel:true|keydown:true",
    ),
    "window.event stays what it was while it runs": (
        "window.when('x').subscribe(() => log.push(String(window.event && window.event.type)));"
        " window.addEventListener('y', () => window.dispatchEvent(new Event('x')));"
        " window.dispatchEvent(new Event('x')); window.dispatchEvent(new Event('y')); return log.join()",
        "value: undefined,y",
    ),
    "self.when('error') hears what reportError() reports": (
        "self.when('error').take(1).subscribe((e) => log.push([e.constructor.name, e.message, e.error.message].join(':')));"
        " reportError(new Error('boom')); reportError(new Error('again')); return [log, reported].join('|')",
        "value: ErrorEvent:Uncaught Error: boom:boom|Uncaught Error: boom,Uncaught Error: again",
    ),
    "when() converts its arguments as Chrome does": (
        "const t = new EventTarget(); const message = (f) => { try { f(); return 'none'; } catch (e) { return e.name + ': ' + e.message; } };"
        " t.when(1).subscribe((e) => log.push('heard ' + e.type)); t.dispatchEvent(new Event('1'));"
        " return [log, message(() => t.when()), message(() => t.when('x', 5)),"
        " message(() => EventTarget.prototype.when.call({}, 'x')), t.when('x') instanceof Observable,"
        " t.when('x') === t.when('x'), EventTarget.prototype.when.length].join('|')",
        (
            "value: heard 1|TypeError: Failed to execute 'when' on 'EventTarget': 1 argument required, but only 0 present.|"
            "TypeError: Failed to execute 'when' on 'EventTarget': The provided value is not of type 'ObservableEventListenerOptions'.|"
            "TypeError: Illegal invocation|true|false|1"
        ),
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(WHEN.values()), ids=list(WHEN))
def test_event_target_when_does_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script) == chrome


# What a collection does to a subscription, as in Chrome: one that no script reaches goes, though the signal of its
# observer could still abort it, so the next subscribe() runs the producer anew; one that a script holds stays, and the
# signal still aborts it once many that shared the signal have gone. gc() is V8's, which --expose-gc gives the Page
# program, and Chrome too for the recording.
AFTER_A_COLLECTION = {
    "a subscription that no script reaches goes": (
        "let runs = 0; const c = new AbortController(); const o = new Observable(() => { runs++; });"
        " o.subscribe({}, { signal: c.signal }); await tick(); gc(); await tick(); o.subscribe(); return runs",
        "value: 2",
    ),
    "a subscription that a script holds stays": (
        "let runs = 0; let sub; const c = new AbortController();"
        " const o = new Observable((s) => { runs++; sub = s; });"
        " o.subscribe({}, { signal: c.signal }); await tick(); gc(); await tick(); o.subscribe();"
        " return [runs, sub.active].join()",
        "value: 1,true",
    ),
    "a signal still aborts those held once many that shared it have gone": (
        "const c = new AbortController();"
        " for (let i = 0; i < 100; i++) new Observable(() => {}).subscribe({}, { signal: c.signal });"
        " let held; new Observable((s) => { held = s; s.addTeardown(() => log.push('held')); })"
        ".subscribe({}, { signal: c.signal });"
        " await tick(); gc(); await tick();"
        " let later; new Observable((s) => { later = s; s.addTeardown(() => log.push('later')); })"
        ".subscribe({}, { signal: c.signal });"
        " c.abort(); return [log, held.active, later.active].join()",
        "value: held,later,false,false",
    ),
    "flatMap()'s queue keeps the values that only it holds": (
        "let source; let first; const got = [];"
        " new Observable((s) => { source = s; }).flatMap((v) => (v === 0 ? new Observable((s) => { first = s; }) : [v]))"
        ".subscribe({ next: (v) => got.push(v) });"
        " source.next(0); for (let i = 1; i <= 50; i++) source.next({ i, text: 'v' + i });"
        " await tick(); gc(); await tick(); first.complete();"
        " return [got.length, got.every((v, k) => v.i === k + 1 && v.text === 'v' + (k + 1))].join()",
        "value: 50,true",
    ),
    "inspect()'s abort callback goes with a subscription that no script reaches": (
        "const c = new AbortController(); const source = new Observable(() => {});"
        " source.inspect({ abort: () => log.push('abort') }).subscribe({}, { signal: c.signal });"
        " let held; new Observable((s) => { held = s; }).inspect({ abort: () => log.push('held abort') })"
        ".subscribe({}, { signal: c.signal });"
        " await tick(); gc(); await tick(); c.abort(); return [log, held.active].join()",
        "value: held abort,false",
    ),
    "the values that the promise operators hold stay": (
        "let source; const o = new Observable((s) => { source = s; }); const all = o.toArray(); const last = o.last();"
        " const sum = o.reduce((a, v) => ({ n: a.n + v.n }));"
        " for (let i = 1; i <= 20; i++) source.next({ n: i, text: 'v' + i });"
        " await tick(); gc(); await tick(); source.complete(); const a = await all;"
        " return [a.length, a.every((v, k) => v.n === k + 1 && v.text === 'v' + (k + 1)), (await last).n, (await sum).n]"
        ".join()",
        "value: 20,true,20,210",
    ),
    "a promise operator's signal still rejects its promise once a collection has run": (
        "let source; const c = new AbortController();"
        " const p = new Observable((s) => { source = s; }).toArray({ signal: c.signal });"
        " await tick(); gc(); await tick(); c.abort();"
        " return [await p.then(() => 'resolved', (e) => 'rejected ' + e.name), source.active].join()",
        "value: rejected AbortError,false",
    ),
    "when()'s Observable of a target that has gone subscribes to nothing": (
        "const registry = new FinalizationRegistry(() => log.push('collected'));"
        " const o = (() => { const t = new EventTarget(); registry.register(t, 0); return t.when('x'); })();"
        " await tick(); gc(); await tick(); await tick();"
        " o.inspect({ subscribe: () => log.push('subscribe') }).subscribe({ complete: () => log.push('complete'),"
        " error: () => log.push('error') }); o.subscribe(); return log.join()",
        "value: collected,subscribe",
    ),
    "the promise of an operator whose subscription no script reaches stays pending": (
        "const c = new AbortController(); let settled = 'pending';"
        " new Observable(() => {}).toArray({ signal: c.signal }).then(() => { settled = 'resolved'; },"
        " () => { settled = 'rejected'; }); await tick(); gc(); await tick(); c.abort(); await tick(); return settled",
        "value: pending",
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(AFTER_A_COLLECTION.values()), ids=list(AFTER_A_COLLECTION))
def test_a_collection_does_to_a_subscription_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script, "--js-flags=--expose-gc") == chrome


# What from() leaves to the window: errors and promises that no one handles, which a Page that a Session opens reports,
# as the Page program alone does not. These run on such a Page, as those across realms below do.
FROM_REPORTED = {
    "a rejected promise errors the subscription, or is reported without an error callback": (
        "let unhandled = 0; addEventListener('unhandledrejection', () => unhandled++);"
        " Observable.from(Promise.reject(new Error('no'))).subscribe({ error: (e) => log.push('error ' + e.message) });"
        " Observable.from(Promise.reject(new Error('reported'))).subscribe();"
        " await tick(); await tick(); return [log, reported, unhandled].join('|')",
        "value: error no|Uncaught Error: reported|0",
    ),
    "what an async iterable's return() does wrong rejects a promise that no one handles": (
        "const reasons = []; addEventListener('unhandledrejection', (e) => { reasons.push(e.reason instanceof Error"
        " ? e.reason.name + ': ' + e.reason.message : 'reason ' + e.reason); e.preventDefault(); });"
        " const thrown = [];"
        " const run = (ret, sync) => { const c = new AbortController(); const iterator = {"
        " next() { return { value: 1, done: false }; }, return: ret }; const iterable = sync"
        " ? { [Symbol.asyncIterator]() {} } : { [Symbol.asyncIterator]() { return iterator; } };"
        " const o = Observable.from(iterable);"
        " if (sync) { delete iterable[Symbol.asyncIterator]; iterable[Symbol.iterator] = () => iterator; }"
        " o.subscribe(() => { try { c.abort(); thrown.push('none'); } catch (e) { thrown.push(e.message); } },"
        " { signal: c.signal }); };"
        " run(() => { throw new Error('return'); }); run(() => 5); run(() => Promise.resolve(5)); run(5);"
        " run(() => Promise.reject(new Error('rejects'))); run(() => 5, true); run(() => ({}), true);"
        " run(() => ({ value: Promise.reject(new Error('value')) }), true);"
        " for (let i = 0; i < 4; i++) await tick(); return [thrown.join(), reasons.join(';')].join('|')",
        (
            "value: none,none,none,none,none,none,none,none|Error: return;TypeError: Failed to execute 'abor"
            "t' on 'AbortController': return() function must be callable;TypeError: Failed to execute 'from'"
            " on 'Observable': Expected return() to resolve to an Object.;TypeError: Failed to execute 'from"
            "' on 'Observable': Expected return() to resolve to an Object.;Error: rejects;TypeError: Expecte"
            "d return() to return an Object.;Error: value"
        ),
    ),
}


# A frame's Observable and Subscriber with the page's methods: the producer gets a Subscriber of its own realm, whatever
# the receiver's, and the AbortError that closes a subscription is of the realm of the call that closes it. A frame needs a document that a Session loads, so these run on a Page that a Session opens at
# 127.0.0.1, which serves the document of the recording.
_DOCUMENT = b"<!doctype html><title>t</title><body>"
ACROSS_REALMS = {
    "the producer gets a Subscriber of its own realm, whatever the receiver's": (
        "const frame = document.createElement('iframe'); frame.srcdoc = '';"
        " await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });"
        " const w = frame.contentWindow;"
        " let ours; Observable.prototype.subscribe.call(new w.Observable((s) => { ours = s; }));"
        " let theirs; const make = w.eval('(f) => (s) => f(s)');"
        " Observable.prototype.subscribe.call(new w.Observable(make((s) => { theirs = s; })));"
        " return [ours instanceof Subscriber, ours instanceof w.Subscriber, theirs instanceof Subscriber,"
        " theirs instanceof w.Subscriber].join()",
        "value: true,false,false,true",
    ),
    "the AbortError of the page's complete() on a frame's Subscriber is the page's": (
        "const frame = document.createElement('iframe'); frame.srcdoc = '';"
        " await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });"
        " const w = frame.contentWindow;"
        " let sub; new w.Observable((s) => { sub = s; }).subscribe(); Subscriber.prototype.complete.call(sub);"
        " return [sub.signal.reason instanceof DOMException, sub.signal.reason instanceof w.DOMException].join()",
        "value: true,false",
    ),
    "from()'s errors and reactions are of the realms that Chrome gives them": (
        "const frame = document.createElement('iframe'); frame.srcdoc = '';"
        " await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });"
        " const w = frame.contentWindow; const realm = (e) => (e instanceof TypeError ? 'page' : '')"
        " + (e instanceof w.TypeError ? 'frame' : '');"
        " const iterable = { [Symbol.iterator]: function* () {} }; const o = w.Observable.from(iterable);"
        " log.push(o instanceof w.Observable); iterable[Symbol.iterator] = null;"
        " Observable.prototype.subscribe.call(o, { error: (e) => log.push('null ' + realm(e)) });"
        " Observable.prototype.subscribe.call(w.Observable.from({ [Symbol.iterator]() { return { next: () => 5 }; } }),"
        " { error: (e) => log.push('next ' + realm(e)) });"
        " addEventListener('unhandledrejection', (e) => { log.push('page ' + realm(e.reason)); e.preventDefault(); });"
        " w.addEventListener('unhandledrejection', (e) => { log.push('frame ' + realm(e.reason) + ' ' + e.reason.message);"
        " e.preventDefault(); });"
        " const c = new AbortController();"
        " Observable.prototype.subscribe.call(w.Observable.from({ [Symbol.asyncIterator]() {"
        " return { next() { return { value: 1, done: false }; }, return() { return 5; } }; } }),"
        " () => c.abort(), { signal: c.signal });"
        " Observable.prototype.subscribe.call(w.Observable.from({ [Symbol.asyncIterator]() {"
        " return { next() { return Promise.resolve(5); } }; } }), { error: (e) => log.push('result ' + realm(e)) });"
        " for (let i = 0; i < 4; i++) await tick(); return log.join('|')",
        (
            "value: true|null page|next page|result frame|frame frame Failed to execute 'from' on 'Observabl"
            "e': Expected return() to resolve to an Object."
        ),
    ),
    "an operator's Observable and the AbortError that closes its source are of the realms Chrome gives them": (
        "const frame = document.createElement('iframe'); frame.srcdoc = '';"
        " await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });"
        " const w = frame.contentWindow; const realm = (e) => (e instanceof DOMException ? 'page' : '')"
        " + (e instanceof w.DOMException ? 'frame' : '');"
        " const theirs = new w.Observable((s) => { s.signal.addEventListener('abort',"
        " () => log.push('their source ' + realm(s.signal.reason))); s.next(1); s.next(2); });"
        " const ours = new Observable((s) => { s.signal.addEventListener('abort',"
        " () => log.push('our source ' + realm(s.signal.reason))); s.next(1); s.next(2); });"
        " const m = Observable.prototype.take.call(theirs, 1); log.push(m instanceof Observable, m instanceof w.Observable);"
        " const t = w.Observable.prototype.take.call(ours, 1); log.push(t instanceof Observable, t instanceof w.Observable);"
        " m.subscribe(() => {}); Observable.prototype.subscribe.call(t, () => {}); w.Observable.prototype.subscribe.call("
        "ours.take(1), () => {});"
        " return log.join('|')",
        "value: false|true|true|false|their source page|our source page|our source page",
    ),
    "the errors of flatMap(), switchMap() and catch() are of the realms that Chrome gives them": (
        "const frame = document.createElement('iframe'); frame.srcdoc = '';"
        " await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });"
        " const w = frame.contentWindow; const realm = (e) => (e instanceof Error ? 'page' : '')"
        " + (e instanceof w.Error ? 'frame' : '');"
        " const producers = { page: (s) => { s.next(1); s.error(2); }, frame: w.eval('(s) => { s.next(1); s.error(2); }') };"
        " const subscribes = { page: Observable.prototype.subscribe, frame: w.Observable.prototype.subscribe };"
        " for (const op of ['flatMap', 'switchMap', 'catch']) for (const p in producers) for (const s in subscribes)"
        " subscribes[s].call(new Observable(producers[p])[op](() => 5), { error: (e) => log.push(op + ' '"
        " + p + ' producer ' + s + ' subscribe ' + realm(e)) });"
        " const twice = w.eval('(s) => { s.next(1); s.next(2); }');"
        " new Observable(twice).switchMap(() => new Observable((s) => { s.signal.addEventListener('abort',"
        " () => log.push('inner abort ' + realm(s.signal.reason))); })).subscribe();"
        " return log.join('|')",
        (
            "value: flatMap page producer page subscribe page|flatMap page producer frame subscribe page|flatMa"
            "p frame producer page subscribe frame|flatMap frame producer frame subscribe frame|switchMap page "
            "producer page subscribe page|switchMap page producer frame subscribe page|switchMap frame producer"
            " page subscribe frame|switchMap frame producer frame subscribe frame|catch page producer page subs"
            "cribe page|catch page producer frame subscribe page|catch frame producer page subscribe page|catch"
            " frame producer frame subscribe page|inner abort frame"
        ),
    ),
    "the promise operators' promises, arrays and errors are of the realms that Chrome gives them": (
        "const frame = document.createElement('iframe'); frame.srcdoc = '';"
        " await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });"
        " const w = frame.contentWindow;"
        " const realm = (x, C) => (x instanceof C ? 'page' : '') + (x instanceof w[C.name] ? 'frame' : '');"
        " const completes = w.eval('(s) => s.complete()');"
        " const p1 = Observable.prototype.toArray.call(new w.Observable((s) => { s.next(1); s.complete(); }));"
        " log.push('toArray ' + realm(p1, Promise) + ' ' + realm(await p1, Array));"
        " const p2 = w.Observable.prototype.first.call(new Observable(completes));"
        " log.push('first ' + realm(p2, Promise) + ' ' + realm(await p2.catch((e) => e), RangeError));"
        " const p3 = w.Observable.prototype.reduce.call(new Observable(completes), () => 1);"
        " log.push('reduce ' + realm(p3, Promise) + ' ' + realm(await p3.catch((e) => e), TypeError));"
        " let reason; await Observable.prototype.first.call(new w.Observable((s) => {"
        " s.signal.addEventListener('abort', () => { reason = s.signal.reason; }); s.next(1); }));"
        " log.push('first abort ' + realm(reason, DOMException));"
        " const p5 = w.Observable.prototype.forEach.call(new Observable(() => {}));"
        " log.push('forEach ' + realm(p5, Promise) + ' ' + realm(await p5.catch((e) => e), TypeError));"
        " const p6 = w.Observable.prototype.some.call(new Observable(() => {}), () => 1, { signal: AbortSignal.abort() });"
        " log.push('some ' + realm(p6, Promise) + ' ' + realm(await p6.catch((e) => e), DOMException));"
        " return log.join('|')",
        (
            "value: toArray frame frame|first page frame|reduce page frame|first abort page|forEach frame fram"
            "e|some page page"
        ),
    ),
}


@pytest.fixture
def page_url() -> Iterator[str]:
    """Serve the document of the recording at 127.0.0.1, and return its URL."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(_DOCUMENT)))
            self.end_headers()
            self.wfile.write(_DOCUMENT)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}/"
    finally:
        server.shutdown()
        server.server_close()


def _evaluate_in_a_session(page_url: str, script: str) -> Any:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        return page.evaluate(wrap(script), timeout=_TIMEOUT_SECONDS)


@pytest.mark.parametrize(("script", "chrome"), list(FROM_REPORTED.values()), ids=list(FROM_REPORTED))
def test_what_observable_from_leaves_is_reported_as_chrome_reports_it(
    native_library: Any, page_url: str, script: str, chrome: str
) -> None:
    assert _evaluate_in_a_session(page_url, script) == chrome


@pytest.mark.parametrize(("script", "chrome"), list(ACROSS_REALMS.values()), ids=list(ACROSS_REALMS))
def test_an_observable_across_realms_does_what_chrome_does(
    native_library: Any, page_url: str, script: str, chrome: str
) -> None:
    assert _evaluate_in_a_session(page_url, script) == chrome


# when() where it takes a document, frames or a worker, on a Page that a Session opens, as those across realms above.
_FRAME = (
    "const frame = document.createElement('iframe'); frame.srcdoc = '';"
    " await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });"
    " const w = frame.contentWindow;"
)
WHEN_ON_A_PAGE = {
    "capture and bubbling listeners at a node's path": (
        "const outer = document.createElement('div'); const inner = document.createElement('span');"
        " outer.append(inner); document.body.append(outer);"
        " outer.when('click', { capture: true }).subscribe((e) => log.push('capture ' + e.eventPhase));"
        " outer.when('click').subscribe((e) => log.push('bubble ' + e.eventPhase));"
        " inner.when('click').subscribe((e) => log.push('target ' + e.eventPhase + ' ' + (e instanceof MouseEvent)));"
        " inner.click(); return log.join()",
        "value: capture 1,target 2 true,bubble 3",
    ),
    "touch and wheel at a document and its body are passive, and at another element not": (
        "const div = document.createElement('div'); document.body.append(div); const results = [];"
        " for (const [target, type, options] of [[document, 'touchstart', {}], [document.body, 'wheel', {}],"
        " [document, 'touchmove', { passive: false }], [div, 'wheel', {}]]) {"
        " const sub = new AbortController();"
        " target.when(type, options).subscribe((e) => { e.preventDefault(); }, { signal: sub.signal });"
        " const e = new Event(type, { cancelable: true }); target.dispatchEvent(e);"
        " results.push(type + ':' + e.defaultPrevented); sub.abort(); }"
        " return results.join('|')",
        "value: touchstart:false|wheel:false|touchmove:true|wheel:true",
    ),
    "an event that has no wrapper yet gets one of the subscription's realm": (
        _FRAME + " const form = w.document.createElement('form'); w.document.body.append(form); let seen;"
        " form.when('reset').subscribe((e) => { seen = e; }); HTMLFormElement.prototype.reset.call(form);"
        " return [seen instanceof w.Event, seen instanceof Event].join()",
        "value: true,false",
    ),
    "a subscription of another realm hears the rest of an event once a listener removed the target's frame": (
        _FRAME + " const doc = w.document;"
        " doc.addEventListener('x', () => { frame.remove(); log.push('removed'); });"
        " new Observable((s) => s.next(0)).flatMap(() => doc.when('x')).subscribe((e) => log.push('heard ' + e.type));"
        " doc.addEventListener('x', () => log.push('page after'));"
        " doc.dispatchEvent(new Event('x')); return log.join()",
        "value: removed",
    ),
    "one at an EventTarget that a frame made hears it, as nothing removes that listener": (
        _FRAME + " const t = new w.EventTarget();"
        " t.addEventListener('x', () => { frame.remove(); log.push('removed'); });"
        " new Observable((s) => s.next(0)).flatMap(() => t.when('x')).subscribe((e) => log.push('heard ' + e.type));"
        " t.addEventListener('x', () => log.push('page after'));"
        " t.dispatchEvent(new Event('x')); return log.join()",
        "value: removed,heard x",
    ),
    "a target whose frame has gone adds no listener, which adoption does not bring back": (
        _FRAME + " const node = w.document.createElement('div'); w.document.body.append(node); frame.remove();"
        " node.addEventListener('x', () => log.push('page'));"
        " new Observable((s) => s.next(0)).flatMap(() => node.when('x')).subscribe(() => log.push('when'));"
        " document.body.append(node); node.dispatchEvent(new Event('x')); return log.join()",
        "value: ",
    ),
    "the page's observer of a subscription that a removed frame started": (
        _FRAME + " const t = new EventTarget(); const o = t.when('x');"
        " w.eval('(o, log) => new Observable((s) => s.next(0)).flatMap(() => o).subscribe(() => log.push(\"frame\"))')"
        "(o, log); o.subscribe(() => log.push('page'));"
        " t.dispatchEvent(new Event('x')); frame.remove(); log.push('removed');"
        " t.dispatchEvent(new Event('x')); return log.join()",
        "value: frame,page,removed,page",
    ),
    "an event with no wrapper, once the frame that started the subscription has gone": (
        _FRAME
        + " const form = document.createElement('form'); document.body.append(form); const o = form.when('reset');"
        " const FrameEvent = w.Event;"
        " w.eval('(o, log) => new Observable((s) => s.next(0)).flatMap(() => o).subscribe(() => log.push(\"frame\"))')"
        "(o, log); o.subscribe((e) => log.push('page ' + (e instanceof Event) + ' ' + (e instanceof FrameEvent)));"
        " form.reset(); frame.remove(); log.push('removed'); form.reset(); return log.join()",
        "value: frame,page false true,removed,page false true",
    ),
    "an event with no wrapper, once the frame that started the subscription has navigated": (
        _FRAME
        + " const form = document.createElement('form'); document.body.append(form); const o = form.when('reset');"
        " const FrameEvent = w.Event;"
        " w.eval('(o, log) => new Observable((s) => s.next(0)).flatMap(() => o).subscribe(() => log.push(\"frame\"))')"
        "(o, log); o.subscribe((e) => log.push('page ' + (e instanceof Event) + ' ' + (e instanceof FrameEvent)));"
        " form.reset(); await new Promise((resolve) => { frame.onload = resolve; frame.srcdoc = '<p>next'; });"
        " log.push('navigated ' + (w.Event !== FrameEvent)); form.reset(); return log.join()",
        "value: frame,page false true,navigated true,page false true",
    ),
    "an unload listener meets the permissions policy, which refuses it by default": (
        "const make = async (allow) => { const f = document.createElement('iframe'); f.allow = allow; f.srcdoc = '';"
        " await new Promise((resolve) => { f.onload = resolve; document.body.append(f); }); return f; };"
        " const frames = [['default', await make('')], ['none', await make(\"unload 'none'\")]];"
        " for (const [name, f] of frames) { const fw = f.contentWindow;"
        " fw.when('unload').subscribe(() => log.push(name + ' when'));"
        " fw.addEventListener('unload', () => log.push(name + ' page'));"
        " fw.when('pagehide').subscribe(() => log.push(name + ' pagehide')); }"
        " for (const [, f] of frames) f.remove(); return log.join()",
        "value: default pagehide,none pagehide",
    ),
    "a worker's self.when()": (
        "const source = \"self.when('message').take(2).subscribe({ next: (e) => postMessage('got ' + e.data),"
        " complete: () => postMessage('complete') });"
        " self.when('error').take(1).subscribe((e) => { e.preventDefault(); postMessage('error ' + e.message); });"
        " postMessage('ready'); reportError(new Error('boom'));\";"
        " const worker = new Worker(URL.createObjectURL(new Blob([source])));"
        " await new Promise((resolve) => { setTimeout(resolve, 5000); worker.onmessage = (e) => { log.push(e.data);"
        " if (e.data === 'ready') { worker.postMessage('a'); worker.postMessage('b'); worker.postMessage('c'); }"
        " if (e.data === 'complete') setTimeout(resolve, 100); }; });"
        " worker.terminate(); return log.join('|')",
        "value: ready|error Uncaught Error: boom|got a|got b|complete",
    ),
}


@pytest.mark.parametrize(("script", "chrome"), list(WHEN_ON_A_PAGE.values()), ids=list(WHEN_ON_A_PAGE))
def test_event_target_when_on_a_page_does_what_chrome_does(
    native_library: Any, page_url: str, script: str, chrome: str
) -> None:
    assert _evaluate_in_a_session(page_url, script) == chrome
