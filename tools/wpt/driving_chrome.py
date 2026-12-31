# Copyright 2013 The Chromium Authors
# Copyright 2012 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""The input that a test asks for through testdriver.js, in Chrome: driving.py says what to do, and the Input domain of
Chrome's debugging port does it, with the events that ChromeDriver sends there.

A drag that a page starts goes to Windows, with the machine's real mouse, unless the session that pressed the button
takes it, which it does only until the release. So each page has a second session, the guard, which takes what the first
one leaves. A drag that comes to it started too late, and fails the run, which a new Chrome then repeats.
"""

# Upstream: chrome/test/chromedriver/chrome/ui_events.cc
# Upstream: chrome/test/chromedriver/chrome/web_view_impl.cc
# Upstream: chrome/test/chromedriver/element_commands.cc
# Upstream: chrome/test/chromedriver/element_util.cc
# Upstream: chrome/test/chromedriver/session.cc
# Upstream: chrome/test/chromedriver/window_commands.cc

import contextlib
import time
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Final, cast

from tools.wpt.chrome_keys import action_event, modifier_of, stroke_events, uses_clipboard
from tools.wpt.debugging import ChromeError, Connection, DetachedError, NoAnswerError, RefusedError
from tools.wpt.driving import CODE, OUT_OF_BOUNDS, ActionError, Source, UnsupportedError, Window, script, strokes
from tools.wpt.files import WPT_ROOT

__all__ = ["ChromeWindow"]

_CLICK_SECONDS: Final = 0.5
_CLICK_PIXELS: Final = 2
_DRAG: Final = "Input.dragIntercepted"

_BUTTONS: Final = (("left", 1), ("middle", 4), ("right", 2), ("back", 8), ("forward", 16))
"""The debugging port's name of each button, by its MouseEvent.button, and its bit in `buttons`."""


@dataclass(slots=True)
class _Pointer:
    """What ExecutePerformActions() keeps of a pointer or a wheel."""

    viewport: Mapping[str, int]
    x: int = 0
    y: int = 0
    buttons: int = 0
    last_button: int = 0
    button_name: str = "none"


@dataclass(slots=True)
class _Session:
    """What ChromeDriver's Session keeps of the input.

    Attributes:
        modifiers: The modifiers that key actions hold, as the debugging port's bits.
        keys: Each source of keys, with the keys that are down and the modifiers that they hold.
        pointers: Each pointer and wheel.
        pressed: What a release undoes, in the order that it was pressed: the source, the key or the button, and the
            event.
        click_count: The count of the last press, or 0 before the first.
        click_time: When that was.
        click_place: Where the last press or the last turn of a wheel was.
    """

    modifiers: int = 0
    keys: dict[str, tuple[set[str], int]] = field(default_factory=dict[str, tuple[set[str], int]])
    pointers: dict[str, _Pointer] = field(default_factory=dict[str, _Pointer])
    pressed: list[tuple[str, str | int, dict[str, Any]]] = field(
        default_factory=list[tuple[str, str | int, dict[str, Any]]]
    )
    click_count: int = 0
    click_time: float = 0.0
    click_place: tuple[int, int] = (0, 0)


class _Shared:
    """What the windows of a test have in common."""

    def __init__(
        self, connection: Connection, deadline: float, *, ignored: frozenset[str], has_clipboard: bool
    ) -> None:
        self.connection = connection
        self.deadline = deadline
        self.ignored = ignored
        self.has_clipboard = has_clipboard
        self.session = _Session()
        self.windows: dict[str, ChromeWindow] = {}

    def call(self, method: str, session: str | None = None, **params: object) -> dict[str, Any]:
        """Send a command that has until the test's deadline.

        Raises:
            ActionError: Chrome refused it, as for a page that is gone.
            NoAnswerError: The deadline came first.
        """
        try:
            return self.connection.call(method, session=session, seconds=self.left(), **params)
        except RefusedError as error:
            raise ActionError(str(error)) from error

    def left(self) -> float:
        """How many seconds the test has.

        Raises:
            NoAnswerError: None, so that nothing more may happen in it.
        """
        if (left := self.deadline - time.monotonic()) <= 0:
            raise NoAnswerError("the test has run out of time")
        return left


