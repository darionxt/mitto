"""The input of each Recording Case of input: timed steps of a mouse and a keyboard, planned on the page's layout.

The box's driver plays these steps with SendInput, and a Parity Check plays the steps that a Baseline holds into a Page,
so both give the page the same samples at the same times. Places are CSS pixels of the viewport, on the display's pixel
grid, and times are seconds. The mouse reports every 8 ms while it moves, at the Persona's 125 Hz, and nothing while it
is still. Nothing is random: two recordings of a case get the same input. docs/capture.md, "Recording Cases of input",
says what each case does.
"""

import math
from collections.abc import Callable, Iterable, Mapping, Sequence
from dataclasses import dataclass
from enum import StrEnum
from typing import Final

from tools.capture.probe import RecordValue

__all__ = [
    "KEYS",
    "MOUSE_RATE",
    "WHEEL_PIXELS",
    "Button",
    "Key",
    "KeySpec",
    "Layout",
    "Move",
    "Notch",
    "Press",
    "Step",
    "dumps_steps",
    "inside",
    "plan",
    "read_steps",
]

MOUSE_RATE: Final = 125
"""How many times a second the mouse reports while it moves: the Persona's constant."""

WHEEL_PIXELS: Final = 100
"""The pixels of one notch of the wheel, with Windows' 3 lines a notch: the Persona's constant."""

_SAMPLE: Final = 1 / MOUSE_RATE
_SPEED: Final = 750.0
_SLOW: Final = 420.0
_BEND: Final = 0.12
_MOST_BEND: Final = 10.0
_OUTSIDE: Final = 30.0


class Button(StrEnum):
    LEFT = "left"
    MIDDLE = "middle"
    RIGHT = "right"


@dataclass(frozen=True, slots=True)
class Move:
    """The mouse reports a place."""

    at: float
    x: float
    y: float


@dataclass(frozen=True, slots=True)
class Press:
    """A button goes down, or comes up."""

    at: float
    button: Button
    down: bool


@dataclass(frozen=True, slots=True)
class Notch:
    """The wheel turns by whole notches, down for a positive number."""

    at: float
    notches: int


@dataclass(frozen=True, slots=True)
class Key:
    """A key goes down, or comes up. The key is named by its KeyboardEvent.key in the US layout with no modifier."""

    at: float
    key: str
    down: bool


type Step = Move | Press | Notch | Key


@dataclass(frozen=True, slots=True)
class KeySpec:
    """A key of the US layout.

    Attributes:
        code: Its KeyboardEvent.code.
        scan: Its scan code, with 0xE000 added for an extended key.
    """

    code: str
    scan: int


def _keys() -> dict[str, KeySpec]:
    keys = {
        "Shift": KeySpec("ShiftLeft", 0x2A),
        "Control": KeySpec("ControlLeft", 0x1D),
        "Alt": KeySpec("AltLeft", 0x38),
        "Enter": KeySpec("Enter", 0x1C),
        "Backspace": KeySpec("Backspace", 0x0E),
        "Tab": KeySpec("Tab", 0x0F),
        "Escape": KeySpec("Escape", 0x01),
        "ArrowLeft": KeySpec("ArrowLeft", 0xE04B),
        "ArrowRight": KeySpec("ArrowRight", 0xE04D),
        "ArrowUp": KeySpec("ArrowUp", 0xE048),
        "ArrowDown": KeySpec("ArrowDown", 0xE050),
        " ": KeySpec("Space", 0x39),
        ".": KeySpec("Period", 0x34),
        ",": KeySpec("Comma", 0x33),
    }
    letters = "qwertyuiop", "asdfghjkl", "zxcvbnm"
    for row, first in zip(letters, (0x10, 0x1E, 0x2C), strict=True):
        for offset, letter in enumerate(row):
            keys[letter] = KeySpec("Key" + letter.upper(), first + offset)
    for offset, digit in enumerate("1234567890"):
        keys[digit] = KeySpec("Digit" + digit, 0x02 + offset)
    return keys


KEYS: Final[Mapping[str, KeySpec]] = _keys()
"""The keys the cases press, by name."""


