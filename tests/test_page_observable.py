"""Tests of Observable and Subscriber in the Page program: docs/runtime.md, "Observables".

Both have behaviour, Blink's, in native/dom: the constructor, subscribe() with an observer or a function and a signal,
a Subscriber's next(), error(), complete(), addTeardown(), active and signal, errors reported to the window, and a
subscription that later subscribe() calls join while it is active. Each expected value is what Chrome for Testing
157.0.8103.79 gave for the same script. These run where MITTO_PAGE_PROGRAM names the Page program, as
tests/test_page_program.py does, but for those across realms, which run on a Page that a Session opens and so need the
native library beside the Page program.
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
}


@pytest.mark.parametrize(("script", "chrome"), list(AFTER_A_COLLECTION.values()), ids=list(AFTER_A_COLLECTION))
def test_a_collection_does_to_a_subscription_what_chrome_does(program: Path, script: str, chrome: str) -> None:
    assert _evaluate(program, script, "--js-flags=--expose-gc") == chrome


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


@pytest.mark.parametrize(("script", "chrome"), list(ACROSS_REALMS.values()), ids=list(ACROSS_REALMS))
def test_an_observable_across_realms_does_what_chrome_does(
    native_library: Any, page_url: str, script: str, chrome: str
) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        assert page.evaluate(wrap(script), timeout=_TIMEOUT_SECONDS) == chrome
