# Copyright 2019 The Chromium Authors
# Copyright 2013 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""What a caller types in a Page and where they move its mouse, as the samples of the message that its process plays
(docs/runtime.md, "Input").

It works out which keys go down and come up for a text, and when: as the caller says, or in the rhythm of the person that
a Session's Machine belongs to. It waits for nothing and knows no Page. The Page's process makes the events of the keys,
from the same US layout, so nothing here says what an event holds.
"""

# Upstream: chrome/test/chromedriver/js/get_element_location.js
# Upstream: chrome/test/chromedriver/window_commands.cc

import itertools
import json
import math
import random
import string
import struct
from collections.abc import Callable, Generator, Iterable, Iterator, Mapping, Sequence
from dataclasses import dataclass, replace
from typing import Final, Self, cast

from mitto._arguments import require_type
from mitto._draws import habits, scattered
from mitto._errors import PageInputError
from mitto._hand import MOUSE_PLACES, ButtonChange, MouseMove, Place, WheelTurn
from mitto._timeout import is_number

__all__ = [
    "MAX_INPUT_SAMPLES",
    "MAX_INPUT_SECONDS",
    "TypingStyle",
    "Typist",
    "UsKey",
    "button_samples",
    "display_place",
    "find_button",
    "find_key",
    "hand_samples",
    "key_samples",
    "move_samples",
    "pause_samples",
    "require_seconds",
    "us_keys",
    "wheel_samples",
]

MAX_INPUT_SAMPLES: Final = 65_536
"""How many samples one input may hold, which a Page's process refuses more than."""

MAX_INPUT_SECONDS: Final = 3_600
"""How long one input may take."""

_PAUSE = 1
_KEY_DOWN = 2
_KEY_UP = 3
_CLIPBOARD = 4
_FOCUS = 5
_MOUSE_MOVE = 16
_MOUSE_DOWN = 17
_MOUSE_UP = 18
_MOUSE_WHEEL = 19

_SAYS_SHIFT = 1
_NEVER_REPEATS = 2

_MAX_SELECTOR_SIZE = 65_536

# The buttons of a mouse that give a page events, by their MouseEvent.button. Chrome takes those at a mouse's side, 3 and
# 4, for its own Back and Forward on Windows, and only WebDriver's actions give them to a page.
_MOUSE_BUTTONS: Final = {"left": 0, "middle": 1, "right": 2}
_WEBDRIVER_BUTTONS = range(5)

# How many CSS pixels a notch of the wheel scrolls by with Windows' defaults, how many parts Windows counts in it, how far
# a Page's process lets the wheel turn at once, and its flag for WebDriver's, which turns by CSS pixels.
_WHEEL_PIXELS = 100
_WHEEL_UNITS = 120
_WHEEL_DELTAS = range(-120_000, 120_001)
_WHEEL_IN_CSS_PIXELS = 1

# The page of the USB HID tables that a keyboard's usages are on.
_KEYBOARD_PAGE = 0x070000

_SHIFT = "ShiftLeft"
_CONTROL = "ControlLeft"


@dataclass(frozen=True, slots=True)
class UsKey:
    """A key of the US layout.

    Attributes:
        code: Its KeyboardEvent.code.
        usage: Its usage on the USB HID tables, which a Page's process knows it by.
        character: What it types, or "" for one that types nothing or is named by what it does.
        shifted: What it types with Shift.
        name: Its KeyboardEvent.key, for one that is named by what it does.
    """

    code: str
    usage: int
    character: str = ""
    shifted: str = ""
    name: str = ""


def us_keys() -> Iterator[UsKey]:
    """Give the keys of a US keyboard, by their usages."""

    def key(code: str, usage: int, character: str = "", shifted: str = "", name: str = "") -> UsKey:
        return UsKey(code, _KEYBOARD_PAGE + usage, character, shifted, name)

    def named(usage: int, *codes: str) -> Iterator[UsKey]:
        for offset, code in enumerate(codes):
            yield key(code, usage + offset, name=code)

    for offset, letter in enumerate(string.ascii_uppercase):
        yield key(f"Key{letter}", 0x04 + offset, letter.lower(), letter)
    for offset, (digit, shifted) in enumerate(zip("1234567890", "!@#$%^&*()", strict=True)):
        yield key(f"Digit{digit}", 0x1E + offset, digit, shifted)
    yield from named(0x28, "Enter", "Escape", "Backspace", "Tab")
    yield key("Space", 0x2C, " ", " ")
    for code, usage, characters in (
        ("Minus", 0x2D, "-_"),
        ("Equal", 0x2E, "=+"),
        ("BracketLeft", 0x2F, "[{"),
        ("BracketRight", 0x30, "]}"),
        ("Backslash", 0x31, "\\|"),
        ("Semicolon", 0x33, ";:"),
        ("Quote", 0x34, "'\""),
        ("Backquote", 0x35, "`~"),
        ("Comma", 0x36, ",<"),
        ("Period", 0x37, ".>"),
        ("Slash", 0x38, "/?"),
    ):
        yield key(code, usage, *characters)
    yield from named(0x39, "CapsLock", *(f"F{number}" for number in range(1, 13)))
    yield from named(0x46, "PrintScreen", "ScrollLock", "Pause", "Insert", "Home", "PageUp", "Delete", "End")
    yield from named(0x4E, "PageDown", "ArrowRight", "ArrowLeft", "ArrowDown", "ArrowUp", "NumLock")
    for code, usage, character in (
        ("NumpadDivide", 0x54, "/"),
        ("NumpadMultiply", 0x55, "*"),
        ("NumpadSubtract", 0x56, "-"),
        ("NumpadAdd", 0x57, "+"),
    ):
        yield key(code, usage, character, character)
    yield key("NumpadEnter", 0x58, name="Enter")
    for offset, digit in enumerate("1234567890"):
        yield key(f"Numpad{digit}", 0x59 + offset, digit, digit)
    yield key("NumpadDecimal", 0x63, ".", ".")
    yield key("IntlBackslash", 0x64, "\\", "|")
    yield from named(0x65, "ContextMenu")
    yield key("NumpadEqual", 0x67, "=", "=")
    yield from named(0x68, *(f"F{number}" for number in range(13, 25)))
    yield from named(0x75, "Help")
    yield key("NumpadComma", 0x85, ",", ",")
    for usage, side in ((0xE0, "Left"), (0xE4, "Right")):
        for offset, name in enumerate(("Control", "Shift", "Alt", "Meta")):
            yield key(f"{name}{side}", usage + offset, name=name)


