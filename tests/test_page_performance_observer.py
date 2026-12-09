"""Tests of PerformanceObserver and its PerformanceObserverEntryList, in a window and in a dedicated worker, on a local server.

Each case is a top-level page of one origin with no favicon to fetch. Its script logs what its observers get, the errors
and the order of their callbacks against other tasks, and sets window.finished once it is done. The expected values in
tests/data/performance_observer_cases.json are what headless Chrome for Testing 157.0.8103.79 gave for the same pages,
each case in a profile of its own, the same twice: the page's log, the console's messages but for DevTools' own "Failed
to load resource" lines, and the errors that no script caught.
"""

from __future__ import annotations

import contextlib
import http.server
import json
import threading
import time
import urllib.parse
from collections.abc import Generator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_RECORD = Path(__file__).parent / "data" / "performance_observer_cases.json"

# What every case's script starts with. `names()` gives entries as type:name, with the page's origin as A.
_PRELUDE = """
window.said = [];
const log = (s) => said.push(String(s));
const names = (entries) => entries.map((e) => e.entryType + ':' + e.name.replace(location.origin, 'A')).join(',');
const json = (o) => JSON.stringify(o);
const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
const finish = (ms) => setTimeout(() => { window.finished = true; }, ms);
const afterLoad = (run) => addEventListener('load', () => setTimeout(run, 0));
"""

# The errors of the constructor and of observe(), and observe()'s warnings, which go to the console.
_ERRORS = """
afterLoad(() => {
  const attempt = (label, f) => {
    try { f(); log(label + ' ok'); } catch (e) { log(label + ' ' + e.name + ': ' + e.message); }
  };
  attempt('call', () => PerformanceObserver(() => {}));
  attempt('no callback', () => new PerformanceObserver());
  attempt('not a function', () => new PerformanceObserver({}));
  const first = new PerformanceObserver(() => log('first called'));
  attempt('no options', () => first.observe());
  attempt('empty', () => first.observe({}));
  attempt('both', () => first.observe({entryTypes: ['mark'], type: 'mark'}));
  attempt('not a dictionary', () => first.observe(1));
  attempt('threshold not finite', () => first.observe({type: 'event', durationThreshold: NaN}));
  attempt('unknown type', () => first.observe({type: 'bogus'}));
  attempt('then entryTypes', () => first.observe({entryTypes: ['mark']}));
  const second = new PerformanceObserver(() => log('second called'));
  attempt('unknown entryTypes', () => second.observe({entryTypes: ['bogus', 'taskattribution', '']}));
  attempt('entryTypes buffered', () => second.observe({entryTypes: ['mark', 'nope'], buffered: true}));
  attempt('entryTypes threshold', () => second.observe({entryTypes: ['measure'], durationThreshold: 50}));
  attempt('then type', () => second.observe({type: 'mark'}));
  attempt('entryTypes not a sequence', () => second.observe({entryTypes: 'mark'}));
  log('records ' + first.takeRecords().length + ' ' + Array.isArray(second.takeRecords()));
  log('disconnect ' + second.disconnect());
  finish(300);
});
"""

# Buffered entries: sorted by start time with what waits, and given in the order the observers began to wait. The live
# mark comes after observe(), with a time of its own, so that a list's sort puts it last however soon the page loads.
_BUFFERED = """
afterLoad(() => {
  performance.mark('late', {startTime: 5});
  performance.mark('early', {startTime: 1});
  performance.measure('span', {start: 2, end: 3});
  const marks = new PerformanceObserver((list, observer, options) =>
    log('marks ' + names(list.getEntries()) + ' ' + json(options)));
  marks.observe({type: 'mark', buffered: true});
  marks.observe({type: 'measure', buffered: true});
  const unbuffered = new PerformanceObserver((list, observer, options) =>
    log('unbuffered ' + names(list.getEntries()) + ' ' + json(options)));
  unbuffered.observe({type: 'mark'});
  performance.mark('now', {startTime: 50});
  const visibility = new PerformanceObserver((list) =>
    log('visibility ' + list.getEntries().map((e) => e.name + ' ' + e.startTime).join(',')));
  visibility.observe({type: 'visibility-state', buffered: true});
  const navigation = new PerformanceObserver((list) => log('navigation ' + names(list.getEntries())));
  navigation.observe({type: 'navigation', buffered: true});
  const resources = new PerformanceObserver(() => log('resources called'));
  resources.observe({type: 'resource', buffered: true});
  log('observed');
  finish(300);
});
"""

