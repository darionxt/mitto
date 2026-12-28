# Copyright 2013 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""The input that a test asks for through testdriver.js, performed as wptrunner has ChromeDriver perform it: the same way
in a Page and in the Chrome that a Page's results are compared with (docs/wpt.md, "Tests that drive the browser").

A test puts each action into a queue of its window, which wptrunner's testdriver-extra.js fills. A Driver takes them one
after the other, finds what they name with driving.js, performs them with a browser's Window, and answers the test.
"""

# Upstream: chrome/test/chromedriver/key_converter.cc

import contextlib
import json
from collections.abc import Callable, Iterator, Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Final, Protocol, cast

__all__ = [
    "CODE",
    "OUT_OF_BOUNDS",
    "RIGHT_MODIFIERS",
    "SHIFTED",
    "ActionError",
    "Driver",
    "Source",
    "Stroke",
    "UnsupportedError",
    "Window",
    "script",
    "strokes",
]

type Source = dict[str, Any]
"""An input source of a tick, as WebDriver has it but with one action, whose place is from the viewport's corner or from
where the pointer is."""

_SCRIPT: Final = (Path(__file__).parent / "driving.js").read_text(encoding="utf-8")

CODE: Final = _SCRIPT[_SCRIPT.index("\n(name, args) => {") + 1 :].rstrip()
"""driving.js's function, without the comments above it."""

_NULL = "\ue000"
_SHIFT = "\ue008"

RIGHT_MODIFIERS: Final = {"\ue050": _SHIFT, "\ue051": "\ue009", "\ue052": "\ue00a", "\ue053": "\ue03d"}
"""WebDriver's modifiers on the right of a keyboard, each with the one on the left, in the order that a null releases them
in: Shift, Control, Alt and Meta."""

_MODIFIERS: Final = tuple(RIGHT_MODIFIERS.values())

SHIFTED: Final = frozenset('ABCDEFGHIJKLMNOPQRSTUVWXYZ~!@#$%^&*()_+{}|:"<>?')
"""The characters that a US keyboard types with Shift."""

OUT_OF_BOUNDS: Final = "move target out of bounds"
"""WebDriver's error for a pointer that would leave the viewport, whose words a test may show."""


class ActionError(Exception):
    """An action that failed, whose reason the test gets."""


class UnsupportedError(ActionError):
    """An action that this harness does not perform, though a browser would. A recording names each test that asked for
    one, since its result says nothing about Chrome."""


@dataclass(frozen=True, slots=True)
class Stroke:
    """A key that goes down or comes up as Element Send Keys types.

    Attributes:
        key: The character, or WebDriver's name of the key.
        down: Whether it goes down.
        modifiers: The modifiers that its events say are held.
    """

    key: str
    down: bool
    modifiers: frozenset[str]


class Window(Protocol):
    """A window of a browser, or a frame whose origin the window around it may not read, that a test drives."""

    def ask(self, name: str, arguments: Mapping[str, object]) -> Any:
        """What driving.js answers here.

        Raises:
            ActionError: It gives an error, or fails.
        """
        ...

    def others(self) -> Iterator["Window"]:
        """The other windows that a test may name, and the frames that no window before them reads."""
        ...

    def place(self, answer: Mapping[str, Any]) -> tuple[int, int]:
        """Where a place that driving.js gave is in the viewport that perform() has."""
        ...

    def click(self, answer: Mapping[str, Any]) -> None:
        """Click with the left button at a place that driving.js gave, as Element Click does."""
        ...

    def type(self, keys: str) -> None:
        """Type into what has the focus, as Element Send Keys does."""
        ...

    def set_files(self, answer: Mapping[str, Any]) -> None:
        """Give a file input the files that driving.js took from its keys."""
        ...

    def perform(self, sources: Sequence[Source]) -> None:
        """Perform a tick of Perform Actions."""
        ...

    def release(self) -> None:
        """Release what Perform Actions has left pressed, last first, and forget where its pointers are."""
        ...