_KEYS: Final = {key.code: key for key in us_keys()}


def _keys_by_name() -> dict[str, UsKey]:
    """Return the keys by each name that a caller may give one: its code, or what it types or is called without its code,
    where the first key that has it is meant, the one on the main part of the keyboard or on its left."""
    names = dict(_KEYS)
    for key in _KEYS.values():
        for name in (key.character, key.shifted, key.name):
            if name:
                names.setdefault(name, key)
    return names


_KEYS_BY_NAME: Final = _keys_by_name()
# The key of each character that typing gives, on the main part of the keyboard, with whether it takes Shift.
_MAIN_KEYS: Final = [key for key in _KEYS.values() if key.character and key.usage < _KEYS["CapsLock"].usage]
_TYPED: Final = {
    **{key.shifted: (key, True) for key in _MAIN_KEYS},
    **{key.character: (key, False) for key in _MAIN_KEYS},
    "\n": (_KEYS["Enter"], False),
    "\t": (_KEYS["Tab"], False),
}

# The keys of WebDriver's code points of the private use area, from U+E000 on, as ChromeDriver takes them, and the
# characters of those that type one. ChromeDriver gives the event of U+E018 no code, and this the one of its key.
_WEBDRIVER_KEYS: Final = {
    **{
        chr(0xE000 + offset): (code, "")
        for first, codes in (
            (0x02, "Help Backspace Tab"),
            (0x06, "Enter NumpadEnter ShiftLeft ControlLeft AltLeft Pause Escape Space PageUp PageDown End Home"),
            (0x12, "ArrowLeft ArrowUp ArrowRight ArrowDown Insert Delete"),
            (0x31, "F1 F2 F3 F4 F5 F6 F7 F8 F9 F10 F11 F12 MetaLeft"),
            (0x50, "ShiftRight ControlRight AltRight MetaRight Numpad9 Numpad3 Numpad1 Numpad7"),
            (0x58, "Numpad4 Numpad8 Numpad6 Numpad2 Numpad0 NumpadDecimal"),
        )
        for offset, code in enumerate(codes.split(), first)
    },
    "\ue018": ("Semicolon", ";"),
    "\ue019": ("NumpadEqual", "="),
    **{chr(0xE01A + digit): (f"Numpad{digit}", str(digit)) for digit in range(10)},
    "\ue024": ("NumpadMultiply", "*"),
    "\ue025": ("NumpadAdd", "+"),
    "\ue026": ("NumpadComma", ","),
    "\ue027": ("NumpadSubtract", "-"),
    "\ue028": ("NumpadDecimal", "."),
    "\ue029": ("NumpadDivide", "/"),
    # The shorthands that ChromeDriver knows.
    "\n": ("Enter", ""),
    "\t": ("Tab", ""),
    "\b": ("Backspace", ""),
}

# Shift's two keys. While both are down, the release of one leaves Shift held by the other, as on a keyboard, where
# ChromeDriver has one bit for both and ends it.
_WEBDRIVER_SHIFTS: Final = frozenset("\ue008\ue050")

# WindowViewportSize().
_VIEWPORT_SCRIPT = "[Math.floor(innerWidth), Math.floor(innerHeight)]"

# GetElementLocationInViewCenter(), whose element WebDriver has a reference to. A test's selectors find it here: the
# first one in the document, and each other one in the shadow tree of the element before. It gives null for text that is
# no selector.
_ELEMENT_SCRIPT = """
(selectors => {
  let element = null;
  let tree = document;
  for (const selector of selectors) {
    try {
      element = tree?.querySelector(selector);
    } catch {
      return null;
    }
    if (!element) return `no element matches '${selector}'`;
    tree = element.shadowRoot;
  }
  const middle = () => {
    const rects = [...element.getClientRects()];
    const rect = rects.find(({width, height}) => width > 0 && height > 0) ?? rects[0];
    return rect && [
      0.5 * (Math.max(0, rect.left) + Math.min(innerWidth, rect.right)),
      0.5 * (Math.max(0, rect.top) + Math.min(innerHeight, rect.bottom)),
    ];
  };
  const isInView = () => {
    const place = middle();
    if (!place || place[0] <= 0 || place[1] <= 0 || place[0] >= innerWidth || place[1] >= innerHeight) return false;
    for (let inner = element; inner; inner = inner.getRootNode().host) {
      if (!inner.getRootNode().elementsFromPoint(...place).includes(inner)) return false;
    }
    return true;
  };
  if (!isInView()) element.scrollIntoView({behavior: "instant", block: "end", inline: "nearest"});
  return middle() ?? `the element that matches '${selectors.at(-1)}' has no box`;
})"""


