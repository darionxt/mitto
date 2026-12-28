"""Tests of how the web-platform-tests harness performs what a test asks of the browser through testdriver.js, without a
browser. They need no native library."""

from collections.abc import Callable, Iterator, Mapping, Sequence
from pathlib import Path
from typing import Any, cast

import pytest

from mitto._errors import PageInputError, PageTimeoutError
from tools.wpt import driving_chrome, driving_page
from tools.wpt.chrome_keys import ALT, CONTROL, META, SHIFT, action_event, stroke_events, uses_clipboard
from tools.wpt.debugging import ChromeError, DetachedError, NoAnswerError, RefusedError
from tools.wpt.driving import ActionError, Driver, Source, UnsupportedError, Window, strokes
from tools.wpt.driving_chrome import ChromeWindow
from tools.wpt.driving_page import PageWindow
from tools.wpt.files import WPT_ROOT
from tools.wpt.server import WptServer

# What ChromeDriver's key_converter_unittest.cc expects for each text on a US keyboard: the event, Windows' key code, the
# modifiers, and what the key types with them and without.
_DOWN, _CHAR, _UP = "rawKeyDown", "char", "keyUp"
_TYPED: dict[str, list[tuple[str, int, int, str, str]]] = {
    "h": [(_DOWN, 0x48, 0, "h", "h"), (_CHAR, 0x48, 0, "h", "h"), (_UP, 0x48, 0, "h", "h")],
    "1": [(_DOWN, 0x31, 0, "1", "1"), (_CHAR, 0x31, 0, "1", "1"), (_UP, 0x31, 0, "1", "1")],
    "\ue00d": [(_DOWN, 0x20, 0, " ", " "), (_CHAR, 0x20, 0, " ", " "), (_UP, 0x20, 0, " ", " ")],
    "\ue031": [(_DOWN, 0x70, 0, "", ""), (_UP, 0x70, 0, "", "")],
    "A": [
        (_DOWN, 0x10, 0, "", ""),
        (_DOWN, 0x41, SHIFT, "A", "a"),
        (_CHAR, 0x41, SHIFT, "A", "a"),
        (_UP, 0x41, SHIFT, "A", "a"),
        (_UP, 0x10, 0, "", ""),
    ],
    "!": [
        (_DOWN, 0x10, 0, "", ""),
        (_DOWN, 0x31, SHIFT, "!", "1"),
        (_CHAR, 0x31, SHIFT, "!", "1"),
        (_UP, 0x31, SHIFT, "!", "1"),
        (_UP, 0x10, 0, "", ""),
    ],
    "\ue008aB": [
        (_DOWN, 0x10, SHIFT, "", ""),
        (_DOWN, 0x41, SHIFT, "A", "a"),
        (_CHAR, 0x41, SHIFT, "A", "a"),
        (_UP, 0x41, SHIFT, "A", "a"),
        (_DOWN, 0x42, SHIFT, "B", "b"),
        (_CHAR, 0x42, SHIFT, "B", "b"),
        (_UP, 0x42, SHIFT, "B", "b"),
        (_UP, 0x10, 0, "", ""),
    ],
    "\ue008\ue008\ue009\ue009\ue00a\ue00a\ue03d\ue03d": [
        (_DOWN, 0x10, SHIFT, "", ""),
        (_UP, 0x10, 0, "", ""),
        (_DOWN, 0x11, CONTROL, "", ""),
        (_UP, 0x11, 0, "", ""),
        (_DOWN, 0x12, ALT, "", ""),
        (_UP, 0x12, 0, "", ""),
        (_DOWN, 0x5B, META, "", ""),
        (_UP, 0x5B, 0, "", ""),
    ],
    "\ue008\ue009": [
        (_DOWN, 0x10, SHIFT, "", ""),
        (_DOWN, 0x11, SHIFT | CONTROL, "", ""),
        (_UP, 0x10, 0, "", ""),
        (_UP, 0x11, 0, "", ""),
    ],
    "\ue03da": [
        (_DOWN, 0x5B, META, "", ""),
        (_DOWN, 0x41, META, "a", "a"),
        (_CHAR, 0x41, META, "a", "a"),
        (_UP, 0x41, META, "a", "a"),
        (_UP, 0x5B, 0, "", ""),
    ],
    "\U0001f600": [(kind, 0, 0, "\U0001f600", "\U0001f600") for kind in (_DOWN, _CHAR, _UP)],
}


