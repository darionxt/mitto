"""The keyboard of a Page from Python, through both APIs: the events of its keys as Chrome 157 on Windows gives them, when
they come, how a call ends, and what a key lets a page do.

What Chrome gave is in the Baselines of input, tests/baselines/157/input/, whose keys are replayed here from the first one
on: what is typed into an editing host, and of what is typed into a field only the keys' own events, since a key types
nothing there yet. What the other keys do by themselves is in tests/test_page_key_actions.py. docs/runtime.md, "Input",
says what a Page does.
"""

import concurrent.futures
import dataclasses
import http.server
import itertools
import threading
import time
from collections.abc import Callable, Iterator, Mapping, Sequence
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from mitto._errors import PageEndedError, PageError, PageInputError, PageTimeoutError
from tests.local_server import QuietServer
from tests.page_tasks import start_task
from tools.capture.input_form import input_normal_form
from tools.capture.input_gestures import Key, Step
from tools.parity import BASELINES_DIRECTORY
from tools.parity import input as input_check
from tools.parity.input import load_input_baselines, record_input, replay

_TIMEOUT = 30
# Far longer than a test waits, for an input that something else has to end.
_AN_HOUR = 3600
_HTML = b"""<!DOCTYPE html>
<html><head><title>t</title></head>
<body>
<input id="field">
<input id="date" type="date">
<script>
  const keys = [];
  function listen(type) {
    addEventListener(type, (event) => {
      keys.push({
        type, key: event.key, code: event.code, repeat: event.repeat, target: event.target.id || event.target.localName,
        shift: event.shiftKey, control: event.ctrlKey, time: event.timeStamp,
      });
    });
  }
  ["keydown", "keypress", "keyup"].forEach(listen);
</script>
</body></html>"""


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Gives the page at every path."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_HTML)))
        self.end_headers()
        self.wfile.write(_HTML)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page_program(native_library: Any, both_apis: str) -> None:
    """Run a test through each API in turn, or skip it if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def url() -> Iterator[str]:
    with QuietServer(("127.0.0.1", 0), _PageHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


@pytest.fixture
def session(page_program: None) -> Iterator[mitto.Session]:
    with mitto.Session(_allow_popups=True) as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Any:
    return session._open_page(url, timeout=_TIMEOUT)  # pyright: ignore[reportPrivateUsage]


@pytest.fixture
def page(session: mitto.Session, url: str) -> Iterator[Any]:
    with _open_page(session, url) as page:
        yield page


def _keys(page: Any) -> list[dict[str, Any]]:
    return page.evaluate("keys.splice(0)", timeout=_TIMEOUT)


def _seen(page: Any) -> list[str]:
    """What the page saw since the last call, such as "keydown a"."""
    return [f"{key['type']} {key['key']}" for key in _keys(page)]


def _type_as_chrome(monkeypatch: pytest.MonkeyPatch, name: str, element: str) -> list[list[dict[str, Any]]]:
    """Give `element` the keys of a Baseline, and return what the page saw of them and what the Baseline has of them."""
    monkeypatch.setattr(input_check, "Session", mitto.Session)
    [baseline] = [
        item
        for item in load_input_baselines(BASELINES_DIRECTORY)
        if item.release == "157" and item.baseline.case == name
    ]

    def play(page: Any, steps: Sequence[Step]) -> None:
        # The click that comes first in the Baseline needs a mouse, so a script gives the focus.
        page.evaluate(f"document.getElementById('{element}').focus()", timeout=_TIMEOUT)
        keys = [step for step in steps if isinstance(step, Key)]
        replay(page, [dataclasses.replace(key, at=key.at - keys[0].at) for key in keys])

    recorded = record_input(baseline, play).record

    assert recorded is not None
    return [_from_first_key(form) for form in (input_normal_form(recorded), baseline.baseline.form)]


def _from_first_key(form: Mapping[str, Any]) -> list[dict[str, Any]]:
    """The events in a Normal Form from the first key on, before which the mouse has moved, and the end, each with the
    page's state then, but for what the mouse is over."""
    events: list[dict[str, Any]] = []
    state: dict[str, Any] = {}
    end: dict[str, Any] = {"type": "end", "state": form["end"]}
    for event in [*cast(list[dict[str, Any]], form["events"]), end]:
        # An event has a state only where that differs from the one before.
        state = event.get("state", state)
        events.append({**event, "state": {name: value for name, value in state.items() if name != "hover"}})
    return list(itertools.dropwhile(lambda event: event["type"] != "keydown", events))