def find_key(name: str) -> UsKey:
    """Return the key that `name` is: a KeyboardEvent.code, such as "ShiftRight" or "Numpad1", a character of the US
    layout, whose case makes no difference, or a KeyboardEvent.key, such as "Enter" or "Control", which is the left one.

    Raises:
        ValueError: If no US keyboard has it.
    """
    try:
        return _KEYS_BY_NAME[name]
    except KeyError:
        raise ValueError(f"no key of a US keyboard is {name!r}") from None


@dataclass(frozen=True, slots=True)
class _Sample:
    """Something that happens in an input, `at` so many seconds from its start."""

    at: float
    kind: int
    fields: bytes = b""


def _key(at: float, down: bool, key: UsKey, *, flags: int = 0, character: str = "") -> _Sample:
    fields = struct.pack("<IBI", key.usage, flags, ord(character) if character else 0)
    return _Sample(at, _KEY_DOWN if down else _KEY_UP, fields)


def _text(at: float, kind: int, text: bytes) -> _Sample:
    return _Sample(at, kind, struct.pack("<I", len(text)) + text)


def _encoded(name: str, text: str) -> bytes:
    try:
        return text.encode()
    except UnicodeEncodeError:
        # Its own message shows the character, which is part of the caller's text.
        raise ValueError(f"{name} holds a lone surrogate, which UTF-8 cannot encode") from None


def _packed(samples: Iterable[_Sample]) -> bytes:
    """Return the bytes of `samples`, in the order of their times and those of one time in the order they are in.

    Raises:
        ValueError: If a Page's process refuses so many of them, or an input of so long.
    """
    ordered = sorted(samples, key=lambda sample: sample.at)
    if len(ordered) > MAX_INPUT_SAMPLES:
        raise ValueError(
            f"the input presses and releases keys {len(ordered)} times, and one call takes at most {MAX_INPUT_SAMPLES}: "
            "type the text in parts, or paste it"
        )
    if ordered[-1].at > MAX_INPUT_SECONDS:
        raise ValueError(
            f"the input takes {ordered[-1].at:.0f} seconds, and one call takes at most {MAX_INPUT_SECONDS}: type the "
            "text in parts, or paste it"
        )
    packed = bytearray()
    before = 0
    for sample in ordered:
        # Each time is rounded, and not each wait, so that a long text ends when it says.
        now = round(sample.at * 1_000_000)
        packed += struct.pack("<BI", sample.kind, now - before)
        packed += sample.fields
        before = now
    return bytes(packed)


def require_seconds(name: str, value: object) -> float:
    """Return `value` as seconds.

    Raises:
        TypeError: If it is no number.
        ValueError: If it is negative, not finite or longer than an input may take.
    """
    if not is_number(value):
        raise TypeError(f"{name} has to be a number of seconds, not {type(value).__name__}")
    seconds = float(cast(float, value))
    if not 0 <= seconds <= MAX_INPUT_SECONDS:
        raise ValueError(f"{name} has to be from 0 to {MAX_INPUT_SECONDS} seconds, not {seconds}")
    return seconds


def key_samples(name: str, *, down: bool, after: float | None) -> bytes:
    """Return the samples of one key that goes down or comes up, `after` seconds from the input before, or at once.

    Raises:
        TypeError: If `name` is not text, or `after` is neither a number nor None.
        ValueError: If no US keyboard has the key, or `after` is negative, not finite or longer than an input may take.
    """
    require_type("key", name, str, "text")
    at = 0.0 if after is None else require_seconds("after", after)
    return _packed([_key(at, down, find_key(name))])


def button_samples(button: str, *, down: bool, after: float | None) -> bytes:
    """Return the samples of a button of the mouse that goes down or comes up where the mouse is, `after` seconds from the
    input before, or at once.

    Raises:
        TypeError: If `button` is not text, or `after` is neither a number nor None.
        ValueError: If `button` is not "left", "middle" or "right", or `after` is negative, not finite or longer than an
            input may take.
    """
    number = find_button(button)
    at = 0.0 if after is None else require_seconds("after", after)
    return _packed([_button(at, down, number)])


def find_button(name: str) -> int:
    """Return the MouseEvent.button of the button that `name` is.

    Raises:
        TypeError: If `name` is not text.
        ValueError: If it is not "left", "middle" or "right".
    """
    require_type("button", name, str, "text")
    if (number := _MOUSE_BUTTONS.get(name)) is None:
        raise ValueError(f"button has to be one of {', '.join(map(repr, _MOUSE_BUTTONS))}, not {name!r}")
    return number