@pytest.mark.parametrize("keys", _TYPED)
def test_a_text_is_typed_as_chromedriver_types_it(keys: str) -> None:
    events = [event for stroke in strokes(keys) for event in stroke_events(stroke)]

    names = ("type", "windowsVirtualKeyCode", "modifiers", "text", "unmodifiedText")
    assert [tuple(event[name] for name in names) for event in events] == _TYPED[keys]


def test_webdriver_s_own_keys_type_what_chromedriver_types() -> None:
    # kTextForKeys, from U+E001 on, with a dot for a key that types nothing.
    texts = ".....\r\r..... ........" + "..;=0123456789*+,-./" + "." * 13
    keys = [*range(0xE001, 0xE02A), *range(0xE031, 0xE03E)]

    typed: list[str] = []
    for key in keys:
        chars = [event for stroke in strokes(chr(key)) for event in stroke_events(stroke) if event["type"] == _CHAR]
        typed.append(chars[0]["unmodifiedText"] if chars else ".")
    # U+E028 types a dot of its own.
    assert "".join(typed) == texts


@pytest.mark.parametrize(
    ("value", "name"),
    [
        ("\ue008", "Shift"),
        ("\ue051", "Control"),
        ("\ue00a", "Alt"),
        ("\ue03d", "Meta"),
        ("\ue012", "ArrowLeft"),
        ("\ue013", "ArrowUp"),
        ("\ue014", "ArrowRight"),
        ("\ue015", "ArrowDown"),
        ("\ue058", "ArrowLeft"),
        ("\ue00c", "Escape"),
    ],
)
def test_only_a_modifier_s_name_leaves_out_its_side(value: str, name: str) -> None:
    events = [event for stroke in strokes(value) for event in stroke_events(stroke)]

    assert {event["key"] for event in (*events, action_event(value, True, 0))} == {name}


def test_a_key_action_names_the_code_and_the_side_of_its_key() -> None:
    equal, pause = action_event("\ue019", True, 0), action_event("\ue00b", True, 0)
    shift, right_shift = action_event("\ue008", True, SHIFT), action_event("\ue050", True, SHIFT)

    assert (equal["code"], equal["isKeypad"]) == ("NumpadEqual", True)
    assert pause["code"] == "Pause"
    assert "location" not in pause
    assert (shift["key"], shift["code"], shift["location"]) == ("Shift", "ShiftLeft", 1)
    assert (right_shift["key"], right_shift["code"], right_shift["location"]) == ("Shift", "ShiftRight", 2)


def test_a_key_that_copies_or_pastes_is_known() -> None:
    def chord(key: str, held: int) -> bool:
        return uses_clipboard(action_event(key, True, held))

    assert all(chord(key, held) for key in "cxv" for held in (CONTROL, META, CONTROL | SHIFT))
    assert chord("\ue016", SHIFT)  # Insert
    assert chord("\ue017", SHIFT)  # Delete, which cuts
    assert chord("\ue016", CONTROL)
    assert not any(chord(key, 0) for key in "cxv\ue016\ue017")
    assert not any(chord(key, CONTROL) for key in "abyz\ue017")
    assert not chord("v", SHIFT)