def test_typing_into_an_editing_host_is_chromes(page_program: None, monkeypatch: pytest.MonkeyPatch) -> None:
    seen, chromes = _type_as_chrome(monkeypatch, "type_editing_host", "edit")
    assert seen == chromes


def test_the_events_of_keys_in_a_field_are_chromes(page_program: None, monkeypatch: pytest.MonkeyPatch) -> None:
    seen, chromes = _type_as_chrome(monkeypatch, "type_field", "field")
    assert _key_events(seen) == _key_events(chromes)


def _key_events(events: list[dict[str, Any]]) -> list[dict[str, Any]]:
    """The events of keys and of the focus, without the page's state."""
    return [
        {name: value for name, value in event.items() if name != "state"}
        for event in events
        if event["type"] in ("keydown", "keypress", "keyup", "blur", "focusout", "focus", "focusin")
    ]


def test_type_goes_to_the_element_with_the_focus(page: Any) -> None:
    page.evaluate("document.querySelector('#field').focus()")
    # Shift goes down up to 0.12 seconds before the key that takes it, and the key before that is up by then.
    page.type("#field", "aB", gaps=[0.3], hold=0.01, timeout=_TIMEOUT)
    keys = _keys(page)
    assert [f"{key['type']} {key['key']}" for key in keys] == [
        "keydown a",
        "keypress a",
        "keyup a",
        "keydown Shift",
        "keydown B",
        "keypress B",
        "keyup B",
        "keyup Shift",
    ]
    assert {key["target"] for key in keys} == {"field"}


def test_type_needs_an_element_that_takes_the_focus(page: Any) -> None:
    with pytest.raises(PageInputError, match="no element matches '#none'"):
        page.type("#none", "a", timeout=_TIMEOUT)
    with pytest.raises(ValueError, match="not a valid selector"):
        page.type("#", "a", timeout=_TIMEOUT)
    page.evaluate("field.disabled = true", timeout=_TIMEOUT)
    with pytest.raises(PageInputError, match="have the focus"):
        page.type("#field", "a", timeout=_TIMEOUT)
    # Nothing behind the selector was played, and the next input is.
    assert _seen(page) == []
    page.keyboard.type("a", timeout=_TIMEOUT)
    assert _seen(page) == ["keydown a", "keypress a", "keyup a"]


def test_type_that_fails_leaves_the_keys_as_they_are(page: Any) -> None:
    page.keyboard.down("Shift", timeout=_TIMEOUT)
    with pytest.raises(PageInputError):
        page.type("#none", "A", timeout=_TIMEOUT)
    page.keyboard.down("b", timeout=_TIMEOUT)
    assert _seen(page) == ["keydown Shift", "keydown B", "keypress B"]


def test_type_goes_into_a_frame_that_has_the_focus(page: Any) -> None:
    page.evaluate(
        """{
          const frame = document.createElement("iframe");
          frame.id = "frame";
          document.body.append(frame);
          window.inner = [];
          frame.contentDocument.body.innerHTML = "<input>";
          frame.contentWindow.addEventListener("keydown", (event) => inner.push(event.key));
          frame.contentDocument.querySelector("input").focus();
        } 0""",
        timeout=_TIMEOUT,
    )
    page.type("#frame", "a", timeout=_TIMEOUT)
    assert page.evaluate("inner", timeout=_TIMEOUT) == ["a"]
    assert _seen(page) == []


def test_a_chord_holds_its_keys(page: Any) -> None:
    page.press("Control+Shift+ArrowLeft", timeout=_TIMEOUT)
    keys = _keys(page)
    assert [(key["type"], key["code"], key["control"], key["shift"]) for key in keys] == [
        ("keydown", "ControlLeft", True, False),
        ("keydown", "ShiftLeft", True, True),
        ("keydown", "ArrowLeft", True, True),
        ("keyup", "ArrowLeft", True, True),
        ("keyup", "ShiftLeft", True, False),
        ("keyup", "ControlLeft", False, False),
    ]
    assert {key["target"] for key in keys} == {"body"}


