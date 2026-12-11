"""Tests of what a Page does once a script has used its stack up: docs/runtime.md, "What the bindings run on".

A script that recurses until V8 throws "Maximum call stack size exceeded" and then, in the deepest catch, reports the
error, reads an interface object, a factory function or a namespace that nothing read before, or makes the first
wrapper of an interface, goes on as in Chrome: the bindings make what it asks for, and an error event that cannot run
its listener at that depth is heard by no one. Each expected value is what Chrome for Testing 157.0.8103.79 gave for
the same script on the Mac, in a page that 127.0.0.1 serves. How deep a stack goes differs between the two programs, so
a value that depends on it is checked by what holds in both, and its comment says what Chrome gave. Where Chrome's
renderer aborts, the test says so, and checks that the Page goes on.

These run on a Page that a Session opens, and so need the native library beside the Page program. The ticket's script
also runs on the Page program alone, where MITTO_PAGE_PROGRAM names it, as tests/test_page_program.py does.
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
_DOCUMENT = b"<!doctype html><title>t</title><body>"

# What the scripts share: a log, the messages of the errors reported to the window, and a task's wait, after which an
# error reported meanwhile has been heard.
_PRELUDE = """
const log = [];
const reported = [];
addEventListener("error", (event) => { reported.push(event.message); event.preventDefault(); });
const tick = () => new Promise((resolve) => setTimeout(resolve, 0));
"""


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


# The ticket's script, which reports the RangeError of the deepest call in the catch of the call before it. Chrome went
# 8826 calls deep, caught once, and its window heard nothing until a later report.
REPORTED_AT_THE_LIMIT = (
    "let depth = 0; let caught = 0;"
    " const f = () => { depth++; try { f(); } catch (e) { caught++; reportError(e); } }; f();"
    " const atTheLimit = reported.length; await tick();"
    " reportError(new Error('later'));"
    " return [depth > 1000, caught, atTheLimit, reported.join(';')].join('|')",
    "value: true|1|0|Uncaught Error: later",
)

# What Chrome for Testing 157.0.8103.79 gave for each script.
AT_THE_LIMIT = {
    "reportError() at the stack limit reports nothing, and the script runs to its end": REPORTED_AT_THE_LIMIT,
    # Chrome drained 1062 of the 2,000 values, then stopped with no error and no complete.
    "flatMap() drains a queue of 2,000 values until the stack limit, then stops quietly": (
        "let source; let first; const got = []; let error = 'none';"
        " new Observable((s) => { source = s; }).flatMap((v) => (v === 0 ? new Observable((s) => { first = s; }) : [v]))"
        ".subscribe({ next: (v) => got.push(v), error: (e) => { error = String(e); },"
        " complete: () => got.push('complete') });"
        " source.next(0); for (let i = 1; i <= 2000; i++) source.next(i); source.complete(); log.push(got.length);"
        " first.complete(); const drained = got.length; await tick();"
        " return [log, drained > 100 && drained < 2000, got.length === drained, got.every((v, i) => v === i + 1),"
        " error, reported.length].join('|')",
        "value: 0|true|true|true|none|0",
    ),
    "the first read of an interface object at the stack limit gives it, with its prototype chain": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof HTMLMeterElement; } }; f();"
        " return [out, caught, Object.getPrototypeOf(HTMLMeterElement) === HTMLElement,"
        " Object.getPrototypeOf(HTMLMeterElement.prototype) === HTMLElement.prototype,"
        " Object.getOwnPropertyDescriptor(window, 'HTMLMeterElement').value === HTMLMeterElement,"
        " document.createElement('meter') instanceof HTMLMeterElement].join('|')",
        "value: function|1|true|true|true|true",
    ),
    "an interface object whose ancestors no script read yet is made with theirs at the stack limit": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof SVGFEDropShadowElement; } }; f();"
        " return [out, caught, Object.getPrototypeOf(SVGFEDropShadowElement) === SVGElement,"
        " Object.getPrototypeOf(SVGElement) === Element, typeof SVGFEDropShadowElement.prototype.setStdDeviation]"
        ".join('|')",
        "value: function|1|true|true|function",
    ),
    # MIDIInputMap has no class in the Runtime, and its @@iterator goes on its prototype for each context.
    "an interface object of a secure context with members for each context is made at the stack limit": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof MIDIInputMap; } }; f();"
        " return [out, caught, MIDIInputMap.prototype[Symbol.iterator] === MIDIInputMap.prototype.entries,"
        " Object.getOwnPropertyNames(MIDIInputMap.prototype).length].join('|')",
        "value: function|1|true|8",
    ),
    "an interface object whose prototype has unscopables is made at the stack limit": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof DocumentType; } }; f();"
        " const unscopables = DocumentType.prototype[Symbol.unscopables];"
        " return [out, caught, JSON.stringify(unscopables), Object.getPrototypeOf(unscopables) === null].join('|')",
        'value: function|1|{"after":true,"before":true,"remove":true,"replaceWith":true}|true',
    ),
    "an interface object made at the stack limit has the members of a secure context": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof Crypto; } }; f();"
        " return [out, caught, typeof Crypto.prototype.randomUUID, 'subtle' in Crypto.prototype,"
        " typeof crypto.randomUUID()].join('|')",
        "value: function|1|function|true|string",
    ),
    # AudioContext has no class in the Runtime, and its members of a secure context, as its parent's, go on its prototype
    # for each context.
    "an interface object without a class made at the stack limit has the members of a secure context": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof AudioContext; } }; f();"
        " return [out, caught, typeof AudioContext.prototype.setSinkId, 'sinkId' in AudioContext.prototype,"
        " 'onsinkchange' in AudioContext.prototype, 'audioWorklet' in BaseAudioContext.prototype,"
        " Object.getPrototypeOf(AudioContext) === BaseAudioContext].join('|')",
        "value: function|1|function|true|true|true|true",
    ),
    # StyleMedia has no interface object, so its prototype loses the `constructor` that V8 gave it.
    "the first wrapper of an interface without an interface object made at the stack limit is made": (
        "let media; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; media = styleMedia; } }; f();"
        " return [Object.prototype.toString.call(media), caught,"
        " Object.hasOwn(Object.getPrototypeOf(media), 'constructor'), typeof window.StyleMedia,"
        " typeof media.matchMedium].join('|')",
        "value: [object StyleMedia]|1|false|undefined|function",
    ),
    # Each read is a statement of its own, so that the deepest catch makes no call between them, and the context's room
    # for its interface objects grows there. The last value lists those that are missing.
    "every interface object of the window read first at the stack limit is made": (
        "const names = Object.getOwnPropertyNames(window).filter((name) => /^[A-Z]/.test(name));"
        " const state = { caught: 0 };"
        " state.f = new Function('state', 'return () => { try { state.f(); } catch { state.caught++; '"
        " + names.map((name) => 'typeof ' + name + ';').join(' ') + ' } };')(state);"
        " state.f();"
        " return [state.caught, names.length > 500, names.every((name) => typeof window[name] !== 'undefined'),"
        " names.filter((name) => typeof window[name] === 'undefined').join(',')].join('|')",
        "value: 1|true|true|",
    ),
    "the first wrapper of an interface made at the stack limit has its interface's prototype": (
        "let element; let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++;"
        " try { element = document.createElement('output'); out = 'made'; } catch (e) { out = 'threw ' + e.name; } } };"
        " f();"
        " return [out, caught, Object.prototype.toString.call(element),"
        " Object.getPrototypeOf(element) === HTMLOutputElement.prototype, element.constructor === HTMLOutputElement]"
        ".join('|')",
        "value: made|1|[object HTMLOutputElement]|true|true",
    ),
    "the first read of a factory function at the stack limit gives it": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof Audio; } }; f();"
        " return [out, caught, Audio === Audio, Audio.prototype === HTMLAudioElement.prototype,"
        " new Audio() instanceof HTMLAudioElement, Audio.name, Audio.length].join('|')",
        "value: function|1|true|true|true|Audio|0",
    ),
    "the first read of a namespace at the stack limit gives it": (
        "let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof CSS; } }; f();"
        " return [out, caught, typeof CSS.supports, CSS.supports.length, Object.prototype.toString.call(CSS)].join('|')",
        "value: object|1|function|1|[object CSS]",
    ),
    # V8 checks the stack as it pushes the arguments of a `new`, so how many catches out the construction runs depends on
    # where the limit falls in the frame: Chrome took 5 catches here, 1 without the read, and 6 without `out =` and
    # `.message` as well.
    "the first read of ErrorEvent at the stack limit gives it, and an ErrorEvent is made": (
        "let out = 'unreached'; let first = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; if (caught === 1) first = typeof ErrorEvent;"
        " out = new ErrorEvent('x', { message: 'm' }).message; } }; f();"
        " return [first, out, new ErrorEvent('y').type].join('|')",
        "value: function|m|y",
    ),
    "a RangeError that nothing catches is reported once the stack has unwound": (
        "setTimeout(() => { const g = () => g(); g(); }); await tick(); await tick(); return reported.join(';')",
        "value: Uncaught RangeError: Maximum call stack size exceeded",
    ),
    "a frame's factory function and interface object read first at the stack limit are the frame's": (
        "const frame = document.createElement('iframe'); document.body.append(frame); const w = frame.contentWindow;"
        " let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch { caught++; out = typeof w.Option; } }; f();"
        " return [out, caught, w.Option !== Option, w.Option === w.Option, new w.Option() instanceof w.HTMLOptionElement,"
        " new w.Option() instanceof HTMLOptionElement, w.Option.prototype === w.HTMLOptionElement.prototype,"
        " Object.getPrototypeOf(w.HTMLOptionElement) === w.HTMLElement].join('|')",
        "value: function|1|true|true|true|false|true|true",
    ),
    # The worker's own listener cannot run at that depth, so the error goes on to the Worker object's error event.
    "a worker that reads an interface object and reports an error at the stack limit goes on": (
        "const source = \"let reported = 0; addEventListener('error', (e) => { reported++; e.preventDefault(); });"
        " let out = 'unreached'; let caught = 0;"
        " const f = () => { try { f(); } catch (e) { caught++; out = typeof TextDecoderStream; reportError(e); } };"
        " f(); postMessage([out, caught, reported, typeof TextDecoderStream].join('|'));\";"
        " const worker = new Worker(URL.createObjectURL(new Blob([source]))); const errors = [];"
        " worker.onerror = (e) => { errors.push(e.message); e.preventDefault(); };"
        " const message = await new Promise((resolve) => { worker.onmessage = (e) => resolve(e.data); });"
        " await new Promise((resolve) => setTimeout(resolve, 100));"
        " return [message, errors.join(';')].join(' / ')",
        (
            "value: function|1|0|function / Uncaught RangeError: Maximum call stack size exceeded;"
            "Uncaught RangeError: Maximum call stack size exceeded"
        ),
    ),
}

# A factory function that the window's lazy property gives once and then holds, in each realm its own.
IDENTITY = {
    "a factory function is the same on each read, and makes objects of its interface": (
        "const first = Image;"
        " return [Image === Image, first === window.Image, new Image() instanceof Image,"
        " Object.getPrototypeOf(new Image()) === Image.prototype, Image.prototype === HTMLImageElement.prototype,"
        " Image.name, Image.length, JSON.stringify(Object.getOwnPropertyDescriptor(Image, 'prototype'),"
        " ['writable', 'enumerable', 'configurable'])].join('|')",
        'value: true|true|true|true|true|Image|0|{"writable":false,"enumerable":false,"configurable":false}',
    ),
    "a frame's factory function is the frame's": (
        "const frame = document.createElement('iframe'); document.body.append(frame); const w = frame.contentWindow;"
        " return [w.Image !== Image, w.Image === w.Image, new w.Image() instanceof w.Image,"
        " new w.Image() instanceof Image, Object.getPrototypeOf(new w.Image()) === w.HTMLImageElement.prototype,"
        " w.Image.prototype === w.HTMLImageElement.prototype].join('|')",
        "value: true|true|true|false|true|true",
    ),
    # Reading every interface object of a window grows the table of those its context made several times. Each read
    # again is the same object, as is trivially true in Chrome, and one made before the growth is still found: the
    # first wrapper of Crypto finds its interface object and installs nothing again, so a member of a secure context
    # that the script deleted stays deleted.
    "the interface objects of a window and a frame stay theirs as their contexts make hundreds": (
        "const run = (w) => { const crypto = w.Crypto; const before = 'randomUUID' in crypto.prototype;"
        " delete crypto.prototype.randomUUID;"
        " const names = w.Object.getOwnPropertyNames(w).filter((name) => /^[A-Z]/.test(name));"
        " const first = names.map((name) => w[name]); const again = names.map((name) => w[name]);"
        " return [before, names.filter((name) => typeof w[name] === 'function').length > 300,"
        " first.every((object, i) => Object.is(object, again[i])), Object.getPrototypeOf(w.crypto) === crypto.prototype,"
        " 'randomUUID' in crypto.prototype].join('/'); };"
        " const frame = document.createElement('iframe'); document.body.append(frame);"
        " return [run(window), run(frame.contentWindow), frame.contentWindow.Crypto !== Crypto].join('|')",
        "value: true/true/true/true/false|true/true/true/true/false|true",
    ),
}

# What Chrome's console said of the ticket's script: the error that the window heard nothing of, and the one that
# calling the window's listener threw at that depth.
CHROME_CONSOLE_OF_THE_REPORT = ["Uncaught RangeError: Maximum call stack size exceeded"] * 2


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


def _evaluate_in_a_session(page_url: str, script: str) -> tuple[Any, list[str]]:
    """Return what `script` gave on a new Page, and what reached the Session of each error that no script caught."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        return page.evaluate(wrap(script), timeout=_TIMEOUT_SECONDS), page.uncaught_errors