# The navigation's entry, which observers of its type get once the window's load event has been dispatched.
_NAVIGATION = """
const navigation = new PerformanceObserver((list, observer, options) => log('navigation ' + list.getEntries().map(
  (e) => [e.entryType, e.name === location.href, e.loadEventEnd > 0, e.duration > 0].join(' ')).join(',')
  + ' ' + json(options)));
navigation.observe({type: 'navigation'});
const buffered = new PerformanceObserver((list) =>
  log('buffered ' + list.getEntries().map((e) => e.entryType + ' ' + (e.loadEventEnd > 0)).join(',')));
buffered.observe({type: 'navigation', buffered: true});
document.addEventListener('DOMContentLoaded', () => log('DOMContentLoaded'));
addEventListener('load', () => {
  log('load');
  setTimeout(() => log('timeout after load'), 0);
  finish(300);
});
log('parsed');
"""

# Delivery: in the order the observers began to wait, not the order they registered, from a task of its own, with the
# microtasks that each callback queues after it; a callback's new entries wait for the next task.
_ORDER = """
afterLoad(() => {
  const measures = new PerformanceObserver((list, observer, options) =>
    log('measures ' + names(list.getEntries()) + ' ' + json(options)));
  const both = new PerformanceObserver((list, observer, options) => {
    log('both ' + names(list.getEntries()) + ' ' + json(options));
    if (!window.again) {
      window.again = true;
      performance.mark('from-callback');
      queueMicrotask(() => log('microtask from callback'));
    }
  });
  measures.observe({type: 'measure'});
  both.observe({entryTypes: ['mark', 'measure']});
  performance.mark('m1');
  performance.measure('me1');
  performance.mark('m2');
  queueMicrotask(() => log('microtask'));
  setTimeout(() => log('timeout'), 0);
  addEventListener('message', () => log('message'));
  postMessage('message', '*');
  log('sync end');
  finish(300);
});
"""

# droppedEntriesCount: the resource entries that went to the secondary buffer, in the first callback after each
# observe() of an observer of resources.
_DROPPED = """
afterLoad(async () => {
  performance.clearResourceTimings();
  performance.setResourceTimingBufferSize(1);
  performance.addEventListener('resourcetimingbufferfull', () => log('bufferfull'));
  for (const n of [1, 2, 3]) {
    await (await fetch('/r?n=' + n)).text();
    await wait(50);
  }
  const observer = new PerformanceObserver((list, o, options) =>
    log('observer ' + names(list.getEntries()) + ' ' + json(options)));
  observer.observe({type: 'resource', buffered: true});
  await wait(50);
  observer.observe({type: 'mark'});
  performance.mark('x');
  await wait(50);
  performance.mark('y');
  await wait(50);
  const marks = new PerformanceObserver((list, o, options) =>
    log('marks ' + names(list.getEntries()) + ' ' + json(options)));
  marks.observe({type: 'mark'});
  performance.mark('z');
  finish(300);
});
"""

# takeRecords() and disconnect().
_TAKE_RECORDS = """
afterLoad(() => {
  const observer = new PerformanceObserver((list, o, options) =>
    log('callback ' + names(list.getEntries()) + ' ' + json(options)));
  observer.observe({type: 'mark'});
  performance.mark('t1');
  performance.mark('t2');
  log('took ' + names(observer.takeRecords()));
  log('took again ' + observer.takeRecords().length);
  performance.mark('t3');
  observer.disconnect();
  performance.mark('t4');
  log('after disconnect ' + observer.takeRecords().length);
  try { observer.observe({entryTypes: ['mark']}); } catch (e) { log('entryTypes after disconnect ' + e.name); }
  observer.observe({type: 'mark'});
  performance.mark('t5');
  setTimeout(() => {
    performance.mark('t6');
    observer.disconnect();
    log('disconnected with t6 waiting');
  }, 50);
  finish(300);
});
"""