@dataclass(frozen=True, slots=True)
class Layout:
    """Where a page's parts lie, as its ready message gave them.

    Attributes:
        scale: The page's devicePixelRatio, whose pixels places fall on.
        viewport: The viewport's width and height in CSS pixels.
        elements: The left, top, width and height of each element that input aims at, by id.
        words: Each word of the page's text with its left, top, width and height.
    """

    scale: float
    viewport: tuple[float, float]
    elements: Mapping[str, tuple[float, float, float, float]]
    words: Sequence[tuple[str, float, float, float, float]]

    @classmethod
    def from_ready(cls, ready: Mapping[str, RecordValue]) -> "Layout":
        """Read a page's ready message.

        Raises:
            ValueError: The message lacks a part, or a part has the wrong shape.
        """
        match ready:
            case {
                "devicePixelRatio": int() | float() as scale,
                "innerWidth": int() | float() as width,
                "innerHeight": int() | float() as height,
                "elements": dict() as elements,
                "words": list() as words,
            }:
                return cls(
                    float(scale),
                    (float(width), float(height)),
                    {name: _box(box) for name, box in elements.items()},
                    [_word(word) for word in words],
                )
            case _:
                raise ValueError("the page's ready message has no layout")

    def element(self, name: str) -> tuple[float, float, float, float]:
        return self.elements[name]

    def word(self, text: str) -> tuple[float, float, float, float]:
        for word, x, y, w, h in self.words:
            if word == text:
                return x, y, w, h
        raise ValueError(f"the page has no word {text!r}")


def _box(value: RecordValue) -> tuple[float, float, float, float]:
    match value:
        case [int() | float() as x, int() | float() as y, int() | float() as w, int() | float() as h]:
            return float(x), float(y), float(w), float(h)
        case _:
            raise ValueError(f"{value!r} is no box")


def _word(value: RecordValue) -> tuple[str, float, float, float, float]:
    match value:
        case [str() as word, *box]:
            return (word, *_box(box))
        case _:
            raise ValueError(f"{value!r} is no word")


class _Hand:
    """Builds the steps of a gesture, from a place outside the viewport, keeping the time and the mouse's place."""

    def __init__(self, layout: Layout, start: tuple[float, float]) -> None:
        self._layout = layout
        self._time = 0.0
        self._place = self._snap(start)
        self.steps: list[Step] = [Move(0.0, *self._place)]

    def _snap(self, place: tuple[float, float]) -> tuple[float, float]:
        # A place falls on the display's pixels, as a mouse's does.
        scale = self._layout.scale
        return round(place[0] * scale) / scale, round(place[1] * scale) / scale

    def wait(self, seconds: float) -> None:
        self._time += seconds

    def glide(self, to: tuple[float, float], speed: float = _SPEED) -> None:
        """Move along a gentle curve, eased in and out, with one report every 8 ms."""
        (ax, ay), (bx, by) = self._place, to
        distance = math.hypot(bx - ax, by - ay)
        count = max(4, math.ceil((0.12 + distance / speed) / _SAMPLE))
        # The curve bows to one side by at most half of _MOST_BEND, so that a long way along a lane stays in it.
        bend = min(_BEND, _MOST_BEND / distance) if distance else 0.0
        cx = (ax + bx) / 2 - (by - ay) * bend
        cy = (ay + by) / 2 + (bx - ax) * bend
        for index in range(1, count + 1):
            t = 0.5 - math.cos(math.pi * index / count) / 2
            place = self._snap(
                (
                    (1 - t) ** 2 * ax + 2 * (1 - t) * t * cx + t * t * bx,
                    (1 - t) ** 2 * ay + 2 * (1 - t) * t * cy + t * t * by,
                )
            )
            if place != self._place:
                # A mouse that has not moved by a pixel reports nothing.
                self.steps.append(Move(round(self._time + index * _SAMPLE, 6), *place))
                self._place = place
        self._time += count * _SAMPLE

    def button(self, button: Button, down: bool) -> None:
        self.steps.append(Press(round(self._time, 6), button, down))

    def click(self, button: Button = Button.LEFT, hold: float = 0.09) -> None:
        self.button(button, True)
        self.wait(hold)
        self.button(button, False)

    def notch(self, notches: int) -> None:
        self.steps.append(Notch(round(self._time, 6), notches))

    def key(self, key: str, down: bool) -> None:
        if key not in KEYS:
            raise ValueError(f"no key {key!r} in the table")
        self.steps.append(Key(round(self._time, 6), key, down))

    def tap(self, key: str, hold: float, gap: float) -> None:
        self.key(key, True)
        self.wait(hold)
        self.key(key, False)
        self.wait(gap)

    def type(self, text: str) -> None:
        """Type text as a person does, with holds and gaps that vary but are the same every time."""
        holds = (0.085, 0.07, 0.095, 0.075, 0.08)
        gaps = (0.14, 0.11, 0.17, 0.12, 0.15, 0.13)
        for index, char in enumerate(text):
            hold, gap = holds[index % len(holds)], gaps[index % len(gaps)]
            if char.isupper():
                self.key("Shift", True)
                self.wait(0.06)
                self.tap(char.lower(), hold, 0.05)
                self.key("Shift", False)
                self.wait(gap)
            else:
                self.tap(char, hold, gap)