class ChromeWindow:
    """A window of Chrome that a test drives, or a frame of another site, whose page is in a process of its own, as
    driving.Window has it."""

    def __init__(self, shared: _Shared, target: str, session: str, page: "ChromeWindow | None" = None) -> None:
        self._shared = shared
        self._target = target
        self._session = session
        self._page = page or self
        self._guard = self._start_guard() if page is None else ""
        shared.windows[target] = self

    @classmethod
    def of_test(
        cls,
        connection: Connection,
        target: str,
        session: str,
        deadline: float,
        *,
        ignored: frozenset[str] = frozenset(),
        has_clipboard: bool = False,
    ) -> "ChromeWindow":
        """Make it for the page of a test.

        Args:
            connection: The connection to the browser.
            target: The page's target.
            session: A session of it, whose events the test gets.
            deadline: When the test has run out of time, in time.monotonic()'s seconds.
            ignored: The targets of the pages that are not the test's.
            has_clipboard: Whether Chrome has a clipboard of its own, as a headless one does, so that a test may copy
                and paste.

        Raises:
            ChromeError: Chrome does not let the page's drags be watched.
        """
        shared = _Shared(connection, deadline, ignored=ignored | {target}, has_clipboard=has_clipboard)
        try:
            return cls(shared, target, session)
        except ActionError as error:
            raise ChromeError(str(error)) from error

    def ask(self, name: str, arguments: Mapping[str, object], context: int | None = None) -> Any:
        """What driving.js answers here, or in an execution context of this page.

        Raises:
            ActionError: It gives an error, or fails.
            NoAnswerError: The test's deadline came first.
        """
        answer = self._evaluate(script(name, arguments), context, returnByValue=True).get("value")
        if isinstance(answer, dict) and "error" in answer:
            raise ActionError(str(cast(dict[str, object], answer)["error"]))
        return cast(Any, answer)

    def others(self) -> Iterator[Window]:
        """The windows that the test opened, and then the frames of all of them whose origin the page around them may not
        read, those of other sites last."""
        targets = cast(list[dict[str, Any]], self._shared.call("Target.getTargets")["targetInfos"])
        popups = [
            self._window_of(target["targetId"])
            for target in targets
            if target["type"] == "page" and target["targetId"] not in self._shared.ignored
        ]
        yield from popups
        for window in (self, *popups):
            yield from window._frames()
        for target in targets:
            page = self._shared.windows.get(_page_around(target, targets))
            if target["type"] == "iframe" and page is not None:
                window = self._window_of(target["targetId"], page)
                yield window
                yield from window._frames()

    def place(self, answer: Mapping[str, Any]) -> tuple[int, int]:
        """Where a place that driving.js gave is in the viewport."""
        return int(answer["x"]), int(answer["y"])

    def click(self, answer: Mapping[str, Any]) -> None:
        """Click with the left button at a place that driving.js gave, as ExecuteClickElement() does."""
        x, y = self.place(answer)
        try:
            self._mouse("mouseMoved", x, y)
            self._mouse("mousePressed", x, y, button="left", clickCount=1)
            self._mouse("mouseReleased", x, y, button="left", buttons=1, clickCount=1)
        except ActionError as error:
            # The click may close its own window.
            if not isinstance(error.__cause__, DetachedError):
                raise
        self._shared.session.click_place = x, y

    def type(self, keys: str) -> None:
        """Type into what has the focus, as SendKeysOnWindow() does."""
        state = self._shared.session
        held = frozenset(key for key in "\ue008\ue009\ue00a\ue03d" if state.modifiers & modifier_of(key))
        for stroke in strokes(keys, held):
            for event in stroke_events(stroke):
                self._key(event)
        state.modifiers = 0

    def set_files(self, answer: Mapping[str, Any], context: int | None = None) -> None:
        """Give a file input the files that driving.js took from its keys.

        Raises:
            ActionError: One has no absolute path, or Chrome refused them.
            UnsupportedError: One is not of the tests, so what the test sees would be the machine's.
        """
        files: list[str] = []
        for named in answer["files"]:
            if not Path(named).is_absolute():
                raise ActionError("invalid argument")
            file = Path(named).resolve()
            if not file.is_relative_to(WPT_ROOT.resolve()):
                raise UnsupportedError("a file that is not of the tests")
            files.append(str(file))
        found = self._evaluate(f"window.__mittoHeldElements[{int(answer['held'])}]", context)
        self._call("DOM.setFileInputFiles", files=files, objectId=found["objectId"])

    def perform(self, sources: Sequence[Source]) -> None:
        """Perform a tick, as ExecutePerformActions() does.

        Raises:
            ActionError: A pointer would leave the viewport, or Chrome refused an event.
            UnsupportedError: A key would reach for the machine's clipboard, or a pointer is in a frame of another site.
            ChromeError: A drag started after the release of its button.
            NoAnswerError: The test's deadline came first.
        """
        longest = 0.0
        for source in sources:
            (action,) = source["actions"]
            name = f"{source['type']} {source.get('id')}"
            kind = action["type"]
            if kind in ("pause", "pointerMove", "scroll"):
                longest = max(longest, action.get("duration") or 0)
            if kind in ("keyDown", "keyUp"):
                self._perform_key(name, str(action["value"]), kind == "keyDown")
            elif kind != "pause":
                self._perform_pointer(name, action)
        if longest:
            time.sleep(min(longest / 1000, self._shared.left()))

    def release(self) -> None:
        """Release what is pressed, last first, as ExecuteReleaseActions() does."""
        state = self._shared.session
        for name, value, event in reversed(state.pressed):
            if isinstance(value, str):
                down, _ = state.keys[name]
                if value in down:
                    down.remove(value)
                    self._key(event)
            elif state.pointers[name].buttons & _BUTTONS[value][1]:
                state.pointers[name].buttons &= ~_BUTTONS[value][1]
                self._page._release_button(event)
        self._shared.session = _Session()

    def _perform_key(self, name: str, value: str, down: bool) -> None:
        """ConvertKeyActionToKeyEvent()"""
        state = self._shared.session
        pressed, held = state.keys.setdefault(name, (set(), 0))
        if not down and value not in pressed:
            return
        if modifier := modifier_of(value):
            held = held | modifier if down else held & ~modifier
            state.modifiers = state.modifiers | modifier if down else state.modifiers & ~modifier
        (pressed.add if down else pressed.remove)(value)
        state.keys[name] = pressed, held
        event = action_event(value, down, held)
        if down:
            state.pressed.append((name, value, {**event, "type": "keyUp"}))
        self._key(event)

    def _perform_pointer(self, name: str, action: Mapping[str, Any]) -> None:
        if self._page is not self:
            raise UnsupportedError("a pointer in a frame of another site")
        state = self._shared.session
        pointer = state.pointers.get(name)
        if pointer is None:
            pointer = state.pointers[name] = _Pointer(self.ask("viewport", {}))
        kind = action["type"]
        if kind in ("pointerMove", "scroll"):
            from_pointer = action.get("origin") == "pointer"
            x = action.get("x", 0) + (pointer.x if from_pointer else 0)
            y = action.get("y", 0) + (pointer.y if from_pointer else 0)
            if not (0 <= x <= pointer.viewport["width"] and 0 <= y <= pointer.viewport["height"]):
                raise ActionError(OUT_OF_BOUNDS)
            pointer.x, pointer.y = int(x), int(y)
        place = pointer.x, pointer.y
        more = {name: action[name] for name in ("tangentialPressure", "tiltX", "tiltY", "twist") if name in action}
        match kind:
            case "scroll":
                state.click_place = place
                turn = {"deltaX": int(action.get("deltaX", 0)), "deltaY": int(action.get("deltaY", 0))}
                self._mouse("mouseWheel", *place, **turn)
            case "pointerMove":
                if not pointer.buttons:
                    pointer.button_name = "none"
                force = action.get("pressure", 0.5) if pointer.buttons else 0
                self._mouse(
                    "mouseMoved", *place, button=pointer.button_name, buttons=pointer.buttons, force=force, **more
                )
                if pointer.buttons:
                    # The page may start a drag, which the debugging port has to know of before the next event.
                    self.ask("viewport", {})
            case "pointerDown":
                number = int(action.get("button", 0))
                pointer.button_name, bit = _BUTTONS[number]
                now = time.monotonic()
                state.click_count = _click_count(state, place, bit, pointer.last_button, now)
                state.click_place, state.click_time = place, now
                event = {"button": pointer.button_name, "buttons": pointer.buttons, "clickCount": state.click_count}
                pointer.buttons |= bit
                pointer.last_button = bit
                state.pressed.append((name, number, {"x": place[0], "y": place[1], **event, **more}))
                self._mouse("mousePressed", *place, **event, force=action.get("pressure", 0.5), **more)
            case "pointerUp":
                pointer.button_name, bit = _BUTTONS[int(action.get("button", 0))]
                event = {"button": pointer.button_name, "buttons": pointer.buttons, "clickCount": state.click_count}
                pointer.buttons &= ~bit
                self._release_button({"x": place[0], "y": place[1], **event, **more})
            case _:
                raise UnsupportedError(f"the action {kind}")

    def _release_button(self, event: Mapping[str, Any]) -> None:
        """Release a button of the mouse.

        Raises:
            ChromeError: A drag started after that.
        """
        self._mouse("mouseReleased", **event)
        # The page may be gone by now, as a click takes it to another.
        with contextlib.suppress(ActionError):
            self.ask("viewport", {})
        self.check_drags()

    def check_drags(self) -> None:
        """Make sure that no drag has come to a guard: Windows would have had it, and the test sees no end of it.

        Raises:
            ChromeError: One has.
        """
        for window in self._shared.windows.values():
            if window._guard and self._shared.connection.take_events(_DRAG, window._guard):
                raise ChromeError("a drag started after its button's release")

    def _mouse(self, kind: str, x: int, y: int, **event: object) -> None:
        """WebViewImpl::DispatchMouseEvents()"""
        defaults = {"button": "none", "buttons": 0, "clickCount": 0, "force": 0, "tangentialPressure": 0}
        self._call(
            "Input.dispatchMouseEvent",
            **{
                "type": kind,
                "x": x,
                "y": y,
                "modifiers": self._shared.session.modifiers,
                **defaults,
                "tiltX": 0,
                "tiltY": 0,
                "twist": 0,
                "pointerType": "mouse",
                **event,
            },
        )

    def _key(self, event: dict[str, Any]) -> None:
        if not self._shared.has_clipboard and uses_clipboard(event):
            raise UnsupportedError("a key that reaches for the machine's clipboard")
        self._page._call("Input.dispatchKeyEvent", **event)

    def _call(self, method: str, **params: object) -> dict[str, Any]:
        return self._shared.call(method, self._session, **params)

    def _evaluate(self, expression: str, context: int | None = None, **params: object) -> dict[str, Any]:
        """The result of an expression, as the debugging port describes it."""
        if context is not None:
            params["contextId"] = context
        answer = self._call("Runtime.evaluate", expression=expression, **params)
        if "exceptionDetails" in answer:
            details = answer["exceptionDetails"]
            raise ActionError(str(details.get("exception", {}).get("description", details.get("text"))))
        return cast(dict[str, Any], answer["result"])

    def _start_guard(self) -> str:
        """Attach the guard, after the session that presses the buttons, since Chrome asks the two in that order."""
        guard = str(self._shared.call("Target.attachToTarget", targetId=self._target, flatten=True)["sessionId"])
        self._shared.call("Input.setInterceptDrags", guard, enabled=True)
        return guard

    def _window_of(self, target: str, page: "ChromeWindow | None" = None) -> "ChromeWindow":
        """The window of a target, whose page has its focus emulated from its first use on, as the test's has."""
        if (known := self._shared.windows.get(target)) is not None:
            return known
        session = str(self._shared.call("Target.attachToTarget", targetId=target, flatten=True)["sessionId"])
        if page is None:
            self._shared.call("Emulation.setFocusEmulationEnabled", session, enabled=True)
        return ChromeWindow(self._shared, target, session, page)

    def _frames(self) -> Iterator["_Frame"]:
        """The frames of this page that are in its process, each with its page's own scripts' execution context."""
        self._call("Runtime.enable")
        created = self._shared.connection.take_events("Runtime.executionContextCreated", self._session)
        self._call("Runtime.disable")
        for context in (event["context"] for event in created):
            of = context["auxData"]
            if of["isDefault"] and of["frameId"] != self._target:
                yield _Frame(self, str(of["frameId"]), int(context["id"]))

    def outer_place(self, frame: str, x: int, y: int, frames: int) -> tuple[int, int]:
        """A place in the frame that is so many `frames` outside of one of this page's, in the page's viewport."""
        outer: dict[str, str] = {}
        trees = [cast(dict[str, Any], self._call("Page.getFrameTree")["frameTree"])]
        for tree in trees:
            children = cast(list[dict[str, Any]], tree.get("childFrames", []))
            outer |= {str(child["frame"]["id"]): str(tree["frame"]["id"]) for child in children}
            trees += children
        for _ in range(frames):
            frame = outer[frame]
        while frame in outer:
            contents = self._contents_of(frame)
            x, y, frame = x + contents["x"], y + contents["y"], outer[frame]
        return x, y

    def _contents_of(self, frame: str) -> dict[str, int]:
        """What driving.js says of where a frame's contents are in the page around it."""
        owner = self._call("DOM.getFrameOwner", frameId=frame)["backendNodeId"]
        element = self._call("DOM.resolveNode", backendNodeId=owner)["object"]["objectId"]
        answer = self._call(
            "Runtime.callFunctionOn",
            objectId=element,
            functionDeclaration=f"function () {{ return ({CODE})('contents', this); }}",
            returnByValue=True,
        )["result"]["value"]
        if "error" in answer:
            raise ActionError(str(answer["error"]))
        return cast(dict[str, int], answer)


