"""The input that a test asks for through testdriver.js, in a Page: driving.py says what to do, and the Page's own hands
do it."""

import math
import time
from collections.abc import Iterator, Mapping, Sequence
from dataclasses import dataclass, field
from typing import Any, Final, cast

from mitto._errors import PageEndedError, PageError, PageInputError, PageTimeoutError, ScriptError
from mitto._page import Page, PagePopup
from tools.wpt.driving import (
    OUT_OF_BOUNDS,
    RIGHT_MODIFIERS,
    ActionError,
    Source,
    UnsupportedError,
    Window,
    script,
    strokes,
)

__all__ = ["PageWindow"]

_CLICK_SECONDS: Final = 0.5
_CLICK_PIXELS: Final = 2
_CLICK_MARGIN: Final = 0.01
"""How soon and how near a press has to follow one of the same button to count on from it, in a Page as in Chrome, and
how much longer than that to wait for one that must not."""


@dataclass(slots=True)
class _Hands:
    """What the test has done with the Page's one mouse and keyboard.

    Attributes:
        held: What is down, in the order that it went down: "key" or "pointer", the name of its source in the Page, and
            the key or the button.
        places: Where each pointer is, by its source's name in the Page.
        counts_on: Whether the next press may count on from the last one, as only one of the same sequence does.
        last_press: The button and the place of the last press, or None before the first.
        pressed_at: When the Page had played that press, since it may play it late.
        sequence: The number of the sequence, which is part of its sources' names, since a new one's pointers start in
            the viewport's corner.
        waited: How many seconds the presses have waited, which are the runner's and not the test's.
    """

    held: list[tuple[str, str, str | int]] = field(default_factory=list[tuple[str, str, str | int]])
    places: dict[str, tuple[float, float]] = field(default_factory=dict[str, tuple[float, float]])
    counts_on: bool = False
    last_press: tuple[int, tuple[float, float]] | None = None
    pressed_at: float = 0.0
    sequence: int = 0
    waited: float = 0.0