def hand_samples(steps: Iterable[MouseMove | ButtonChange | WheelTurn], *, lead: float = 0.0) -> bytes:
    """Return the samples of what a hand does with the mouse, whose times count from `lead` seconds after the start.

    Raises:
        ValueError: If there are more steps than an input may hold, or they take longer than one may.
    """

    def sample(step: MouseMove | ButtonChange | WheelTurn) -> _Sample:
        at = lead + step.at
        match step:
            case MouseMove(place=place):
                return _Sample(at, _MOUSE_MOVE, struct.pack("<ii", place.x, place.y))
            case ButtonChange(down=down, button=button):
                return _button(at, down, button)
            case WheelTurn(dx=dx, dy=dy):
                return _wheel(at, dx, dy)

    return _packed([sample(step) for step in steps])


def pause_samples(seconds: float) -> bytes:
    """Return the samples of an input in which nothing happens for so many seconds."""
    return _packed([_Sample(seconds, _PAUSE)])


def display_place(place: tuple[float, float], scale: float) -> Place:
    """Return the pixel of a display of this scale that `place` is on, which is in CSS pixels.

    Raises:
        TypeError: If `place` does not hold two numbers.
        ValueError: If one is not finite, or further out than Windows says.
    """
    try:
        x, y = place
    except (TypeError, ValueError):
        raise TypeError("a place has to be its x and its y") from None
    return Place(_display_pixel("x", x, scale), _display_pixel("y", y, scale))


def wheel_samples(dx: float, dy: float, *, after: float | None) -> bytes:
    """Return the samples of the mouse's wheel that turns where the mouse is, `after` seconds from the input before, or at
    once.

    Raises:
        TypeError: If `dx` or `dy` is no number, or `after` is neither a number nor None.
        ValueError: If the wheel turns by less than Windows counts or further than a Page takes, or `after` is negative,
            not finite or longer than an input may take.
    """
    deltas = _wheel_units("dx", dx), _wheel_units("dy", dy)
    if not any(deltas):
        raise ValueError(f"the wheel has to turn by {_WHEEL_PIXELS / _WHEEL_UNITS:.2f} CSS pixels or more")
    at = 0.0 if after is None else require_seconds("after", after)
    return _packed([_wheel(at, *deltas)])


def move_samples(path: Sequence[tuple[float, float, float]], scale: float) -> bytes:
    """Return the samples of a mouse that goes through the places of `path`, on a display of this scale.

    Args:
        path: Each place in CSS pixels from the viewport's top left corner, and when the mouse is there, in seconds from
            the start.
        scale: The display's pixels to a CSS pixel.

    Raises:
        TypeError: If `path` does not hold threes of numbers.
        ValueError: If `path` is empty or holds more places than an input may, if a number is not finite, a place is
            further out than Windows says, or a time is before the one of the place before it, negative or longer than an
            input may take.
    """
    if not 0 < len(path) <= MAX_INPUT_SAMPLES:
        raise ValueError(f"path has to hold 1 to {MAX_INPUT_SAMPLES} places, not {len(path)}")
    samples: list[_Sample] = []
    before = 0.0
    for place in path:
        try:
            x, y, time = place
        except (TypeError, ValueError):
            raise TypeError("each place of path has to be its x, its y and its time") from None
        at = require_seconds("the time of a place", time)
        if at < before:
            raise ValueError(f"the times of path have to go up, and {at} comes after {before}")
        before = at
        samples.append(_move(at, x, y, scale))
    return _packed(samples)


def _button(at: float, down: bool, number: int) -> _Sample:
    return _Sample(at, _MOUSE_DOWN if down else _MOUSE_UP, struct.pack("<B", number))


def _wheel(at: float, dx: int, dy: int, *, flags: int = 0) -> _Sample:
    return _Sample(at, _MOUSE_WHEEL, struct.pack("<iiB", dx, dy, flags))


def _wheel_units(name: str, value: object) -> int:
    """Return how far the wheel turns for so many CSS pixels, as Windows counts it.

    Raises:
        TypeError: If `value` is no number.
        ValueError: If it is not finite, or further than a Page takes.
    """
    if not is_number(value):
        raise TypeError(f"{name} has to be a number of CSS pixels, not {type(value).__name__}")
    units = float(cast(float, value)) * _WHEEL_UNITS / _WHEEL_PIXELS
    if not math.isfinite(units) or round(units) not in _WHEEL_DELTAS:
        furthest = _WHEEL_DELTAS[-1] * _WHEEL_PIXELS // _WHEEL_UNITS
        raise ValueError(f"{name} has to be from -{furthest} to {furthest} CSS pixels, not {value}")
    return round(units)


def _move(at: float, x: object, y: object, scale: float) -> _Sample:
    return _Sample(at, _MOUSE_MOVE, struct.pack("<ii", _display_pixel("x", x, scale), _display_pixel("y", y, scale)))


def _display_pixel(name: str, value: object, scale: float) -> int:
    """Return the pixel of a display of this scale that a place is on, as Windows gives a program where the mouse is.

    Raises:
        TypeError: If `value` is no number.
        ValueError: If it is not finite, or further out than Windows says.
    """
    if not is_number(value):
        raise TypeError(f"{name} has to be a number of CSS pixels, not {type(value).__name__}")
    pixels = float(cast(float, value)) * scale
    if not math.isfinite(pixels) or round(pixels) not in MOUSE_PLACES:
        furthest = int(MOUSE_PLACES[-1] / scale)
        raise ValueError(f"{name} has to be from -{furthest} to {furthest} CSS pixels, not {value}")
    return round(pixels)