def _centre(box: tuple[float, float, float, float], fx: float = 0.5, fy: float = 0.5) -> tuple[float, float]:
    x, y, w, h = box
    return x + w * fx, y + h * fy


def _from_the_right(layout: Layout, y: float) -> _Hand:
    """A hand whose mouse rests to the right of the viewport, level with y, off the page and off Chrome's window."""
    return _Hand(layout, (layout.viewport[0] + _OUTSIDE, y))


def _move_path(layout: Layout) -> _Hand:
    target, inner = layout.element("target"), layout.element("inner")
    hand = _from_the_right(layout, inner[1] + inner[3] * 0.6)
    hand.glide(_centre(inner, 0.7, 0.6))
    hand.wait(0.15)
    hand.glide((target[0] + 25, target[1] + target[3] - 18))
    hand.wait(0.1)
    hand.glide((target[0] + target[2] + 150, target[1] + target[3] + 15))
    hand.wait(0.3)
    return hand


def _click(layout: Layout) -> _Hand:
    button = layout.element("button")
    hand = _from_the_right(layout, button[1] + button[3] * 0.55)
    hand.glide(_centre(button, 0.42, 0.55))
    hand.wait(0.25)
    hand.click()
    hand.wait(0.5)
    return hand


def _click_text(layout: Layout) -> _Hand:
    word = layout.word("fox")
    hand = _from_the_right(layout, word[1] + word[3] * 0.5)
    hand.glide(_centre(word, 0.4))
    hand.wait(0.25)
    hand.click()
    hand.wait(0.5)
    return hand


def _dblclick(layout: Layout) -> _Hand:
    word = layout.word("jumps")
    hand = _from_the_right(layout, word[1] + word[3] * 0.5)
    hand.glide(_centre(word, 0.45))
    hand.wait(0.25)
    hand.click(hold=0.08)
    hand.wait(0.12)
    hand.click(hold=0.08)
    hand.wait(0.5)
    return hand


def _right_click(layout: Layout) -> _Hand:
    target = layout.element("target")
    hand = _from_the_right(layout, target[1] + 18)
    hand.glide((target[0] + 30, target[1] + 18))
    hand.wait(0.25)
    hand.click(Button.RIGHT, hold=0.1)
    hand.wait(0.5)
    return hand


def _drag(layout: Layout) -> _Hand:
    drag, drop = layout.element("drag"), layout.element("drop")
    # The lane between the drop zone and the field, then up to the box, so that the way in crosses nothing.
    lane = (drop[1] + drop[3] + layout.element("field")[1]) / 2
    hand = _from_the_right(layout, lane)
    hand.glide((drag[0] + drag[2] + 60, lane))
    hand.glide(_centre(drag, 0.45))
    hand.wait(0.25)
    hand.button(Button.LEFT, True)
    hand.wait(0.12)
    hand.glide(_centre(drop), _SLOW)
    hand.wait(0.4)
    hand.button(Button.LEFT, False)
    hand.wait(0.5)
    return hand


def _drag_select(layout: Layout) -> _Hand:
    first, last = layout.word("quick"), layout.word("lazy")
    middle = first[1] + first[3] * 0.5
    hand = _from_the_right(layout, middle)
    hand.glide((first[0] + 1.5, middle))
    hand.wait(0.25)
    hand.button(Button.LEFT, True)
    hand.wait(0.12)
    hand.glide((last[0] + last[2] - 1.5, middle), _SLOW)
    hand.wait(0.25)
    hand.button(Button.LEFT, False)
    hand.wait(0.5)
    return hand


def _wheel(layout: Layout) -> _Hand:
    # Right of every element, so that nothing passes under the still mouse while the page scrolls.
    right = max(x + w for x, _, w, _ in layout.elements.values())
    place = (right + 150, 260.0)
    if place[0] >= layout.viewport[0] - 40:
        raise ValueError(f"the viewport, {layout.viewport[0]:g} wide, has no room right of the elements")
    hand = _from_the_right(layout, place[1])
    hand.glide(place)
    hand.wait(0.3)
    for _ in range(3):
        hand.notch(1)
        hand.wait(0.12)
    hand.wait(1.0)
    hand.notch(-1)
    hand.wait(0.6)
    return hand


def _type_field(layout: Layout) -> _Hand:
    field = layout.element("field")
    hand = _from_the_right(layout, field[1] + field[3] * 0.5)
    hand.glide(_centre(field, 0.6))
    hand.wait(0.25)
    hand.click()
    hand.wait(0.35)
    hand.type("Hi a1.")
    for key in ("Backspace", "ArrowLeft", "Enter", "Tab"):
        hand.tap(key, 0.08, 0.16)
    return hand