class Driver:
    """What a test asks of the browser, one action after another.

    Attributes:
        unsupported: Why this harness did not perform an action, for each that it did not.
    """

    def __init__(self, window: Window) -> None:
        """Make the driver of the test in a window."""
        self.unsupported: list[str] = []
        self._window = window
        self._has_performed = False
        self._handlers: Final[dict[str, Callable[[Mapping[str, Any]], None]]] = {
            "click": self._click,
            "send_keys": self._send_keys,
            "action_sequence": self._perform_sequence,
        }

    def step(self) -> bool:
        """Perform the test's next action and answer the test, and return whether there was one."""
        try:
            message = self._window.ask("take", {})
        except ActionError:
            # The window is on its way to another page.
            return False
        if message is None:
            return False
        action = str(message["action"])
        try:
            handler = self._handlers.get(action)
            if handler is None:
                self.unsupported.append(f"the action {action}")
                status, text = "error", f"Action {action} not implemented"
            else:
                handler(message["params"])
                status, text = "success", json.dumps({"result": None})
        except ActionError as error:
            if isinstance(error, UnsupportedError):
                self.unsupported.append(f"{action}: {error}")
            status, text = "error", f"Action {action} failed: {error}"
        # The action may have taken the window to another page, which waits for no answer.
        with contextlib.suppress(ActionError):
            self._window.ask("reply", {"id": message["id"], "status": status, "message": text})
        return True

    def _ask(self, name: str, arguments: Mapping[str, Any]) -> tuple[Window, dict[str, Any]]:
        """What driving.js answers about the context that `arguments` name, with the window that knows it."""
        answer = self._window.ask(name, arguments)
        if "elsewhere" not in answer:
            return self._window, answer
        for window in self._window.others():
            answer = window.ask(name, arguments)
            if "elsewhere" not in answer:
                return window, answer
        raise ActionError(f"Window with id {arguments.get('context')} not found")

    def _click(self, params: Mapping[str, Any]) -> None:
        window, answer = self._ask("click", {"context": params.get("context"), "selectors": params["selectors"]})
        if "x" in answer:
            window.click(answer)

    def _send_keys(self, params: Mapping[str, Any]) -> None:
        keys = str(params["keys"])
        window, answer = self._ask(
            "keys", {"context": params.get("context"), "selectors": params["selectors"], "keys": keys}
        )
        if "files" in answer:
            window.set_files(answer)
        elif "types" in answer:
            window.type(keys)

    def _perform_sequence(self, params: Mapping[str, Any]) -> None:
        """Perform an action sequence tick by tick, after what an earlier one left is released, in the window of this one."""
        context = {"context": params.get("context")}
        if self._has_performed:
            window, _ = self._ask("hold", {**context, "origins": []})
            window.release()
        self._has_performed = True
        sources = cast(list[dict[str, Any]], params["actions"])
        for source in sources:
            parameters = cast(dict[str, Any], source.get("parameters") or {})
            pointer = parameters.get("pointerType", "mouse")
            if source["type"] == "pointer" and pointer != "mouse":
                raise UnsupportedError(f"a pointer of the type {pointer}")
        actions = [action for source in sources for action in source["actions"]]
        named = [action for action in actions if "selectors" in _origin(action)]
        has_elements = any("held" in _origin(action) for action in actions)
        # wptrunner looks up each element before the first tick, when a later one may have none.
        window, answer = self._ask("hold", {**context, "origins": [action["origin"]["selectors"] for action in named]})
        if has_elements and window is not self._window:
            raise UnsupportedError("a wheel that turns at an element of another window")
        for action, held in zip(named, answer["held"], strict=True):
            action["origin"] = {"held": held}
        for tick in range(max((len(source["actions"]) for source in sources), default=0)):
            window.perform(
                [
                    {**source, "actions": [_from_viewport(window, source["actions"][tick])]}
                    for source in sources
                    if tick < len(source["actions"])
                ]
            )


def _origin(action: Mapping[str, Any]) -> Mapping[str, Any]:
    """What an action's place counts from, if that is an element."""
    origin = action.get("origin")
    return cast(Mapping[str, Any], origin) if isinstance(origin, dict) else {}


def _from_viewport(window: Window, action: dict[str, Any]) -> dict[str, Any]:
    """An action whose place counts from an element, as one from the viewport's corner, as ElementInViewCenter() does."""
    held = _origin(action)
    if not held:
        return action
    x, y = window.place(window.ask("place", held))
    return {**action, "origin": "viewport", "x": x + action.get("x", 0), "y": y + action.get("y", 0)}


def script(name: str, arguments: Mapping[str, object]) -> str:
    """The expression that asks driving.js for one of its answers."""
    return f"({CODE})({json.dumps(name)}, {json.dumps(arguments)})"


def strokes(keys: str, held: frozenset[str] = frozenset()) -> Iterator[Stroke]:
    """The keys that Element Send Keys presses and releases for a text, as ConvertKeysToKeyEvents() has them, with what an
    action sequence has left of the modifiers held: a modifier in the text stays down until its next one, a null, or the
    end, and a character that needs Shift gets it."""
    for character in keys + _NULL:
        modifier = RIGHT_MODIFIERS.get(character, character)
        if character == _NULL:
            yield from (Stroke(key, False, frozenset()) for key in _MODIFIERS if key in held)
            held = frozenset()
        elif modifier in _MODIFIERS:
            held ^= {modifier}
            yield Stroke(modifier, modifier in held, held)
        elif character != "\r":
            needs_shift = character in SHIFTED and _SHIFT not in held
            all_held = held | {_SHIFT} if needs_shift else held
            if needs_shift:
                yield Stroke(_SHIFT, True, held)
            yield Stroke(character, True, all_held)
            yield Stroke(character, False, all_held)
            if needs_shift:
                yield Stroke(_SHIFT, False, held)