def _encoded_selector(selector: str) -> bytes:
    """Return the UTF-8 of `selector`.

    Raises:
        TypeError: If `selector` is not text.
        ValueError: If it is empty, longer than 65,536 bytes of UTF-8 or holds a lone surrogate.
    """
    require_type("selector", selector, str, "text")
    encoded = _encoded("selector", selector)
    if not 0 < len(encoded) <= _MAX_SELECTOR_SIZE:
        raise ValueError(f"selector has to be 1 to {_MAX_SELECTOR_SIZE} bytes of UTF-8, not {len(encoded)}")
    return encoded


def _focus(selector: str) -> _Sample:
    """Return the sample that goes on once the first element that `selector` matches has the focus, with the errors of
    _encoded_selector()."""
    return _text(0.0, _FOCUS, _encoded_selector(selector))


# How fast people type, in words of five characters a minute: 52 on average and 120 at the most, of the 168,000 in
# Dhakal et al., "Observations on Typing from 136 Million Keystrokes" (CHI 2018). How the others lie around the average
# and how even one person's typing is are mitto's choice, and so is how long a key stays down.
_MEAN_WORDS_A_MINUTE = 52
_WORDS_A_MINUTE_SPREAD = 0.3
_WORDS_A_MINUTE = (20.0, 120.0)
_CHARACTERS_A_WORD = 5
_HOLD_SECONDS = 0.1
_HOLD_SPREAD = 0.15
_GAP_NOISE = 0.3
_HOLD_NOISE = 0.2


@dataclass(frozen=True, slots=True)
class TypingStyle:
    """How a person types.

    Attributes:
        gap: The seconds from one key's press to the next one's, in the middle of what they take.
        hold: The seconds that a key stays down, likewise.
    """

    gap: float
    hold: float

    @classmethod
    def draw(cls, seed: int | None) -> Self:
        """Return the style of the person at a Machine: from its seed, or at random for a Machine with none."""
        source = habits("typing", seed)
        # A spread on the logarithm lifts the average above the middle by this.
        middle = _MEAN_WORDS_A_MINUTE / math.exp(_WORDS_A_MINUTE_SPREAD**2 / 2)
        least, most = _WORDS_A_MINUTE
        words = min(max(scattered(middle, _WORDS_A_MINUTE_SPREAD, source), least), most)
        return cls(
            gap=60 / (words * _CHARACTERS_A_WORD),
            hold=scattered(_HOLD_SECONDS, _HOLD_SPREAD, source),
        )


@dataclass(frozen=True, slots=True)
class _Stroke:
    """A key that types a character, from when it goes down until it comes up."""

    key: UsKey
    shift: bool
    down: float
    up: float