def _type_editing_host(layout: Layout) -> _Hand:
    edit = layout.element("edit")
    hand = _from_the_right(layout, edit[1] + edit[3] * 0.5)
    hand.glide(_centre(edit))
    hand.wait(0.25)
    hand.click()
    hand.wait(0.35)
    hand.type("ab")
    hand.tap("Enter", 0.08, 0.16)
    hand.type("c")
    for _ in range(2):
        hand.tap("Backspace", 0.08, 0.16)
    return hand


def _calibrate(layout: Layout) -> _Hand:
    # A few reports well inside the viewport, wherever the guess put it.
    hand = _Hand(layout, (layout.viewport[0] * 0.6, layout.viewport[1] * 0.6))
    hand.wait(0.1)
    hand.glide((layout.viewport[0] * 0.6 + 40, layout.viewport[1] * 0.6 + 20))
    return hand


_PLANS: Mapping[str, Callable[[Layout], _Hand]] = {
    "calibrate": _calibrate,
    "move_path": _move_path,
    "click": _click,
    "click_text": _click_text,
    "dblclick": _dblclick,
    "right_click": _right_click,
    "drag": _drag,
    "drag_select": _drag_select,
    "wheel": _wheel,
    "type_field": _type_field,
    "type_editing_host": _type_editing_host,
}


def plan(case: str, layout: Layout) -> list[Step]:
    """Return the steps of a case on a page laid out as given, from a place outside the viewport, at 0 seconds.

    Raises:
        KeyError: There is no such case.
        ValueError: The page lacks what the case aims at, or has no room for it.
    """
    return _PLANS[case](layout).steps


def inside(steps: Iterable[Step], viewport: tuple[float, float]) -> list[Step]:
    """Return the steps from the first move inside the viewport on, with the times counted from it.

    That is the input a page sees, and what a Parity Check gives a Page: a mouse outside the viewport reaches no page.

    Raises:
        ValueError: A move after that one leaves the viewport, or no move enters it.
    """
    width, height = viewport
    kept: list[Step] = []
    start: float | None = None
    for step in steps:
        is_inside = isinstance(step, Move) and 0 <= step.x < width and 0 <= step.y < height
        if start is None:
            if not is_inside:
                continue
            start = step.at
        elif isinstance(step, Move) and not is_inside:
            raise ValueError(f"the move at {step.at:.4f} s leaves the viewport")
        kept.append(_shifted(step, -start))
    if start is None:
        raise ValueError("no move enters the viewport")
    return kept


def _shifted(step: Step, by: float) -> Step:
    at = round(step.at + by, 6)
    match step:
        case Move():
            return Move(at, step.x, step.y)
        case Press():
            return Press(at, step.button, step.down)
        case Notch():
            return Notch(at, step.notches)
        case Key():
            return Key(at, step.key, step.down)


def dumps_steps(steps: Iterable[Step]) -> list[RecordValue]:
    """Write steps as a Baseline holds them.

    A step is [t, "move", x, y], [t, "down" or "up", button], [t, "wheel", pixels], or [t, "keydown" or "keyup", key],
    with t in seconds to a tenth of a millisecond.
    """
    written: list[RecordValue] = []
    for step in steps:
        at = round(step.at, 4)
        match step:
            case Move():
                written.append([at, "move", step.x, step.y])
            case Press():
                written.append([at, "down" if step.down else "up", step.button.value])
            case Notch():
                written.append([at, "wheel", step.notches * WHEEL_PIXELS])
            case Key():
                written.append([at, "keydown" if step.down else "keyup", step.key])
    return written


def read_steps(value: RecordValue) -> list[Step]:
    """Read steps as dumps_steps() writes them.

    Raises:
        ValueError: A step has the wrong shape.
    """
    if not isinstance(value, list):
        raise ValueError("the input is no list")
    return [_step(item) for item in value]


def _step(value: RecordValue) -> Step:
    match value:
        case [int() | float() as at, "move", int() | float() as x, int() | float() as y]:
            return Move(float(at), float(x), float(y))
        case [int() | float() as at, "down" | "up" as kind, str() as button] if button in Button:
            return Press(float(at), Button(button), kind == "down")
        case [int() | float() as at, "wheel", int() as pixels] if pixels and not pixels % WHEEL_PIXELS:
            return Notch(float(at), pixels // WHEEL_PIXELS)
        case [int() | float() as at, "keydown" | "keyup" as kind, str() as key] if key in KEYS:
            return Key(float(at), key, kind == "keydown")
        case _:
            raise ValueError(f"{value!r} is no step")