class FakeWindow:
    """A window that answers what a test of the driver says, and notes what it is told to do."""

    def __init__(self, answers: Mapping[str, Any], others: Sequence["FakeWindow"] = ()) -> None:
        self.messages: list[dict[str, Any]] = []
        self.done: list[Any] = []
        self._answers = answers
        self._others = others

    def ask(self, name: str, arguments: Mapping[str, object]) -> Any:
        if name == "take":
            return self.messages.pop(0) if self.messages else None
        if name == "reply":
            self.done.append((arguments["status"], arguments["message"]))
            return {}
        answer = self._answers[name]
        if isinstance(answer, Exception):
            raise answer
        return answer(arguments) if callable(answer) else answer

    def others(self) -> Iterator[Window]:
        yield from self._others

    def place(self, answer: Mapping[str, Any]) -> tuple[int, int]:
        return answer["x"], answer["y"]

    def click(self, answer: Mapping[str, Any]) -> None:
        self.done.append(("click", answer["x"], answer["y"]))

    def type(self, keys: str) -> None:
        self.done.append(("type", keys))

    def set_files(self, answer: Mapping[str, Any]) -> None:
        self.done.append(("files", answer["files"]))

    def perform(self, sources: Sequence[Source]) -> None:
        self.done.append(list(sources))

    def release(self) -> None:
        self.done.append("release")


def _drive(window: FakeWindow, *messages: tuple[str, dict[str, Any]]) -> Driver:
    window.messages = [
        {"id": index, "action": action, "params": params} for index, (action, params) in enumerate(messages)
    ]
    driver = Driver(window)
    while driver.step():
        pass
    return driver


_SUCCESS = ("success", '{"result": null}')


def test_a_click_and_keys_go_to_what_the_test_names() -> None:
    window = FakeWindow({"click": {"x": 5, "y": 6, "frames": 0}, "keys": {"types": True}})

    driver = _drive(window, ("click", {"selectors": ["#a"]}), ("send_keys", {"selectors": ["#a"], "keys": "hey"}))

    assert window.done == [("click", 5, 6), _SUCCESS, ("type", "hey"), _SUCCESS]
    assert driver.unsupported == []


def test_an_option_takes_no_click_and_a_file_input_no_keys() -> None:
    window = FakeWindow({"click": {}, "keys": {"files": ["/a"], "held": 0}})

    _drive(window, ("click", {"selectors": ["option"]}), ("send_keys", {"selectors": ["input"], "keys": "/a"}))

    assert window.done == [_SUCCESS, ("files", ["/a"]), _SUCCESS]


def test_a_test_hears_why_an_action_failed() -> None:
    window = FakeWindow({"click": ActionError("no such element")})

    driver = _drive(window, ("click", {"selectors": ["#a"]}), ("minimize_window", {}))

    assert window.done == [
        ("error", "Action click failed: no such element"),
        ("error", "Action minimize_window not implemented"),
    ]
    # Only the second says nothing about the browser.
    assert driver.unsupported == ["the action minimize_window"]


def test_an_action_goes_to_the_window_that_its_context_names() -> None:
    def answer(arguments: Mapping[str, object]) -> dict[str, Any]:
        return {"x": 1, "y": 2} if arguments["context"] == "b" else {}

    popup = FakeWindow({"click": answer})
    window = FakeWindow({"click": {"elsewhere": True}}, [FakeWindow({"click": {"elsewhere": True}}), popup])

    _drive(window, ("click", {"selectors": ["#a"], "context": "b"}))

    assert popup.done == [("click", 1, 2)]
    assert window.done == [_SUCCESS]


def test_a_sequence_releases_what_the_last_one_left_in_its_own_window() -> None:
    def hold(arguments: Mapping[str, object]) -> dict[str, Any]:
        return {"held": []}

    popup = FakeWindow({"hold": hold})
    window = FakeWindow({"hold": {"elsewhere": True}}, [popup])
    press = {"context": "b", "actions": [{"type": "pointer", "id": "p", "actions": [{"type": "pointerDown"}]}]}

    _drive(window, ("action_sequence", press), ("action_sequence", press))

    assert popup.done == [press["actions"], "release", press["actions"]]
    assert window.done == [_SUCCESS, _SUCCESS]