class Typist:
    """The person who types in a Page: works out the samples of what a caller asks for, with their rhythm where the
    caller gives none.

    Two calls never have quite the same rhythm, whatever the Machine's seed is.
    """

    def __init__(self, style: TypingStyle, source: random.Random | None = None) -> None:
        """Start a typist of `style`, whose rhythm comes from the system's source, or from `source` for a test."""
        self._style = style
        self._source = random.SystemRandom() if source is None else source
        # The values and the buttons that WebDriver's actions have pressed and not released, and where they have moved a
        # pointer to, by the ID of their input source.
        self._pressed: dict[str, set[str]] = {}
        self._places: dict[str, tuple[int, int]] = {}
        # Where the mouse was last moved for one of them.
        self._pointed: tuple[int, int] | None = None

    def type(
        self,
        text: str,
        *,
        gaps: Sequence[float] | None = None,
        hold: float | None = None,
    ) -> bytes:
        """Return the samples of the keys that type `text`, with a line feed as Enter and a tab as Tab, into what has the
        focus.

        Shift goes down before a character that takes it and comes up once no next one does.

        Args:
            text: What to type, of the characters of the US layout.
            gaps: The seconds from each key's press to the next one's, one fewer than the characters, or None to draw them.
            hold: The seconds that each key stays down, or None to draw them.

        Raises:
            TypeError: If `text` is not text, or `gaps` or `hold` are neither numbers of seconds nor None.
            ValueError: If `text` is empty or holds a character that no US key types, the gaps are not as many as they have
                to be, a time is negative or not finite, or the text is longer than one input may hold or take.
        """
        return _packed(self._typed(text, gaps, hold))

    def type_into(
        self,
        selector: str,
        text: str,
        *,
        gaps: Sequence[float] | None = None,
        hold: float | None = None,
        lead: float = 0.0,
    ) -> bytes:
        """Return the samples of type() behind one that looks, after `lead` seconds, whether the first element that
        `selector` matches has the focus.

        Raises:
            TypeError: If `selector` is not text, and as type() does.
            ValueError: If `selector` is empty, longer than 65,536 bytes of UTF-8 or holds a lone surrogate, and as type()
                does.
        """
        typed = [replace(sample, at=lead + sample.at) for sample in self._typed(text, gaps, hold)]
        return _packed([replace(_focus(selector), at=lead), *typed])

    def _typed(self, text: str, gaps: Sequence[float] | None, hold: float | None) -> list[_Sample]:
        """Return the samples of the keys that type `text`."""
        require_type("text", text, str, "text")
        if not text:
            raise ValueError("text has to hold a character to type")
        typed: list[tuple[UsKey, bool]] = []
        for character in text:
            if (stroke := _TYPED.get(character)) is None:
                raise ValueError(f"no US key types {character!r}: paste the text with paste()")
            typed.append(stroke)
        return _with_shift(self._strokes(typed, gaps, hold), self._lead)

    def press(self, keys: str, *, hold: float | None = None) -> bytes:
        """Return the samples of one press of a key, or of a chord, whose keys go down in order and come up in reverse.

        Args:
            keys: A key as find_key() takes it, such as "Enter" or "a", where a character that takes Shift gets it, or
                several with "+" between them, such as "Control+A", where each names a key and Shift is only what it
                names.
            hold: The seconds that the last key stays down, or None to draw them.

        Raises:
            TypeError: If `keys` is not text, or `hold` is neither a number nor None.
            ValueError: If no US keyboard has a key, or `hold` is negative or not finite.
        """
        require_type("keys", keys, str, "text")
        held = self._hold() if hold is None else require_seconds("hold", hold)
        if (typed := _TYPED.get(keys)) is not None:
            key, shift = typed
            return _packed(_with_shift([_Stroke(key, shift, 0.0, held)], self._lead))
        chord = [find_key(name) for name in _chord(keys)]
        return _packed(self._chord(chord, held))

    def paste(self, text: str) -> bytes:
        """Return the samples that put `text` on the Page's clipboard and press Control and V.

        Raises:
            TypeError: If `text` is not text.
            ValueError: If `text` holds a lone surrogate.
        """
        require_type("text", text, str, "text")
        copied = _text(0.0, _CLIPBOARD, _encoded("text", text))
        return _packed([copied, *self._chord([_KEYS[_CONTROL], _KEYS["KeyV"]], self._hold())])

    def perform(self, sources: Sequence[Mapping[str, object]], scale: float) -> Generator[bytes | str, object, None]:
        """Play WebDriver's actions tick by tick, as ChromeDriver does, which waits in a tick for the longest of its pauses
        and moves. A pointer moves once at the start of its tick, however long that takes.

        What an action presses is pressed for the calls after this one too, also if a later action fails. A wheel turns once
        at the start of its tick too, and the mouse goes to where it turns, of which the page has the events of a move.

        Args:
            sources: The input sources, each with its "type" and its "actions", whose durations are in milliseconds. The
                origin of a pointer's move is "viewport", "pointer" or a dict with the "selectors" of an element, as
                testdriver.js names one in place of WebDriver's reference to it.
            scale: The display's pixels to a CSS pixel.

        Yields:
            The samples to play next, or a script to run in the Page, whose result it is to be sent. Each has to have
            ended before the next one is asked for.

        Raises:
            ValueError: If the actions are not WebDriver's, or press a key that no US keyboard has, before anything is
                yielded, or if a selector that a pointer moves from or a wheel turns at is not valid, as its tick comes.
            NotImplementedError: If a source is a pointer that is no mouse, before anything is yielded.
            PageInputError: If no element matches the selectors that a pointer moves from or a wheel turns at, or it
                has no box, or the place is outside the viewport.
        """
        columns = [_source_actions(source) for source in sources]
        width = height = 0.0
        if any(column.has_places and column.actions for column in columns):
            width, height = _two_numbers((yield _VIEWPORT_SCRIPT))
        ticks = itertools.zip_longest(*(column.actions for column in columns))
        for tick in cast(Iterator[tuple[_Action | None, ...]], ticks):
            longest = 0.0
            for column, action in zip(columns, tick, strict=True):
                held = self._pressed.setdefault(column.source, set())
                before = self._places.get(column.source, (0, 0))
                match action:
                    case _PauseAction(seconds):
                        longest = max(longest, seconds)
                    case _KeyAction():
                        # Each press is one of its own, which ChromeDriver never calls a repeat, and a release of a key
                        # that this source has not pressed plays nothing.
                        if action.down or action.value in held:
                            (held.add if action.down else held.discard)(action.value)
                            yield _packed([action.sample(shift=not held.isdisjoint(_WEBDRIVER_SHIFTS))])
                    case _MoveAction(origin, x, y, seconds) | _ScrollAction(origin, x, y, seconds):
                        if origin == "pointer":
                            x, y = before[0] + x, before[1] + y
                        elif origin != "viewport":
                            place = yield f"{_ELEMENT_SCRIPT}({json.dumps(origin)})"
                            if place is None:
                                raise ValueError(f"{', '.join(map(repr, origin))} is not a valid selector")
                            if isinstance(place, str):
                                raise PageInputError(place)
                            left, top = _two_numbers(place)
                            x, y = int(left) + x, int(top) + y
                        if not (0 <= x <= width and 0 <= y <= height):
                            raise PageInputError(f"the pointer would go to {x:g},{y:g}, which is outside the viewport")
                        self._places[column.source] = self._pointed = (int(x), int(y))
                        turn = action.samples() if isinstance(action, _ScrollAction) else []
                        yield _packed([_move(0, *self._pointed, scale), *turn])
                        longest = max(longest, seconds)
                    case _ButtonAction(down, button):
                        # WebDriver passes over a press of a button that is down and a release of one that is up.
                        value = f"button {button}"
                        if (value in held) == down:
                            continue
                        # One mouse stands for all the pointers, each of which is in the viewport's corner at first.
                        if self._pointed != before:
                            self._pointed = before
                            yield _packed([_move(0, *before, scale)])
                        (held.add if down else held.discard)(value)
                        yield _packed([_button(0, down, button)])
                    case None:
                        pass
            if longest:
                yield pause_samples(longest)

    def _strokes(
        self, typed: Sequence[tuple[UsKey, bool]], gaps: Sequence[float] | None, hold: float | None
    ) -> list[_Stroke]:
        """Return each key of a text with its times, whose first goes down at 0."""
        held = None if hold is None else require_seconds("hold", hold)
        if gaps is None:
            waits = [scattered(self._style.gap, _GAP_NOISE, self._source) for _ in typed[1:]]
        else:
            waits = [require_seconds("a gap", gap) for gap in gaps]
            if len(waits) != len(typed) - 1:
                raise ValueError(f"{len(typed)} characters have {len(typed) - 1} gaps between them, not {len(waits)}")
        downs = [0.0]
        for wait in waits:
            downs.append(downs[-1] + wait)
        # A key that types again comes up before that.
        next_down: dict[str, float] = {}
        strokes: list[_Stroke] = []
        for (key, shift), down in zip(reversed(typed), reversed(downs), strict=True):
            up = min(down + (self._hold() if held is None else held), next_down.get(key.code, math.inf))
            strokes.append(_Stroke(key, shift, down, up))
            next_down[key.code] = down
        return strokes[::-1]

    def _chord(self, keys: Sequence[UsKey], hold: float) -> list[_Sample]:
        """Return the samples of `keys` that go down one after the other and come up in reverse, the last after `hold`."""
        samples: list[_Sample] = []
        at = 0.0
        for index, key in enumerate(keys):
            at += self._lead() if index else 0.0
            samples.append(_key(at, True, key))
        at += hold
        for index, key in enumerate(reversed(keys)):
            at += self._lead() if index else 0.0
            samples.append(_key(at, False, key))
        return samples

    def _hold(self) -> float:
        return scattered(self._style.hold, _HOLD_NOISE, self._source)

    def _lead(self) -> float:
        """Draw how long a key that changes others is down before the next one, or up after it."""
        return scattered(self._style.hold, _HOLD_NOISE, self._source) / 2