@pytest.mark.parametrize(("script", "chrome"), list(AT_THE_LIMIT.values()), ids=list(AT_THE_LIMIT))
def test_a_page_at_the_stack_limit_does_what_chrome_does(
    native_library: Any, page_url: str, script: str, chrome: str
) -> None:
    value, _ = _evaluate_in_a_session(page_url, script)

    assert value == chrome


@pytest.mark.parametrize(("script", "chrome"), list(IDENTITY.values()), ids=list(IDENTITY))
def test_a_factory_function_is_one_object_in_each_realm_as_in_chrome(
    native_library: Any, page_url: str, script: str, chrome: str
) -> None:
    value, _ = _evaluate_in_a_session(page_url, script)

    assert value == chrome


def test_what_the_window_heard_nothing_of_at_the_stack_limit_reaches_the_session_as_chromes_console(
    native_library: Any, page_url: str
) -> None:
    script, chrome = REPORTED_AT_THE_LIMIT

    value, uncaught = _evaluate_in_a_session(page_url, script)

    assert value == chrome
    assert uncaught == CHROME_CONSOLE_OF_THE_REPORT


def test_a_frame_inserted_at_the_stack_limit_has_its_window(native_library: Any, page_url: str) -> None:
    # Chrome 157's renderer aborts here, as V8 reports an empty handle that Blink checked (v8_initializer.cc:919, "Empty
    # MaybeLocal"). The Page goes on: the frame has its window, whose interface objects are its own.
    script = (
        "let out = 'unreached'; let caught = 0; let frame;"
        " const f = () => { try { f(); } catch { caught++; if (caught === 1) {"
        " frame = document.createElement('iframe'); document.body.append(frame); out = typeof frame.contentWindow; } } };"
        " f(); await tick(); const w = frame.contentWindow;"
        " return [out, caught, typeof w.Option, w.Option !== Option, w.document.URL,"
        " new w.Option() instanceof w.HTMLOptionElement].join('|')"
    )

    value, uncaught = _evaluate_in_a_session(page_url, script)

    assert (value, uncaught) == ("value: object|1|function|true|about:blank|true", [])


def test_the_page_program_alone_runs_the_report_at_the_stack_limit_to_its_end() -> None:
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    script, chrome = REPORTED_AT_THE_LIMIT

    result = subprocess.run(
        [Path(path), "-"],
        input=wrap(script),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stdout.removesuffix("\n")) == (0, chrome)
    assert result.stderr.splitlines() == CHROME_CONSOLE_OF_THE_REPORT