def test_an_unknown_context_fails_the_action() -> None:
    window = FakeWindow({"click": {"elsewhere": True}})

    _drive(window, ("click", {"selectors": ["#a"], "context": "b"}))

    assert window.done == [("error", "Action click failed: Window with id b not found")]


def _pointer(*actions: dict[str, Any], kind: str = "mouse") -> dict[str, Any]:
    return {"type": "pointer", "id": "p", "parameters": {"pointerType": kind}, "actions": list(actions)}


def test_a_sequence_goes_tick_by_tick_from_the_places_of_its_elements() -> None:
    def place(arguments: Mapping[str, object]) -> dict[str, Any]:
        return {3: {"x": 10, "y": 20}}[cast(int, arguments["held"])]

    def hold(arguments: Mapping[str, object]) -> dict[str, Any]:
        return {"held": [3 for _ in cast(list[object], arguments["origins"])]}

    window = FakeWindow({"hold": hold, "place": place})
    move = {"type": "pointerMove", "x": 1, "y": 2, "origin": {"selectors": ["#a"]}}
    key = {"type": "key", "id": "k", "actions": [{"type": "keyDown", "value": "a"}]}

    _drive(
        window,
        ("action_sequence", {"actions": [_pointer(move, {"type": "pointerDown", "button": 0}), key]}),
        ("action_sequence", {"actions": []}),
    )

    first, second, *rest = window.done
    assert [source["actions"] for source in first] == [
        [{"type": "pointerMove", "x": 11, "y": 22, "origin": "viewport"}],
        [{"type": "keyDown", "value": "a"}],
    ]
    assert [source["actions"] for source in second] == [[{"type": "pointerDown", "button": 0}]]
    # What a sequence leaves pressed stays so until the next one.
    assert rest == [_SUCCESS, "release", _SUCCESS]


@pytest.mark.parametrize("kind", ["touch", "pen"])
def test_only_a_mouse_points(kind: str) -> None:
    window = FakeWindow({})

    driver = _drive(window, ("action_sequence", {"actions": [_pointer({"type": "pointerDown"}, kind=kind)]}))

    assert window.done == [("error", f"Action action_sequence failed: a pointer of the type {kind}")]
    assert driver.unsupported == [f"action_sequence: a pointer of the type {kind}"]


class ScriptedPort:
    """A stand-in for Chrome's debugging port, which notes the input that it gets."""

    def __init__(self) -> None:
        self.input: list[dict[str, Any]] = []
        self.sessions: list[str] = []
        self.answers: dict[str, Callable[[dict[str, Any]], Any]] = {}
        self.drags: list[str] = []
        self.late_drag_at: str | None = None

    def call(self, method: str, *, session: str | None = None, seconds: float = 0, **params: Any) -> dict[str, Any]:
        if (answer := self.answers.get(method)) is not None:
            return answer({"session": session, **params})
        match method:
            case "Target.attachToTarget":
                self.sessions.append(f"{params['targetId']}-{len(self.sessions)}")
                return {"sessionId": self.sessions[-1]}
            case "Input.setInterceptDrags" | "Emulation.setFocusEmulationEnabled":
                return {}
            case "Runtime.evaluate":
                return {"result": {"value": {"width": 800, "height": 600}}}
            case "Input.dispatchMouseEvent" | "Input.dispatchKeyEvent":
                self.input.append({"session": session, **params})
                if params["type"] == self.late_drag_at:
                    self.drags.append(self.sessions[0])
                return {}
            case _:
                raise AssertionError(method)

    def take_events(self, method: str, session: str) -> list[dict[str, Any]]:
        assert method == "Input.dragIntercepted"
        taken: list[dict[str, Any]] = [{} for drag in self.drags if drag == session]
        self.drags = [drag for drag in self.drags if drag != session]
        return taken