# The entry list's getters, each sorted by start time.
_ENTRY_LIST = """
afterLoad(() => {
  const observer = new PerformanceObserver((list) => {
    log('all ' + names(list.getEntries()));
    log('marks ' + names(list.getEntriesByType('mark')));
    log('unknown ' + list.getEntriesByType('bogus').length + ' ' + list.getEntriesByType('navigation').length);
    log('x ' + names(list.getEntriesByName('x')));
    log('x measure ' + names(list.getEntriesByName('x', 'measure')));
    log('x unknown ' + list.getEntriesByName('x', 'bogus').length);
    log('x undefined ' + names(list.getEntriesByName('x', undefined)));
    log('x null ' + list.getEntriesByName('x', null).length);
    log('new arrays ' + (list.getEntries() !== list.getEntries()));
    log('same entries ' + (list.getEntries()[0] === list.getEntries()[0]));
    log(Object.prototype.toString.call(list) + ' ' + list.constructor.name);
  });
  observer.observe({entryTypes: ['mark', 'measure']});
  performance.mark('x', {startTime: 3});
  performance.mark('y', {startTime: 1});
  performance.measure('x', {start: 2, end: 4});
  performance.mark('x', {startTime: 0.5});
  performance.mark('z', {startTime: 1});
  finish(300);
});
"""

# The callback's `this` and arguments, the same entry for each observer, and a callback that throws.
_CALLBACK = """
afterLoad(() => {
  addEventListener('error', (e) => log('error event ' + e.message));
  const first = new PerformanceObserver(function (list, observer, options) {
    window.entry = list.getEntries()[0];
    log('first this ' + (this === first) + ' observer ' + (observer === first) + ' arguments ' + arguments.length
        + ' options ' + (Object.getPrototypeOf(options) === Object.prototype) + ' ' + Object.keys(options)
        + ' timeline ' + (window.entry === performance.getEntriesByName('c')[0]));
    queueMicrotask(() => log('microtask from first'));
    throw new Error('thrown by first');
  });
  const second = new PerformanceObserver((list) => log('second same entry ' + (list.getEntries()[0] === window.entry)));
  first.observe({type: 'mark'});
  second.observe({type: 'mark'});
  performance.mark('c');
  finish(300);
});
"""

# The incumbent realm of a callback that runs no script of its own: the parent's, which made a frame's observer with a
# bound native function of the frame, so the message that the callback posts comes from the parent.
_INCUMBENT = """
afterLoad(() => {
  const frame = document.createElement('iframe');
  document.body.appendChild(frame);
  const inner = frame.contentWindow;
  inner.addEventListener('message', (e) => {
    log('source ' + (e.source === window ? 'parent' : e.source === inner ? 'frame' : String(e.source)));
    finish(100);
  });
  const callback = inner.Reflect.apply.bind(null, inner.postMessage, inner, ['posted', '*']);
  const observer = new inner.PerformanceObserver(callback);
  observer.observe({type: 'mark'});
  inner.performance.mark('m');
});
"""

# An observer in a dedicated worker, which observes marks, measures and resources alone.
_WORKER_SCRIPT = """
const said = [];
const names = (entries) => entries.map((e) => e.entryType + ':' + e.name.replace(location.origin, 'A')).join(',');
said.push('supported ' + PerformanceObserver.supportedEntryTypes.join(','));
performance.mark('w1');
const observer = new PerformanceObserver((list, o, options) => {
  said.push('callback ' + names(list.getEntries()) + ' ' + JSON.stringify(options) + ' ' + (o === observer));
  if (list.getEntriesByType('resource').length) {
    postMessage(said);
  }
});
observer.observe({type: 'navigation'});
observer.observe({type: 'mark', buffered: true});
observer.observe({type: 'resource'});
performance.mark('w2');
fetch('/r?n=worker').then((response) => response.text());
"""
_WORKER = """
afterLoad(() => {
  const worker = new Worker('/worker.js');
  worker.onmessage = (e) => {
    for (const line of e.data) log(line);
    finish(100);
  };
});
"""