def test_a_key_that_stays_down_changes_the_next_calls(page: Any) -> None:
    page.keyboard.down("Shift", timeout=_TIMEOUT)
    page.keyboard.down("a", timeout=_TIMEOUT)
    page.keyboard.down("a", timeout=_TIMEOUT)
    page.keyboard.up("Shift", timeout=_TIMEOUT)
    page.keyboard.up("a", timeout=_TIMEOUT)
    assert [(key["type"], key["key"], key["repeat"]) for key in _keys(page)] == [
        ("keydown", "Shift", False),
        ("keydown", "A", False),
        ("keypress", "A", False),
        ("keydown", "A", True),
        ("keypress", "A", False),
        ("keyup", "Shift", False),
        ("keyup", "a", False),
    ]


def test_a_keydown_that_a_script_cancels_has_no_keypress(page: Any) -> None:
    page.evaluate("addEventListener('keydown', (event) => event.preventDefault())")
    page.press("a", timeout=_TIMEOUT)
    assert _seen(page) == ["keydown a", "keyup a"]


def test_paste_presses_control_and_v(page: Any) -> None:
    page.paste("no US key types é", timeout=_TIMEOUT)
    assert [key["code"] for key in _keys(page) if key["type"] == "keydown"] == ["ControlLeft", "KeyV"]


def test_keys_are_played_at_their_times(page: Any) -> None:
    page.keyboard.type("abc", gaps=[0.2, 0.4], hold=0.05, timeout=_TIMEOUT)
    page.keyboard.down("Shift", after=0.3, timeout=_TIMEOUT)
    keys = _keys(page)
    downs = [key["time"] for key in keys if key["type"] == "keydown"]
    ups = [key["time"] for key in keys if key["type"] == "keyup"]
    # An event is never early, and how late one is depends on the runner.
    for before, after, least in (
        (downs[0], downs[1], 200),
        (downs[1], downs[2], 400),
        (downs[0], ups[0], 50),
    ):
        assert after - before > least - 25
    assert downs[3] - ups[2] > 275


def test_the_first_key_waits_too(page: Any) -> None:
    started = time.perf_counter()
    page.keyboard.down("a", after=0.4, timeout=_TIMEOUT)
    assert time.perf_counter() - started >= 0.4


def test_a_timeout_ends_the_wait_and_not_the_input(page: Any) -> None:
    with pytest.raises(PageTimeoutError, match=r"the end of the input did not arrive within 0\.1 seconds"):
        page.keyboard.type("ab", gaps=[0.5], timeout=0.1)
    # The next input waits for the end of that one.
    page.press("Enter", timeout=_TIMEOUT)
    assert [key["key"] for key in _keys(page) if key["type"] == "keydown"] == ["a", "b", "Enter"]


def test_scripts_run_while_an_input_waits(page: Any) -> None:
    with pytest.raises(PageTimeoutError):
        page.keyboard.down("a", after=_AN_HOUR, timeout=0.1)
    assert page.evaluate("1 + 1", timeout=_TIMEOUT) == 2


def _end_while_waiting(page: Any, end: Callable[[], None]) -> BaseException | None:
    """Return what a call whose input waits for an hour raises once `end` has run, which has to be soon after."""
    with concurrent.futures.ThreadPoolExecutor(1) as pool:
        waiting = pool.submit(page.keyboard.down, "a", after=_AN_HOUR)
        time.sleep(0.3)
        started = time.perf_counter()
        end()
        error = waiting.exception(_TIMEOUT)
        assert time.perf_counter() - started < _TIMEOUT / 2
        return error


def test_closing_the_page_ends_an_input_that_waits(page: Any) -> None:
    error = _end_while_waiting(page, page.close)
    assert isinstance(error, ValueError)
    assert "this Page has been closed" in str(error)


def test_closing_the_session_ends_an_input_that_waits(session: mitto.Session, page: Any) -> None:
    assert isinstance(_end_while_waiting(page, session.close), PageEndedError)


def _open_popup(page: Any) -> Any:
    page.evaluate("window.popup = open(location.href); 0", timeout=_TIMEOUT)
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    popup.wait_for_load(timeout=_TIMEOUT)
    return popup