class Clock:
    """A clock that only sleep() moves."""

    def __init__(self) -> None:
        self.now = 100.0

    def monotonic(self) -> float:
        return self.now

    def sleep(self, seconds: float) -> None:
        self.now += seconds


@pytest.fixture
def clock(monkeypatch: pytest.MonkeyPatch) -> Clock:
    clock = Clock()
    monkeypatch.setattr(driving_chrome, "time", clock)
    return clock


def _window(port: ScriptedPort, *, has_clipboard: bool = False) -> ChromeWindow:
    connection: Any = port
    return ChromeWindow.of_test(connection, "test", "main", 200.0, has_clipboard=has_clipboard)


def _perform(window: ChromeWindow, *actions: dict[str, Any]) -> None:
    for action in actions:
        window.perform([_pointer(action)])


def _brief(event: Mapping[str, Any]) -> tuple[Any, ...]:
    return tuple(event[name] for name in ("type", "x", "y", "button", "buttons", "clickCount", "force"))


_PRESS, _RELEASE = {"type": "pointerDown", "button": 0}, {"type": "pointerUp", "button": 0}


@pytest.mark.usefixtures("clock")
def test_a_pointer_sends_chrome_the_events_of_chromedriver() -> None:
    port = ScriptedPort()
    window = _window(port)

    _perform(
        window,
        {"type": "pointerMove", "x": 10, "y": 20},
        _PRESS,
        {"type": "pointerMove", "x": 3, "y": 4, "origin": "pointer"},
        _RELEASE,
        {"type": "pointerMove", "x": 0, "y": 0},
    )

    # `buttons` holds a button only after its press and until after its release.
    assert [_brief(event) for event in port.input] == [
        ("mouseMoved", 10, 20, "none", 0, 0, 0),
        ("mousePressed", 10, 20, "left", 0, 1, 0.5),
        ("mouseMoved", 13, 24, "left", 1, 0, 0.5),
        ("mouseReleased", 13, 24, "left", 1, 1, 0),
        ("mouseMoved", 0, 0, "none", 0, 0, 0),
    ]
    assert {event["session"] for event in port.input} == {"main"}


def test_presses_count_on_while_they_are_near_and_soon(clock: Clock) -> None:
    port = ScriptedPort()
    window = _window(port)

    def click(x: int) -> None:
        _perform(window, {"type": "pointerMove", "x": x, "y": 5}, _PRESS, _RELEASE)

    click(5)
    click(7)
    click(10)
    click(10)
    clock.sleep(0.6)
    click(10)

    presses = [event["clickCount"] for event in port.input if event["type"] == "mousePressed"]
    assert presses == [1, 2, 1, 2, 1]


@pytest.mark.usefixtures("clock")
def test_a_wheel_turns_where_it_is() -> None:
    port = ScriptedPort()
    window = _window(port)

    window.perform(
        [
            {
                "type": "wheel",
                "id": "w",
                "actions": [{"type": "scroll", "x": 5, "y": 6, "deltaX": 1, "deltaY": 120, "origin": "viewport"}],
            }
        ]
    )

    (turn,) = port.input
    assert _brief(turn) == ("mouseWheel", 5, 6, "none", 0, 0, 0)
    assert (turn["deltaX"], turn["deltaY"]) == (1, 120)


@pytest.mark.usefixtures("clock")
def test_a_pointer_stays_in_the_viewport() -> None:
    window = _window(ScriptedPort())

    with pytest.raises(ActionError, match="move target out of bounds"):
        _perform(window, {"type": "pointerMove", "x": 801, "y": 0})