class PageWindow:
    """A window of a Page that a test drives, as driving.Window has it."""

    def __init__(
        self, page: Page, deadline: float, popup: PagePopup | None = None, hands: _Hands | None = None
    ) -> None:
        """Make it for the Page's own window, or for a popup of it, until a deadline in time.monotonic()'s seconds."""
        self._page = page
        self._deadline = deadline
        self._popup = popup
        self._hands = hands or _Hands()

    @property
    def deadline(self) -> float:
        """When the test has run out of time, which each wait for a click to count anew puts off by its length."""
        return self._deadline + self._hands.waited

    def ask(self, name: str, arguments: Mapping[str, object]) -> Any:
        """What driving.js answers here.

        Raises:
            ActionError: It gives an error, or fails.
            PageEndedError: The Page ended.
            PageTimeoutError: The deadline came first.
        """
        try:
            answer = (self._popup or self._page).evaluate(script(name, arguments), timeout=self._left())
        except ScriptError as error:
            raise ActionError(str(error)) from error
        if isinstance(answer, dict) and "error" in answer:
            raise ActionError(str(cast(dict[str, object], answer)["error"]))
        return cast(Any, answer)

    def others(self) -> Iterator[Window]:
        """The windows that the test opened. No script of a Page reaches a frame of another origin."""
        for popup in self._page.popups:
            if not popup.closed:
                yield PageWindow(self._page, self._deadline, popup, self._hands)

    def place(self, answer: Mapping[str, Any]) -> tuple[int, int]:
        """Where a place that driving.js gave is in the viewport."""
        return int(answer["x"]), int(answer["y"])

    def click(self, answer: Mapping[str, Any]) -> None:
        """Click with the left button at a place that driving.js gave, after the buttons that a sequence still holds come
        up: ChromeDriver clicks on in Chrome as if they were up, and a hand cannot press a button that is down."""
        for held in [held for held in self._hands.held if held[0] == "pointer"]:
            self._let_go(held)
        x, y = self.place(answer)
        self._hands.counts_on = False
        down = {"type": "pointerDown", "button": 0}
        move = {"type": "pointerMove", "x": x, "y": y}
        self._hands.sequence += 1
        source = {"type": "pointer", "id": f"click {self._hands.sequence}"}
        self._press_from(0, (x, y))
        self._play([{**source, "actions": [move, down, {"type": "pointerUp", "button": 0}]}])
        self._hands.counts_on = False

    def type(self, keys: str) -> None:
        """Type into what has the focus, as Element Send Keys does. A modifier that a sequence has left held counts, and comes
        up with those of the text, from the source that pressed it, as no other can release it."""
        left: dict[str, list[tuple[str, str, str | int]]] = {}
        for held in self._hands.held:
            modifier = RIGHT_MODIFIERS.get(str(held[2]), str(held[2]))
            if held[0] == "key" and modifier in RIGHT_MODIFIERS.values():
                left.setdefault(modifier, []).append(held)
        actions: list[dict[str, Any]] = []
        for stroke in strokes(keys, frozenset(left)):
            if stroke.key in left and not stroke.down:
                self._type(actions)
                actions = []
                for held in left.pop(stroke.key):
                    self._let_go(held)
            else:
                actions.append({"type": "keyDown" if stroke.down else "keyUp", "value": stroke.key})
        self._type(actions)

    def _type(self, actions: Sequence[Mapping[str, Any]]) -> None:
        if actions:
            self._play([{"type": "key", "id": "send keys", "actions": list(actions)}])

    def set_files(self, answer: Mapping[str, Any]) -> None:
        """Give a file input its files, which no Page takes."""
        raise UnsupportedError("a file for a Page's file input")

    def perform(self, sources: Sequence[Source]) -> None:
        """Perform a tick of Perform Actions."""
        hands = self._hands
        tick: list[Source] = []
        for source in sources:
            name = f"{hands.sequence} {source['type']} {source.get('id')}"
            (action,) = source["actions"]
            tick.append({**source, "id": name})
            match action["type"]:
                case "pointerMove" | "scroll":
                    x, y = hands.places.get(name, (0, 0)) if action.get("origin") == "pointer" else (0, 0)
                    hands.places[name] = x + action["x"], y + action["y"]
                case "pointerDown":
                    button = int(action.get("button", 0))
                    self._press_from(button, hands.places.get(name, (0, 0)))
                    hands.held.append(("pointer", name, button))
                case "keyDown":
                    hands.held.append(("key", name, str(action["value"])))
                case "pointerUp":
                    self._forget("pointer", name, int(action.get("button", 0)))
                case "keyUp":
                    self._forget("key", name, str(action["value"]))
                case _:
                    pass
        self._play(tick)

    def release(self) -> None:
        """Release what Perform Actions has left pressed, last first, and forget where its pointers are."""
        for held in reversed(self._hands.held):
            self._let_go(held)
        self._hands.sequence += 1
        self._hands.places.clear()
        self._hands.counts_on = False

    def _let_go(self, held: tuple[str, str, str | int]) -> None:
        kind, name, value = held
        self._forget(*held)
        action = {"type": "keyUp", "value": value} if kind == "key" else {"type": "pointerUp", "button": value}
        self._play([{"type": kind, "id": name, "actions": [action]}])

    def _forget(self, kind: str, name: str, value: str | int) -> None:
        self._hands.held = [held for held in self._hands.held if held != (kind, name, value)]

    def _press_from(self, button: int, place: tuple[float, float]) -> None:
        """Note a press, after a wait if ChromeDriver counts its clicks anew and a Page would count on: a Page's mouse has
        no count to be told, and counts as Windows does for a hand."""
        hands = self._hands
        if hands.last_press is not None and not hands.counts_on:
            last_button, last_place = hands.last_press
            left = hands.pressed_at + _CLICK_SECONDS + _CLICK_MARGIN - time.monotonic()
            is_near = math.dist(place, last_place) <= math.hypot(_CLICK_PIXELS, _CLICK_PIXELS)
            if button == last_button and is_near and left > 0:
                time.sleep(left)
                hands.waited += left
        hands.counts_on = True
        hands.last_press = button, place

    def _play(self, sources: Sequence[Source]) -> None:
        try:
            self._page._perform_actions(sources, popup=self._popup, timeout=self._left())  # pyright: ignore[reportPrivateUsage]
        except (PageEndedError, PageTimeoutError):
            raise
        except (PageError, ValueError) as error:
            is_outside = isinstance(error, PageInputError) and str(error).endswith("outside the viewport")
            raise ActionError(OUT_OF_BOUNDS if is_outside else str(error)) from error
        finally:
            if any(action["type"] == "pointerDown" for source in sources for action in source["actions"]):
                self._hands.pressed_at = time.monotonic()

    def _left(self) -> float:
        """How many seconds the test has.

        Raises:
            PageTimeoutError: None, so that nothing more may happen in it.
        """
        if (left := self.deadline - time.monotonic()) <= 0:
            raise PageTimeoutError(0.0, "the test's end")
        return left
