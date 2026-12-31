"""Tests of a Page's session history within a document: pushState() and replaceState(), state, length and
scrollRestoration, back(), forward() and go(), and the Navigation API's entries and traversals, as Chrome 157 gives
them. Each expected value is what Chrome for Testing 157.0.8103.79 gave for the same script in a new tab.

A local server serves each page. Each test goes through both APIs, and needs a native library with the Page program
beside it, as CI's native job installs it on every Host.
"""

import json
import threading
import time
from collections.abc import Callable, Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page, PageNavigation, PagePopup
from tests.page_server import HTML, TIMEOUT_SECONDS, RecordingServer, Route, png, without_favicon

pytestmark = pytest.mark.usefixtures("both_apis")


_NO_STORE = [("Cache-Control", "no-store")]
# A resource whose response says no-store, which keeps a no-store page whose script fetches it out of the back/forward
# cache, as in Chrome. The runs of Chrome that gave the traversal tests' values kept their no-store pages out so, through
# a favicon of no-store, which Chrome's renderer fetches as a script's request.
_KEPT_OUT = "/kept-out"


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as page_server:
        page_server.route(_KEPT_OUT, b"", "text/plain", _NO_STORE)
        yield page_server


def _kept_out(script: str) -> str:
    """Return a script that runs `script` once a fetch() of the page has had the response of no-store."""
    return f"fetch('{_KEPT_OUT}').then(r => r.text()).then(() => (0, eval)({json.dumps(script)}))"


def _skip_without_page_program() -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session through each API in turn, or skip if no Page program lies beside the library."""
    _skip_without_page_program()
    with mitto.Session() as session:
        yield session


@pytest.fixture
def cached_session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session that keeps a cache in memory, as Chrome always has one, through each API in turn."""
    _skip_without_page_program()
    with mitto.Session(cache="memory") as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _next(page: Page | PagePopup) -> PageNavigation:
    return page.wait_for_navigation(timeout=TIMEOUT_SECONDS)


def _next_document(page: Page) -> PageNavigation:
    """Return the next navigation to another document, past those within the document before it."""
    while (navigation := _next(page)).same_document:
        pass
    return navigation