def test_a_popup_has_the_keys_of_its_own_calls(page: Any) -> None:
    popup = _open_popup(page)
    popup.evaluate("document.querySelector('#field').focus()")
    popup.type("#field", "a", timeout=_TIMEOUT)
    popup.press("Enter", timeout=_TIMEOUT)
    popup.keyboard.type("b", timeout=_TIMEOUT)
    popup.paste("c", timeout=_TIMEOUT)
    assert [key["key"] for key in _keys(popup) if key["type"] == "keydown"] == ["a", "Enter", "b", "Control", "v"]
    assert _seen(page) == []


def test_a_popup_that_closes_ends_its_input(page: Any) -> None:
    popup = _open_popup(page)
    popup.evaluate("addEventListener('keydown', () => close())")
    with pytest.raises(PageError, match="Execution context was destroyed"):
        popup.keyboard.type("abc", gaps=[0.3, 0.3], timeout=_TIMEOUT)
    # The keyboard is the Page's, so what the Popup's input pressed stays down until a call lets it go.
    page.press("Enter", timeout=_TIMEOUT)
    assert _seen(page) == ["keydown Enter", "keypress Enter", "keyup Enter"]


def test_a_popup_that_closes_ends_a_wait_of_its_input(page: Any) -> None:
    popup = _open_popup(page)
    with concurrent.futures.ThreadPoolExecutor(2) as pool:
        waiting = pool.submit(popup.keyboard.down, "Shift", after=_AN_HOUR, timeout=_TIMEOUT)
        time.sleep(0.3)
        # This one waits behind it.
        behind = pool.submit(popup.keyboard.down, "b", after=_AN_HOUR, timeout=_TIMEOUT)
        time.sleep(0.1)
        closed = time.perf_counter()
        page.evaluate("popup.close(); 0", timeout=_TIMEOUT)
        for call in (waiting, behind):
            assert "Execution context was destroyed" in str(call.exception(_TIMEOUT))
    page.keyboard.down("a", after=0.4, timeout=_TIMEOUT)
    # The wait counts from there, and the Shift that never went down shifts nothing.
    assert time.perf_counter() - closed >= 0.4
    assert _seen(page) == ["keydown a", "keypress a"]


def test_a_popup_that_closes_ends_its_input_behind_another(page: Any) -> None:
    popup = _open_popup(page)
    with pytest.raises(PageTimeoutError):
        page.keyboard.down("a", after=_AN_HOUR, timeout=0.1)
    with concurrent.futures.ThreadPoolExecutor(1) as pool:
        behind = pool.submit(popup.keyboard.down, "b", timeout=_TIMEOUT)
        time.sleep(0.3)
        page.evaluate("popup.close(); 0", timeout=_TIMEOUT)
        assert "Execution context was destroyed" in str(behind.exception(_TIMEOUT))
    assert _seen(page) == []


def _activation(page: Any) -> list[bool]:
    return page.evaluate(
        "[navigator.userActivation.isActive, navigator.userActivation.hasBeenActive]", timeout=_TIMEOUT
    )


def test_a_key_activates_the_page_and_a_modifier_does_not(page: Any) -> None:
    assert _activation(page) == [False, False]
    page.press("Shift", timeout=_TIMEOUT)
    page.press("Escape", timeout=_TIMEOUT)
    assert _activation(page) == [False, False]
    page.press("a", timeout=_TIMEOUT)
    assert _activation(page) == [True, True]


def test_an_activation_passes_and_stays_known(page: Any) -> None:
    page.press("a", timeout=_TIMEOUT)
    # Chrome's lasts five seconds.
    settled = "new Promise((resolve) => setTimeout(resolve, 5200))"
    page.evaluate(settled, timeout=_TIMEOUT)
    assert _activation(page) == [False, True]


def test_a_picker_needs_an_activation_and_uses_it_up(page: Any) -> None:
    show = """(() => {
      try {
        document.querySelector("#date").showPicker();
        return "shown";
      } catch (error) {
        return error.name;
      }
    })()"""
    assert page.evaluate(show, timeout=_TIMEOUT) == "NotAllowedError"
    page.press("a", timeout=_TIMEOUT)
    assert page.evaluate(show, timeout=_TIMEOUT) == "shown"
    assert page.evaluate(show, timeout=_TIMEOUT) == "NotAllowedError"