class _Frame:
    """A frame that shares its page's process, but whose origin the page may not read."""

    def __init__(self, window: ChromeWindow, frame: str, context: int) -> None:
        self._window = window
        self._frame = frame
        self._context = context

    def ask(self, name: str, arguments: Mapping[str, object]) -> Any:
        """What driving.js answers here."""
        return self._window.ask(name, arguments, self._context)

    def others(self) -> Iterator[Window]:
        """None: the window of the test gives them all."""
        return iter(())

    def place(self, answer: Mapping[str, Any]) -> tuple[int, int]:
        """Where a place that driving.js gave is in the viewport of the page around this frame."""
        return self._window.outer_place(self._frame, int(answer["x"]), int(answer["y"]), int(answer["frames"]))

    def click(self, answer: Mapping[str, Any]) -> None:
        """Click with the left button at a place that driving.js gave."""
        x, y = self.place(answer)
        self._window.click({"x": x, "y": y})

    def type(self, keys: str) -> None:
        """Type into what has the focus."""
        self._window.type(keys)

    def set_files(self, answer: Mapping[str, Any]) -> None:
        """Give a file input its files."""
        self._window.set_files(answer, self._context)

    def perform(self, sources: Sequence[Source]) -> None:
        """Perform a tick, whose places are in the viewport of the page around this frame."""
        self._window.perform(sources)

    def release(self) -> None:
        """Release what is pressed."""
        self._window.release()


def _page_around(target: dict[str, Any], targets: Sequence[dict[str, Any]]) -> str:
    """The target of the page that a frame of another site is in, or "" if that page is going away."""
    by_id = {other["targetId"]: other for other in targets}
    around: dict[str, Any] | None = target
    while around is not None and around["type"] == "iframe":
        around = by_id.get(around.get("parentId"))
    return "" if around is None else str(around["targetId"])


def _click_count(state: _Session, place: tuple[int, int], button: int, last_button: int, now: float) -> int:
    """GetMouseClickCount() on Windows."""
    is_near = all(abs(at - last) <= _CLICK_PIXELS for at, last in zip(place, state.click_place, strict=True))
    if state.click_count == 0 or now - state.click_time > _CLICK_SECONDS or not is_near or last_button != button:
        return 1
    return state.click_count + 1