def _terminated(first: str) -> str:
    """A worker whose first observer's callback does `first`, which runs forever until terminate() stops it.

    The window terminates the worker once the callback has said so, and the script still running 2 s later is stopped,
    as Blink's forced termination does. The batch goes on: the next observer's callback runs and says so on a
    BroadcastChannel, which the window still hears, and a microtask that the stopped callback queued runs after it.
    """
    worker = (
        "const channel = new BroadcastChannel('c');"
        f"new PerformanceObserver(() => {{ {first} }}).observe({{type: 'mark'}});"
        "new PerformanceObserver(() => channel.postMessage('second')).observe({type: 'mark'});"
        "performance.mark('x');"
    )
    return f"""
afterLoad(() => {{
  new BroadcastChannel('c').onmessage = (e) => log(e.data);
  const worker = new Worker(URL.createObjectURL(new Blob([{json.dumps(worker)}], {{type: 'text/javascript'}})));
  worker.onmessage = (e) => {{
    log(e.data);
    worker.terminate();
    finish(4000);
  }};
}});
"""


_TERMINATED_CALLBACK = _terminated(
    "Promise.resolve().then(() => channel.postMessage('micro')); postMessage('looping'); for (;;) {}"
)
_TERMINATED_MICROTASK = _terminated("Promise.resolve().then(() => { postMessage('looping'); for (;;) {} });")

# A link prefetch that the policy allows or blocks, as content-security-policy/resource-hints/ tries one: the resource
# entry that an observer gets says whether it was fetched. Its events come in any order, so the log is sorted, once the
# link's event and the entry have come and a task after them has run, by which time a violation, queued before the
# link's error, has come too.
_PREFETCH = """
afterLoad(() => {
  document.addEventListener('securitypolicyviolation', (e) => log('violation ' + e.violatedDirective + ' '
    + e.effectiveDirective + ' ' + e.blockedURI.replace(location.origin, 'A')));
  let waiting = 2;
  const came = () => {
    if (--waiting === 0) setTimeout(() => { said.sort(); window.finished = true; });
  };
  const link = document.createElement('link');
  link.rel = 'prefetch';
  link.href = '/r?n=prefetch&cors=1';
  link.crossOrigin = 'anonymous';
  link.onload = () => { log('link load'); came(); };
  link.onerror = () => { log('link error'); came(); };
  const observer = new PerformanceObserver((list) => {
    for (const e of list.getEntriesByName(link.href)) {
      log('entry ' + e.initiatorType + ' ' + (e.requestStart > 0) + ' ' + (e.decodedBodySize > 0) + ' '
          + e.responseStatus);
      came();
    }
  });
  observer.observe({entryTypes: ['resource']});
  document.head.appendChild(link);
});
"""

_POLICIES = {
    "": "",
    "allowed": "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'self' 'unsafe-inline'\">",
    "blocked": "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; script-src 'unsafe-inline'\">",
}
# Each case's policy, which a meta element in its head gives, and its script.
CASES: dict[str, tuple[str, str]] = {
    "errors": ("", _ERRORS),
    "buffered": ("", _BUFFERED),
    "navigation": ("", _NAVIGATION),
    "order": ("", _ORDER),
    "dropped": ("", _DROPPED),
    "take-records": ("", _TAKE_RECORDS),
    "entry-list": ("", _ENTRY_LIST),
    "callback": ("", _CALLBACK),
    "incumbent": ("", _INCUMBENT),
    "worker": ("", _WORKER),
    "terminated-callback": ("", _TERMINATED_CALLBACK),
    "terminated-microtask": ("", _TERMINATED_MICROTASK),
    "prefetch-allowed": ("allowed", _PREFETCH),
    "prefetch-blocked": ("blocked", _PREFETCH),
}


# Observers of the types that a Page never makes, buffered and not, for the test of their silence.
_NEVER_MADE = """<!DOCTYPE html><script>
window.said = [];
const types = ['paint', 'largest-contentful-paint', 'event', 'first-input', 'layout-shift', 'longtask',
               'long-animation-frame', 'element', 'soft-navigation', 'interaction-contentful-paint'];
for (const type of types) {
  new PerformanceObserver(() => said.push(type)).observe({type, buffered: true});
}
new PerformanceObserver(() => said.push('entryTypes')).observe({entryTypes: types});
window.supported = types.filter((type) => PerformanceObserver.supportedEntryTypes.includes(type));
addEventListener('load', () => setTimeout(() => { window.finished = true; }, 500));
</script>"""