@dataclass(frozen=True, slots=True)
class _PauseAction:
    seconds: float


@dataclass(frozen=True, slots=True)
class _KeyAction:
    down: bool
    value: str

    def sample(self, *, shift: bool) -> _Sample:
        """Return the sample, of what the key types with Shift if its source holds Shift, whichever of the key's two
        characters names it."""
        flags = _NEVER_REPEATS
        if (known := _WEBDRIVER_KEYS.get(self.value)) is not None:
            code, character = known
            key = _KEYS[code]
        else:
            character = self.value
            key, is_shifted = _TYPED.get(character, (UsKey("", 0), False))
            flags |= _SAYS_SHIFT if is_shifted else 0
        if shift and character == key.character:
            character = key.shifted
        return _key(0, self.down, key, flags=flags, character=character)


@dataclass(frozen=True, slots=True)
class _ButtonAction:
    down: bool
    button: int


@dataclass(frozen=True, slots=True)
class _MoveAction:
    """A pointer goes `x` and `y` CSS pixels from the "viewport"'s top left corner, from where the "pointer" is, or from the
    middle of what shows of the element that the selectors find."""

    origin: str | list[str]
    x: float
    y: float
    seconds: float


@dataclass(frozen=True, slots=True)
class _ScrollAction:
    """A wheel turns by `dx` and `dy` CSS pixels at a place, as a _MoveAction has it."""

    origin: str | list[str]
    x: float
    y: float
    seconds: float
    dx: int
    dy: int

    __match_args__ = ("origin", "x", "y", "seconds")

    def samples(self) -> list[_Sample]:
        # A Page takes no turn by nothing.
        return [_wheel(0, self.dx, self.dy, flags=_WHEEL_IN_CSS_PIXELS)] if self.dx or self.dy else []


type _Action = _PauseAction | _KeyAction | _ButtonAction | _MoveAction | _ScrollAction


@dataclass(frozen=True, slots=True)
class _SourceActions:
    """What an input source of WebDriver does, tick by tick.

    Attributes:
        source: The ID of the source.
        kind: "key", "pointer", "wheel" or "none".
        actions: Its action of each tick, but for those that ChromeDriver plays nothing for, which are None.
    """

    source: str
    kind: str
    actions: Sequence[_Action | None]

    @property
    def has_places(self) -> bool:
        return self.kind in ("pointer", "wheel")