@pytest.mark.usefixtures("clock")
def test_a_release_takes_back_what_is_pressed_last_first() -> None:
    port = ScriptedPort()
    window = _window(port)

    window.perform([{"type": "key", "id": "k", "actions": [{"type": "keyDown", "value": "\ue008"}]}])
    _perform(window, {"type": "pointerMove", "x": 5, "y": 6}, _PRESS)
    port.input.clear()
    window.release()
    window.release()

    button, shift = port.input
    assert (_brief(button), button["modifiers"]) == (("mouseReleased", 5, 6, "left", 0, 1, 0), SHIFT)
    assert (shift["type"], shift["key"]) == ("keyUp", "Shift")


@pytest.mark.usefixtures("clock")
def test_a_drag_after_its_button_s_release_fails_the_run() -> None:
    port = ScriptedPort()
    port.late_drag_at = "mouseReleased"
    window = _window(port)

    with pytest.raises(ChromeError, match="a drag started after") as raised:
        _perform(window, _PRESS, {"type": "pointerMove", "x": 50, "y": 50}, _RELEASE)

    # The run is no answer to the test, which would go on.
    assert not isinstance(raised.value, ActionError)
    window.check_drags()


@pytest.mark.usefixtures("clock")
def test_a_page_may_go_as_its_button_is_released() -> None:
    port = ScriptedPort()
    window = _window(port)
    _perform(window, _PRESS)

    def gone(_: dict[str, Any]) -> Any:
        raise DetachedError("Session with given id not found.")

    port.answers["Runtime.evaluate"] = gone
    _perform(window, _RELEASE)

    assert [event["type"] for event in port.input] == ["mousePressed", "mouseReleased"]


@pytest.mark.usefixtures("clock")
def test_keys_for_a_frame_of_another_site_go_to_the_page_around_it(monkeypatch: pytest.MonkeyPatch) -> None:
    port = ScriptedPort()
    pages = [{"targetId": name, "type": "page"} for name in ("test", "popup", "settings")]
    # A frame inside another, one that is gone from a page, and one of a page that is not the test's.
    parents = {"inner": "outer", "outer": "popup", "own": "test", "lost": None, "other": "settings"}
    frames = [
        {"targetId": name, "type": "iframe"} | ({} if parent is None else {"parentId": parent})
        for name, parent in parents.items()
    ]
    port.answers["Target.getTargets"] = lambda _: {"targetInfos": [*frames, *pages]}

    def no_frames(_: ChromeWindow) -> Iterator[Window]:
        return iter(())

    monkeypatch.setattr(ChromeWindow, "_frames", no_frames)
    connection: Any = port
    window = ChromeWindow.of_test(connection, "test", "main", 200.0, ignored=frozenset({"settings"}))

    popup, *others = window.others()
    for other in others:
        cast(ChromeWindow, other).type("a")

    # A sequence there may have keys too, but the port would not take a pointer to the frame.
    outer = cast(ChromeWindow, others[0])
    outer.perform([{"type": "key", "id": "k", "actions": [{"type": "keyUp", "value": "a"}]}])
    with pytest.raises(UnsupportedError, match="a pointer in a frame of another site"):
        _perform(outer, _PRESS)

    in_popup = next(session for session in port.sessions if session.startswith("popup"))
    assert [event["session"] for event in port.input if event["type"] == "char"] == [in_popup, in_popup, "main"]
    assert isinstance(popup, ChromeWindow)


def test_no_input_comes_after_the_end_of_the_test_s_time(clock: Clock) -> None:
    port = ScriptedPort()
    window = _window(port)

    window.perform([{"type": "none", "id": "n", "actions": [{"type": "pause", "duration": 500_000}]}])
    assert clock.now == 200.0
    with pytest.raises(NoAnswerError, match="run out of time"):
        _perform(window, _PRESS)

    assert port.input == []


