"""The focusing steps of autofocus, dialogs, popovers and constraint validation in a Page, as Chrome 157 gives them.

tests/focus_steps_cases.js runs in a Page at an empty page that a local server gives: what show(), showModal() and
close() of a dialog focus, the inertness of a modal dialog, what showPopover() and hidePopover() focus, and the focus
that reportValidity() and a form's submission give the first invalid control. A top-level document processes its
autofocus candidates once, so each autofocus case is a page of its own, _AUTOFOCUS_PAGES, which a Page of its own
opens: the page's markup in a body whose head watches the focus events at elements and the focused element at the
first animation frame after the parser's end, and _AUTOFOCUS_RESULT gives what they saw and the focused element after
the page's own steps.
Each case's value, and the console messages that the page's documents added, are compared with what Chrome for Testing
157.0.8103.79 gave for the same pages and scripts, in tests/data/focus_steps_cases.json, whose messages are those that
the DevTools protocol's Log domain gave. docs/runtime.md, "Focus", says what a Page does.
"""

import http.server
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any
from urllib.parse import quote, unquote, urlsplit

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "focus_steps_cases.js").read_text(encoding="utf-8")
_PAGE = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
_AUTOFOCUS_PATH = "/autofocus/"

# What the head of each autofocus page does: it names each focus event that the window sees at an element, and keeps
# the focused element of the first animation frame that finds the document parsed, which follows frames and shadow
# roots, as chain() does. The window's own events are not kept: Chrome fires its focus as the tab takes the focus at
# load, before the page's steps or after them.
#
# On a slow machine the head's script uses up the parser's first 10 ms, so that the parser yields after the first token
# of the body, and a frame may come there. So that token is of a <p> that no case is about: an autofocus element in its
# place would have the focus before the script behind it ran.
_AUTOFOCUS_HEAD = """<!DOCTYPE html><html><head><title>t</title><script>
const named = (target) => {
  if (target === null) return "null";
  if (target === window) return "window";
  if (target.nodeType === Node.DOCUMENT_NODE) return "document";
  return target.id || target.nodeName;
};
window.events = [];
for (const type of ["focus", "blur", "focusin", "focusout"]) {
  window.addEventListener(type, (e) => e.target !== window && events.push(e.type + ">" + named(e.target)), true);
}
window.chain = () => {
  const chain = [];
  for (let root = document; root; ) {
    const element = root.activeElement;
    chain.push(named(element));
    if (element && element.shadowRoot && element.shadowRoot.activeElement) {
      root = element.shadowRoot;
    } else if (element && element.localName === "iframe") {
      try {
        root = element.contentDocument;
      } catch (e) {
        root = null;
      }
    } else {
      root = null;
    }
  }
  return chain.join("/");
};
window.firstFrame = new Promise((resolve) => {
  const look = () => (document.readyState === "loading" ? requestAnimationFrame(look) : resolve(chain()));
  requestAnimationFrame(look);
});
</script></head><body><p></p>"""

# What an autofocus page gives: the focused element at that animation frame and once a page's own after() has run, and
# the focus events between.
_AUTOFOCUS_RESULT = """(async () => {
  const frames = () =>
    new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(resolve, 0))));
  const first = await firstFrame;
  await frames();
  if (window.after) {
    await window.after();
    await frames();
  }
  return JSON.stringify([first, chain(), ...events]);
})()"""

