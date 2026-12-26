"""The classes of UI events in a Page that a Session opened, as Chrome 157 gives them.

tests/ui_event_cases.js runs in a Page at an empty page that a local server gives, and each case's value is compared
with what Chrome for Testing 157.0.8103.79 gave for the same script on the same page, in
tests/data/ui_event_cases.json: UIEvent and the classes that inherit from it as a script makes them, with their init
dictionaries, defaults, legacy init functions and errors, where a mouse event is from its target and its layer, what a
dispatch does to them, and the click that a label fires for another. What the key of a Machine's shortcuts is depends
on its platform, which Chrome's Mac is not a Page's, so that case is apart. docs/runtime.md, "UI events", says what a
Page does.
"""

import contextlib
import http.server
import json
import re
import threading
from collections.abc import Generator, Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "ui_event_cases.js").read_text(encoding="utf-8")
_PAGE = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
_SCROLLED_PAGE = (
    b"<!DOCTYPE html><div style='height: 5000px'></div>"
    b"<script>scrollTo(0, 300); parent.postMessage(scrollY, '*')</script>"
)
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "ui_event_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
# A number with so many decimals comes from a sine, a cosine or a tangent, whose last digits each Host's C library decides.
_ANGLE = re.compile(r"\d\.\d{12,}")


class _EmptyPageHandler(http.server.BaseHTTPRequestHandler):
    """Gives a page that scrolls itself at /scrolled, and the empty page at every other path."""

    def do_GET(self) -> None:
        body = _SCROLLED_PAGE if self.path == "/scrolled" else _PAGE
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@contextlib.contextmanager
def _open_page(scale: float) -> Generator[Any]:
    """Open a Page at the empty page on a display of `scale`, or skip without the library and a Page program."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    server = QuietServer(("127.0.0.1", 0), _EmptyPageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    machine = mitto.Machine.draw(seed=1, scale=scale)
    try:
        url = f"http://127.0.0.1:{server.server_port}/"
        with (
            mitto.Session(machine=machine) as session,
            session._open_page(url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            yield page
    finally:
        server.shutdown()
        server.server_close()


@pytest.fixture(scope="module")
def page() -> Iterator[Any]:
    """Open a Page on a display of the scale that Chrome was asked on."""
    with _open_page(scale=1.0) as page:
        yield page


@pytest.fixture(scope="module")
def cases(page: Any) -> dict[str, str]:
    """Return what each case gave in the Page."""
    page_cases: dict[str, str] = json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS))
    return page_cases


def _rounded(value: str) -> str:
    """Return a case's value with its angles to 12 digits."""
    return _ANGLE.sub(lambda angle: f"{float(angle[0]):.12g}", value)


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_ui_event_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert _rounded(cases[name]) == _rounded(_CHROME_CASES[name])


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


@pytest.mark.parametrize(("host", "page_y"), [("127.0.0.1", 305), ("localhost", 5)])
def test_a_view_adds_its_scroll_offset_unless_it_is_of_another_site(page: Any, host: str, page_y: int) -> None:
    # As Blink's InitCoordinates() asks a LocalDOMWindow alone. localhost is another site than 127.0.0.1, so Chrome has its
    # frame in another process, and the page's script has a RemoteDOMWindow for it.
    script = """(async (host) => {
      const frame = document.createElement("iframe");
      const scrolled = new Promise((resolve) => addEventListener("message", (e) => resolve(e.data), { once: true }));
      frame.src = `http://${host}:${location.port}/scrolled`;
      document.body.append(frame);
      const scrollY = await scrolled;
      const event = new MouseEvent("click", { clientX: 4, clientY: 5, view: frame.contentWindow });
      const place = [scrollY, event.pageX, event.pageY];
      frame.remove();
      return place;
    })"""
    assert page.evaluate(f"{script}({json.dumps(host)})", timeout=_TIMEOUT_SECONDS) == [300, 4, page_y]


def test_accel_is_the_control_key_on_windows(page: Any) -> None:
    # As Blink's GetModifierState() has it for every platform but macOS, whose Accel is the Meta key.
    script = (
        "[navigator.platform, new KeyboardEvent('keydown', {ctrlKey: true}).getModifierState('Accel'),"
        " new MouseEvent('click', {metaKey: true}).getModifierState('Accel')]"
    )
    assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == ["Win32", True, False]


def test_a_pointer_event_with_no_type_reaches_no_listener(page: Any) -> None:
    # Blink's PointerEvent::DispatchEvent() ends before the dispatch, and its MouseEvent's only for a trusted event.
    dispatched = page.evaluate(
        """(() => {
          const target = document.createElement("div");
          const heard = [];
          target.addEventListener("", (event) => {
            heard.push(event.constructor.name);
            event.preventDefault();
          });
          const init = {cancelable: true};
          return [
            target.dispatchEvent(new PointerEvent("", init)),
            target.dispatchEvent(new MouseEvent("", init)),
            heard,
          ];
        })()""",
        timeout=_TIMEOUT_SECONDS,
    )

    assert dispatched == [True, False, ["MouseEvent"]]


def test_only_a_plain_mouse_event_without_a_view_is_in_its_windows_zoom() -> None:
    # Blink keeps an event's point in layout's units from when it is made, and the event classes that inherit from
    # MouseEvent don't take the script's window for the view that they lack.
    script = """(() => {
      const box = document.createElement("div");
      box.style.cssText = "position: absolute; left: 10px; top: 20px; width: 100px; height: 100px";
      document.body.append(box);
      const offset = (Type, init) => {
        const event = new Type("move", {clientX: 50, clientY: 60, ...init});
        box.dispatchEvent(event);
        return [event.offsetX, event.offsetY, event.layerX, event.layerY];
      };
      const types = [MouseEvent, PointerEvent, WheelEvent, DragEvent];
      return types.map((Type) => [offset(Type, {}), offset(Type, {view: window})]);
    })()"""

    with _open_page(scale=1.25) as page:
        offsets = page.evaluate(script, timeout=_TIMEOUT_SECONDS)

    with_zoom = [40, 40, 40, 40]
    # 50 and 60 of layout's units are 40 and 48 pixels.
    without_zoom = [30, 28, 40, 40]
    assert offsets == [[with_zoom, with_zoom], *([[without_zoom, with_zoom]] * 3)]