@pytest.mark.usefixtures("clock")
def test_chrome_takes_no_file_that_is_not_of_the_tests() -> None:
    port = ScriptedPort()
    given: list[object] = []
    port.answers["Runtime.evaluate"] = lambda _: {"result": {"objectId": "input"}}
    port.answers["DOM.setFileInputFiles"] = lambda params: given.append(params["files"]) or {}
    window = _window(port)
    ours = str((WPT_ROOT / "IndexedDB" / "resources" / "file_to_save.txt").resolve())

    window.set_files({"held": 0, "files": [str(WPT_ROOT / "dom" / ".." / Path(ours).relative_to(WPT_ROOT.resolve()))]})
    for other in (str(WPT_ROOT.parent / "tests.json"), str(WPT_ROOT / ".." / "tests.json")):
        with pytest.raises(UnsupportedError, match="not of the tests"):
            window.set_files({"held": 0, "files": [ours, other]})
    with pytest.raises(ActionError, match="invalid argument"):
        window.set_files({"held": 0, "files": ["tests/wpt/wpt/IndexedDB/resources/file_to_save.txt"]})

    assert given == [[ours]]


@pytest.mark.usefixtures("clock")
def test_only_a_chrome_with_a_clipboard_of_its_own_copies() -> None:
    windowed, headless = ScriptedPort(), ScriptedPort()

    with pytest.raises(UnsupportedError, match="clipboard"):
        _window(windowed).type("\ue009c")
    _window(headless, has_clipboard=True).type("\ue009c")

    assert [event["key"] for event in windowed.input] == ["Control"]
    assert [event["type"] for event in headless.input] == ["rawKeyDown", "rawKeyDown", "keyUp", "keyUp"]
    assert headless.input[1]["commands"] == ["Copy"]


@pytest.mark.usefixtures("clock")
def test_a_click_may_close_its_window() -> None:
    port = ScriptedPort()
    window = _window(port)

    def closes(event: dict[str, Any]) -> dict[str, Any]:
        port.input.append(event)
        if event["type"] != "mouseMoved":
            raise DetachedError("the page is gone")
        return {}

    port.answers["Input.dispatchMouseEvent"] = closes
    window.click({"x": 5, "y": 6})

    def refuses(event: dict[str, Any]) -> dict[str, Any]:
        raise RefusedError("no")

    port.answers["Input.dispatchMouseEvent"] = refuses
    with pytest.raises(ActionError, match="no"):
        window.click({"x": 5, "y": 6})


@pytest.mark.usefixtures("clock")
def test_a_place_in_a_frame_counts_from_the_page_around_it() -> None:
    port = ScriptedPort()
    window = _window(port)
    contents = {"middle": {"x": 100, "y": 10}, "inner": {"x": 1, "y": 2}, "deep": {"x": 1000, "y": 1000}}
    port.answers = {
        "Page.getFrameTree": lambda params: {
            "frameTree": {
                "frame": {"id": "test"},
                "childFrames": [
                    {
                        "frame": {"id": "middle"},
                        "childFrames": [{"frame": {"id": "inner"}, "childFrames": [{"frame": {"id": "deep"}}]}],
                    }
                ],
            }
        },
        "DOM.getFrameOwner": lambda params: {"backendNodeId": params["frameId"]},
        "DOM.resolveNode": lambda params: {"object": {"objectId": params["backendNodeId"]}},
        "Runtime.callFunctionOn": lambda params: {"result": {"value": contents[params["objectId"]]}},
    }

    # A place that driving.js gave in "deep" already counts from "inner", whose window it could read.
    assert window.outer_place("deep", 5, 6, 1) == (106, 18)


def test_a_test_loads_wptrunner_s_testdriver(tmp_path: Path) -> None:
    server = WptServer(tmp_path)
    server._write_driver()  # pyright: ignore[reportPrivateUsage]

    served = (tmp_path / "testdriver.js").read_text(encoding="utf-8")
    assert served.index("window.test_driver_internal") < served.index("__wptrunner_message_queue")


# In a Page