def _source_actions(source: Mapping[str, object]) -> _SourceActions:
    """Return the actions of an input source, with the errors that Typist.perform() names."""
    match source.get("type"):
        case "key" | "none" | "pointer" | "wheel" as kind:
            pass
        case kind:
            raise ValueError(f"no input source is of the type {kind!r}")
    parameters = source.get("parameters")
    pointer = cast(Mapping[str, object], parameters).get("pointerType", "mouse") if parameters else "mouse"
    if kind == "pointer" and pointer in ("pen", "touch"):
        raise NotImplementedError(f"a Page takes no pointer of the type {pointer!r} yet")
    if pointer != "mouse":
        raise ValueError(f"no pointer is of the type {pointer!r}")
    actions = cast(Sequence[Mapping[str, object]], source.get("actions", ()))
    return _SourceActions(
        source=str(source.get("id", "")),
        kind=str(kind),
        actions=[_webdriver_action(str(kind), action) for action in actions],
    )


def _webdriver_action(kind: str, action: Mapping[str, object]) -> _Action | None:
    """Return what an action of a source of the type `kind` does."""
    match kind, action:
        case _, {"type": "pause"}:
            return _PauseAction(_action_seconds(action))
        case "key", {"type": "keyDown" | "keyUp" as what, "value": str(value)}:
            if len(value) != 1:
                raise ValueError(f"the value of a key action is one character, not {value!r}")
            if value not in _WEBDRIVER_KEYS and "\ue000" <= value <= "\uf8ff":
                raise ValueError(f"no key of a US keyboard is WebDriver's U+{ord(value):04X}")
            _encoded("value", value)
            # ChromeDriver plays nothing for a carriage return.
            return None if value == "\r" else _KeyAction(what == "keyDown", value)
        case "pointer", {"type": "pointerDown" | "pointerUp" as what, "button": int(button)} if (
            button in _WEBDRIVER_BUTTONS
        ):
            return _ButtonAction(what == "pointerDown", button)
        case "pointer", {"type": "pointerMove"}:
            x, y = _two_numbers([action.get("x"), action.get("y")])
            return _MoveAction(_origin(action), x, y, _action_seconds(action))
        case "wheel", {"type": "scroll", "x": int(x), "y": int(y), "deltaX": int(dx), "deltaY": int(dy)} if (
            action.get("origin") != "pointer"
        ):
            if dx not in _WHEEL_DELTAS or dy not in _WHEEL_DELTAS:
                raise ValueError(f"{dx},{dy} is too far for the wheel")
            return _ScrollAction(_origin(action), x, y, _action_seconds(action), dx, dy)
        case _:
            what = action.get("button" if kind == "pointer" else "value")
            raise ValueError(f"no {kind} action is {action.get('type')!r} of {what!r}")


def _origin(action: Mapping[str, object]) -> str | list[str]:
    """Return what a pointer moves from: the viewport or itself, by those names, or an element, by its selectors."""
    origin = action.get("origin", "viewport")
    if origin in ("viewport", "pointer"):
        return str(origin)
    selectors = cast(Mapping[str, object], origin).get("selectors") if isinstance(origin, Mapping) else None
    names = cast(Sequence[object], selectors) if isinstance(selectors, list | tuple) else ()
    if not names or not all(isinstance(name, str) for name in names):
        raise ValueError(f"no pointer moves from {origin!r}")
    return [str(name) for name in names]


def _action_seconds(action: Mapping[str, object]) -> float:
    """Return how long an action of WebDriver takes, 0 if it does not say."""
    milliseconds = action.get("duration", 0)
    if not is_number(milliseconds):
        raise ValueError(f"the duration of an action is a number, not {milliseconds!r}")
    return require_seconds("the duration of an action", float(cast(float, milliseconds)) / 1000)


def _two_numbers(place: object) -> tuple[float, float]:
    """Return the x and y of an action, or of a script's result, which a page can change."""
    numbers = cast(Sequence[object], place) if isinstance(place, list) else ()
    if len(numbers) != 2 or not all(is_number(number) and math.isfinite(cast(float, number)) for number in numbers):
        raise ValueError(f"a pointer moves to two numbers, not {place!r}")
    x, y = cast(Sequence[float], numbers)
    return float(x), float(y)


def _chord(keys: str) -> list[str]:
    """Return the names of the keys of a chord, the last of which may be "+" itself."""
    if keys.endswith("++"):
        return [*keys[:-2].split("+"), "+"]
    return keys.split("+")


def _with_shift(strokes: Sequence[_Stroke], lead: Callable[[], float]) -> list[_Sample]:
    """Return the samples of `strokes`, with a Shift that is down for each run of characters that take it.

    It goes down a moment before the first, or at the start of the input, which the rest then waits for, and comes up with
    the last, or as the next key goes down if that is earlier.
    """
    shift = _KEYS[_SHIFT]
    samples: list[_Sample] = []
    start = lead() if strokes[0].shift else 0.0
    before = 0.0
    for index, stroke in enumerate(strokes):
        following = strokes[index + 1] if index + 1 < len(strokes) else None
        shifted_before = index > 0 and strokes[index - 1].shift
        if stroke.shift and not shifted_before:
            # Never before the key before it goes down.
            down = start + max(before, stroke.down - lead()) if index else 0.0
            samples.append(_key(down, True, shift))
        samples.append(_key(start + stroke.down, True, stroke.key))
        samples.append(_key(start + stroke.up, False, stroke.key))
        if stroke.shift and not (following and following.shift):
            up = stroke.up if following is None else min(stroke.up, following.down)
            samples.append(_key(start + up, False, shift))
        before = stroke.down
    return samples
