"""Focus in a Page that a Session opened, as Chrome 157 gives it.

tests/focus_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared
with what Chrome for Testing 157.0.8103.79 gave for the same script on the same page, in tests/data/focus_cases.json:
focus(), blur(), activeElement and hasFocus(), the focus events and their order, which elements can have the focus,
shadow trees and delegatesFocus, what removal, moveBefore(), an attribute and a style do to the focused element,
:focus, :focus-visible and :focus-within, labels, select(), editing hosts, embeds, and the focus of frames. The cases
of _NAVIGATION_CASES leave their page, so each has a Page of its own, as it had a Chrome of its own. A Session's Page
runs them all, as some wait for animation frames and tasks. Those of _FRAGMENT_CASES open a page of their own, whose
fragment, or whose frame's, names an element. docs/runtime.md, "Focus", says what a Page does.
"""

import http.server
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "focus_cases.js").read_text(encoding="utf-8")
_PAGE = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
_CHROME: dict[str, Any] = json.loads((_TESTS / "data" / "focus_cases.json").read_text(encoding="utf-8"))
_CHROME_CASES: dict[str, str] = _CHROME["cases"]

# Cases that leave the page: each script with whether it leaves the document, whose value counts for nothing then.
_FOCUS_A_FRAME = "document.body.appendChild(document.createElement('iframe')).contentWindow.focus();"
_HEAR = (
    "window.heard = []; for (const type of ['pageshow', 'focus', 'blur'])"
    " addEventListener(type, () => heard.push([type, document.hasFocus()])); 0"
)
_ONCE_SETTLED = (
    "new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(() => setTimeout(resolve, 0))))"
)
_FOCUS_ONCE_SETTLED = (
    _ONCE_SETTLED + ".then(() => [document.hasFocus(), document.activeElement.nodeName, window.heard || null])"
)
_NAVIGATION_CASES: dict[str, list[tuple[str, bool]]] = {
    "a page after one whose frame had the focus": [
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back after one whose frame had the focus": [
        (_HEAR, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back after one that had the focus itself": [
        (_HEAR, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back whose focused frame had gone": [
        (_FOCUS_A_FRAME + _HEAR, False),
        ("document.querySelector('iframe').remove(); " + _FOCUS_ONCE_SETTLED, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back without the focus after one whose frame had it": [
        (_FOCUS_A_FRAME + _HEAR, False),
        ("document.querySelector('iframe').remove(); " + _FOCUS_ONCE_SETTLED, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("document.body.appendChild(document.createElement('input')).focus(); 0", False),
        (_FOCUS_ONCE_SETTLED, False),
    ],
    "a page that the cache gives back with its focused element": [
        ("document.body.appendChild(document.createElement('input')).focus(); 0", False),
        (_HEAR, False),
        ("location.href = '/next'; 0", True),
        (_FOCUS_A_FRAME + _FOCUS_ONCE_SETTLED, False),
        ("history.back(); 0", True),
        (_FOCUS_ONCE_SETTLED, False),
        ("[':focus', ':focus-visible'].map((s) => document.querySelector('input').matches(s))", False),
        ("document.activeElement.blur(); 0", False),
        (_FOCUS_ONCE_SETTLED, False),
    ],
}

# Pages whose URL, or whose frame's, has a fragment that names a focusable element, and what each gives once it has
# settled: the element that has the focus, that of the frame's document, and the element that the fragment indicates.
_HTML = "text/html; charset=utf-8"
_FRAMED = (
    "<!DOCTYPE html><title>t</title><body><div id=before tabindex=0></div><iframe src={}></iframe>"
    "<div id=after tabindex=0></div>"
)
_FILES: dict[str, tuple[str, bytes]] = {
    "/image.svg": (
        "image/svg+xml",
        b"<svg xmlns='http://www.w3.org/2000/svg' id='root' tabindex='0' width='10' height='10'></svg>",
    ),
    "/frame.html": (_HTML, b"<!DOCTYPE html><title>t</title><body><p id=root tabindex=0>r</p>"),
    "/svg-in-a-frame": (_HTML, _FRAMED.format("/image.svg#root").encode()),
    "/html-in-a-frame": (_HTML, _FRAMED.format("/frame.html#root").encode()),
}
_IN_THE_FRAME = _ONCE_SETTLED + (
    ".then(() => { const inner = document.querySelector('iframe').contentDocument;"
    " return [document.activeElement.nodeName, inner.activeElement ? inner.activeElement.nodeName : null,"
    " inner.querySelector(':target').id]; })"
)
_IN_THE_PAGE = _ONCE_SETTLED + (
    ".then(() => [document.activeElement ? document.activeElement.nodeName : null,"
    " document.querySelector(':target').id])"
)
_FRAGMENT_CASES: dict[str, tuple[str, str]] = {
    "an SVG document in a frame": ("svg-in-a-frame", _IN_THE_FRAME),
    "an HTML document in a frame": ("html-in-a-frame", _IN_THE_FRAME),
    "an SVG document of its own": ("image.svg#root", _IN_THE_PAGE),
}


@pytest.fixture(scope="module")
def page_url() -> Iterator[str]:
    """Serve _FILES at 127.0.0.1, and the empty page at every other path, and return its URL."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            content_type, body = _FILES.get(self.path, (_HTML, _PAGE))
            self.send_response(200)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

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


@pytest.fixture(scope="module")
def session() -> Iterator[mitto.Session]:
    """Open a Session for the module's Pages, or skip without the library and a Page program."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    with mitto.Session() as session:
        yield session


@pytest.fixture(scope="module")
def cases(session: mitto.Session, page_url: str) -> dict[str, str]:
    """Return what each case gave in a Page at the empty page."""
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_focus_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


@pytest.mark.parametrize("name", list(_NAVIGATION_CASES))
def test_a_page_has_the_focus_as_in_chrome_after_a_navigation(session: mitto.Session, page_url: str, name: str) -> None:
    values: list[Any] = []
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        for script, leaves in _NAVIGATION_CASES[name]:
            value = page.evaluate(script, timeout=_TIMEOUT_SECONDS)
            if not leaves:
                values.append(value)
                continue
            while page.wait_for_navigation(timeout=_TIMEOUT_SECONDS).same_document:
                pass
    assert values == _CHROME["navigations"][name]


@pytest.mark.parametrize("name", list(_FRAGMENT_CASES))
def test_a_fragment_gives_the_focus_as_in_chrome(session: mitto.Session, page_url: str, name: str) -> None:
    path, script = _FRAGMENT_CASES[name]
    with session._open_page(page_url + path, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == _CHROME["fragments"][name]


# Checking the two buttons of a radio group in turn, in a form of few and of many other groups that each remember the
# button that last had the focus: each check asks for its own group's, as a reset of a form does for each group, which
# must not look at the others. The least of a few rounds is what a busy machine disturbs least.
_CHECKS_BESIDE_OTHER_GROUPS = """(() => {
  const timeBeside = (groups) => {
    const form = document.createElement("form");
    for (let i = 0; i < groups; ++i) form.insertAdjacentHTML("beforeend", `<input type=radio name=g${i}>`);
    form.insertAdjacentHTML("beforeend", "<input type=radio name=checked><input type=radio name=checked>");
    document.body.append(form);
    const buttons = [...form.children];
    const [a, b] = buttons.splice(groups);
    for (const button of buttons) button.focus();
    let least = Infinity;
    for (let round = 0; round < 5; ++round) {
      const start = performance.now();
      for (let i = 0; i < 4000; ++i) {
        a.checked = true;
        b.checked = true;
      }
      least = Math.min(least, performance.now() - start);
    }
    form.remove();
    return least;
  };
  return [timeBeside(10), timeBeside(250)];
})()"""


def test_a_radio_group_finds_the_button_it_remembers_without_the_other_groups(
    session: mitto.Session, page_url: str
) -> None:
    with session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        few, many = page.evaluate(_CHECKS_BESIDE_OTHER_GROUPS, timeout=_TIMEOUT_SECONDS)
    # 25 times as many groups may take no more than four times as long.
    assert many < few * 4, (few, many)