def test_a_script_sees_that_input_is_pending(page: Any) -> None:
    assert page.evaluate("navigator.scheduling.isInputPending()", timeout=_TIMEOUT) is False
    start_task(
        page,
        """
          const end = performance.now() + 20_000;
          while (performance.now() < end && !navigator.scheduling.isInputPending()) {}
          window.pending = navigator.scheduling.isInputPending();
          window.seenBefore = keys.length;
        """,
    )
    page.press("a", timeout=_TIMEOUT)
    assert page.evaluate("[pending, seenBefore, navigator.scheduling.isInputPending()]", timeout=_TIMEOUT) == [
        True,
        0,
        False,
    ]


@pytest.mark.parametrize(("host", "pending"), [("127.0.0.1", True), ("localhost", False)])
def test_input_of_another_window_is_pending_for_its_site(page: Any, host: str, pending: bool) -> None:
    page.evaluate(f"window.popup = open(location.href.replace('127.0.0.1', '{host}')); 0", timeout=_TIMEOUT)
    popup = page.wait_for_popup(timeout=_TIMEOUT)
    popup.wait_for_load(timeout=_TIMEOUT)
    page.evaluate(
        """setTimeout(() => {
          window.started = performance.timeOrigin + performance.now();
          const end = performance.now() + 2_000;
          window.pending = false;
          while (performance.now() < end) pending ||= navigator.scheduling.isInputPending();
          window.ended = performance.timeOrigin + performance.now();
        }, 0); 0""",
        timeout=_TIMEOUT,
    )
    popup.keyboard.down("a", after=0.5, timeout=_TIMEOUT)
    # The key came while the script ran.
    played = popup.evaluate("performance.timeOrigin", timeout=_TIMEOUT) + _keys(popup)[0]["time"]
    started, ended = page.evaluate("[started, ended]", timeout=_TIMEOUT)
    assert started < played < ended
    assert page.evaluate("pending", timeout=_TIMEOUT) is pending


def test_actions_are_played_as_chromedriver_plays_them(page: Any) -> None:
    actions = [
        {"type": action, "value": value} for value in ("A", "\u00e9", "\ue01b") for action in ("keyDown", "keyUp")
    ]
    page._perform_actions([{"type": "key", "id": "keyboard", "actions": actions}], timeout=_TIMEOUT)
    assert [(key["type"], key["key"], key["code"], key["shift"]) for key in _keys(page)] == [
        ("keydown", "A", "KeyA", True),
        ("keypress", "A", "KeyA", True),
        ("keyup", "A", "KeyA", True),
        ("keydown", "\u00e9", "", False),
        ("keypress", "\u00e9", "", False),
        ("keyup", "\u00e9", "", False),
        ("keydown", "1", "Numpad1", False),
        ("keypress", "1", "Numpad1", False),
        ("keyup", "1", "Numpad1", False),
    ]


def test_wrong_arguments_press_nothing(page: Any) -> None:
    with pytest.raises(ValueError, match="no US key types 'é'"):
        page.keyboard.type("aé", timeout=_TIMEOUT)
    with pytest.raises(ValueError, match="no key of a US keyboard"):
        page.press("Return", timeout=_TIMEOUT)
    with pytest.raises(ValueError, match="timeout has to be"):
        page.press("a", timeout=0)
    with pytest.raises(TypeError, match="selector has to be"):
        page.type(None, "a", timeout=_TIMEOUT)
    keyboard = {"type": "key", "id": "keyboard"}
    with pytest.raises(ValueError, match="timeout has to be"):
        page._perform_actions([{**keyboard, "actions": [{"type": "keyDown", "value": "a"}]}], timeout=0)
    page._perform_actions([{**keyboard, "actions": [{"type": "keyUp", "value": "a"}]}], timeout=_TIMEOUT)
    assert _seen(page) == []


def test_a_closed_page_takes_no_keys(page: Any) -> None:
    page.close()
    with pytest.raises(ValueError, match="this Page has been closed"):
        page.press("a", timeout=_TIMEOUT)