def test_push_state_and_replace_state_change_the_entry_at_once(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>History</title>")
    script = """(() => {
      const r = [history.length, history.state];
      history.pushState(1, '', '?a');
      r.push(location.search, history.state, history.length);
      const pushed = history.state;
      r.push(history.state === pushed);
      history.replaceState({x: 2}, '', '#b');
      r.push(location.href.endsWith('?a#b'), JSON.stringify(history.state), history.length,
             history.state === history.state);
      history.replaceState(null, '', '');
      r.push(location.href.endsWith('?a#b'), history.state);
      history.pushState(null, '', ' ');
      r.push(location.hash, location.search);
      return r;
    })()"""

    with _open_page(session, url) as page:
        # The URL, the state and the length change before each call returns, and history.state gives the same
        # object until the state changes. A URL of white space is the document's without its fragment.
        assert page.evaluate(script) == [1, None, "?a", 1, 2, True, True, '{"x":2}', 2, True, True, None, "", "?a"]
        # The Session hears of each new URL, as a navigation within the document.
        assert _next(page) == PageNavigation(url=url + "?a", status=0, same_document=True)
        assert _next(page) == PageNavigation(url=url + "?a#b", status=0, same_document=True)
        assert _next(page) == PageNavigation(url=url + "?a#b", status=0, same_document=True)
        assert _next(page) == PageNavigation(url=url + "?a", status=0, same_document=True)
        assert page.url == url + "?a"
    assert without_favicon(server.paths()) == ["/"]


def test_a_request_after_push_state_names_the_new_url(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/a", "<title>Referer</title>")
    server.route("/one", b"1", "text/plain")
    server.route("/two", b"2", "text/plain")
    script = """(async () => {
      history.pushState(null, '', '/pushed?x#f');
      await fetch('/one');
      history.replaceState(null, '', '/replaced');
      await fetch('/two');
      return 0;
    })()"""

    with _open_page(session, url) as page:
        # The Session hears each URL that the history API gives the document, which its requests then name.
        page.evaluate(script)
        referers = [
            {name.lower(): value for name, value in headers}.get("referer")
            for path in ("/one", "/two")
            for headers in server.headers_of(path)
        ]
        assert referers == [server.url("/pushed?x"), server.url("/replaced")]


def test_push_state_refuses_what_chrome_refuses(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/errors", "<title>Errors</title>")
    script = """(() => {
      const r = [];
      for (const f of [
        () => history.pushState(1, '', 'http://www.example.com/test.html'),
        () => history.replaceState(() => 1, ''),
        () => history.pushState(1, '', 'http://['),
        () => history.pushState(1),
        () => navigation.updateCurrentEntry({state: () => 1}),
      ]) {
        try { f(); r.push('none'); } catch (e) { r.push(e.name + ': ' + e.message); }
      }
      return [r, history.length];
    })()"""

    with _open_page(session, url) as page:
        assert page.evaluate(script) == [
            [
                "SecurityError: Failed to execute 'pushState' on 'History': A history state object with URL "
                f"'http://www.example.com/test.html' cannot be created in a document with origin '{server.origin}' "
                f"and URL '{url}'.",
                "DataCloneError: Failed to execute 'replaceState' on 'History': () => 1 could not be cloned.",
                "SecurityError: Failed to execute 'pushState' on 'History': A history state object with URL "
                f"'http://[/' cannot be created in a document with origin '{server.origin}' and URL '{url}'.",
                "TypeError: Failed to execute 'pushState' on 'History': 2 arguments required, but only 1 present.",
                "DataCloneError: Failed to execute 'updateCurrentEntry' on 'Navigation': () => 1 could not be cloned.",
            ],
            1,
        ]


def test_back_traverses_within_the_document_from_a_later_task(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Traverse</title>")
    script = """new Promise(resolve => {
      const seen = [];
      navigation.addEventListener('navigate', e => seen.push(`navigate ${e.navigationType} ${e.cancelable} `
        + `${e.canIntercept} ${e.hashChange} ${e.destination.sameDocument} ${e.destination.index} `
        + `${JSON.stringify(e.destination.getState())}`));
      navigation.addEventListener('currententrychange', e =>
        seen.push(`currententrychange ${e.from.index} ${navigation.currentEntry.index}`));
      navigation.addEventListener('navigatesuccess', () => seen.push('navigatesuccess'));
      addEventListener('popstate', e => seen.push(`popstate ${JSON.stringify(e.state)} ${e.state === history.state} `
        + `${location.hash} ${e.bubbles} ${e.cancelable}`));
      addEventListener('hashchange', e => {
        seen.push(`hashchange ${new URL(e.oldURL).hash} ${new URL(e.newURL).hash}`);
        setTimeout(() => resolve(seen), 50);
      });
      history.pushState({s: 1}, '', '#one');
      history.pushState({s: 2}, '', '#two');
      history.back();
      seen.push(`after back ${location.hash} ${history.length} ${JSON.stringify(history.state)}`);
    })"""

    with _open_page(session, url) as page:
        # Nothing moves until a later task, which runs the navigate event, the commit with its entry's state, then
        # popstate with the object that history.state gives, and hashchange from a task after it.
        assert page.evaluate(script) == [
            "navigate push true true false true -1 undefined",
            "currententrychange 0 1",
            "navigate push true true false true -1 undefined",
            "currententrychange 1 2",
            'after back #two 3 {"s":2}',
            "navigatesuccess",
            "navigate traverse true true true true 1 undefined",
            "currententrychange 2 1",
            "navigatesuccess",
            'popstate {"s":1} true #one false false',
            "hashchange #two #one",
        ]
        assert page.evaluate("[history.length, navigation.currentEntry.index, navigation.canGoForward]") == [
            3,
            1,
            True,
        ]


def test_what_runs_after_a_traversal_counts_from_its_entry(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>After</title>")
    script = """(async () => {
      const r = [];
      history.pushState({x: 1}, '');
      await new Promise(resolve => { addEventListener('popstate', resolve, {once: true}); history.back(); });
      r.push(history.state?.x ?? null, history.length);
      history.pushState({x: 2}, '');
      const key = navigation.entries()[0].key;
      await new Promise(resolve => { addEventListener('popstate', resolve, {once: true}); history.back(); });
      r.push(history.state?.x ?? null, history.length, navigation.currentEntry.index);
      history.pushState({x: 3}, '');
      r.push(await navigation.traverseTo(key).finished.then(e => 'traversed ' + e.index, e => e.name));
      r.push(history.state?.x ?? null);
      return r;
    })()"""

    with _open_page(session, url) as page:
        # The microtasks of a traversal's popstate run once it has committed, so a back() or traverseTo() there
        # counts from the entry that it went to, as WPT's back-pushstate-back-history-state does.
        assert page.evaluate(script) == [None, 2, None, 2, 0, "traversed 0", None]


def test_each_go_goes_from_where_the_one_before_it_went(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Go</title>")
    script = """new Promise(resolve => {
      location.hash = 'foo';
      location.hash = 'bar';
      location.hash = 'baz';
      const seen = [];
      let count = 0;
      addEventListener('hashchange', e => {
        count += 1;
        if (count <= 3) return;
        seen.push(new URL(e.newURL).hash);
        if (count == 5) setTimeout(() => resolve([seen, location.hash, history.length]), 50);
      });
      setTimeout(() => {
        history.go(-2);
        seen.push('now ' + location.hash);
        history.go(-1);
      }, 0);
    })"""

    with _open_page(session, url) as page:
        assert page.evaluate(script) == [["now #baz", "#foo", ""], "", 4]
        # Past the ends, go() does nothing.
        assert (
            page.evaluate("history.go(-1); history.go(10); new Promise(r => setTimeout(() => r(location.hash), 50))")
            == ""
        )


# Logs a traversal's events, and those of the page's tasks beside it, as run() has the page's own entry and those of #1
# and #2, and a child frame.
_LOGGED_PAGE = """<!doctype html><title>Logged</title><body><script>
  const log = [];
  const post = name => {
    const channel = new MessageChannel();
    channel.port1.onmessage = () => log.push(name);
    channel.port2.postMessage(0);
  };
  const run = async (ask, events) => {
    const wait = ms => new Promise(resolve => setTimeout(resolve, ms));
    addEventListener('popstate', () => log.push('popstate ' + location.hash));
    addEventListener('hashchange', event =>
      log.push(`hashchange ${new URL(event.oldURL).hash} ${new URL(event.newURL).hash}`));
    history.pushState(1, '', '#1');
    history.pushState(2, '', '#2');
    const child = document.body.appendChild(document.createElement('iframe'));
    child.onload = () => log.push('load of the child');
    await wait(0);
    setTimeout(Function('child', ask), 0, child);
    while (log.length < events) await wait(10);
    await wait(50);
    return [log, location.hash, navigation.entries().map(entry => new URL(entry.url).hash)];
  };
</script>"""
_LOGGED_ASKS = {
    # A change of the document's own URL is no ask, and its hashchange comes before the traversal.
    "a fragment": (
        "history.back(); location.hash = '#x';",
        ["popstate #x", "hashchange #2 #x", "popstate #1", "hashchange #x #1"],
        ("#1", ["", "#1", "#2", "#x"]),
    ),
    "pushState()": (
        "history.back(); history.pushState(9, '', '#p');",
        ["popstate #1", "hashchange #p #1"],
        ("#1", ["", "#1", "#2", "#p"]),
    ),
    "a message": (
        "history.back(); post('message');",
        ["message", "popstate #1", "hashchange #2 #1"],
        ("#1", ["", "#1", "#2"]),
    ),
    "traverseTo()": (
        "navigation.traverseTo(navigation.entries()[1].key); location.hash = '#x';",
        ["popstate #x", "hashchange #2 #x", "popstate #1", "hashchange #x #1"],
        ("#1", ["", "#1", "#2", "#x"]),
    ),
    # The next ask comes behind what the one before queued.
    "two traversals": (
        "history.back(); post('message'); history.back();",
        ["message", "popstate #1", "hashchange #2 #1", "popstate ", "hashchange #1 "],
        ("", ["", "#1", "#2"]),
    ),
    # A traversal that a later task asks for comes behind what a task that waited before it queues, as the first one does.
    # The task takes 20 ms, for which the first one's answer waits in Chrome.
    "a traversal of a later task": (
        """history.back();
        const turn = then => {
          const channel = new MessageChannel();
          channel.port1.onmessage = then;
          channel.port2.postMessage(0);
        };
        turn(() => {
          for (const end = performance.now() + 20; performance.now() < end;);
          turn(() => { log.push('message'); post('message of the message'); });
          history.back();
        });""",
        [
            "popstate #1",
            "message",
            "hashchange #2 #1",
            "message of the message",
            "popstate ",
            "hashchange #1 ",
        ],
        ("", ["", "#1", "#2"]),
    ),
    "a fragment between two traversals": (
        "history.back(); location.hash = '#x'; history.back();",
        [
            "popstate #x",
            "hashchange #2 #x",
            "popstate #1",
            "hashchange #x #1",
            "popstate #2",
            "hashchange #1 #2",
        ],
        ("#2", ["", "#1", "#2", "#x"]),
    ),
    "a frame's about:blank": (
        "history.back(); child.contentWindow.location.replace('about:blank?x');",
        ["popstate #1", "hashchange #2 #1", "load of the child"],
        ("#1", ["", "#1", "#2"]),
    ),
    "a frame's data: URL": (
        "history.back(); child.src = 'data:text/html,x';",
        ["popstate #1", "hashchange #2 #1", "load of the child"],
        ("#1", ["", "#1", "#2"]),
    ),
    "a frame's about:blank before": (
        "child.contentWindow.location.replace('about:blank?x'); history.back();",
        ["load of the child", "popstate #1", "hashchange #2 #1"],
        ("#1", ["", "#1", "#2"]),
    ),
}


@pytest.mark.parametrize(("ask", "events", "end"), _LOGGED_ASKS.values(), ids=_LOGGED_ASKS)
def test_what_a_page_asks_for_beside_a_traversal_keeps_its_order(
    session: mitto.Session, server: RecordingServer, ask: str, events: list[str], end: tuple[str, list[str]]
) -> None:
    url = server.page("/", "<title>Order</title>")
    server.page("/logged", _LOGGED_PAGE)
    script = """(async () => {
      const frame = document.createElement('iframe');
      const loaded = new Promise(resolve => { frame.onload = resolve; });
      frame.src = '/logged';
      document.body.append(frame);
      await loaded;
      return await frame.contentWindow.eval('run')(ASK, EVENTS);
    })()"""

    with _open_page(session, url) as page:
        # As in Chrome for Testing 157, each in a frame, 10 times out of 10, and that of a later task 19 out of 20.
        ran = script.replace("ASK", json.dumps(ask)).replace("EVENTS", str(len(events)))
        assert page.evaluate(ran, timeout=TIMEOUT_SECONDS) == [events, *end]


_FAR_PAGE = """<!doctype html><title>Far</title><body><script>
  const log = [];
  addEventListener('popstate', () => log.push('popstate ' + location.hash));
  addEventListener('hashchange', event =>
    log.push(`hashchange ${new URL(event.oldURL).hash} ${new URL(event.newURL).hash}`));
  addEventListener('message', event => {
    const entries = navigation.entries().map(entry => new URL(entry.url).hash);
    event.source.postMessage([log, location.hash, entries], '*');
  });
</script>"""
# Makes a frame of URL, `far`, which read() asks for its log, its fragment and those of its entries, and reached() asks
# until the log has so many events.
_FAR_FRAME = """(async () => {
  window.frame = document.createElement('iframe');
  const loaded = new Promise(resolve => { frame.onload = resolve; });
  frame.src = URL;
  document.body.append(frame);
  await loaded;
  window.far = frame.contentWindow;
  window.read = () => new Promise(resolve => {
    addEventListener('message', event => resolve(event.data), {once: true});
    far.postMessage(0, '*');
  });
  window.reached = async count => {
    let last;
    while ((last = await read())[0].length < count) await new Promise(resolve => setTimeout(resolve, 10));
    return last;
  };
})()"""


def _open_far_frame(page: Page, server: RecordingServer, path: str) -> str:
    """Open a frame of `path` that is in another process in Chrome, and return its URL: localhost is another site than
    127.0.0.1."""
    far = server.page(path, _FAR_PAGE, _NO_STORE).replace("127.0.0.1", "localhost")
    page.evaluate(_FAR_FRAME.replace("URL", json.dumps(far)), timeout=TIMEOUT_SECONDS)
    return far


@pytest.mark.parametrize(
    ("ask", "entries", "events", "end"),
    [
        (
            "history.back(); far.location = url + '#x';",
            ["#1", "#2"],
            ["popstate #1", "hashchange #2 #1", "popstate #x", "hashchange #1 #x"],
            ("#x", ["", "#1", "#x"]),
        ),
        (
            "far.location = url + '#x'; history.back();",
            ["#1", "#2"],
            ["popstate #x", "hashchange #2 #x", "popstate #1", "hashchange #x #1"],
            ("#1", ["", "#1", "#2", "#x"]),
        ),
        # The second traversal counts from the entry that the history was at, as Chrome's browser drops the pending one.
        (
            "history.back(); far.location = url + '#x'; history.back();",
            ["#1", "#2", "#3"],
            [
                "popstate #2",
                "hashchange #3 #2",
                "popstate #x",
                "hashchange #2 #x",
                "popstate #2",
                "hashchange #x #2",
            ],
            ("#2", ["", "#1", "#2", "#x"]),
        ),
    ],
    ids=["after", "before", "between"],
)
def test_a_fragment_of_a_frame_of_another_process_keeps_its_order_beside_a_traversal(
    session: mitto.Session,
    server: RecordingServer,
    ask: str,
    entries: list[str],
    events: list[str],
    end: tuple[str, list[str]],
) -> None:
    url = server.page("/", "<title>Order</title>")

    with _open_page(session, url) as page:
        far = _open_far_frame(page, server, "/far")
        for number, fragment in enumerate(entries):
            script = f"far.location = {json.dumps(far + fragment)}; reached({2 * number + 2}).then(() => 0)"
            page.evaluate(script, timeout=TIMEOUT_SECONDS)
        before = 2 * len(entries)
        # As in Chrome for Testing 157, 20 times out of 20 each.
        assert page.evaluate(
            f"setTimeout(Function('url', {json.dumps(ask)}), 0, {json.dumps(far)});"
            f" reached({before + len(events)}).then(([log, ...end]) => [log.slice({before}), ...end])",
            timeout=TIMEOUT_SECONDS,
        ) == [events, *end]


# Asks for a traversal from a timer that runs before the parse ends: the script runs for longer than the parser's budget
# of 10 ms, so the parser yields after it, and, as the document's body had ended while the parser waited for the script
# before, it ends the parse from a second task, which the first one queues.
_PARSED_PAGE = """<!doctype html><title>Parsed</title><body><a id=fragment></a><script src="/held.js"></script><script>
  const log = [];
  const post = name => {
    const channel = new MessageChannel();
    channel.port1.onmessage = () => log.push(name);
    channel.port2.postMessage(0);
  };
  for (const type of ['popstate', 'hashchange', 'DOMContentLoaded', 'load']) {
    addEventListener(type, () => log.push(type));
  }
  ENTRY
  history.pushState(null, '', '#done');
  setTimeout(() => {
    log.push('timeout ' + document.readyState);
    post('message before');
    ASK
    post('message after');
  }, 0);
  const start = performance.now();
  while (performance.now() - start < 15);
</script><p>end"""


@pytest.mark.parametrize(
    "ask",
    ["history.back();", "navigation.traverseTo(navigation.entries().at(-2).key);"],
    ids=["back()", "traverseTo()"],
)
@pytest.mark.parametrize("entry", ["", "location.hash = '#fragment';"], ids=["the document", "a fragment"])
def test_a_traversal_comes_after_the_end_of_a_parse_that_is_queued(
    session: mitto.Session, server: RecordingServer, entry: str, ask: str
) -> None:
    url = server.page("/", "<title>Parse</title>")
    held = threading.Event()
    server.routes["/held.js"] = Route(b"", headers=[("Content-Type", "text/javascript")], hold=held)
    server.page("/parsed", _PARSED_PAGE.replace("ENTRY", entry).replace("ASK", ask))
    # The entry's own events, as the document goes to the fragment.
    before = ["popstate", "hashchange"] if entry else []

    with _open_page(session, url) as page:
        page.evaluate(
            "window.frame = document.createElement('iframe'); frame.src = '/parsed'; document.body.append(frame); 0"
        )
        assert server.wait_for_path("/held.js")
        # The document's body has ended before the script comes.
        assert page.evaluate(
            "new Promise(resolve => { const look = () => frame.contentWindow.performance.timing.responseEnd"
            " ? resolve(frame.contentDocument.readyState) : setTimeout(look, 5); look(); })",
            timeout=TIMEOUT_SECONDS,
        ) == ("loading")
        held.set()
        # As in Chrome for Testing 157, in a frame, 50 times out of 50. The log is there once the script has run.
        assert page.evaluate(
            "new Promise(resolve => { const look = () => {"
            " const log = frame.contentWindow.eval('typeof log == `undefined` ? [] : log');"
            " const last = log.lastIndexOf('hashchange'); log.includes('load') && last > log.indexOf('timeout loading')"
            " && last > log.lastIndexOf('popstate') ? resolve(log) : setTimeout(look, 10); }; look(); })",
            timeout=TIMEOUT_SECONDS,
        ) == [
            *before,
            "timeout loading",
            "message before",
            "message after",
            "DOMContentLoaded",
            "load",
            "popstate",
            "hashchange",
        ]


def test_a_traversal_goes_to_the_entry_it_asked_for_when_it_asked(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Asked</title>")
    script = """new Promise(resolve => {
      location.hash = '#1';
      location.hash = '#2';
      const anchor = document.createElement('a');
      anchor.href = '#3';
      anchor.onclick = () => history.back();
      const seen = [];
      onpopstate = () => {
        seen.push(location.hash);
        if (seen.length == 2) resolve([seen, location.hash, history.length]);
      };
      anchor.click();
    })"""

    with _open_page(session, url) as page:
        # back() asks for the entry before #2, and the link's navigation to #3, which commits before the traversal
        # runs, does not change which.
        assert page.evaluate(script) == [["#3", "#1"], "#1", 4]


def test_a_traversal_within_the_document_stops_a_waiting_navigation(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/a", "<title>Waiting</title>")
    held = threading.Event()
    server.routes["/slow"] = Route(b"<title>Slow</title>", headers=[("Content-Type", HTML)], hold=held)
    script = """window.marker = 1;
      history.pushState(null, '', '#x');
      location.href = '/slow';
      history.back();
      new Promise(r => setTimeout(() => r([location.href, history.length, window.marker]), 300))"""

    with _open_page(session, url) as page:
        # back() goes to the first entry, and its history navigation takes the place of the navigation that waits for
        # its response, as FrameTreeNode::TakeNavigationRequest() resets it: Chrome for Testing 157.0.8103.79 stayed at
        # /a and never committed /slow, the same twice.
        assert page.evaluate(script) == [url, 2, 1]
        with pytest.raises(mitto.RequestError, match="ERR_ABORTED"):
            _next_document(page)
        held.set()
        assert page.url == url
        assert page.evaluate("[history.length, navigation.entries().map(e => new URL(e.url).pathname)]") == [
            2,
            ["/a", "/a"],
        ]


def test_go_with_no_offset_reloads(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Reload</title>")

    with _open_page(session, url) as page:
        page.evaluate("history.go()")
        assert _next(page) == PageNavigation(url=url, status=200)
    # A reload validates what the cache holds.
    first, reloaded = server.headers_of("/")
    assert "Cache-Control" not in dict(first)
    assert dict(reloaded)["Cache-Control"] == "max-age=0"


def test_the_session_history_keeps_50_entries(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Cap</title>")
    script = """new Promise(resolve => {
      for (let i = 0; i < 60; i++) history.pushState(i, '', '?' + i);
      const r = [history.length, navigation.entries().length, navigation.currentEntry.index];
      setTimeout(() => {
        r.push(history.length, navigation.entries().length, navigation.currentEntry.index,
               navigation.entries()[0].url.split('?')[1]);
        resolve(r);
      }, 300);
    })"""

    with _open_page(session, url) as page:
        # history.length counts 50 at once, and the Navigation API drops the oldest entries once the session history
        # tells it, from a later task.
        assert page.evaluate(script) == [50, 61, 60, 50, 50, 49, "10"]


def test_scroll_restoration_belongs_to_each_entry(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Scroll</title>")
    script = """new Promise(resolve => {
      const r = [history.scrollRestoration];
      history.scrollRestoration = 'manual';
      history.pushState(1, '', '#1');
      r.push(history.scrollRestoration);
      history.scrollRestoration = 'auto';
      history.pushState(2, '', '#2');
      r.push(history.scrollRestoration);
      history.scrollRestoration = 'nonsense';
      r.push(history.scrollRestoration);
      history.scrollRestoration = 'manual';
      addEventListener('popstate', () => { r.push(history.scrollRestoration); history.forward(); }, {once: true});
      addEventListener('hashchange', () => {
        addEventListener('popstate', () => { r.push(history.scrollRestoration); resolve(r); }, {once: true});
      }, {once: true});
      history.back();
    })"""

    with _open_page(session, url) as page:
        # A new entry within the document takes the one before it's, a value that is none of the enumeration's does
        # nothing but warn, as Blink's bindings do, and a traversal reads its entry's own.
        assert page.evaluate(script) == ["auto", "manual", "auto", "auto", "auto", "manual"]
        assert page.console_messages == [
            _native.ConsoleMessage(
                level="warning",
                text="The provided value 'nonsense' is not a valid enum value of type ScrollRestoration.",
            )
        ]


def test_the_navigation_api_traverses_within_the_document(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Navigation</title>")
    script = """(async () => {
      const r = [];
      history.pushState(null, '', '#a');
      history.pushState(null, '', '#b');
      navigation.addEventListener('navigate', e => r.push('navigate ' + e.navigationType + ' ' + e.info),
                                  {once: true});
      const res = navigation.back({info: 'x'});
      r.push('sync ' + location.hash);
      const c = await res.committed;
      r.push('committed ' + c.url.split('#')[1] + ' ' + c.index);
      const f = await res.finished;
      r.push('finished ' + (f === c));
      try { await navigation.traverseTo('nope').finished; } catch (e) { r.push(e.name + ': ' + e.message); }
      const cur = await navigation.traverseTo(navigation.currentEntry.key).finished;
      r.push('same ' + (cur === navigation.currentEntry));
      navigation.addEventListener('currententrychange',
        e => r.push('cec ' + (e.from === navigation.currentEntry) + ' ' + e.navigationType), {once: true});
      navigation.updateCurrentEntry({state: {n: 1}});
      r.push(JSON.stringify(navigation.currentEntry.getState()));
      const two = navigation.forward();
      const again = navigation.forward();
      r.push('same result ' + (two.finished === again.finished));
      await two.finished;
      r.push('forward ' + location.hash + ' ' + JSON.stringify(navigation.entries()[1].getState()));
      try { await navigation.forward().finished; } catch (e) { r.push(e.name + ': ' + e.message); }
      return r;
    })()"""

    with _open_page(session, url) as page:
        assert page.evaluate(script) == [
            "sync #b",
            "navigate traverse x",
            "committed a 1",
            "finished true",
            "InvalidStateError: Invalid key",
            "same true",
            "cec true null",
            '{"n":1}',
            "same result true",
            'forward #b {"n":1}',
            "InvalidStateError: Cannot go forward",
        ]


def test_canceling_the_navigate_event_of_a_traversal_keeps_the_entry(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Cancel</title>")
    script = """new Promise(resolve => {
      const r = [];
      history.pushState(null, '', '#a');
      navigation.addEventListener('navigate', e => {
        r.push('navigate ' + e.navigationType + ' ' + e.cancelable);
        e.preventDefault();
      }, {once: true});
      navigation.addEventListener('navigateerror', e => r.push('navigateerror ' + e.error.name));
      addEventListener('popstate', () => r.push('popstate'));
      navigation.back().finished.catch(e => r.push('finished ' + e.name + ': ' + e.message));
      setTimeout(() => { r.push(location.hash, navigation.currentEntry.index, history.length); resolve(r); }, 200);
    })"""

    with _open_page(session, url) as page:
        assert page.evaluate(script) == [
            "navigate traverse true",
            "navigateerror AbortError",
            "finished AbortError: Navigation was aborted",
            "#a",
            1,
            2,
        ]


def test_a_traverse_to_the_entry_that_a_traversal_goes_to_finds_no_entry(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Pending</title>")
    script = """(async () => {
      const r = [];
      const settle = p => p.then(() => 'fulfilled', e => 'rejected ' + e.name);
      history.pushState(null, '', '#a');
      let inner;
      navigation.addEventListener('navigate', e => {
        r.push('navigate ' + e.navigationType + ' ' + new URL(e.destination.url).hash);
        if (!inner) inner = navigation.traverseTo(e.destination.key);
      });
      history.back();
      await new Promise(resolve => setTimeout(resolve, 100));
      r.push(await settle(inner.committed), await settle(inner.finished), location.hash, navigation.currentEntry.index);
      return r;
    })()"""

    with _open_page(session, url) as page:
        # Chrome's controller looks for the key from the entry that the traversal goes to, which it leaves out, as
        # it does the current entry, so the traverseTo() that its navigate event's listener calls finds none.
        assert page.evaluate(script) == [
            "navigate traverse ",
            "rejected InvalidStateError",
            "rejected InvalidStateError",
            "",
            0,
        ]


def test_a_traversal_whose_entry_a_listener_drops_goes_nowhere(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Dropped</title>")
    script = """(async () => {
      const r = [];
      const settle = p => p.then(() => 'fulfilled', e => 'rejected ' + e.name);
      history.pushState(null, '', '#1');
      await new Promise(res => { addEventListener('popstate', res, {once: true}); history.back(); });
      navigation.addEventListener('navigate', e => {
        r.push('navigate ' + e.navigationType + ' ' + new URL(e.destination.url).hash);
        if (e.navigationType == 'replace') e.intercept({handler: () => new Promise(() => {})});
      });
      const first = navigation.navigate('#2', {history: 'replace'});
      first.committed.catch(() => {});
      first.finished.catch(() => {});
      navigation.addEventListener('navigateerror', e => {
        r.push('navigateerror ' + e.error.name);
        history.pushState(null, '', '#3');
      }, {once: true});
      addEventListener('popstate', () => r.push('popstate ' + location.hash));
      const result = navigation.forward();
      r.push(await settle(result.committed), await settle(result.finished));
      await new Promise(res => setTimeout(res, 200));
      r.push(location.hash, navigation.currentEntry.index, navigation.entries().map(e => new URL(e.url).hash));
      return r;
    })()"""

    with _open_page(session, url) as page:
        # The traversal aborts the navigation that its handler holds, whose navigateerror listener pushes an entry in
        # place of the one that the traversal goes to, which then goes nowhere. history.length is 2 here, where
        # Chrome's renderer copy of it gives 3, as it has taken the traversal's offset before the push.
        assert page.evaluate(script) == [
            "navigate replace #2",
            "navigateerror AbortError",
            "navigate push #3",
            "rejected AbortError",
            "rejected AbortError",
            "#3",
            1,
            ["#2", "#3"],
        ]


def test_update_current_entry_keeps_the_entry_it_was_called_for(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/a", "<title>Update</title>")
    server.page("/other", "<title>Other</title>")
    script = """(() => {
      const before = navigation.currentEntry;
      const r = [];
      navigation.addEventListener('currententrychange',
        e => r.push(['cec', e.from === before, location.hash]));
      navigation.updateCurrentEntry({state: {get s() { history.pushState(null, '', '#p'); return 1; }}});
      r.push(JSON.stringify(before.getState()), navigation.currentEntry === before,
             navigation.currentEntry.getState() === undefined, location.hash, navigation.currentEntry.index);
      return r;
    })()"""
    entries = (
        "navigation.entries().map(e => [new URL(e.url).pathname + new URL(e.url).hash, e.getState() === undefined])"
    )

    with _open_page(session, url) as page:
        # A getter of the state pushes an entry: the entry that was current takes the state, and the event names it,
        # but the session history keeps the state for no entry, as the entry is no longer the current one. The
        # event's navigationType is a Known Gap.
        assert page.evaluate(script) == [
            ["cec", True, "#p"],
            ["cec", True, "#p"],
            '{"s":1}',
            False,
            True,
            "#p",
            1,
        ]
        page.evaluate("location.href = '/other'; 0")
        _next_document(page)
        assert page.evaluate(entries) == [["/a", True], ["/a#p", True], ["/other", True]]


def test_a_new_document_adds_an_entry_that_history_counts(session: mitto.Session, server: RecordingServer) -> None:
    second = server.page("/second", "<title>Second</title>")
    first = server.page("/first", "<title>First</title>")
    entries = (
        "[history.length, navigation.entries().map(e => new URL(e.url).pathname), navigation.activation.navigationType,"
        " navigation.activation.from && new URL(navigation.activation.from.url).pathname]"
    )

    with _open_page(session, first) as page:
        # The first document takes the place of the tab's initial entry.
        assert page.evaluate(entries) == [1, ["/first"], "replace", None]
        page.evaluate("location.href = '/second'; 0")
        assert _next(page).url == second
        assert page.evaluate(entries) == [2, ["/first", "/second"], "push", "/first"]
        page.evaluate("location.replace('/first'); 0")
        assert _next(page).url == first
        assert page.evaluate(entries) == [2, ["/first", "/first"], "replace", "/second"]


def test_a_document_whose_referrer_policy_hides_its_url_leaves_it_out_of_later_entries(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/norefer?q=1", "<title>No referrer</title>", [("Referrer-Policy", "no-referrer")])
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>")
    entries = (
        "[navigation.entries().map(e => e.url), navigation.activation.from === null,"
        " navigation.activation.from && navigation.activation.from.url]"
    )

    with _open_page(session, first) as page:
        # A document sees its own URLs.
        assert page.evaluate(entries) == [[first], True, None]
        page.evaluate("history.pushState(null, '', '/norefer?q=2'); location.href = '/b'; 0")
        assert _next_document(page).url == second
        # Later documents see each of its entries, without a URL, as Chrome's protect_url_in_navigation_api keeps
        # it from them.
        assert page.evaluate(entries) == [[None, None, second], False, None]
        page.evaluate("history.pushState(null, '', '/b2'); location.replace('/c'); 0")
        assert _next_document(page).url == third
        assert page.evaluate(entries) == [[None, None, second, third], False, server.url("/b2")]


def test_a_meta_referrer_policy_changes_only_the_current_entry(session: mitto.Session, server: RecordingServer) -> None:
    hidden = server.page("/norefer?q=1", "<title>No referrer</title>", [("Referrer-Policy", "no-referrer")])
    shown = server.page("/a", "<title>Shown</title>")
    later = server.page("/b", "<title>B</title>")
    meta = """(policy => {
      const meta = document.createElement('meta');
      meta.name = 'referrer';
      meta.content = policy;
      document.head.append(meta);
      return 0;
    })"""

    with _open_page(session, hidden) as page:
        # The entry that the document is at when its meta element changes the policy takes it, and the one before
        # keeps what the response's policy gave it.
        page.evaluate(f"history.pushState(null, '', '/norefer?q=2'); {meta}('unsafe-url')")
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == later
        assert page.evaluate("navigation.entries().map(e => e.url)") == [None, server.url("/norefer?q=2"), later]
    with _open_page(session, shown) as page:
        # An entry that the document makes after its meta element's policy takes the response's policy again.
        page.evaluate(
            f"history.pushState(null, '', '/a?2'); {meta}('no-referrer'); history.pushState(null, '', '/a?3')"
        )
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == later
        assert page.evaluate("navigation.entries().map(e => e.url)") == [shown, None, server.url("/a?3"), later]


def test_an_entry_takes_the_navigation_api_state_as_chrome_carries_it(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/a", "<title>State</title>")
    script = """(async () => {
      const r = [];
      const settle = () => new Promise((resolve) => setTimeout(resolve, 50));
      navigation.updateCurrentEntry({state: {s: 1}});
      navigation.addEventListener('navigate', (e) => e.intercept(), {once: true});
      location.href = '/other';
      await settle();
      r.push(location.pathname, navigation.currentEntry.getState() === undefined, history.state);
      navigation.updateCurrentEntry({state: {s: 2}});
      navigation.addEventListener('navigate', (e) => e.intercept(), {once: true});
      location.hash = 'f';
      await settle();
      r.push(location.hash, navigation.currentEntry.getState() === undefined);
      navigation.updateCurrentEntry({state: {s: 3}});
      location.hash = 'g';
      await settle();
      r.push(location.hash, JSON.stringify(navigation.currentEntry.getState()));
      history.pushState({c: 1}, '', '/p');
      navigation.addEventListener('navigate', (e) => e.intercept(), {once: true});
      history.replaceState({c: 2}, '', '/q');
      await settle();
      r.push(location.pathname, JSON.stringify(history.state));
      return r;
    })()"""

    with _open_page(session, url) as page:
        # An intercepted navigation, to a path or a fragment, makes an entry of the history API, which takes no
        # Navigation API state from the one before; a navigation to a fragment that nothing intercepts takes it. An
        # intercepted replaceState() keeps its own state.
        assert page.evaluate(script) == ["/other", True, None, "#f", True, "#g", '{"s":3}', "/q", '{"c":2}']


def test_a_reload_that_a_redirect_takes_to_another_origin_keeps_nothing_of_the_entry(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/r", "<title>Reloaded</title>")
    other = server.page("/b", "<title>Other</title>").replace("127.0.0.1", "localhost")
    entry = (
        "[location.href, navigation.currentEntry.getState() === undefined, navigation.activation.navigationType, "
        "navigation.activation.from, history.length, performance.getEntriesByType('navigation')[0].type]"
    )

    with _open_page(session, url) as page:
        page.evaluate("navigation.updateCurrentEntry({state: {s: 1}})")
        server.routes["/r"] = Route(b"", 302, [("Location", other)])
        page.evaluate("location.reload()")
        assert _next(page).url == other
        # The reload's entry starts anew in the other origin: no state, and no entry that it came from.
        assert page.evaluate(entry) == [other, True, "reload", None, 1, "reload"]


def test_the_initial_about_blank_takes_another_query_and_fragment(session: mitto.Session) -> None:
    with _open_page(session, "about:blank") as page:
        # A relative URL does not resolve against about:blank, and an absolute one of the same path may change only
        # its query and fragment, which the Session takes.
        assert page.evaluate(
            "(() => { try { history.pushState(null, '', '?x'); return 'none'; } "
            "catch (e) { return e.name + ': ' + e.message; } })()"
        ) == (
            "SecurityError: Failed to execute 'pushState' on 'History': A history state object with URL '' cannot "
            "be created in a document with origin 'null' and URL 'about:blank'."
        )
        assert page.evaluate("history.replaceState(null, '', 'about:blank?y#z'); location.href") == "about:blank?y#z"
        assert page.evaluate("history.length") == 1


def test_a_traversal_gives_the_state_of_its_entry_anew(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/", "<title>Anew</title>")
    script = """(async () => {
      history.replaceState({n: 1}, '');
      const changed = history.state;
      changed.n = 2;
      history.pushState({n: 3}, '', '#b');
      let popped;
      await new Promise(resolve => {
        addEventListener('popstate', e => { popped = e.state; resolve(); }, {once: true});
        history.back();
      });
      return [history.state, history.state === changed, popped === history.state, history.state === history.state];
    })()"""

    with _open_page(session, url) as page:
        # The entry's state as it was stored, not the object that the script changed before it left, and then the
        # same object for popstate and each read.
        assert page.evaluate(script) == [{"n": 1}, False, True, True]


def test_a_frame_has_the_history_of_its_tab(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/a", "<title>Frames</title>")
    opened = """(() => {
      const frame = document.createElement('iframe');
      document.body.append(frame);
      const child = frame.contentWindow;
      frame.contentDocument.open();
      frame.contentDocument.write('<p>x</p>');
      frame.contentDocument.close();
      const r = [child.location.href];
      child.history.replaceState(null, '');
      r.push(child.location.href);
      child.history.replaceState(null, '', '?y');
      r.push(child.location.href, child.history.length);
      return r;
    })()"""
    blank = """(() => {
      const frame = document.createElement('iframe');
      document.body.append(frame);
      try {
        frame.contentWindow.history.replaceState(null, '', 'about:blank?x');
        return 'none';
      } catch (e) {
        return [e.name + ': ' + e.message, frame.contentWindow.location.href];
      }
    })()"""

    with _open_page(session, url) as page:
        # document.open() gives the frame's about:blank the URL of the document that opens it, which the history
        # API may then change as that document's.
        assert page.evaluate(opened) == [url, url, url + "?y", 1]
        # An about:blank of its parent's origin, which is not opaque, keeps its query.
        assert page.evaluate(blank) == [
            "SecurityError: Failed to execute 'replaceState' on 'History': A history state object with URL "
            f"'about:blank?x' cannot be created in a document with origin '{server.origin}' and URL 'about:blank'.",
            "about:blank",
        ]


def test_a_frame_s_first_about_blank_replaces_its_entry_until_it_is_opened(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/a", "<title>First</title>")
    script = """(async () => {
      const hashchange = (w) => new Promise((resolve) => w.addEventListener('hashchange', resolve, {once: true}));
      const r = [];
      for (const src of [null, 'about:blank', 'about:blank?q']) {
        const frame = document.createElement('iframe');
        if (src) frame.src = src;
        document.body.append(frame);
        const child = frame.contentWindow;
        const at = child.location.href;
        child.history.pushState(null, '', at + '#p');
        let changed = hashchange(child);
        child.location.hash = 'h';
        await changed;
        changed = hashchange(child);
        child.navigation.navigate(at + '#n');
        await changed;
        const pushed = child.navigation.navigate(at + '#m', {history: 'push'});
        pushed.finished.catch(() => {});
        r.push([child.location.href, history.length, await pushed.committed.catch((e) => e.name)]);
      }
      const opened = document.createElement('iframe');
      document.body.append(opened);
      opened.contentDocument.open();
      opened.contentDocument.close();
      opened.contentWindow.history.pushState(null, '', location.href + '#o');
      r.push([opened.contentWindow.location.href, history.length]);
      return r;
    })()"""

    with _open_page(session, url) as page:
        # The about:blank that a frame commits at once as it is inserted is still its initial about:blank, whose
        # pushState(), fragments and navigate() replace its entry, and which refuses a push, as Blink's
        # FrameLoader::IsOnInitialEmptyDocument() has it, until document.open() opens it. A push that went ahead
        # would never settle, as that document's Navigation API dispatches no events, so the wait is bounded.
        assert page.evaluate(script, timeout=TIMEOUT_SECONDS) == [
            ["about:blank#n", 1, "NotSupportedError"],
            ["about:blank#n", 1, "NotSupportedError"],
            ["about:blank?q#n", 1, "NotSupportedError"],
            [url + "#o", 2],
        ]


def test_each_frame_has_its_own_rate_limit(session: mitto.Session, server: RecordingServer) -> None:
    url = server.page("/a", "<title>Limit</title>")
    script = """(() => {
      const frame = document.createElement('iframe');
      document.body.append(frame);
      const child = frame.contentWindow;
      for (let i = 0; i < 200; i++) child.history.replaceState(i, '');
      history.pushState(null, '', '#after');
      const r = [location.hash, history.length, child.history.state];
      child.history.replaceState('late', '');
      r.push(child.history.state);
      return r;
    })()"""

    with _open_page(session, url) as page:
        # The frame's 200 calls leave the top-level frame's allowance whole, and its own 201st does nothing but warn.
        assert page.evaluate(script) == ["#after", 2, 199, 199]
        assert page.console_messages == [
            _native.ConsoleMessage(
                level="warning",
                text="Throttling navigation to prevent the browser from hanging. See https://crbug.com/1038223. Command "
                "line switch --disable-ipc-flooding-protection can be used to bypass the protection",
            )
        ]


def test_what_an_unload_listener_does_to_the_history_goes_nowhere(
    session: mitto.Session, server: RecordingServer
) -> None:
    # A page that the back/forward cache does not keep, as it keeps the page that the listener's changes would stay of.
    url = server.page("/a", "<title>Unload</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    listen = "addEventListener('pagehide', () => history.pushState(null, '', '#p'));"
    entries = (
        "[history.length, navigation.entries().map(e => new URL(e.url).pathname + new URL(e.url).hash),"
        " new Set(navigation.entries().map(e => e.key)).size, performance.getEntriesByType('navigation')[0].type]"
    )

    with _open_page(session, url) as page:
        # A pagehide listener's pushState() as a new document commits makes no entry, as Chrome's browser ignores the
        # document that it replaces, for a reload as for a new entry.
        page.evaluate(f"{listen} location.reload(); 0")
        assert _next_document(page).url == url
        assert page.evaluate(entries) == [1, ["/a"], 1, "reload"]
        page.evaluate(_kept_out(f"{listen} location.href = '/b'; 0"))
        assert _next_document(page).url == second
        assert page.evaluate(entries) == [2, ["/a", "/b"], 2, "navigate"]


def test_a_long_value_that_an_enumeration_lacks_warns_up_to_the_console_limit(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Long</title>")
    longest = 16 * 1024 * 1024 - 1

    with _open_page(session, url) as page:
        # A Known Gap's setter warns as an implemented attribute's does, as every bind_gen setter does in Chrome.
        assert page.evaluate("const b = new VTTCue(0, 1, ''); b.align = 'bogus'; b.align") == "start"
        # The warning holds the value, cut to what a console message carries, and the Page goes on.
        assert (
            page.evaluate("const c = new VTTCue(0, 1, ''); c.align = 'x'.repeat(16 * 1024 * 1024); c.align") == "start"
        )
        [short, message] = page.console_messages
        assert short == _native.ConsoleMessage(
            level="warning", text="The provided value 'bogus' is not a valid enum value of type AlignSetting."
        )
        assert (message.level, len(message.text.encode()), message.text[:24]) == (
            "warning",
            longest,
            "The provided value 'xxxx",
        )


def test_a_traversal_to_another_document_repeats_its_navigation(
    cached_session: mitto.Session, server: RecordingServer
) -> None:
    second = server.page("/second", "<title>Second</title>")
    first = server.page("/first", "<title>First</title>", _NO_STORE)
    entry = (
        "[history.length, history.state, navigation.activation.navigationType, "
        "performance.getEntriesByType('navigation')[0].type, document.referrer]"
    )

    with _open_page(cached_session, first) as page:
        page.evaluate(_kept_out("history.replaceState({kept: 1}, ''); location.href = '/second'; 0"))
        assert _next(page).url == first
        assert _next(page).url == second
        # The traversal back goes through the Session, and the document takes the entry's state before its scripts
        # run, with no popstate.
        page.evaluate("history.back()")
        assert _next(page) == PageNavigation(url=first, status=200)
        assert page.evaluate(entry) == [2, {"kept": 1}, "traverse", "back_forward", ""]
        # Forward again, to a document that the cache holds, which it takes without asking the server. The back/forward
        # cache did not keep it, as the traversal back put the first page's new document in the browsing instance of
        # its entry, which it shared, as in Chrome.
        page.evaluate("history.forward()")
        assert _next(page) == PageNavigation(url=second, status=200)
        assert page.evaluate(entry) == [2, None, "traverse", "back_forward", first]
    # A page of no-store that the back/forward cache did not keep goes to the server again, with the lines of the
    # navigation that made its entry, the Page's first, which no page started, but for the Initiator, which
    # replaceState() made the document's own, as Chrome's controller updates the entry. The other came from the cache.
    opening, traversal = server.headers_of("/first")
    assert ("Sec-Fetch-Site", "none") in opening
    assert ("Sec-Fetch-Site", "same-origin") in traversal
    assert [("Sec-Fetch-Site", "none") if name == "Sec-Fetch-Site" else (name, value) for name, value in traversal] == (
        opening
    )
    assert ("Sec-Fetch-User", "?1") in traversal
    assert "Referer" not in dict(traversal)
    assert len(server.headers_of("/second")) == 1


def test_a_traversal_repeats_the_initiator_and_referer_of_the_entrys_navigation(
    session: mitto.Session, server: RecordingServer
) -> None:
    third = server.page("/third", "<title>Third</title>")
    second = server.page("/second", "<title>Second</title>", _NO_STORE)
    first = server.page("/first", "<title>First</title>")
    cross_site_third = third.replace("127.0.0.1", "localhost")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/second'; 0")
        assert _next(page).url == second
        # A navigation within the second document makes an entry of its own.
        page.evaluate("history.pushState(null, '', '?pushed'); 0")
        assert _next(page).url == second + "?pushed"
        page.evaluate(_kept_out(f"location.href = '{cross_site_third}'; 0"))
        assert _next(page).url == cross_site_third
        page.evaluate("history.back()")
        assert _next(page).url == second + "?pushed"
        # The new document is of the entry's document, so its first entry is within it now, as in Chrome.
        page.evaluate("history.back()")
        assert _next(page) == PageNavigation(url=second, status=0, same_document=True)
        page.evaluate(_kept_out(f"location.href = '{cross_site_third}'; 0"))
        assert _next(page).url == cross_site_third
        page.evaluate("history.back()")
        assert _next(page).url == second
    # Whichever document goes back, the entry of the second document's navigation repeats it: the first document as
    # its Initiator and Referer, and no Sec-Fetch-User. The entry that pushState() made has the second document's
    # origin as its Initiator, and its Referer, as Chrome keeps them.
    navigated, traversed = server.headers_of("/second")
    (pushed,) = server.headers_of("/second?pushed")
    assert ("Referer", first) in navigated
    assert ("Sec-Fetch-Site", "same-origin") in navigated
    assert "Sec-Fetch-User" not in dict(navigated)
    assert ("Referer", first) in pushed
    assert ("Sec-Fetch-Site", "same-origin") in pushed
    assert "Sec-Fetch-User" not in dict(pushed)
    assert traversed == navigated


@pytest.mark.parametrize("reloads", [False, True], ids=["as it came", "reloaded"])
@pytest.mark.parametrize(
    "opened_by",
    [
        "the caller",
        "its own URL",
        "a click",
        "a script",
        "a script's replace()",
        "a click's open()",
        "a click on _blank",
    ],
)
@pytest.mark.parametrize("goes_back", ["the page", "a frame"])
def test_a_traversal_is_the_users_as_the_entry_of_its_page_is(
    session: mitto.Session, server: RecordingServer, goes_back: str, opened_by: str, reloads: bool
) -> None:
    target = server.page("/target", '<title>Target</title><iframe src="/frame"></iframe>', _NO_STORE)
    link = {
        "a click's open()": """ onclick="window.open(this.href); return false" """,
        "a click on _blank": " target=_blank",
    }
    start = server.page("/start", f'<title>Start</title><a href="/target"{link.get(opened_by, "")}>go</a>')
    after = server.page("/after", "<title>After</title>")
    server.page("/frame", "<title>Frame</title>", _NO_STORE)
    server.page("/moved", "<title>Moved</title>", _NO_STORE)
    move_the_frame_and_go_back = """(async () => {
      if (document.readyState !== "complete") await new Promise((resolve) => addEventListener("load", resolve));
      const frame = document.querySelector("iframe");
      const load = (start) => new Promise((resolve) => {
        frame.addEventListener("load", resolve, {once: true});
        start();
      });
      await load(() => { frames[0].location = "/moved"; });
      await load(() => history.back());
      return frames[0].location.pathname;
    })()"""

    script = {
        "its own URL": "location = location.href; 0",
        "a script": "location.href = '/target'; 0",
        "a script's replace()": "location.replace('/target')",
    }
    with _open_page(session, target if opened_by in ("the caller", "its own URL") else start) as page:
        shown: Page | PagePopup = page
        if opened_by != "the caller":
            if opened_by in script:
                page.evaluate(script[opened_by])
            else:
                page.click("a")
            if opened_by in link:
                shown = page.wait_for_popup(timeout=TIMEOUT_SECONDS)
            assert _next(shown).url == target
        if reloads:
            shown.evaluate("location.reload()")
            assert _next(shown).url == target
        if goes_back == "a frame":
            assert shown.evaluate(move_the_frame_and_go_back, timeout=TIMEOUT_SECONDS) == "/frame"
        else:
            shown.evaluate(_kept_out("location.href = '/after'; 0"))
            assert _next(shown).url == after
            shown.evaluate("history.back()")
            assert _next(shown).url == target
    # Chrome's entry of a page has the user's activation or not, for each frame of it. A navigation that a document
    # starts gives its entry none, though a click's own request has Sec-Fetch-User, but for the first one of a window with
    # no opener, which Chrome's browser starts. One that replaces the entry makes a new one, and a reload keeps it.
    opening = dict(server.headers_of("/target")[0])
    traversal = dict(server.headers_of("/target" if goes_back == "the page" else "/frame")[-1])
    assert opening.get("Sec-Fetch-User") == (None if opened_by.startswith("a script") else "?1")
    of_the_user = opened_by in ("the caller", "a click on _blank")
    assert traversal.get("Sec-Fetch-User") == ("?1" if of_the_user else None)


def test_a_redirected_traversal_starts_its_entry_anew(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/t", "<title>T</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    moved = server.page("/t2", "<title>T2</title>", _NO_STORE)
    entry = (
        "[location.href, history.length, history.state, navigation.currentEntry.getState() ?? null,"
        " navigation.activation.navigationType, navigation.entries().map(e => new URL(e.url).pathname),"
        " navigation.currentEntry.key === sessionStorage.k0]"
    )

    with _open_page(session, first) as page:
        page.evaluate(
            _kept_out(
                "history.replaceState({s: 1}, ''); navigation.updateCurrentEntry({state: {n: 1}});"
                " sessionStorage.k0 = navigation.currentEntry.key; location.href = '/b'; 0"
            )
        )
        assert _next_document(page).url == second
        server.routes["/t"] = Route(b"", 302, [("Location", "/t2"), *_NO_STORE])
        page.evaluate("history.back()")
        # A redirect leaves nothing of the entry for its response, which takes the entry's place with a new key.
        assert _next_document(page).url == moved
        assert page.evaluate(entry) == [moved, 2, None, None, "traverse", ["/t2", "/b"], False]
        page.evaluate(_kept_out("history.forward()"))
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page).url == moved
    # The traversal back to the entry asks for its new URL.
    assert len(server.headers_of("/t2")) == 2


def test_a_traversal_redirected_to_another_origin_takes_no_state(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/t", "<title>T</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    other = server.page("/tx", "<title>Other</title>", _NO_STORE).replace("127.0.0.1", "localhost")
    entry = (
        "[location.href, history.length, history.state, navigation.currentEntry.getState() ?? null,"
        " navigation.activation.navigationType, navigation.entries().length]"
    )

    with _open_page(session, first) as page:
        page.evaluate("history.replaceState({s: 1}, ''); navigation.updateCurrentEntry({state: {n: 1}}); 0")
        page.evaluate(_kept_out("location.href = '/b'; 0"))
        assert _next_document(page).url == second
        server.routes["/t"] = Route(b"", 302, [("Location", other), *_NO_STORE])
        page.evaluate("history.back()")
        assert _next_document(page).url == other
        assert page.evaluate(entry) == [other, 2, None, None, "traverse", 1]


def test_a_traversal_sends_the_referer_that_its_navigation_ended_with(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    server.routes["/r"] = Route(b"", 302, [("Location", "/final"), ("Referrer-Policy", "no-referrer")])
    final = server.page("/final", "<title>Final</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/r'; 0")
        assert _next_document(page).url == final
        page.evaluate(_kept_out("location.href = '/b'; 0"))
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page).url == final
    # The redirect's policy left the navigation's last request with no Referer, and the traversal repeats that.
    navigated, traversed = server.headers_of("/final")
    assert "Referer" not in dict(navigated)
    assert "Referer" not in dict(traversed)


def test_a_traversal_finds_an_entry_of_a_document_that_changed_its_url_often(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    pushed = server.page("/p1", "<title>P1</title>")
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "history.pushState(null, '', '/p1'); history.pushState(null, '', '/p2');"
            " for (let i = 0; i < 60; i++) history.replaceState(null, '', '/q' + i); location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        page.evaluate("history.go(-2)")
        assert _next_document(page).url == pushed
        assert page.evaluate("[location.pathname, history.length]") == ["/p1", 4]


def test_a_traversal_that_the_page_asks_for_while_one_waits_goes_nowhere(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate("location.href = '/c'; 0")
        assert _next_document(page).url == third
        # The first back() waits for its response when the second's task runs, which goes nowhere.
        page.evaluate("history.back(); history.back(); 0")
        assert _next_document(page).url == second
        assert page.evaluate(
            "new Promise(r => setTimeout(() => r([location.pathname, history.length, navigation.currentEntry.index]),"
            " 300))"
        ) == ["/b", 3, 1]


# Keeps the window busy as it hears of a traversal to another document, whose request has gone by then, until the
# response has come.
_BUSY = """navigation.addEventListener('navigate', (event) => {
  if (event.navigationType !== 'traverse') return;
  const end = performance.now() + 300;
  while (performance.now() < end) {}
})"""


@pytest.mark.parametrize(
    ("second", "restored"),
    [
        ("history.back()", True),
        ("history.back()", False),
        ("history.forward()", True),
        ("history.forward()", False),
        ("document.querySelector('iframe').src = 'about:blank'; history.back()", False),
    ],
    ids=["back-restored", "back-loaded", "forward-restored", "forward-loaded", "back-behind-a-frame-s-navigation"],
)
def test_a_traversal_goes_nowhere_while_one_waits_whose_response_is_quick(
    session: mitto.Session, server: RecordingServer, second: str, restored: bool
) -> None:
    server.page("/s", "<title>S</title>")
    # The back/forward cache keeps no document with a frame.
    body = "" if restored else "<iframe src=/s></iframe>"
    a, b, c, d = (server.page(path, f"<title>{path}</title>{body}", _NO_STORE) for path in ("/a", "/b", "/c", "/d"))

    with _open_page(session, a) as page:
        for url in (b, c, d):
            page.evaluate(f"location.href = '{url}'; 0")
            assert _next_document(page).url == url
        page.evaluate("history.back(); 0")
        navigation = _next_document(page)
        assert (navigation.url, navigation.restored) == (c, restored)
        # The response of the first back(), or its restore, is there before the task of the second ask runs. Chrome's
        # browser took both asks before it, and ignores the second, five times of five in Chrome for Testing 157 for
        # those that load.
        page.evaluate(f"{_BUSY}; history.back(); {second}; 0")
        navigation = _next_document(page)
        assert (navigation.url, navigation.restored) == (b, restored)
        assert page.evaluate(
            "new Promise(r => setTimeout(() => r([location.pathname, history.length, navigation.currentEntry.index]),"
            " 300))"
        ) == ["/b", 4, 1]


# Gives a frame the entries of /f0 to /f3, the last one current, and then has the frame keep the path of each document
# that it loads in frameLoads.
_FRAME_ENTRIES = """(async () => {
  const loaded = (frame) => new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}))
    .then(() => new Promise((resolve) => setTimeout(resolve, 0)));
  const frame = document.createElement('iframe');
  frame.src = '/f0';
  document.body.append(frame);
  await loaded(frame);
  for (const path of ['/f1', '/f2', '/f3']) {
    const next = loaded(frame);
    frame.contentWindow.location.href = path;
    await next;
  }
  window.frame = frame;
  window.frameLoads = [];
  frame.addEventListener('load', () => frameLoads.push(frame.contentWindow.location.pathname));
  return history.length;
})()"""

# Another frame, at /s, once it has loaded.
_SIBLING = """new Promise((resolve) => {
  window.sibling = document.createElement('iframe');
  sibling.src = '/s';
  sibling.addEventListener('load', resolve, {once: true});
  document.body.append(sibling);
})"""


@pytest.mark.parametrize(
    ("second", "documents", "path"),
    [
        # From the entry that the first goes to, whose document the frame never shows.
        ("history.back()", "/f0", "/f0"),
        # To the entry that the history is at, which stops the first.
        ("history.forward()", "", "/f2"),
        # The browser ignores the frame's own navigations while its traversal waits.
        ("frame.contentWindow.location.href = 'about:blank'", "/f1", "/f1"),
        ("frame.contentWindow.location.href = '/f3'", "/f1", "/f1"),
    ],
    ids=["back", "forward", "about-blank", "document"],
)
def test_what_comes_behind_a_frame_s_traversal_finds_it_waiting_though_its_response_is_quick(
    session: mitto.Session, server: RecordingServer, second: str, documents: str, path: str
) -> None:
    url = server.page("/", "<title>Top</title><script>shown = []</script>")
    for entry in ("/f0", "/f1", "/f2", "/f3"):
        server.page(entry, "<script>parent.shown.push(location.pathname)</script>", _NO_STORE)

    with _open_page(session, url) as page:
        assert page.evaluate(_FRAME_ENTRIES) == 4
        assert page.evaluate(
            "new Promise(r => { frame.addEventListener('load', () => r(frameLoads), {once: true}); history.back(); })"
        ) == ["/f2"]
        page.evaluate(f"shown = []; frame.contentWindow.eval({json.dumps(_BUSY)}); history.back(); {second}; 0")
        # Five times of five in Chrome for Testing 157, which showed the same documents.
        first = "poll()" if documents else "setTimeout(resolve, 600)"
        assert page.evaluate(
            "new Promise((resolve) => {"
            f" const poll = () => shown.length ? resolve() : setTimeout(poll, 10); {first};"
            " }).then(() => new Promise((resolve) => setTimeout(resolve, 300)))"
            ".then(() => [shown.join(' '), frame.contentWindow.location.pathname, history.length])"
        ) == [documents, path, 4]


@pytest.mark.parametrize(
    ("before", "held_path", "first", "second", "expected"),
    [
        # The first go() goes to /f1, and the second one back from there.
        ("", "/f1", "history.go(-2)", "history.go(-1)", "/f0"),
        # At /f2, the first go() goes to /f0, and the second one forward from there, which the frame's count of the
        # entries after /f2 lets through.
        ("history.go(-1)", "/f0", "history.go(-2)", "history.go(1)", "/f1"),
        # A replacement within the top-level document keeps the entry that the first go() goes to.
        ("", "/f1", "history.go(-2)", "history.replaceState(null, ''); history.go(-1)", "/f0"),
        # So do another frame's first document and its replacement within its document, which add no entry.
        ("", "/f1", "history.go(-2)", f"await {_SIBLING}; history.go(-1)", "/f0"),
        (
            "",
            "/f1",
            f"await {_SIBLING}; history.go(-2)",
            "sibling.contentWindow.history.replaceState(null, ''); history.go(-1)",
            "/f0",
        ),
    ],
    ids=["back", "forward", "after-replace-state", "after-a-frame-s-first-document", "after-a-frame-s-replace-state"],
)
def test_a_go_while_a_frame_s_traversal_waits_counts_from_the_entry_that_it_goes_to(
    session: mitto.Session, server: RecordingServer, before: str, held_path: str, first: str, second: str, expected: str
) -> None:
    url = server.page("/", "<title>Top</title>")
    server.page("/s", "<title>S</title>")
    # Of no-store, as Chrome's traversals would otherwise take them from its cache, without a request.
    for path in ("/f0", "/f1", "/f2", "/f3"):
        server.page(path, f"<title>{path}</title>", _NO_STORE)
    held = threading.Event()

    with _open_page(session, url) as page:
        assert page.evaluate(_FRAME_ENTRIES) == 4
        if before:
            assert page.evaluate(
                f"new Promise(r => {{ frame.addEventListener('load', () => r(frameLoads), {{once: true}}); {before}; }})"
            ) == ["/f2"]
            page.evaluate("frameLoads = []; 0")
        server.routes[held_path] = Route(
            f"<title>{held_path}</title>".encode(), headers=[("Content-Type", HTML), *_NO_STORE], hold=held
        )
        others = [path for path in ("/f0", "/f1", "/f2", "/f3") if path != held_path]

        def requested(paths: list[str]) -> int:
            return sum(len(server.headers_of(path)) for path in paths)

        asked = requested([held_path])
        try:
            page.evaluate(f"(async () => {{ {first}; return 0; }})()")
            # The frame's traversal waits for its response as the page asks for the second, in a later task, whose
            # request the first's response waits for.
            with server.requested:
                assert server.requested.wait_for(lambda: requested([held_path]) == asked + 1, TIMEOUT_SECONDS)
            loads = requested(others)
            page.evaluate(f"(async () => {{ {second}; return 0; }})()")
            with server.requested:
                assert server.requested.wait_for(lambda: requested(others) == loads + 1, TIMEOUT_SECONDS)
        finally:
            held.set()
        # Chrome's controller counts the second from the entry that the first goes to, its pending entry, while the
        # frame's load of it waits, and the frame loads that entry's document in place of the first's, as Chrome for
        # Testing 157 does.
        assert page.evaluate(
            "new Promise(resolve => {"
            " const settle = () => setTimeout(() => resolve([frameLoads, history.length]), 300);"
            " if (frameLoads.length) settle(); else frame.addEventListener('load', settle, {once: true});"
            " })"
        ) == [[expected], 4]


def test_a_go_as_a_frame_s_traversal_commits_counts_from_the_entry_that_it_goes_to(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Top</title>")
    for path in ("/f0", "/f1", "/f2", "/f3"):
        server.page(path, f"<title>{path}</title>", _NO_STORE)

    with _open_page(session, url) as page:
        assert page.evaluate(_FRAME_ENTRIES) == 4
        # As the frame's traversal to /f1 commits, the pagehide listener of /f3, which it leaves, asks the top-level
        # history to go back, from the entry that the traversal goes to, which Chrome's browser keeps as its pending
        # entry until it hears of the commit, so the frame goes on to /f0, as in Chrome for Testing 157.
        assert page.evaluate(
            """(async () => {
              const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
              const path = () => frame.contentWindow.location.pathname;
              frame.contentWindow.eval("addEventListener('pagehide', () => parent.history.back())");
              history.go(-2);
              for (let i = 0; i < 250 && ['/f3', '/f1'].includes(path()); i++) await wait(20);
              await wait(300);
              return [path(), history.length];
            })()"""
        ) == ["/f0", 4]


def test_a_go_as_a_frame_s_failed_traversal_s_error_page_commits_counts_from_the_traversal_s_entry(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Top</title>")
    for path in ("/f0", "/f2", "/f3"):
        server.page(path, f"<title>{path}</title>", _NO_STORE)

    with _open_page(session, url) as page:
        # The frame's entries are /f0, a blob: URL, revoked since, /f2 and /f3. Its traversal to the blob: URL fails,
        # and as its error page commits, the pagehide listener of /f3 asks the top-level history to go back, which
        # goes from the traversal's entry, as Chrome's browser has committed the error page in a new frame by the time
        # the old document unloads, so the frame goes to /f0, as in Chrome for Testing 157.
        assert page.evaluate(
            """(async () => {
              const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
              const frame = document.createElement('iframe');
              const loaded = () => new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}))
                .then(() => wait(0));
              frame.src = '/f0';
              document.body.append(frame);
              await loaded();
              const blob = URL.createObjectURL(new Blob(['<title>b</title>'], {type: 'text/html'}));
              for (const path of [blob, '/f2', '/f3']) {
                const next = loaded();
                frame.contentWindow.location.href = path;
                await next;
              }
              URL.revokeObjectURL(blob);
              frame.contentWindow.eval("addEventListener('pagehide', () => parent.history.back())");
              history.go(-2);
              await wait(1500);
              return [frame.contentWindow.location.pathname, history.length];
            })()"""
        ) == ["/f0", 4]


# To another document of the frame, and within its document.
@pytest.mark.parametrize("target", ["/g1", "/g0#section"], ids=["another-document", "fragment"])
def test_a_navigation_from_another_process_drops_the_entry_that_a_waiting_traversal_goes_to(
    session: mitto.Session, server: RecordingServer, target: str
) -> None:
    url = server.page("/", "<title>Top</title>")
    server.page("/g0", "<title>G</title>")
    server.page("/g1", "<title>G</title>")
    for path in ("/f0", "/f1", "/f2", "/f3"):
        server.page(path, f"<title>{path}</title>", _NO_STORE)
    held = threading.Event()

    def requested(path: str) -> int:
        return len(server.headers_of(path))

    with _open_page(session, url) as page:
        assert page.evaluate(_FRAME_ENTRIES) == 4
        # A frame of another site, which another process has.
        page.evaluate(
            "new Promise(resolve => {"
            " window.other = document.createElement('iframe');"
            " other.src = `http://localhost:${location.port}/g0`;"
            " other.addEventListener('load', () => setTimeout(resolve, 0), {once: true});"
            " document.body.append(other);"
            " })"
        )
        server.routes["/f1"] = Route(b"<title>/f1</title>", headers=[("Content-Type", HTML), *_NO_STORE], hold=held)
        asked = requested("/f1")
        try:
            page.evaluate("history.go(-2); 0")
            with server.requested:
                assert server.requested.wait_for(lambda: requested("/f1") == asked + 1, TIMEOUT_SECONDS)
            loads = (requested("/f0"), requested("/f2"))
            # The top-level document navigates that frame, which Chrome's browser takes from a frame proxy, and drops
            # its pending entry as it does (NavigateFromFrameProxy()), so history.back() goes back from the current
            # entry, /f3, to /f2, as in Chrome for Testing 157.
            page.evaluate(
                f"other.contentWindow.location.href = `http://localhost:${{location.port}}{target}`; history.back(); 0"
            )
            with server.requested:
                assert server.requested.wait_for(lambda: (requested("/f0"), requested("/f2")) != loads, TIMEOUT_SECONDS)
            assert (requested("/f0"), requested("/f2")) == (loads[0], loads[1] + 1)
        finally:
            held.set()


def test_a_traversal_that_a_precommit_handler_held_keeps_a_later_one_s_entry_as_it_commits(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Top</title>")
    for path in ("/f0", "/f1", "/f2"):
        server.page(path, f"<title>{path}</title>", _NO_STORE)
    held = threading.Event()

    def requested(paths: tuple[str, ...]) -> int:
        return sum(len(server.headers_of(path)) for path in paths)

    with _open_page(session, url) as page:
        # The entries (/, /f0), (/?x, /f0), (/?x, /f1) and (/?x, /f2), at the second.
        assert page.evaluate(
            """(async () => {
              const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
              window.frame = document.createElement('iframe');
              const loaded = () => new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}))
                .then(() => wait(0));
              frame.src = '/f0';
              document.body.append(frame);
              await loaded();
              history.pushState(null, '', '?x');
              for (const path of ['/f1', '/f2']) {
                const next = loaded();
                frame.contentWindow.location.href = path;
                await next;
              }
              const back = loaded();
              history.go(-2);
              await back;
              window.frameLoads = [];
              frame.addEventListener('load', () => frameLoads.push(frame.contentWindow.location.pathname));
              return [history.length, location.search, frame.contentWindow.location.pathname];
            })()"""
        ) == [4, "?x", "/f0"]
        server.routes["/f1"] = Route(b"<title>/f1</title>", headers=[("Content-Type", HTML), *_NO_STORE], hold=held)
        # A precommit handler holds the top-level document's traversal back to /.
        assert page.evaluate(
            """(async () => {
              navigation.addEventListener('navigate', (event) => {
                if (event.navigationType === 'traverse' && !window.release) {
                  event.intercept({precommitHandler: () => new Promise((resolve) => { window.release = resolve; })});
                }
              });
              history.back();
              for (let i = 0; i < 100 && !window.release; i++) await new Promise((r) => setTimeout(r, 10));
              return [Boolean(window.release), location.search];
            })()"""
        ) == [True, "?x"]
        asked = requested(("/f1",))
        try:
            # The next goes from its entry to (/?x, /f1), which only the frame differs from the current one in, and
            # waits for the frame's response.
            page.evaluate("history.go(2); 0")
            with server.requested:
                assert server.requested.wait_for(lambda: requested(("/f1",)) == asked + 1, TIMEOUT_SECONDS)
            loads = requested(("/f0", "/f2"))
            # The held one commits, and the next go() counts from the later one's entry, which Chrome's controller
            # keeps as its pending entry (keep_pending_entry).
            assert (
                page.evaluate(
                    "(async () => {"
                    " release();"
                    " await new Promise((r) => setTimeout(r, 200));"
                    " const search = location.search;"
                    " history.go(1);"
                    " return search;"
                    " })()"
                )
                == ""
            )
            with server.requested:
                assert server.requested.wait_for(lambda: requested(("/f0", "/f2")) == loads + 1, TIMEOUT_SECONDS)
        finally:
            held.set()
        # As Chrome for Testing 157 does.
        assert page.evaluate(
            "new Promise(resolve => {"
            " const settle = () => setTimeout(() => resolve([frameLoads, location.search, history.length]), 300);"
            " if (frameLoads.length) settle(); else frame.addEventListener('load', settle, {once: true});"
            " })"
        ) == [["/f2"], "?x", 4]


def test_a_traversal_whose_redirects_end_at_its_url_starts_its_entry_anew(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/tc", "<title>TC</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    held = threading.Event()

    with _open_page(session, first) as page:
        page.evaluate(_kept_out("history.replaceState({s: 1}, ''); location.href = '/b'; 0"))
        assert _next_document(page).url == second
        # A redirect away and back, as one that sets a cookie makes.
        server.routes["/tc"] = Route(b"", 302, [("Location", "/tcb"), *_NO_STORE])
        server.routes["/tcb"] = Route(b"", 302, [("Location", "/tc"), *_NO_STORE], hold=held)
        page.evaluate("history.back()")
        assert server.wait_for_path("/tcb")
        server.page("/tc", "<title>TC</title>", _NO_STORE)
        held.set()
        assert _next_document(page).url == first
        assert page.evaluate("[location.pathname, history.state, history.length]") == ["/tc", None, 2]


def test_a_traversal_sends_the_referer_that_the_first_request_s_policy_gives(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a?x=1", "<title>A</title>")
    final = server.page("/final2", "<title>Final</title>", _NO_STORE).replace("127.0.0.1", "localhost")
    server.routes["/r2"] = Route(b"", 302, [("Location", final), ("Referrer-Policy", "unsafe-url"), *_NO_STORE])
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/r2'; 0")
        assert _next_document(page).url == final
        page.evaluate(_kept_out(f"location.href = '{second}'; 0"))
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page).url == final
    # The redirect's unsafe-url sent the full URL, and the traversal applies the first request's policy to it again,
    # which leaves the origin, as Chrome does.
    navigated, traversed = server.headers_of("/final2")
    assert ("Referer", first) in navigated
    assert ("Referer", server.url("/")) in traversed


def test_a_frame_cannot_navigate_its_parent_while_the_parent_commits(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")
    server.page("/evil", "<title>Evil</title>")

    with _open_page(session, first) as page:
        page.evaluate(
            "sessionStorage.n = 0; navigation.addEventListener('navigate', e => {"
            " if (/evil|#h/.test(e.destination.url)) sessionStorage.n = Number(sessionStorage.n) + 1; });"
            " const f = document.createElement('iframe'); document.body.append(f);"
            " f.contentWindow.addEventListener('pagehide', () => {"
            " parent.location.hash = 'h'; parent.location.href = '/evil'; });"
            " location.href = '/b'; 0"
        )
        assert _next_document(page).url == second
        # The frame's pagehide runs while the new document commits, when nothing navigates the frame, before any
        # navigate event, as in Chrome.
        assert page.evaluate(
            "new Promise(r => setTimeout(() => r([location.pathname + location.hash, history.length,"
            " sessionStorage.n]), 300))"
        ) == ["/b", 2, "0"]
    assert server.headers_of("/evil") == []


def test_a_traversal_wins_over_what_its_navigate_listener_starts(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>", _NO_STORE)
    server.page("/c", "<title>C</title>")
    entries = (
        "[location.pathname + location.hash, history.length,"
        " navigation.entries().map(e => new URL(e.url).pathname + new URL(e.url).hash)]"
    )

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate(_kept_out("history.back()"))
        assert _next_document(page).url == first
        page.evaluate(
            "navigation.addEventListener('navigate', e => { if (e.navigationType == 'traverse') {"
            " location.href = '/c'; history.pushState(null, '', '#p'); } }); history.forward(); 0"
        )
        assert _next_document(page).url == second
        assert page.evaluate(entries) == ["/b", 2, ["/a", "/b"]]
    assert server.headers_of("/c") == []


def test_a_traversal_to_an_entry_the_session_did_not_see_goes_nowhere(
    session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/a", "<title>Opened</title>")
    second = server.page("/b", "<title>B</title>")
    opened = """new Promise(resolve => {
      const frame = document.createElement('iframe');
      document.body.append(frame);
      window.done = resolve;
      frame.contentWindow.setTimeout(frame.contentWindow.Function(`
        const top = parent;
        top.document.open();
        top.document.write('<p>y</p>');
        top.document.close();
        top.history.replaceState(null, '');
        top.done(top.location.href);
      `), 0);
    })"""

    with _open_page(session, url) as page:
        assert page.evaluate(opened) == "about:blank"
        page.evaluate(f"location.href = '{second}'; 0")
        assert _next_document(page).url == second
        # The entry's about:blank is no URL that the Session goes to, and the document stays: a Known Gap, where
        # Chrome makes a new about:blank.
        page.evaluate("history.back()")
        with pytest.raises(mitto.RequestError):
            _next_document(page)
        assert page.evaluate("[location.pathname, history.length]") == ["/b", 2]


def test_an_entry_within_a_document_keeps_the_document_s_referrer_policy(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/eb", "<title>EB</title>", _NO_STORE)
    pushed = server.page("/ep", "<title>EP</title>", _NO_STORE)
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/eb'; 0")
        assert _next_document(page).url == second
        page.evaluate(
            _kept_out(
                "const m = document.createElement('meta'); m.name = 'referrer'; m.content = 'no-referrer';"
                " document.head.append(m); history.pushState(null, '', '/ep'); location.href = '/c'; 0"
            )
        )
        assert _next_document(page).url == third
        page.evaluate("history.back()")
        assert _next_document(page).url == pushed
    # The entry that pushState() made goes with the document's policy then, which sends no Referer, as in Chrome.
    (traversed,) = server.headers_of("/ep")
    assert "Referer" not in dict(traversed)


def test_a_frame_cannot_traverse_its_parent_while_the_parent_commits(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>")
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate(
            "const f = document.createElement('iframe'); document.body.append(f);"
            " f.contentWindow.addEventListener('pagehide', () => { parent.history.back(); });"
            " location.href = '/c'; 0"
        )
        assert _next_document(page).url == third
        assert page.evaluate(
            "new Promise(r => setTimeout(() => r([location.pathname, history.length, navigation.currentEntry.index]),"
            " 300))"
        ) == ["/c", 3, 2]


def test_a_traversal_past_another_origin_fires_navigate_with_no_destination_entry(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    other = server.page("/b", "<title>B</title>").replace("127.0.0.1", "localhost")
    third = server.page("/c", "<title>C</title>")

    with _open_page(session, first) as page:
        page.evaluate(f"location.href = '{other}'; 0")
        assert _next_document(page).url == other
        page.evaluate(f"location.href = '{third}'; 0")
        assert _next_document(page).url == third
        assert (
            page.evaluate(
                "navigation.addEventListener('navigate', e => { sessionStorage.seen = JSON.stringify([e.navigationType,"
                " e.destination.index, e.cancelable, e.canIntercept, new URL(e.destination.url).pathname]); });"
                " history.go(-2); navigation.entries().length"
            )
            == 1
        )
        assert _next_document(page).url == first
        assert page.evaluate("JSON.parse(sessionStorage.seen)") == ["traverse", -1, False, False, "/a"]


def test_a_traversal_that_a_critical_client_hint_restarts_starts_its_entry_anew(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/tcc", "<title>TCC</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>")

    with _open_page(session, first) as page:
        page.evaluate(_kept_out("history.replaceState({s: 1}, ''); location.href = '/b'; 0"))
        assert _next_document(page).url == second
        server.page(
            "/tcc",
            "<title>TCC</title>",
            [
                *_NO_STORE,
                ("Accept-CH", "Sec-CH-UA-Full-Version-List"),
                ("Critical-CH", "Sec-CH-UA-Full-Version-List"),
            ],
        )
        page.evaluate("history.back()")
        assert _next_document(page).url == first
        # The restart for the hint counts as a redirect, which leaves nothing of the entry, as in Chrome.
        assert page.evaluate("[location.pathname, history.state]") == ["/tcc", None]
    assert len(server.headers_of("/tcc")) == 3


def test_a_traversal_s_request_does_not_wait_for_its_navigate_listeners(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b2", "<title>B2</title>", _NO_STORE)
    held = threading.Event()
    server.routes["/sawb"] = Route(b"seen", headers=[("Content-Type", "text/plain"), *_NO_STORE], hold=held)
    listen = """navigation.addEventListener('navigate', e => {
      if (e.navigationType != 'traverse') return;
      const xhr = new XMLHttpRequest();
      xhr.open('GET', '/sawb', false);
      xhr.send();
    }); history.forward(); 0"""

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b2'; 0")
        assert _next_document(page).url == second
        page.evaluate(_kept_out("history.back()"))
        assert _next_document(page).url == first
        page.evaluate(listen)
        # The listener waits for the server, which answers only once the traversal has asked for its page, as in
        # Chrome, whose browser starts the traversal without waiting for the navigate event.
        deadline = time.monotonic() + TIMEOUT_SECONDS
        while len(server.headers_of("/b2")) < 2 and time.monotonic() < deadline:
            time.sleep(0.01)
        asked = len(server.headers_of("/b2"))
        held.set()
        assert asked == 2
        assert _next_document(page).url == second


def test_window_chrome_says_a_traversal_is_back_forward_and_a_reload_reload(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>", _NO_STORE)
    second = server.page("/b", "<title>B</title>")
    kind = "[chrome.loadTimes().navigationType, chrome.csi().tran]"

    with _open_page(session, first) as page:
        assert page.evaluate(kind) == ["Other", 15]
        page.evaluate(_kept_out("location.href = '/b'; 0"))
        assert _next_document(page).url == second
        page.evaluate("history.back()")
        assert _next_document(page).url == first
        assert page.evaluate(kind) == ["BackForward", 6]
        page.evaluate("location.reload()")
        assert _next_document(page).url == first
        assert page.evaluate(kind) == ["Reload", 16]


def test_a_document_keeps_loading_while_its_traversal_waits(session: mitto.Session, server: RecordingServer) -> None:
    first = server.page("/x", "<title>X</title>", _NO_STORE)
    held = threading.Event()
    server.routes["/held.js"] = Route(b"", headers=[("Content-Type", "text/javascript")], hold=held)
    loading = server.page(
        "/s", "<title>S</title><script>history.back();</script><script src='/held.js'></script><p id=late>late</p>"
    )

    with _open_page(session, first) as page:
        server.routes["/x"] = Route(b"", 204, list(_NO_STORE))
        page.evaluate(_kept_out("location.href = '/s'; 0"))
        assert _next_document(page).url == loading
        # The traversal runs while the parser waits for the script, and its 204 leaves the document, which goes on
        # parsing once the script comes, as in Chrome, whose browser tells the renderer nothing till a commit.
        assert server.wait_for_path("/held.js")
        deadline = time.monotonic() + TIMEOUT_SECONDS
        while len(server.headers_of("/x")) < 2 and time.monotonic() < deadline:
            time.sleep(0.01)
        held.set()
        assert page.evaluate(
            "new Promise(r => setTimeout(() => r([location.pathname, !!document.getElementById('late'),"
            " document.readyState]), 300))"
        ) == ["/s", True, "complete"]


# Has the about:blank of a new frame open the top document, which takes its URL, and gives what the document then says.
_OPENED_BY_A_BLANK_FRAME = """new Promise(resolve => {
  const frame = document.createElement('iframe');
  document.body.append(frame);
  window.done = resolve;
  frame.contentWindow.setTimeout(frame.contentWindow.Function(`
    const top = parent;
    top.document.open();
    top.document.write('<p>y</p>');
    top.document.close();
    top.done([top.location.href, top.self.origin, top.navigation.entries().length,
              top.navigation.currentEntry && top.navigation.currentEntry.url]);
  `), 0);
})"""


def test_a_traversal_goes_past_the_url_that_document_open_gave_a_document(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    second = server.page("/b", "<title>B</title>", [("Cache-Control", "no-store")])
    third = server.page("/c", "<title>C</title>")
    state = (
        "[navigation.entries().map(entry => entry.url.replace(origin, '')), navigation.currentEntry.index,"
        " location.href.replace(origin, ''), history.state]"
    )
    shown = f"new Promise(resolve => {{ onpopstate = () => resolve({state}); }})"

    with _open_page(session, first) as page:
        page.evaluate("location.href = '/b'; 0")
        assert _next_document(page).url == second
        page.evaluate(_OPENED_BY_A_BLANK_FRAME)
        # Its entries are of the document's origin, also the one at about:blank, so their keys are found, and the
        # document goes back to the URL that it had, and forward again.
        entries = ["/a", "/b", "about:blank"]
        assert page.evaluate(f"history.pushState(7, ''); {state}") == [entries, 2, "about:blank", 7]
        assert page.evaluate(f"navigation.back().finished.then(() => {state})") == [entries, 1, "/b", None]
        assert page.evaluate(f"navigation.forward().finished.then(() => {state})") == [entries, 2, "about:blank", 7]
        assert page.evaluate(f"history.back(); {shown}") == [entries, 1, "/b", None]
        assert page.evaluate(f"history.forward(); {shown}") == [entries, 2, "about:blank", 7]
        # A new document of the page takes the URL within itself as well, and keeps its origin.
        page.evaluate("location.href = origin + '/c'; 0")
        assert _next_document(page).url == third
        entries.append("/c")
        page.evaluate("history.go(-2); 0")
        assert _next_document(page).url == second
        assert page.evaluate(state) == [entries, 1, "/b", None]
        assert page.evaluate(f"history.forward(); {shown}") == [entries, 2, "about:blank", 7]
        assert page.evaluate("origin") == server.origin
        assert page.evaluate(f"history.back(); {shown}") == [entries, 1, "/b", None]
        page.evaluate("history.go(2); 0")
        assert _next_document(page).url == third
        assert page.evaluate(state) == [entries, 3, "/c", None]


def test_a_new_document_goes_back_past_the_url_that_document_open_gave_the_one_before(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>", [("Cache-Control", "no-store")])
    second = server.page("/c", "<title>C</title>")
    state = "[location.href.replace(origin, ''), history.state, history.length]"
    shown = f"new Promise(resolve => {{ onpopstate = () => resolve({state}); }})"

    with _open_page(session, first) as page:
        page.evaluate("history.pushState(1, '', '/b')")
        page.evaluate(_OPENED_BY_A_BLANK_FRAME)
        page.evaluate("history.pushState(2, ''); location.href = origin + '/c'; 0")
        assert _next_document(page).url == second
        # A new document takes the first entry, and goes to the URLs that the one before had.
        page.evaluate("history.go(-3); 0")
        assert _next_document(page).url == first
        assert page.evaluate(state) == ["/a", None, 4]
        assert page.evaluate(f"history.go(2); {shown}") == ["about:blank", 2, 4]
        assert page.evaluate(f"history.back(); {shown}") == ["/b", 1, 4]
        assert page.evaluate(f"history.back(); {shown}") == ["/a", None, 4]


def test_document_open_from_a_srcdoc_leaves_the_document_its_url(
    session: mitto.Session, server: RecordingServer
) -> None:
    first = server.page("/a", "<title>A</title>")
    opened = """new Promise(resolve => {
      const frame = document.createElement('iframe');
      frame.srcdoc = '<p>s';
      frame.onload = () => {
        window.done = resolve;
        frame.contentWindow.setTimeout(frame.contentWindow.Function(`
          const top = parent;
          top.document.open();
          top.document.write('<p>y</p>');
          top.document.close();
          top.done([top.location.href, top.origin, top.document.baseURI]);
        `), 0);
      };
      document.body.append(frame);
    })"""
    state = "[location.href, history.state, navigation.entries().map(entry => entry.url.replace(origin, ''))]"

    with _open_page(session, first) as page:
        assert page.evaluate(opened) == [first, server.origin, first]
        assert page.evaluate(f"history.pushState(2, ''); {state}") == [first, 2, ["/a", "/a"]]
        assert page.evaluate(f"history.pushState(3, '', '/z'); {state}") == [server.url("/z"), 3, ["/a", "/a", "/z"]]


def test_a_frame_s_traversal_takes_its_document_s_subresources_from_the_cache_until_its_load(
    cached_session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Top</title>")
    # A document of no-store, which the traversal fetches again, whose subresources the cache keeps but says are stale.
    server.page(
        "/f0",
        """<title>/f0</title>
        <link rel=stylesheet href="/r?style" onload="window.styled = true">
        <script src="/r?script"></script>
        <script type=module src="/r?module"></script>
        <img src="/r?image">
        <script>
          fetch('/r?no-cache', {cache: 'no-cache'});
          const xhr = new XMLHttpRequest();
          xhr.open('GET', '/r?xhr');
          // Once the responses that do not hold back the load event have come whole, for the cache to keep them.
          window.done = Promise.all([
            fetch('/r?fetch').then((response) => response.text()),
            new Promise((resolve) => { xhr.onloadend = () => resolve([xhr.status, xhr.responseText]); }),
          ]);
          xhr.send();
          const sync = new XMLHttpRequest();
          sync.open('GET', '/r?sync-xhr', false);
          sync.send();
          window.synchronous = [sync.status, sync.responseText];
          new Worker('/r?worker');
          addEventListener('load', () => setTimeout(() => fetch('/r?after-load'), 0));
        </script>
        <iframe src="/g0"></iframe>
        <script>
          // Frames of no entry of their own, whose names are new: one of the site, and one of another.
          for (const [name, src] of [['same', '/s0'], ['other', `http://localhost:${location.port}/o0`]]) {
            const frame = document.createElement('iframe');
            frame.name = name + Math.random();
            frame.src = src;
            document.body.append(frame);
          }
        </script>""",
        _NO_STORE,
    )
    server.page("/f1", "<title>/f1</title>", _NO_STORE)
    for path, script in (("/g0", "child"), ("/s0", "same-site"), ("/o0", "other-site")):
        server.page(path, f'<script src="/r?{script}"></script>', _NO_STORE)
    stale = [("Cache-Control", "max-age=0")]
    for name in ("script", "module", "child", "same-site", "other-site"):
        server.route(
            f"/r?{name}", f"window.ran = (window.ran || []).concat('{name}');".encode(), "text/javascript", stale
        )
    server.route("/r?worker", b"fetch('/r?worker-fetch');", "text/javascript", stale)
    server.route("/r?style", b"p { color: red }", "text/css", stale)
    server.image("/r?image", png(1, 1), headers=stale)
    for name in ("fetch", "no-cache", "xhr", "sync-xhr", "after-load", "worker-fetch"):
        server.route(f"/r?{name}", name.encode(), "text/plain", stale)
    every = [
        "/r?style", "/r?script", "/r?module", "/r?image", "/r?fetch", "/r?no-cache", "/r?xhr", "/r?sync-xhr",
        "/r?worker", "/r?worker-fetch", "/r?after-load", "/r?child", "/r?same-site", "/r?other-site",
    ]  # fmt: skip
    # What a traversal's document asks for after its load, what it asks for with a mode of its own, and what a worker,
    # whose fetches take no frame's mode, or a frame of another process, which walks past its remote parent, asks for.
    asked_again = {"/r?after-load", "/r?no-cache", "/r?worker", "/r?worker-fetch", "/r?other-site"}
    # What the document's subresources gave it, once the responses have come whole: those of the fetch, the
    # XMLHttpRequests, the scripts, its own and those of its frames of the site, the style sheet's load and the image.
    loaded = """frame.contentWindow.done.then(([text, xhr]) => {
      const w = frame.contentWindow;
      return [text, xhr, w.synchronous, w.ran, w.styled,
              w.document.querySelector('img').naturalWidth, [w.frames[0].ran, w.frames[1].ran]];
    })"""
    gave = [
        "fetch",
        [200, "xhr"],
        [200, "sync-xhr"],
        ["script", "module"],
        True,
        1,
        [["child"], ["same-site"]],
    ]

    def asked() -> dict[str, int]:
        return {path: len(server.headers_of(path)) for path in every}

    def wait_for(counts: dict[str, int]) -> None:
        with server.requested:
            assert server.requested.wait_for(
                lambda: all(len(server.headers_of(path)) >= count for path, count in counts.items()), TIMEOUT_SECONDS
            )

    with _open_page(cached_session, url) as page:
        page.evaluate(
            "new Promise(resolve => {"
            " window.frame = document.createElement('iframe');"
            " frame.src = '/f0';"
            " frame.addEventListener('load', resolve, {once: true});"
            " document.body.append(frame);"
            " })"
        )
        assert page.evaluate(loaded) == gave
        wait_for(dict.fromkeys(every, 1))
        assert asked() == dict.fromkeys(every, 1)
        page.evaluate(
            "new Promise(resolve => {"
            " frame.addEventListener('load', resolve, {once: true});"
            " frame.contentWindow.location.href = '/f1';"
            " })"
        )
        page.evaluate(
            "new Promise(resolve => { frame.addEventListener('load', resolve, {once: true}); history.back(); })"
        )
        assert page.evaluate("frame.contentWindow.location.pathname") == "/f0"
        assert page.evaluate(loaded) == gave
        wait_for(dict.fromkeys(asked_again, 2))
    # Until its load event, the document that the traversal loaded takes force-cache for each request of the default
    # mode, and so do the frames of its process under it, as Blink's DetermineFrameCacheMode() gives them, which the
    # cache answers with no request, as in Chrome for Testing 157.
    assert asked() == {path: 2 if path in asked_again else 1 for path in every}


def test_an_intercepted_navigation_keeps_a_traversal_s_cache_mode_for_what_document_open_loads(
    cached_session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Top</title>")
    # Its load listener starts a navigation within the document that a handler holds, then opens the document again,
    # whose script asks for a stale response, and once that document has loaded, lets the navigation finish and then
    # fetches.
    server.page(
        "/f0",
        """<title>/f0</title>
        <script>
          addEventListener('load', () => {
            navigation.addEventListener('navigate', (event) => event.intercept({
              handler: () => new Promise((resolve) => { window.release = resolve; }),
            }), {once: true});
            const held = navigation.navigate('#x');
            setTimeout(() => {
              document.open();
              addEventListener('load', async () => {
                window.release();
                await held.finished;
                fetch('/r?released');
              }, {once: true});
              document.write('<p>opened<script src="/r?opened"><\\/script>');
              document.close();
            }, 0);
          });
        </script>""",
        _NO_STORE,
    )
    server.page("/f1", "<title>/f1</title>", _NO_STORE)
    stale = [("Cache-Control", "max-age=0")]
    server.route("/r?opened", b"0;", "text/javascript", stale)
    server.route("/r?released", b"0", "text/plain", stale)

    def asked(path: str) -> int:
        return len(server.headers_of(path))

    def wait_for(path: str, count: int) -> None:
        with server.requested:
            assert server.requested.wait_for(lambda: asked(path) >= count, TIMEOUT_SECONDS)

    with _open_page(cached_session, url) as page:
        page.evaluate("window.frame = document.createElement('iframe'); frame.src = '/f0'; document.body.append(frame)")
        wait_for("/r?released", 1)
        page.evaluate(
            "new Promise(resolve => {"
            " frame.addEventListener('load', resolve, {once: true});"
            " frame.contentWindow.location.href = '/f1';"
            " })"
        )
        page.evaluate("history.back(); 0")
        wait_for("/r?released", 2)
    # The document that the traversal loaded, at its entry of #x, which the navigation made, keeps force-cache while
    # the navigation is ongoing, though its load event has run, as Blink's FrameLoader::DidFinishNavigation() keeps its
    # load type then: the script that document.open() loads comes from the cache, with no request, and the fetch
    # after the navigation has finished goes to the server, as in Chrome for Testing 157.
    assert (asked("/f0"), asked("/r?opened"), asked("/r?released")) == (2, 1, 2)


@pytest.mark.parametrize(
    ("held", "opened"),
    [
        # Chrome for Testing 157 took the script from the cache, with no request, the same twice.
        pytest.param(True, 1, id="held-navigation"),
        # Chrome for Testing 157 asked for the script again, the same twice.
        pytest.param(False, 2, id="no-navigation"),
    ],
)
def test_a_frame_that_a_traversal_s_document_starts_at_its_load_holds_back_its_finish(
    cached_session: mitto.Session, server: RecordingServer, held: bool, opened: int
) -> None:
    url = server.page("/", "<title>Top</title>")
    # Its load listener starts a frame, which goes on loading. In a task after the load event, a navigation within the
    # document starts that a handler holds, or none does, and in the next, the document opens again, and its script
    # asks for a stale response. Once that document has loaded, the navigation finishes and the document fetches.
    server.page(
        "/f0",
        f"""<title>/f0</title>
        <script>
          addEventListener('load', () => {{
            const slow = document.createElement('iframe');
            slow.src = '/slow';
            document.body.append(slow);
            setTimeout(() => {{
              let navigated = null;
              if ({"true" if held else "false"}) {{
                navigation.addEventListener('navigate', (event) => event.intercept({{
                  handler: () => new Promise((resolve) => {{ window.release = resolve; }}),
                }}), {{once: true}});
                navigated = navigation.navigate('#x');
              }}
              setTimeout(() => {{
                document.open();
                addEventListener('load', async () => {{
                  if (navigated) {{
                    window.release();
                    await navigated.finished;
                  }}
                  fetch('/r?released');
                }}, {{once: true}});
                document.write('<p>opened<script src="/r?opened"><\\/script>');
                document.close();
              }}, 0);
            }}, 0);
          }});
        </script>""",
        _NO_STORE,
    )
    server.page("/f1", "<title>/f1</title>", _NO_STORE)
    slow = threading.Event()
    server.routes["/slow"] = Route(b"<title>Slow</title>", headers=[("Content-Type", HTML)], hold=slow)
    stale = [("Cache-Control", "max-age=0")]
    server.route("/r?opened", b"0;", "text/javascript", stale)
    server.route("/r?released", b"0", "text/plain", stale)

    def asked(path: str) -> int:
        return len(server.headers_of(path))

    def wait_for(path: str, count: int) -> None:
        with server.requested:
            assert server.requested.wait_for(lambda: asked(path) >= count, TIMEOUT_SECONDS)

    try:
        with _open_page(cached_session, url) as page:
            page.evaluate(
                "window.frame = document.createElement('iframe'); frame.src = '/f0'; document.body.append(frame)"
            )
            wait_for("/r?released", 1)
            page.evaluate(
                "new Promise(resolve => {"
                " frame.addEventListener('load', resolve, {once: true});"
                " frame.contentWindow.location.href = '/f1';"
                " })"
            )
            page.evaluate("history.back(); 0")
            wait_for("/r?released", 2)
    finally:
        slow.set()
    # The frame that the load listener started holds back the finish of the frame of the document that the traversal
    # loaded, as Blink's Document::CheckCompletedInternal() has it, so the document keeps force-cache after its load
    # event. document.open() removes that frame, and with it gone, the frame finishes but while a navigation is
    # ongoing, as FrameLoader::DidFinishNavigation() has it: the script that the open document loads comes from the
    # cache with the held navigation and from the server with none, and the fetch after both goes to the server.
    assert (asked("/f0"), asked("/r?opened"), asked("/r?released")) == (2, opened, 2)


def test_a_traversal_that_goes_nowhere_leaves_the_frame_of_a_traversal_s_document_to_finish(
    cached_session: mitto.Session, server: RecordingServer
) -> None:
    url = server.page("/", "<title>Top</title>")
    # A document of no-store with a beforeunload listener, which Chrome's browser has the renderer run before a
    # traversal leaves it, whose load listener starts a frame that goes on loading, and which can open itself again.
    server.page(
        "/f0",
        """<title>/f0</title>
        <script>
          addEventListener('beforeunload', () => {});
          addEventListener('load', () => {
            const slow = document.createElement('iframe');
            slow.src = '/slow';
            document.body.append(slow);
          });
          window.reopen = () => {
            document.open();
            addEventListener('load', () => fetch('/r?loaded'), {once: true});
            document.write('<script src="/r?opened"><\\/script>');
            document.close();
          };
        </script>""",
        _NO_STORE,
    )
    server.page("/f1", "<title>/f1</title>", _NO_STORE)
    slow = threading.Event()
    server.routes["/slow"] = Route(b"<title>Slow</title>", headers=[("Content-Type", HTML)], hold=slow)
    server.route("/r?opened", b"0;", "text/javascript", [("Cache-Control", "max-age=0")])
    server.route("/r?loaded", b"0", "text/plain")
    dropped = threading.Event()
    loaded = "new Promise(resolve => { frame.addEventListener('load', resolve, {once: true}); %s; })"

    def asked(path: str) -> int:
        return len(server.headers_of(path))

    try:
        with _open_page(cached_session, url) as page:
            # A stale response of the script, in the cache.
            page.evaluate("fetch('/r?opened').then(response => response.text())")
            page.evaluate("window.frame = document.createElement('iframe'); 0")
            page.evaluate(loaded % "frame.src = '/f0'; document.body.append(frame)")
            page.evaluate(loaded % "frame.contentWindow.location.href = '/f1'")
            server.routes["/f1"] = Route(b"", 204, list(_NO_STORE), written=dropped)
            page.evaluate(loaded % "history.back()")
            page.evaluate("history.forward(); 0")
            assert dropped.wait(TIMEOUT_SECONDS)
            page.evaluate("frame.contentWindow.setTimeout(frame.contentWindow.reopen, 0); 0")
            assert server.wait_for_path("/r?loaded")
    finally:
        slow.set()
    # The traversal forward ran the beforeunload listener, and its 204 left the document of the traversal back, whose
    # frame has not finished loading: once document.open() removes the frame that its load listener started, it
    # finishes, as Blink's Document::ShouldComplete() asks only that no load event is running, and the script that
    # the open document loads asks the server again, as in Chrome for Testing 157, the same twice.
    assert (asked("/f0"), asked("/f1"), asked("/r?opened")) == (2, 2, 2)


# The traversals beside other loads below each run their steps through `evaluate`, a Page's in the tests, and Chrome
# for Testing 157.0.8103.79's in the runs that gave the values that they expect, each from a new profile, twice, the
# same each time, so the steps that hold a response, answer it and wait for what follows are those that Chrome ran.
Evaluate = Callable[[str], Any]

# Keeps, in `loads`, the name of each frame that loads a document, with the document's path, or "error" for Chrome's
# error page, whose opaque origin hides it from the parent. Gives `until(done, ms)`, which waits until `done()` holds,
# or `ms` milliseconds have gone by, and then a task more, and gives the loads, and `settled(count, ms)`, which waits
# so until `count` such loads have come.
_WATCH_LOADS = """
  window.pathOf = (frame) => { try { return frame.contentWindow.location.pathname; } catch { return 'error'; } };
  window.loads = [];
  window.watch = (name, frame) => frame.addEventListener('load', () => loads.push(`${name} ${pathOf(frame)}`));
  window.until = (done, ms) => new Promise((resolve) => {
    const deadline = performance.now() + ms;
    const check = () => done() || performance.now() >= deadline
      ? setTimeout(() => resolve(loads.slice()), 0)
      : setTimeout(check, 20);
    check();
  });
  window.settled = (count, ms) => until(() => loads.length >= count, ms);
  0
"""

# How long a step waits for a load that Chrome makes and a Page may not: longer than any local load takes.
_LOAD_WAIT_MS = 3000
# How long a step waits to see that no load comes once the responses that would make one have been answered.
_QUIET_MS = 1000

# Two frames, F and G, at the entries (F, G) of /f0 /g0, /f1 /g0, /f1 /g1, /f2 /g1, /f2 /g2 and /f2 /g3, the last one
# current, whose documents `loads` then keeps.
_TWO_FRAMES = """(async () => {
  const loaded = (frame) => new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}))
    .then(() => new Promise((resolve) => setTimeout(resolve, 0)));
  for (const [name, path] of [['F', '/f0'], ['G', '/g0']]) {
    const frame = document.createElement('iframe');
    frame.src = path;
    document.body.append(frame);
    await loaded(frame);
    window[name] = frame;
  }
  for (const [frame, path] of [[F, '/f1'], [G, '/g1'], [F, '/f2'], [G, '/g2'], [G, '/g3']]) {
    const next = loaded(frame);
    frame.contentWindow.location.href = path;
    await next;
  }
  watch('F', F);
  watch('G', G);
  return history.length;
})()"""

# The index of the entry where the history is: a pushState() of the top-level document, last of all, makes an entry
# right after it, in place of those after it, so history.length then counts the entries up to it, and one more.
_ENTRY_INDEX = "(history.pushState(null, '', '#end'), history.length - 2)"


def _frame_pages(server: RecordingServer) -> str:
    """Serve the top-level page, and the frames' pages of no-store, as Chrome's traversals would otherwise take them
    from its cache, without a request, and return the top-level page's URL."""
    for path in ("/f0", "/f1", "/f2", "/f3", "/f4", "/g0", "/g1", "/g2", "/g3", "/q0", "/q1", "/c0", "/c1", "/s0"):
        server.page(path, f"<title>{path}</title>", _NO_STORE)
    server.page("/p0", '<title>/p0</title><iframe src="/c0"></iframe>', _NO_STORE)
    return server.page("/", "<title>Top</title>")


def _hold(server: RecordingServer, path: str, held: threading.Event, *, no_response: bool = False) -> None:
    server.routes[path] = Route(
        f"<title>{path}</title>".encode(),
        headers=[("Content-Type", HTML), *_NO_STORE],
        hold=held,
        no_response=no_response,
    )


def _wait_until_asked(server: RecordingServer, counts: dict[str, int]) -> None:
    with server.requested:
        assert server.requested.wait_for(
            lambda: all(len(server.headers_of(path)) >= count for path, count in counts.items()), TIMEOUT_SECONDS
        )


def _asked(server: RecordingServer, path: str) -> int:
    return len(server.headers_of(path))


def _a_later_traversal_beside_a_waiting_one(
    evaluate: Evaluate, server: RecordingServer, first: str, then_forward: bool = False, update_entry: bool = False
) -> list[Any]:
    """Two frames' traversals wait for their responses as a later one asks for an entry where only one of the frames
    differs; the server answers the frame named `first` first, and with `then_forward`, the page goes forward once both
    have committed. Returns the frames' paths, their loads, history.length and the index of the entry where the history
    ends. With `update_entry`, F's document updates its entry's state before the page goes forward, and the page then
    goes back to F's entry of /f1, and the index is replaced by the frames' paths there and the state of F's entry."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_TWO_FRAMES) == 6
    # Back to /f2 /g2, which G loads.
    assert evaluate(f"history.go(-1); settled(1, {_LOAD_WAIT_MS})") == ["G /g2"]
    held = {"F": threading.Event(), "G": threading.Event()}
    dropped = threading.Event()
    _hold(server, "/f1", held["F"])
    _hold(server, "/g1", dropped)
    f1, g1 = _asked(server, "/f1"), _asked(server, "/g1")
    try:
        # Back to /f1 /g1, which both frames wait for.
        evaluate("history.go(-2); 0")
        _wait_until_asked(server, {"/f1": f1 + 1, "/g1": g1 + 1})
        # From a later task, forward from there, to /f2 /g1, where only G differs, which loads /g1 again.
        _hold(server, "/g1", held["G"])
        evaluate("history.go(1); 0")
        _wait_until_asked(server, {"/g1": g1 + 2})
        for count, name in enumerate([first, "G" if first == "F" else "F"], start=2):
            held[name].set()
            evaluate(f"settled({count}, {_LOAD_WAIT_MS})")
    finally:
        held["F"].set()
        held["G"].set()
        dropped.set()
    if not then_forward:
        return evaluate(f"[pathOf(F), pathOf(G), loads, history.length, {_ENTRY_INDEX}]")
    if update_entry:
        evaluate("F.contentWindow.navigation.updateCurrentEntry({state: 1}); 0")
    # Forward from where the commits left the history, to /f2 /g2, which the frames load together, in either order.
    evaluate(f"history.forward(); settled(5, {_LOAD_WAIT_MS})")
    forward = "[pathOf(F), pathOf(G), [...loads.slice(0, 3), ...loads.slice(3, 5).sort()], history.length]"
    if not update_entry:
        return evaluate(f"[...{forward}, {_ENTRY_INDEX}]")
    went = evaluate(forward)
    # Back to /f1 /g1, where F's document takes the state of its entry there.
    evaluate(f"history.go(-2); settled(7, {_LOAD_WAIT_MS})")
    return [*went, *evaluate("[pathOf(F), pathOf(G), F.contentWindow.navigation.currentEntry.getState() ?? null]")]


def _a_push_state_beside_waiting_traversals(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """Two frames' traversals wait for their responses as the top-level document pushes an entry and goes back to the
    one before it, within its document. Returns the frames' paths, their loads, history.length and the index of the
    entry where the history ends."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_TWO_FRAMES) == 6
    held = threading.Event()
    _hold(server, "/f1", held)
    _hold(server, "/g1", held)
    f1, g1 = _asked(server, "/f1"), _asked(server, "/g1")
    try:
        # Back to /f1 /g1, which both frames wait for.
        evaluate("history.go(-3); 0")
        _wait_until_asked(server, {"/f1": f1 + 1, "/g1": g1 + 1})
        assert (
            evaluate(
                "new Promise((resolve) => {"
                " addEventListener('popstate', () => setTimeout(() => resolve(location.hash), 0), {once: true});"
                " history.pushState(null, '', '#p');"
                " history.go(-1);"
                " })"
            )
            == ""
        )
    finally:
        held.set()
    evaluate(f"settled(2, {_LOAD_WAIT_MS})")
    return evaluate(f"[pathOf(F), pathOf(G), loads.slice().sort(), history.length, {_ENTRY_INDEX}]")


# A frame F at the entries of /q0, /q1 and /p0, whose document has a frame C, then of /p0 with C at /c1, which C has
# gone back from: (F, C) of /q0, /q1, /p0 /c0 and /p0 /c1, the third one current, whose documents `loads` then keeps.
# F's document stays, as a Page's frame made anew under a traversal's document takes no entry of the frame that it
# replaces, a Known Gap, and two entries come before the current one, as Blink's history.go() goes nowhere past the
# entries before the one that committed.
_NESTED_FRAMES = """(async () => {
  const loaded = (frame) => new Promise((resolve) => frame.addEventListener('load', resolve, {once: true}))
    .then(() => new Promise((resolve) => setTimeout(resolve, 0)));
  window.F = document.createElement('iframe');
  F.src = '/q0';
  let next = loaded(F);
  document.body.append(F);
  await next;
  for (const path of ['/q1', '/p0']) {
    next = loaded(F);
    F.contentWindow.location.href = path;
    await next;
  }
  window.C = F.contentDocument.querySelector('iframe');
  next = loaded(C);
  C.contentWindow.location.href = '/c1';
  await next;
  next = loaded(C);
  history.back();
  await next;
  watch('F', F);
  watch('C', C);
  return [history.length, pathOf(F), pathOf(C)];
})()"""


def _a_traversal_of_a_frame_beside_its_child_s(evaluate: Evaluate, server: RecordingServer, first: str) -> list[Any]:
    """The child C's traversal forward to /c1 waits for its response as a later traversal takes its parent F back to
    /q1, another document, which waits too; the server answers the frame named `first` first. Returns F's path, the
    frames' loads, history.length and the index of the entry where the history ends."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_NESTED_FRAMES) == [4, "/p0", "/c0"]
    held = {"F": threading.Event(), "C": threading.Event()}
    _hold(server, "/q1", held["F"])
    _hold(server, "/c1", held["C"])
    q1, c1 = _asked(server, "/q1"), _asked(server, "/c1")
    try:
        # Forward to /p0 /c1, which C waits for.
        evaluate("history.go(1); 0")
        _wait_until_asked(server, {"/c1": c1 + 1})
        # From a later task, two back from there, to /q1, where F goes to another document.
        evaluate("history.go(-2); 0")
        _wait_until_asked(server, {"/q1": q1 + 1})
        for count, name in enumerate([first, "C" if first == "F" else "F"], start=1):
            held[name].set()
            evaluate(f"settled({count}, {_LOAD_WAIT_MS})")
    finally:
        held["F"].set()
        held["C"].set()
    return evaluate(f"[pathOf(F), loads, history.length, {_ENTRY_INDEX}]")


def test_a_traversal_leaves_a_waiting_traversal_of_a_frame_that_it_does_not_navigate(
    session: mitto.Session, server: RecordingServer
) -> None:
    # Chrome's controller makes a request for each frame whose entry differs, which takes the place of that frame's
    # request alone (FrameTreeNode::TakeNavigationRequest()), and a frame's history navigation that commits moves the
    # history to the entry of its request (RendererDidNavigateAutoSubframe()), as Chrome for Testing 157 does.
    # F's load of /f1 goes on beside G's of /g1 for the later traversal, which is answered first: G's commit moves the
    # history to /f2 /g1, the fourth entry, and F's then moves it back to /f1 /g1, the third.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_later_traversal_beside_a_waiting_one(page.evaluate, server, "G") == [
            "/f1",
            "/g1",
            ["G /g2", "G /g1", "F /f1"],
            6,
            2,
        ]


_FORWARD = ["/f2", "/g2", ["G /g2", "F /f1", "G /g1", "F /f2", "G /g2"], 6]


@pytest.mark.parametrize(
    ("update_entry", "expected"),
    [
        pytest.param(False, [*_FORWARD, 4], id="forward"),
        # F's state goes nowhere, as Chrome's UpdateStateForFrame() drops a state that is not of the item of the frame
        # entry in the entry that G's commit gave every frame (nav_entry_id), /f2's: F's entry of /f1 keeps none, and
        # F's of /f2 stays one that the forward() loads.
        pytest.param(True, [*_FORWARD, "/f1", "/g1", None], id="forward-after-update-current-entry"),
    ],
)
def test_a_traversal_compares_each_frame_s_entry_with_the_document_that_it_shows(
    session: mitto.Session, server: RecordingServer, update_entry: bool, expected: list[Any]
) -> None:
    # Once F's older traversal and G's later one have committed, the history is at /f2 /g1 while F shows /f1, and a
    # forward() to /f2 /g2 loads /f2 in F too, as Chrome's controller compares each frame's entry with the frame's last
    # committed one (DetermineActionForHistoryNavigation()), as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert (
            _a_later_traversal_beside_a_waiting_one(
                page.evaluate, server, "F", then_forward=True, update_entry=update_entry
            )
            == expected
        )


def _a_frame_s_referrer_policy_beside_another_entry(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """F's document, at /f1 while the history is at /f2 /g1 once the older traversal has answered first, takes the
    referrer policy no-referrer from a meta element, and F goes to /f3. Returns the paths of F's Navigation API
    entries, null for one whose URL is hidden."""
    _a_later_traversal_beside_a_waiting_one(evaluate, server, "F")
    evaluate(
        "(() => { const meta = F.contentDocument.createElement('meta'); meta.name = 'referrer';"
        " meta.content = 'no-referrer'; F.contentDocument.head.append(meta); return 0; })()"
    )
    evaluate(f"F.contentWindow.location.href = '/f3'; settled(4, {_LOAD_WAIT_MS})")
    return evaluate("F.contentWindow.navigation.entries().map((entry) => entry.url && new URL(entry.url).pathname)")


def test_a_frame_s_referrer_policy_hides_the_url_of_its_entry_where_the_history_is(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The policy hides the URL of F's entry in the entry that the history is at, /f2's, as Chrome's
    # NavigationControllerImpl::DidChangeReferrerPolicy() sets it on the frame's entry in the last committed entry,
    # whatever item that is of, and F's entry of /f1 keeps its URL, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_frame_s_referrer_policy_beside_another_entry(page.evaluate, server) == ["/f0", "/f1", None, "/f3"]


def _a_traversal_of_a_frame_beside_a_failed_one(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """F's traversal back to /f1 fails beside G's to /g0, and then the page goes forward to the entry of /f1 /g1, where
    only G's entry differs. Returns the frames' paths, history.length, the index of the entry where the history ends,
    and the paths that the server was asked for by the traversal back, in order, and then by the one forward."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_TWO_FRAMES) == 6
    # Whether Chrome's error page fires a load event differs from run to run, so only G's loads are waited for.
    evaluate(
        "window.loadOf = (load, ms) => new Promise((resolve) => {"
        " const deadline = performance.now() + ms;"
        " const check = () => loads.includes(load) || performance.now() >= deadline"
        " ? setTimeout(() => resolve(loads.includes(load)), 0) : setTimeout(check, 20);"
        " check(); }); 0"
    )
    quiet = f"new Promise((resolve) => setTimeout(() => resolve(0), {_QUIET_MS}))"
    server.routes["/f1"] = Route(b"", headers=[("Content-Type", HTML), *_NO_STORE], no_response=True)
    asked, before = _asked(server, "/f1"), len(server.paths())
    # Back to /f1 /g0, the second entry: F's error page commits in place of /f1, beside G's /g0.
    assert evaluate(f"history.go(-4); loadOf('G /g0', {_LOAD_WAIT_MS})") is True
    _wait_until_asked(server, {"/f1": asked + 1})
    evaluate(quiet)
    back = sorted(without_favicon(server.paths()[before:]))
    before = len(server.paths())
    assert evaluate(f"history.forward(); loadOf('G /g1', {_LOAD_WAIT_MS})") is True
    evaluate(quiet)
    forward = without_favicon(server.paths()[before:])
    return [*evaluate(f"[pathOf(F), pathOf(G), history.length, {_ENTRY_INDEX}]"), back, forward]


def test_a_traversal_leaves_a_frame_s_error_page_of_its_entry(session: mitto.Session, server: RecordingServer) -> None:
    # The error page of F's traversal takes the item of the entry that it went to, as Chrome's
    # RenderFrameImpl::CommitFailedNavigation() takes the entry's page state, so the forward(), which F's entry of /f1
    # does not change, asks for nothing of F, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_traversal_of_a_frame_beside_a_failed_one(page.evaluate, server) == [
            "error",
            "/g1",
            6,
            2,
            ["/f1", "/g0"],
            ["/g1"],
        ]


def _a_top_level_state_beside_a_frame_s_commit(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """The top-level document pushes an entry, #a, and goes back within its document to /f2 /g1 as G's traversal to
    /g1 waits, and then forward to #a again, where G's entry is the /g3 that G shows. G's commit then moves the history
    to /f2 /g1 while the top-level document stays at #a, which updates its entry's state. The page then goes back and
    forward to /f2 /g1. Returns the top-level document's fragment and state there, the frames' paths and
    history.length."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_TWO_FRAMES) == 6
    evaluate("history.pushState(null, '', '#a'); 0")
    held = threading.Event()
    _hold(server, "/g1", held)
    g1 = _asked(server, "/g1")
    try:
        evaluate("history.go(-3); new Promise((resolve) => setTimeout(resolve, 300))")
        _wait_until_asked(server, {"/g1": g1 + 1})
        assert evaluate("location.hash") == ""
        evaluate("history.go(3); new Promise((resolve) => setTimeout(resolve, 300))")
        assert evaluate("location.hash") == "#a"
    finally:
        held.set()
    assert evaluate(f"settled(1, {_LOAD_WAIT_MS})") == ["G /g1"]
    evaluate("navigation.updateCurrentEntry({state: 7}); 0")
    # Back to /f1 /g1, which F loads, and forward to /f2 /g1 again, which F loads too.
    evaluate(f"history.go(-1); settled(2, {_LOAD_WAIT_MS})")
    evaluate(f"history.go(1); settled(3, {_LOAD_WAIT_MS})")
    evaluate(f"settled(4, {_QUIET_MS})")
    return evaluate(
        "[location.hash, navigation.currentEntry.getState() ?? null, pathOf(F), pathOf(G), loads, history.length]"
    )


def test_a_top_level_state_goes_nowhere_while_the_history_is_at_another_entry(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The state goes nowhere, as Chrome's UpdateStateForFrame() drops a state that is not of the item of the frame
    # entry in the entry that G's commit gave every frame (nav_entry_id), so /f2 /g1 keeps its own top-level item, as
    # Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_top_level_state_beside_a_frame_s_commit(page.evaluate, server) == [
            "",
            None,
            "/f2",
            "/g1",
            ["G /g1", "F /f1", "F /f2"],
            7,
        ]


def _a_frame_s_document_beside_its_pruned_entries(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """From /f1 /g0, F's traversal to /f2 waits beside G's to /g1 as a later traversal goes to /f1 /g1, where only G
    differs. F's commit, and then G's, leave F at /f2 while the history is at /f1 /g1, and the top-level document's
    pushState() then drops the entries of /f2. F's document pushes an entry, #x, and goes to /f3, and the page goes
    back. Returns F's path and fragment, history.length and the paths that the server was asked for from the
    pushState() on."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_TWO_FRAMES) == 6
    # Back to /f1 /g0, which both frames load.
    assert sorted(evaluate(f"history.go(-4); settled(2, {_LOAD_WAIT_MS})")) == ["F /f1", "G /g0"]
    held = {"F": threading.Event(), "G": threading.Event()}
    dropped = threading.Event()
    _hold(server, "/f2", held["F"])
    _hold(server, "/g1", dropped)
    f2, g1 = _asked(server, "/f2"), _asked(server, "/g1")
    try:
        # Forward to /f2 /g1, which both frames wait for.
        evaluate("history.go(2); 0")
        _wait_until_asked(server, {"/f2": f2 + 1, "/g1": g1 + 1})
        # From a later task, back from there, to /f1 /g1, where only G differs, which loads /g1 again.
        _hold(server, "/g1", held["G"])
        evaluate("history.go(-1); 0")
        _wait_until_asked(server, {"/g1": g1 + 2})
        for count, name in enumerate(["F", "G"], start=3):
            held[name].set()
            evaluate(f"settled({count}, {_LOAD_WAIT_MS})")
    finally:
        held["F"].set()
        held["G"].set()
        dropped.set()
    before = len(server.paths())
    evaluate("history.pushState(null, '', '#p'); F.contentWindow.history.pushState(null, '', '#x'); 0")
    evaluate(f"F.contentWindow.location.href = '/f3'; settled(5, {_LOAD_WAIT_MS})")
    evaluate(f"history.back(); settled(6, {_LOAD_WAIT_MS})")
    return [
        *evaluate("[pathOf(F), F.contentWindow.location.hash, history.length]"),
        without_favicon(server.paths()[before:]),
    ]


def test_a_frame_s_document_keeps_its_record_once_no_entry_holds_it(
    session: mitto.Session, server: RecordingServer
) -> None:
    # F's document of /f2 keeps the record of its navigation once the pushState() has dropped every entry of it, as
    # the frame's last committed entry keeps Chrome's FrameNavigationEntry, so the traversal back to F's entry of #x,
    # which names it, asks for /f2 again, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_frame_s_document_beside_its_pruned_entries(page.evaluate, server) == [
            "/f2",
            "#x",
            6,
            ["/f3", "/f2"],
        ]


def test_a_traversal_within_the_top_level_document_leaves_the_frames_traversals_that_wait(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The frames' loads go on through the pushState() and the traversal back within the top-level document, which
    # navigates no frame, and each commit moves the history to the entry that they went to, /f1 /g1, as Chrome for
    # Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_push_state_beside_waiting_traversals(page.evaluate, server) == [
            "/f1",
            "/g1",
            ["F /f1", "G /g1"],
            7,
            2,
        ]


@pytest.mark.parametrize(
    ("first", "expected"),
    [
        # C's load of /c1 goes on beside F's of /q1 and commits, which moves the history to the fourth entry, and F's
        # commit then moves it to the second.
        pytest.param("C", ["/q1", ["C /c1", "F /q1"], 4, 1], id="child-answered-first"),
        # F's commit takes C, and C's load of /c1 with it, though the server was asked for /c1.
        pytest.param("F", ["/q1", ["F /q1"], 4, 1], id="parent-answered-first"),
    ],
)
def test_a_traversal_of_a_frame_to_another_document_leaves_its_child_s_waiting_traversal(
    session: mitto.Session, server: RecordingServer, first: str, expected: list[Any]
) -> None:
    # Chrome's controller does not look below a frame that goes to another document (FindFramesToNavigate()), whose
    # frames go as its new document commits, and the frame's request takes the place of its own alone
    # (FrameTreeNode::TakeNavigationRequest()), as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_traversal_of_a_frame_beside_its_child_s(page.evaluate, server, first) == expected


# Keeps, in `events`, each navigateerror of the navigation of frame `name`'s window, as frame `frame` has it now.
_WATCH_NAVIGATE_ERRORS = """
  window.events = window.events || [];
  window.watchErrors = (name, frame) => frame.contentWindow.navigation.addEventListener('navigateerror',
    (event) => events.push(`${name} navigateerror ${event.error && event.error.name}`));
  0
"""


_REPORTING_FRAME = """<title>{path}</title><script>
const record = [];
navigation.addEventListener('navigate', (e) => record.push(`navigate ${new URL(e.destination.url).pathname}`));
navigation.addEventListener('navigateerror', (e) => record.push(`navigateerror ${e.error && e.error.name}`));
addEventListener('message', (e) => {
  if (e.data === 'back') {
    const result = navigation.back();
    result.committed.then(() => record.push('committed'), (error) => record.push(`committed ${error.name}`));
    result.finished.then(() => record.push('finished'), (error) => record.push(`finished ${error.name}`));
    e.source.postMessage('asked', '*');
  } else if (e.data === 'report') {
    e.source.postMessage([location.pathname, record], '*');
  }
});
</script>"""

_ASK_FRAME = (
    "new Promise((resolve) => {{ addEventListener('message', (e) => resolve(e.data), {{once: true}});"
    " X.contentWindow.postMessage('{message}', '*'); }})"
)


def _a_cross_site_frame_s_traversal_to_the_current_entry(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """Frame X, of another site than the page, and so in another process, goes back from /x2 to /x1, then waits for its
    response as its navigation.back() goes to /x0, as the page asks for one forward, to the current entry. Returns X's
    path, X's navigate and navigateerror events and how the committed and finished promises of its back() ended, as X
    reports them, and history.length."""
    for path in ("/x0", "/x1", "/x2"):
        server.page(path, _REPORTING_FRAME.replace("{path}", path), _NO_STORE)
    for path in ("/x0", "/x1", "/x2"):
        src = server.url(path).replace("127.0.0.1", "localhost")
        evaluate(
            "new Promise((resolve) => {"
            " window.X = window.X || document.body.appendChild(document.createElement('iframe'));"
            f" X.addEventListener('load', () => setTimeout(resolve, 0), {{once: true}}); X.src = '{src}';"
            " }).then(() => 0)"
        )
    evaluate(
        "new Promise((resolve) => {"
        " X.addEventListener('load', () => setTimeout(resolve, 0), {once: true}); history.back();"
        " }).then(() => history.length)"
    )
    held = threading.Event()
    server.routes["/x0"] = Route(
        _REPORTING_FRAME.replace("{path}", "/x0").encode(), headers=[("Content-Type", HTML), *_NO_STORE], hold=held
    )
    asked = _asked(server, "/x0")
    try:
        assert evaluate(_ASK_FRAME.format(message="back")) == "asked"
        _wait_until_asked(server, {"/x0": asked + 1})
        # Forward from the entry that X's traversal goes to, which is the current one.
        evaluate("history.forward(); new Promise((resolve) => setTimeout(resolve, 300))")
    finally:
        held.set()
    evaluate(f"new Promise((resolve) => setTimeout(resolve, {_QUIET_MS})).then(() => 0)")
    return [*evaluate(_ASK_FRAME.format(message="report")), evaluate("history.length")]


def test_a_traversal_to_the_current_entry_tells_a_frame_of_another_process_nothing(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The traversal of X, a frame of another site, ends with the others, and X's navigate event and its back()'s
    # promises stay as they were: FrameTreeNode::StopLoading() resets X's request, whose NavigationRequest tells the
    # frame only of a same-document load that holds a Navigation API key, and the top-level renderer's stop reaches the
    # frames of its process alone, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_cross_site_frame_s_traversal_to_the_current_entry(page.evaluate, server) == [
            "/x1",
            ["navigate /x0"],
            3,
        ]


def _a_traversal_to_the_current_entry(
    evaluate: Evaluate, server: RecordingServer, fetches: bool, sandboxed: bool = False
) -> list[Any]:
    """A frame's traversal back waits for its response, beside another frame's navigation, as the page asks for one
    forward, to the current entry; with `fetches`, a fetch() of the top-level document and one of the frame's wait too,
    and with `sandboxed`, a frame that its sandbox holds to itself asks for it. Returns the frames' paths, their loads,
    the navigateerror events of their windows, history.length and how each fetch() ended."""
    evaluate(_WATCH_LOADS + _WATCH_NAVIGATE_ERRORS)
    assert evaluate(_FRAME_ENTRIES) == 4
    # Back to /f2, the third entry.
    assert evaluate(f"window.F = frame; watch('F', F); history.back(); settled(1, {_LOAD_WAIT_MS})") == ["F /f2"]
    # A second frame, G, at /g0, in the current entry.
    evaluate(
        "new Promise((resolve) => {"
        " window.G = document.createElement('iframe');"
        " G.src = '/g0';"
        " G.addEventListener('load', () => setTimeout(resolve, 0), {once: true});"
        " document.body.append(G);"
        " }).then(() => { watch('G', G); watchErrors('F', F); watchErrors('G', G); return 0; })"
    )
    if sandboxed:
        # A third frame, S, whose sandbox holds its traversals to itself, in the current entry.
        evaluate(
            "new Promise((resolve) => {"
            " window.S = document.createElement('iframe');"
            " S.sandbox = 'allow-scripts allow-same-origin';"
            " S.src = '/s0';"
            " S.addEventListener('load', () => setTimeout(resolve, 0), {once: true});"
            " document.body.append(S);"
            " }).then(() => 0)"
        )
    held = threading.Event()
    _hold(server, "/g1", held)
    _hold(server, "/f1", held)
    server.routes["/fetched"] = Route(b"fetched", headers=[("Content-Type", "text/plain"), *_NO_STORE], hold=held)
    g1, f1, fetched = _asked(server, "/g1"), _asked(server, "/f1"), _asked(server, "/fetched")
    try:
        evaluate("G.contentWindow.location.href = '/g1'; 0")
        _wait_until_asked(server, {"/g1": g1 + 1})
        if fetches:
            evaluate(
                "window.fetched = {};"
                " for (const [name, w] of [['top', window], ['F', F.contentWindow]]) {"
                "  w.fetch('/fetched').then((response) => response.text())"
                "   .then((text) => { fetched[name] = text; }, (error) => { fetched[name] = `${error.name}: ${error.message}`; });"
                " }"
                " 0"
            )
            _wait_until_asked(server, {"/fetched": fetched + 2})
        evaluate("history.back(); 0")
        _wait_until_asked(server, {"/f1": f1 + 1})
        # Forward from the entry that F's traversal goes to, which is the current one, from a later task, which has
        # its time to reach the browser before the server answers.
        forward = "S.contentWindow.history.forward()" if sandboxed else "history.forward()"
        evaluate(f"{forward}; new Promise((resolve) => setTimeout(resolve, 300))")
    finally:
        held.set()
    evaluate(f"settled(loads.length + 1, {_QUIET_MS})")
    return evaluate(f"[pathOf(F), pathOf(G), loads.slice(1), events, history.length{', fetched' if fetches else ''}]")


@pytest.mark.parametrize(
    ("fetches", "sandboxed", "expected"),
    [
        # The top-level document's fetch() fails as window.stop() fails it, and so does the frame's, whose document
        # the stop reaches through the top-level one.
        pytest.param(
            True,
            False,
            [{"top": "TypeError: Failed to fetch", "F": "TypeError: Failed to fetch"}],
            id="with-fetches",
        ),
        # Chrome's controller stops the loading before it checks the asker's sandbox.
        pytest.param(False, True, [], id="sandboxed-asker"),
    ],
)
def test_a_traversal_to_the_current_entry_stops_every_frame_s_loading(
    session: mitto.Session, server: RecordingServer, fetches: bool, sandboxed: bool, expected: list[Any]
) -> None:
    # Chrome's controller stops the loading of every frame for a traversal to its last committed entry, and navigates
    # nothing (NavigationControllerImpl::NavigateToExistingPendingEntry(), FrameTree::StopLoading()): G's navigation
    # stops with F's traversal, each with a navigateerror, and so does the top-level document's loading, as
    # window.stop() stops it, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_traversal_to_the_current_entry(page.evaluate, server, fetches, sandboxed) == [
            "/f2",
            "/g0",
            [],
            ["F navigateerror AbortError", "G navigateerror AbortError"],
            4,
            *expected,
        ]


def _a_back_from_pagehide(
    evaluate: Evaluate,
    server: RecordingServer,
    path: str,
    fails: bool,
    push_state: bool = False,
    forward_first: bool = False,
) -> list[Any]:
    """The frame's document at /f3, the last of /f0 to /f3, has a pagehide listener that goes back in the top-level
    history. The frame goes to `path`: /f4 as a new navigation, or /f1 as a traversal; with `fails`, the server gives no
    HTTP response, and with `push_state`, the top-level document pushes an entry while the frame waits. With
    `forward_first`, the history goes back to /f1's entry first, whose document has the listener, which goes forward
    before it goes back. Returns the frame's path once it has loaded the document that back() asks for, history.length
    and the paths that the server was asked for from the frame's navigation on.

    Whether Chrome's error page fires its load event before back() takes its place differs from run to run, so the
    frame's loads are not among what it returns."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_FRAME_ENTRIES) == 4
    evaluate("window.F = frame; watch('F', F); 0")
    asks = "parent.history.back()"
    if forward_first:
        evaluate(f"history.go(-2); until(() => loads.includes('F /f1'), {_LOAD_WAIT_MS})")
        asks = "parent.history.forward(); parent.history.back()"
    mark = evaluate("loads.length")
    held = threading.Event()
    _hold(server, path, held, no_response=fails)
    before, asked = len(server.paths()), _asked(server, path)
    go = "F.contentWindow.location.href = '/f4'" if path == "/f4" else "history.go(-2)"
    try:
        evaluate(f"F.contentWindow.eval(\"addEventListener('pagehide', () => {{ {asks}; }})\"); {go}; 0")
        _wait_until_asked(server, {path: asked + 1})
        if push_state:
            evaluate("history.pushState(null, '', '?p'); 0")
    finally:
        held.set()
    # The navigation that back() makes asks for the frame's document before `path`.
    with server.requested:
        assert server.requested.wait_for(
            lambda: len(without_favicon(requested for requested, _ in server.requests[before:])) >= 2, TIMEOUT_SECONDS
        )
    paths = without_favicon(server.paths()[before:])
    evaluate(f"until(() => loads.slice({mark}).includes('F {paths[-1]}'), {_LOAD_WAIT_MS})")
    return [*evaluate("[pathOf(F), history.length]"), paths]


@pytest.mark.parametrize(
    ("path", "fails", "push_state", "expected"),
    [
        # The error page of a new navigation commits, in Chrome in a new frame host, before the old document unloads,
        # so back() goes from the error page's entry, the fifth, to /f3's.
        pytest.param("/f4", True, False, ["/f3", 5, ["/f4", "/f3"]], id="new-navigation-fails"),
        # The error page of a traversal: back() goes from the traversal's entry, the second, to /f0's, though the
        # pushState() dropped the pending entry and made another one meanwhile.
        pytest.param("/f1", True, True, ["/f0", 5, ["/f1", "/f0"]], id="traversal-fails-after-push-state"),
        pytest.param("/f1", True, False, ["/f0", 4, ["/f1", "/f0"]], id="traversal-fails"),
        # A document that commits: the old document unloads before Chrome's browser hears of the commit, so back()
        # goes from the entries before it, from /f3's for a new navigation, and from the traversal's pending one.
        pytest.param("/f4", False, False, ["/f2", 5, ["/f4", "/f2"]], id="new-navigation-commits"),
        pytest.param("/f1", False, False, ["/f0", 4, ["/f1", "/f0"]], id="traversal-commits"),
    ],
)
def test_what_the_unload_listeners_ask_of_the_history_as_an_error_page_commits_counts_from_its_entry(
    session: mitto.Session, server: RecordingServer, path: str, fails: bool, push_state: bool, expected: list[Any]
) -> None:
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_back_from_pagehide(page.evaluate, server, path, fails, push_state) == expected


def test_what_the_unload_listeners_ask_of_the_history_fits_the_entries_that_an_error_page_leaves(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The error page's entry, the third, takes the place of /f2's and /f3's, so forward() goes nowhere, and back() goes
    # from the error page's entry to /f1's, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_back_from_pagehide(page.evaluate, server, "/f4", fails=True, forward_first=True) == [
            "/f1",
            3,
            ["/f4", "/f1"],
        ]


def _a_back_and_forward_from_pagehide(evaluate: Evaluate, server: RecordingServer, back_to_f1: bool) -> list[Any]:
    """The frame's document at /f3, the last of /f0 to /f3, or at /f1 with `back_to_f1`, once the history has gone back
    to /f1's entry, has a pagehide listener that goes back and then forward in the top-level history, as the frame goes
    to /f4, whose server gives no HTTP response. Returns the frame's path once the history has had time to settle, and
    history.length."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_FRAME_ENTRIES) == 4
    evaluate("window.F = frame; watch('F', F); 0")
    if back_to_f1:
        evaluate(f"history.go(-2); until(() => loads.includes('F /f1'), {_LOAD_WAIT_MS})")
    held = threading.Event()
    _hold(server, "/f4", held, no_response=True)
    asked = _asked(server, "/f4")
    try:
        evaluate(
            "F.contentWindow.eval(\"addEventListener('pagehide', () => {"
            ' parent.history.back(); parent.history.forward(); })");'
            " F.contentWindow.location.href = '/f4'; 0"
        )
        _wait_until_asked(server, {"/f4": asked + 1})
    finally:
        held.set()
    evaluate(f"new Promise((resolve) => setTimeout(() => resolve(0), {_QUIET_MS}))")
    return evaluate("[pathOf(F), history.length]")


@pytest.mark.parametrize(
    ("back_to_f1", "expected"),
    [
        # From the last entry, forward() goes nowhere, as the top-level renderer checks the offset against the counts
        # that it has, which have no forward entry, so back() goes on, from the error page's entry to /f3's.
        pytest.param(False, ["/f3", 5], id="last-entry"),
        # From /f1's, forward() goes from back()'s pending entry to the error page's, which is then the one that the
        # history is at, so Chrome's controller stops the frame's loading, back()'s traversal among it, and the frame
        # stays on its error page, whose entry takes the place of /f2's and /f3's.
        pytest.param(True, ["error", 3], id="middle-entry"),
    ],
)
def test_a_traversal_that_unload_listeners_ask_for_to_an_error_page_s_entry_goes_to_it(
    session: mitto.Session, server: RecordingServer, back_to_f1: bool, expected: list[Any]
) -> None:
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_back_and_forward_from_pagehide(page.evaluate, server, back_to_f1) == expected


def _a_push_state_and_back_from_pagehide(evaluate: Evaluate, server: RecordingServer) -> str:
    """The history goes back to /f0's entry, the first of the frame's /f0 to /f3, whose document has a pagehide
    listener that pushes a top-level entry and then goes back, as a traversal forward to /f3's entry, which the server
    gives no HTTP response for, ends in the frame's error page. Returns the frame's path once the history has had time
    to settle."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_FRAME_ENTRIES) == 4
    evaluate(f"window.F = frame; watch('F', F); history.go(-3); until(() => loads.includes('F /f0'), {_LOAD_WAIT_MS})")
    held = threading.Event()
    _hold(server, "/f3", held, no_response=True)
    asked = _asked(server, "/f3")
    try:
        evaluate(
            "F.contentWindow.eval(\"addEventListener('pagehide', () => {"
            " parent.history.pushState(null, '', '?p'); parent.history.back(); })\");"
            " history.go(3); 0"
        )
        _wait_until_asked(server, {"/f3": asked + 1})
    finally:
        held.set()
    evaluate(f"new Promise((resolve) => setTimeout(() => resolve(0), {_QUIET_MS}))")
    return evaluate("pathOf(F)")


def test_a_frame_stays_on_its_error_page_where_unload_listeners_push_an_entry_and_go_back(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The pushState() prunes the entry that the error page goes to before the error page has it, a Known Gap, so back()
    # goes from the entries as they are then; the frame stays on its error page, as in Chrome for Testing 157.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_push_state_and_back_from_pagehide(page.evaluate, server) == "error"


def _a_back_and_navigation_forward_from_pagehide(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """The frame's entries are /f0 to /f3, and the top-level document pushes ?a beside /f3's and goes back, so the
    pushed entry is the one after the current one. /f3's pagehide listener goes back in the top-level history and then
    forward with the top-level navigation.forward(), as the frame goes to /f4, whose server gives no HTTP response.
    Returns the frame's path once it has loaded /f3 again, history.length, the top-level document's query and how
    navigation.forward()'s committed promise ended."""
    evaluate(_WATCH_LOADS)
    assert evaluate(_FRAME_ENTRIES) == 4
    evaluate(
        "window.F = frame; watch('F', F); history.pushState(null, '', '?a');"
        " window.forwardNow = () => {"
        " window.forwarded = navigation.forward().committed.then(() => 'committed', (error) => error.name); };"
        " new Promise((resolve) => {"
        " addEventListener('popstate', () => setTimeout(resolve, 0), {once: true}); history.back(); })"
        ".then(() => history.length)"
    )
    held = threading.Event()
    _hold(server, "/f4", held, no_response=True)
    asked = _asked(server, "/f4")
    try:
        evaluate(
            "F.contentWindow.eval(\"addEventListener('pagehide', () => {"
            ' parent.history.back(); parent.forwardNow(); })");'
            " F.contentWindow.location.href = '/f4'; 0"
        )
        _wait_until_asked(server, {"/f4": asked + 1})
    finally:
        held.set()
    evaluate(f"until(() => loads.at(-1) === 'F /f3', {_LOAD_WAIT_MS})")
    return evaluate("forwarded.then((forward) => [pathOf(F), history.length, location.search, forward])")


def test_a_key_that_unload_listeners_ask_for_is_not_among_the_entries_that_an_error_page_prunes(
    session: mitto.Session, server: RecordingServer
) -> None:
    # The error page's entry takes the place of the pushed one, so navigation.forward()'s key is among no entry, and its
    # traversal goes nowhere, while back() takes the frame from its error page to /f3, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_back_and_navigation_forward_from_pagehide(page.evaluate, server) == [
            "/f3",
            5,
            "",
            "InvalidStateError",
        ]


def _a_back_from_pagehide_under_a_sandboxed_frame(evaluate: Evaluate, server: RecordingServer) -> list[Any]:
    """Frame P, sandboxed with allow-scripts allow-same-origin, at /p0, holds frame C at /c0, which goes to /c1. /c1's
    pagehide listener goes back in P's history, the top-level one, as C goes to /f4, whose server gives no HTTP
    response. Returns C's path once the history has had time to settle, and history.length."""
    evaluate(_WATCH_LOADS)
    evaluate(
        "new Promise((resolve) => {"
        " window.P = document.createElement('iframe'); P.sandbox = 'allow-scripts allow-same-origin';"
        " P.addEventListener('load', () => setTimeout(resolve, 0), {once: true});"
        " P.src = '/p0'; document.body.append(P); })"
        ".then(() => { window.C = P.contentDocument.querySelector('iframe'); watch('C', C); return 0; })"
    )
    assert (
        evaluate(
            "new Promise((resolve) => {"
            " C.addEventListener('load', () => setTimeout(resolve, 0), {once: true});"
            " C.contentWindow.location.href = '/c1'; }).then(() => history.length)"
        )
        == 2
    )
    mark = evaluate("loads.length")
    held = threading.Event()
    _hold(server, "/f4", held, no_response=True)
    asked = _asked(server, "/f4")
    try:
        evaluate(
            "C.contentWindow.eval(\"addEventListener('pagehide', () => parent.history.back())\");"
            " C.contentWindow.location.href = '/f4'; 0"
        )
        _wait_until_asked(server, {"/f4": asked + 1})
    finally:
        held.set()
    evaluate(f"until(() => loads.slice({mark}).includes('C /c1'), {_LOAD_WAIT_MS})")
    return evaluate("[pathOf(C), history.length]")


def test_a_traversal_that_unload_listeners_under_a_sandboxed_frame_ask_for_compares_the_error_page(
    session: mitto.Session, server: RecordingServer
) -> None:
    # P's sandbox keeps its traversals to P and the frames under it: back() from C's error page's entry goes to /c1's,
    # which navigates C alone, as Chrome's controller compares the entry with C's error page, its last committed one,
    # and so C goes back to /c1, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _a_back_from_pagehide_under_a_sandboxed_frame(page.evaluate, server) == ["/c1", 3]


def _asks_from_pagehide_past_the_entry_that_an_error_page_drops(
    evaluate: Evaluate, server: RecordingServer, asks: str
) -> list[Any]:
    """The top-level document has entry 0 with frame F at /f0, pushes ?b for entry 1, and F goes to /f1 for entry 2;
    the top-level document then pushes ?p1 to ?p47, so the history holds 50 entries, the most it keeps. As F goes to
    /f4, whose server gives no HTTP response, so that F's error page adds a 51st entry, which drops entry 0, /f1's
    pagehide listener asks, by `asks`: "go" goes back 49 entries in the top-level history and then back again, "key"
    traverses the top-level navigation to the key of entry 0's item, and "go-key" goes back 49 entries and back again,
    and then traverses to the key of ?b's item. Returns F's path once it has loaded the document that it ends at,
    history.length, the top-level document's query and how the traversal to a key ended, if one was asked for."""
    evaluate(_WATCH_LOADS)
    assert (
        evaluate(
            "new Promise((resolve) => {"
            " window.F = document.createElement('iframe');"
            " F.addEventListener('load', () => setTimeout(resolve, 0), {once: true});"
            " F.src = '/f0'; document.body.append(F); })"
            ".then(() => { window.firstKey = navigation.currentEntry.key; watch('F', F);"
            " history.pushState(null, '', '?b'); window.bKey = navigation.currentEntry.key;"
            " return new Promise((resolve) => {"
            " F.addEventListener('load', () => setTimeout(resolve, 0), {once: true});"
            " F.contentWindow.location.href = '/f1'; }); })"
            ".then(() => { for (let i = 1; i <= 47; i++) history.pushState(null, '', '?p' + i);"
            " return history.length; })"
        )
        == 50
    )
    ask, last = {
        "go": ("parent.history.go(-49); parent.history.back()", "F /f0"),
        "key": ("parent.traverseTo(parent.firstKey)", "F error"),
        "go-key": ("parent.history.go(-49); parent.history.back(); parent.traverseTo(parent.bKey)", "F /f1"),
    }[asks]
    mark = evaluate(
        "window.keyResult = Promise.resolve(null); window.traverseTo = (key) => {"
        " keyResult = navigation.traverseTo(key).committed.then(() => 'committed', (error) => error.name); };"
        " loads.length"
    )
    held = threading.Event()
    _hold(server, "/f4", held, no_response=True)
    asked = _asked(server, "/f4")
    try:
        evaluate(
            f"F.contentWindow.eval(\"addEventListener('pagehide', () => {{ {ask}; }})\");"
            " F.contentWindow.location.href = '/f4'; 0"
        )
        _wait_until_asked(server, {"/f4": asked + 1})
    finally:
        held.set()
    evaluate(f"until(() => loads.slice({mark}).includes('{last}'), {_LOAD_WAIT_MS})")
    return evaluate("keyResult.then((result) => [pathOf(F), history.length, location.search, result])")


@pytest.mark.parametrize(
    ("asks", "expected"),
    [
        ("go", ["/f0", 50, "?b", None]),
        ("key", ["error", 50, "?p47", "InvalidStateError"]),
        ("go-key", ["/f1", 50, "?b", "committed"]),
    ],
)
def test_what_unload_listeners_ask_of_the_history_misses_the_entry_that_an_error_page_s_entry_drops(
    session: mitto.Session, server: RecordingServer, asks: str, expected: list[Any]
) -> None:
    # F's error page's entry is the 51st, so it drops entry 0: going back 49 entries reaches entry 1, as the error
    # page's entry is the 50th then, and nothing reaches entry 0 after it, neither going back again nor a traversal to
    # its key, which finds no entry, while a traversal to a key goes on from entry 1, as Chrome for Testing 157 does.
    url = _frame_pages(server)
    with _open_page(session, url) as page:
        assert _asks_from_pagehide_past_the_entry_that_an_error_page_drops(page.evaluate, server, asks) == expected