# Each autofocus case's markup, after the head, and the fragment of the URL that the Page opens it at. A case with a
# frame waits for the frame's load, and its first animation frame, which may come before that or after, is not kept.
_FRAME_LOADED = (
    "const loaded = new Promise((resolve) => document.getElementById('f').onload = resolve);"
    " window.after = () => loaded; window.firstFrame = Promise.resolve('not kept');"
)
_AUTOFOCUS_PAGES: dict[str, tuple[str, str]] = {
    "the parser's autofocus element": ("<input id=a><input id=b autofocus>", ""),
    "the first autofocus element": ("<input id=a autofocus><input id=b autofocus>", ""),
    "an autofocus element that a script inserts": (
        "<input id=a><script>const b = document.createElement('input'); b.id = 'b'; b.autofocus = true;"
        " document.body.append(b);</script>",
        "",
    ),
    "autofocus is processed once": (
        "<input id=a autofocus><script>window.after = () => { const c = document.createElement('input');"
        " c.id = 'c'; c.autofocus = true; document.body.append(c); };</script>",
        "",
    ),
    "an element that has the focus stops autofocus": (
        "<input id=x><script>document.getElementById('x').focus();</script><input id=y autofocus>",
        "",
    ),
    "a fragment stops autofocus": ("<div id=target>t</div><input id=a autofocus>", "target"),
    "a candidate that can't have the focus is passed over": (
        "<div id=d autofocus>d</div><div popover><input id=p autofocus></div><input id=b autofocus>",
        "",
    ),
    "a candidate that a script removed is passed over": (
        "<input id=a autofocus><input id=b autofocus><script>document.getElementById('a').remove();</script>",
        "",
    ),
    "autofocus in a shadow tree": (
        "<div id=host><template shadowrootmode=open><input id=s autofocus></template></div>",
        "",
    ),
    "autofocus in a frame": (
        '<iframe id=f srcdoc="<input id=i autofocus>"></iframe><script>' + _FRAME_LOADED + "</script>",
        "",
    ),
    "autofocus in a sandboxed frame": (
        '<iframe id=f sandbox srcdoc="<input id=i autofocus>"></iframe><script>' + _FRAME_LOADED + "</script>",
        "",
    ),
    "autofocus in a frame of another origin": (
        '<iframe id=f sandbox=allow-scripts srcdoc="<input id=i autofocus>"></iframe><script>'
        + _FRAME_LOADED
        + "</script>",
        "",
    ),
    "a fragment of a frame's URL stops its autofocus": (
        f'<iframe id=f src="{_AUTOFOCUS_PATH}{quote("a fragment stops autofocus")}#target"></iframe><script>'
        + _FRAME_LOADED
        + "</script>",
        "",
    ),
    "the dialog focusing steps end autofocus": (
        "<dialog id=d><button id=b>b</button></dialog><script>document.getElementById('d').show();</script>"
        "<input id=a autofocus>",
        "",
    ),
    "a popover's focusing steps end autofocus": (
        "<div id=p popover><input id=b autofocus></div><script>document.getElementById('p').showPopover();</script>"
        "<input id=a autofocus>",
        "",
    ),
}

_CHROME: dict[str, Any] = json.loads((_TESTS / "data" / "focus_steps_cases.json").read_text(encoding="utf-8"))


def autofocus_page(name: str) -> bytes:
    """The autofocus page of the case named `name`."""
    markup, _ = _AUTOFOCUS_PAGES[name]
    return (_AUTOFOCUS_HEAD + markup + "</body></html>").encode()


@pytest.fixture(scope="module")
def origin() -> Iterator[str]:
    """Serve the empty page and the autofocus pages at 127.0.0.1, and return the origin."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            path = unquote(urlsplit(self.path).path)
            name = path.removeprefix(_AUTOFOCUS_PATH)
            body = autofocus_page(name) if path.startswith(_AUTOFOCUS_PATH) and name in _AUTOFOCUS_PAGES else _PAGE
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}"
    finally:
        server.shutdown()
        server.server_close()


def messages(page: Any) -> list[list[str]]:
    """The console messages of `page` as the record keeps them: each one's level and text."""
    return [[message.level, message.text] for message in page.console_messages]


@pytest.fixture(scope="module")
def session() -> Iterator[mitto.Session]:
    """A Session for the module's Pages, or skip without the library and a Page program."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    with mitto.Session() as session:
        yield session


@pytest.fixture(scope="module")
def cases(session: mitto.Session, origin: str) -> dict[str, Any]:
    """What each case of tests/focus_steps_cases.js gave in a Page at the empty page, and its console messages."""
    with session._open_page(origin + "/", timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        console = messages(page)
    return {"cases": json.loads(result), "console": console}


@pytest.mark.parametrize("name", list(_CHROME["cases"]))
def test_a_focusing_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases["cases"].get(name) == _CHROME["cases"][name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, Any]) -> None:
    assert list(cases["cases"]) == list(_CHROME["cases"])


def test_the_console_says_what_chrome_s_says(cases: dict[str, Any]) -> None:
    assert cases["console"] == _CHROME["console"]


@pytest.mark.parametrize("name", list(_AUTOFOCUS_PAGES))
def test_an_autofocus_page_gives_what_chrome_gives(session: mitto.Session, origin: str, name: str) -> None:
    _, fragment = _AUTOFOCUS_PAGES[name]
    url = origin + _AUTOFOCUS_PATH + quote(name) + ("#" + fragment if fragment else "")
    with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        result = page.evaluate(_AUTOFOCUS_RESULT, timeout=_TIMEOUT_SECONDS)
        console = messages(page)
    assert {"result": result, "console": console} == _CHROME["autofocus"][name]