class ScriptedPage:
    """A stand-in for a Page, which takes a tenth of a second for each input, and notes when it has played it."""

    def __init__(self, clock: Clock) -> None:
        self.input: list[tuple[float, str]] = []
        self.keys: list[tuple[str, str, str]] = []
        self._clock = clock

    def _perform_actions(self, sources: Sequence[Source], *, popup: object, timeout: float) -> None:
        assert popup is None
        assert timeout > 0
        self._clock.sleep(0.1)
        for source in sources:
            self.input += [(self._clock.now, action["type"]) for action in source["actions"]]
            if source["type"] == "key":
                self.keys += [(source["id"], action["type"], action["value"]) for action in source["actions"]]


def test_a_place_outside_the_viewport_has_webdriver_s_error(clock: Clock, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(driving_page, "time", clock)
    page = ScriptedPage(clock)

    def refuse(sources: Sequence[Source], **options: object) -> None:
        raise PageInputError("the pointer would go to 801,0, which is outside the viewport")

    monkeypatch.setattr(page, "_perform_actions", refuse)
    with pytest.raises(ActionError, match=r"^move target out of bounds$"):
        PageWindow(cast(Any, page), 110.0).perform([_pointer({"type": "pointerMove", "x": 801, "y": 0})])


def test_a_click_that_counts_anew_waits_on_the_runner_s_time(clock: Clock, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(driving_page, "time", clock)
    page = ScriptedPage(clock)
    window = PageWindow(cast(Any, page), 110.0)

    def click(x: int) -> None:
        window.release()
        for action in ({"type": "pointerMove", "x": x, "y": 50}, _PRESS, _PRESS | {"type": "pointerUp"}):
            window.perform([_pointer(action)])

    for x in (50, 50, 400, 402, 402):
        click(x)

    presses = [at for at, kind in page.input if kind == "pointerDown"]
    # Only a press near the last one waits, half a second from when that one was played, and the test gets the wait again.
    assert presses == pytest.approx([100.2, 100.81, 101.11, 101.72, 102.33])
    assert window.deadline == pytest.approx(110.0 + 3 * 0.31)


def test_a_press_of_one_sequence_counts_on_without_a_wait(clock: Clock, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(driving_page, "time", clock)
    page = ScriptedPage(clock)
    window = PageWindow(cast(Any, page), 110.0)

    for action in (_PRESS, _RELEASE, _PRESS, _RELEASE):
        window.perform([_pointer(action)])

    assert [at for at, _ in page.input] == pytest.approx([100.1, 100.2, 100.3, 100.4])
    assert window.deadline == 110.0


def test_keys_come_with_a_modifier_that_a_sequence_left_held(clock: Clock, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(driving_page, "time", clock)
    page = ScriptedPage(clock)
    window = PageWindow(cast(Any, page), 110.0)
    right_shift, control = "\ue050", "\ue009"
    for key in (right_shift, "b"):
        window.perform([{"type": "key", "id": "k", "actions": [{"type": "keyDown", "value": key}]}])
    page.keys.clear()

    window.type("Ab" + control)
    window.release()

    typed = "send keys"
    # The Shift that is down is enough for the A, and comes up from its own source, once.
    assert page.keys == [
        (typed, "keyDown", "A"),
        (typed, "keyUp", "A"),
        (typed, "keyDown", "b"),
        (typed, "keyUp", "b"),
        (typed, "keyDown", control),
        ("0 key k", "keyUp", right_shift),
        (typed, "keyUp", control),
        ("0 key k", "keyUp", "b"),
    ]


def test_a_page_gets_no_input_after_the_end_of_the_test_s_time(clock: Clock, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(driving_page, "time", clock)
    page = ScriptedPage(clock)
    window = PageWindow(cast(Any, page), 100.05)
    window.perform([_pointer(_PRESS)])

    with pytest.raises(PageTimeoutError):
        window.perform([_pointer(_RELEASE)])

    assert [kind for _, kind in page.input] == ["pointerDown"]