def page_of(name: str) -> bytes:
    """The page of the case `name`, whose icon is a data: URL, which nothing fetches, so that no favicon's entry comes."""
    policy, script = CASES[name]
    return (
        f'<!DOCTYPE html><head><link rel="icon" href="data:,">{_POLICIES[policy]}</head>'
        f"<body><script>{_PRELUDE}{script}</script></body>"
    ).encode()


def normal_record(said: list[str], console: list[tuple[str, str]], uncaught: list[str]) -> dict[str, list[str]]:
    """What a case gave, in the form that tests/data/performance_observer_cases.json keeps.

    Args:
        said: What the page logged.
        console: The level and the text of each console message.
        uncaught: What a console says of each error that no script caught.
    """
    return {
        "said": said,
        "console": sorted(
            f"{level}: {text}" for level, text in console if not text.startswith("Failed to load resource")
        ),
        "uncaught": uncaught,
    }


class Server(QuietServer):
    """Serves the cases, their resources and the worker's script at 127.0.0.1."""

    def __init__(self) -> None:
        super().__init__(("127.0.0.1", 0), _Handler)
        self.origin = f"127.0.0.1:{self.server_port}"

    def clean(self, text: str) -> str:
        return text.replace(self.origin, "{A}")


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        url = urllib.parse.urlsplit(self.path)
        query = {key: values[0] for key, values in urllib.parse.parse_qs(url.query).items()}
        status, body = 200, b""
        lines: list[tuple[str, str]] = []
        if url.path == "/case":
            lines.append(("Content-Type", "text/html"))
            body = page_of(url.query)
        elif url.path == "/never-made":
            lines.append(("Content-Type", "text/html"))
            body = _NEVER_MADE.encode()
        elif url.path == "/worker.js":
            lines.append(("Content-Type", "text/javascript"))
            body = _WORKER_SCRIPT.encode()
        elif url.path == "/r":
            lines.append(("Content-Type", "text/plain"))
            if "cors" in query:
                # As the prefetch helper of content-security-policy/ serves its resource.
                lines.append(("Cache-Control", "max-age=604800"))
                lines.append(("Access-Control-Allow-Origin", "*"))
                lines.append(("Timing-Allow-Origin", "*"))
            body = b"resource"
        else:
            status = 404
        self.send_response(status)
        for name, value in lines:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@contextlib.contextmanager
def _page(path: str) -> Generator[tuple[mitto.Session, Any, Server]]:
    """Open `path` of a new server, and give the Session, the Page and the server once the page has finished."""
    server = Server()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        with (
            mitto.Session() as session,
            session._open_page(f"http://{server.origin}{path}", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            deadline = time.monotonic() + _TIMEOUT_SECONDS
            while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
                assert time.monotonic() < deadline
                time.sleep(0.05)
            yield session, page, server
    finally:
        server.shutdown()
        server.server_close()


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", list(CASES))
def test_an_observer_gets_the_timeline_s_entries_as_chrome_s_does(name: str) -> None:
    with _page(f"/case?{name}") as (_, page, server):
        said = [server.clean(line) for line in page.evaluate("said", timeout=_TIMEOUT_SECONDS)]
        console = [(message.level, server.clean(message.text)) for message in page.console_messages]
        uncaught = [server.clean(text) for text in page.uncaught_errors]
    assert normal_record(said, console, uncaught) == json.loads(_RECORD.read_text(encoding="utf-8"))["record"][name]


@pytest.mark.usefixtures("page_program")
def test_an_observer_of_a_type_that_a_page_never_makes_gets_nothing_though_the_type_is_supported() -> None:
    # A Page paints nothing and takes no input, so Chrome's paint, input, layout and long task entries never come.
    with _page("/never-made") as (_, page, _):
        assert page.evaluate("said", timeout=_TIMEOUT_SECONDS) == []
        assert len(page.evaluate("supported", timeout=_TIMEOUT_SECONDS)) == 10
        assert page.console_messages == []
