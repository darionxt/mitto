# Copyright 2013 The Chromium Authors
# Copyright 2015 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""The key events that ChromeDriver sends to Chrome through the debugging port for the keys of WebDriver's commands, with
the US layout, which it loads on Windows for itself."""

# Upstream: chrome/test/chromedriver/chrome/ui_events.cc
# Upstream: chrome/test/chromedriver/chrome/web_view_impl.cc
# Upstream: chrome/test/chromedriver/key_converter.cc
# Upstream: chrome/test/chromedriver/keycode_text_conversion_win.cc
# Upstream: ui/events/keycodes/dom_us_layout_data.h

import string
from dataclasses import dataclass
from typing import Any, Final

from tools.wpt.driving import RIGHT_MODIFIERS, Stroke

__all__ = ["ALT", "CONTROL", "META", "SHIFT", "action_event", "modifier_of", "stroke_events", "uses_clipboard"]

ALT: Final = 1
CONTROL: Final = 2
META: Final = 4
SHIFT: Final = 8
"""The bits of the debugging port's `modifiers`."""

_MODIFIERS: Final = {"\ue00a": ALT, "\ue009": CONTROL, "\ue03d": META, "\ue008": SHIFT}


@dataclass(frozen=True, slots=True)
class _Key:
    """A key of the US layout, which Windows' key code names.

    Attributes:
        code: Its KeyboardEvent.code.
        number: Windows' key code.
        plain: Its KeyboardEvent.key, which is also what it types unless `types` is false.
        shifted: The same with Shift.
        types: Whether it types a character.
    """

    code: str
    number: int
    plain: str
    shifted: str
    types: bool = True


_NOTHING: Final = _Key("", 0, "", "", types=False)
"""ChromeDriver's key for a character that no key of the layout types."""


def _printing() -> list[_Key]:
    """The keys of kPrintableCodeMap that Windows' key codes name."""
    letters = [_Key(f"Key{letter}", ord(letter), letter.lower(), letter) for letter in string.ascii_uppercase]
    digits = [
        _Key(f"Digit{digit}", ord(digit), digit, shifted)
        for digit, shifted in zip("1234567890", "!@#$%^&*()", strict=True)
    ]
    others = [
        _Key(code, number, characters[0], characters[1])
        for code, number, characters in (
            ("Space", 0x20, "  "),
            ("Semicolon", 0xBA, ";:"),
            ("Equal", 0xBB, "=+"),
            ("Comma", 0xBC, ",<"),
            ("Minus", 0xBD, "-_"),
            ("Period", 0xBE, ".>"),
            ("Slash", 0xBF, "/?"),
            ("Backquote", 0xC0, "`~"),
            ("BracketLeft", 0xDB, "[{"),
            ("Backslash", 0xDC, "\\|"),
            ("BracketRight", 0xDD, "]}"),
            ("Quote", 0xDE, "'\""),
        )
    ]
    pad = [_Key(f"Numpad{digit}", 0x60 + digit, str(digit), str(digit)) for digit in range(10)]
    operators = [
        _Key(f"Numpad{name}", number, character, character)
        for name, number, character in (
            ("Multiply", 0x6A, "*"),
            ("Add", 0x6B, "+"),
            ("Subtract", 0x6D, "-"),
            ("Decimal", 0x6E, "."),
            ("Divide", 0x6F, "/"),
        )
    ]
    return [*letters, *digits, *others, *pad, *operators]


def _named() -> list[_Key]:
    """The keys of kNonPrintableCodeMap that WebDriver's characters name."""
    numbers = {
        "Abort": 0x03,
        "Backspace": 0x08,
        "Tab": 0x09,
        "NumpadClear": 0x0C,
        "Enter": 0x0D,
        "ShiftLeft": 0x10,
        "ControlLeft": 0x11,
        "AltLeft": 0x12,
        "Pause": 0x13,
        "Escape": 0x1B,
        "PageUp": 0x21,
        "PageDown": 0x22,
        "End": 0x23,
        "Home": 0x24,
        "ArrowLeft": 0x25,
        "ArrowUp": 0x26,
        "ArrowRight": 0x27,
        "ArrowDown": 0x28,
        "Insert": 0x2D,
        "Delete": 0x2E,
        "Help": 0x2F,
        "MetaLeft": 0x5B,
        "MetaRight": 0x5C,
        **{f"F{number}": 0x6F + number for number in range(1, 13)},
        "ShiftRight": 0xA1,
        "ControlRight": 0xA3,
        "AltRight": 0xA5,
        "Lang5": 0xF3,
    }
    names = {"Abort": "Cancel", "NumpadClear": "Clear", "Lang5": "ZenkakuHankaku"}
    keys: list[_Key] = []
    for code, number in numbers.items():
        side = code.startswith(("Shift", "Control", "Alt", "Meta"))
        name = names.get(code, code.removesuffix("Left").removesuffix("Right") if side else code)
        keys.append(_Key(code, number, name, name, types=False))
    return keys


_BY_CODE: Final = {key.code: key for key in (*_printing(), *_named())}
_BY_CHARACTER: Final = {
    character: key
    for key in _BY_CODE.values()
    if key.types and not key.code.startswith("Numpad")
    for character in (key.plain, key.shifted)
}

_SPECIAL: Final = {
    chr(first + offset): _BY_CODE[code]
    for first, codes in (
        (0xE001, "Abort Help Backspace Tab NumpadClear Enter Enter ShiftLeft ControlLeft AltLeft Pause Escape Space"),
        (0xE00E, "PageUp PageDown End Home ArrowLeft ArrowUp ArrowRight ArrowDown Insert Delete Semicolon Equal"),
        (0xE01A, "Numpad0 Numpad1 Numpad2 Numpad3 Numpad4 Numpad5 Numpad6 Numpad7 Numpad8 Numpad9"),
        (0xE024, "NumpadMultiply NumpadAdd Comma NumpadSubtract NumpadDecimal NumpadDivide"),
        (0xE031, "F1 F2 F3 F4 F5 F6 F7 F8 F9 F10 F11 F12 MetaLeft"),
        (0xE040, "Lang5"),
        (0xE050, "ShiftRight ControlRight AltRight MetaRight"),
        (0xE054, "PageUp PageDown End Home ArrowLeft ArrowUp ArrowRight ArrowDown Insert Delete"),
    )
    for offset, code in enumerate(codes.split())
}
"""kSpecialWebDriverKeys: the key that each of WebDriver's own characters presses."""

_SHORTHANDS: Final = {"\n": _BY_CODE["Enter"], "\t": _BY_CODE["Tab"], "\b": _BY_CODE["Backspace"]}
"""KeyCodeFromShorthandKey(), but for the space, which is a character of the layout too."""

_CODES: Final = {
    "\ue001": "",
    "\ue005": "",
    "\ue007": "NumpadEnter",
    "\ue018": "",
    "\ue019": "NumpadEqual",
    "\ue026": "NumpadComma",
    "\ue040": "",
    **{
        chr(0xE054 + offset): f"Numpad{name}"
        for offset, name in enumerate(("9", "3", "1", "7", "4", "8", "6", "2", "0", "Decimal"))
    },
    ">": "IntlBackslash",
    **dict.fromkeys(_SHORTHANDS, ""),
}
"""kCodeForKey, where an action says another code than that of the key it presses."""

_COMMANDS: Final = {"KeyA": "SelectAll", "KeyC": "Copy", "KeyX": "Cut", "KeyY": "Redo", "KeyV": "Paste", "KeyZ": "Undo"}
_COMMANDS_WITH_SHIFT: Final = {**_COMMANDS, "KeyV": "PasteAndMatchStyle", "KeyZ": "Redo"}


def modifier_of(key: str) -> int:
    """The bit of the modifier that a key of WebDriver's is, or 0."""
    return _MODIFIERS.get(RIGHT_MODIFIERS.get(key, key), 0)


def action_event(value: str, down: bool, held: int) -> dict[str, Any]:
    """The parameters of Input.dispatchKeyEvent for a key action, as ConvertKeyActionToKeyEvent() has them.

    Args:
        value: The action's key.
        down: Whether it goes down.
        held: The bits of the modifiers that are held after it, if it is one of them, or as it comes.
    """
    key = _key_of(value)
    if value in _BY_CHARACTER and value != _BY_CHARACTER[value].plain:
        held |= SHIFT
    plain, text = _texts(value, key, held)
    event: dict[str, Any] = {
        "type": "keyDown" if down else "keyUp",
        **_common(held, plain, text, key, _CODES.get(value, key.code)),
        "key": (key.shifted if held & SHIFT else key.plain) or value,
    }
    match _location(value):
        case 0:
            pass
        case 3:
            event["isKeypad"] = True
        case location:
            event["location"] = location
    return event


def stroke_events(stroke: Stroke) -> list[dict[str, Any]]:
    """The parameters of each Input.dispatchKeyEvent for a key of Element Send Keys, as ConvertKeysToKeyEvents() has them:
    what it types is an event of its own."""
    key = _key_of(stroke.key)
    held = sum(_MODIFIERS[modifier] for modifier in stroke.modifiers)
    plain, text = _texts(stroke.key, key, held)
    event = _common(held, plain, text, key, key.code)
    if name := key.shifted if held & SHIFT else key.plain:
        event["key"] = name
    if not stroke.down:
        return [{"type": "keyUp", **event}]
    return [{"type": kind, **event} for kind in (("rawKeyDown", "char") if plain or text else ("rawKeyDown",))]


def uses_clipboard(event: dict[str, Any]) -> bool:
    """Whether a key event may make Chrome copy, cut or paste."""
    held = event["modifiers"]
    number = event["windowsVirtualKeyCode"]
    insert, delete = _BY_CODE["Insert"].number, _BY_CODE["Delete"].number
    if held & (CONTROL | META) and (number == insert or chr(number) in "CXV"):
        return True
    return bool(held & SHIFT) and number in (insert, delete)


def _key_of(value: str) -> _Key:
    return _SPECIAL.get(value) or _SHORTHANDS.get(value) or _BY_CHARACTER.get(value) or _NOTHING


def _texts(value: str, key: _Key, held: int) -> tuple[str, str]:
    """What a key types without any modifier and with those that are held."""
    if key is _NOTHING:
        return value, value
    if key.code == "Enter":
        return "\r", "\r"
    if not key.types:
        return "", ""
    text = _typed(key, held)
    # A character that types nothing with the modifiers sends nothing, but one of WebDriver's own keys still says what it
    # would type without them.
    return (key.plain, text) if text or value in _SPECIAL else ("", "")


def _typed(key: _Key, held: int) -> str:
    """What ToUnicode() gives for a key that types, without the control characters."""
    if held & CONTROL:
        return " " if key.code == "Space" and not held & ALT else ""
    if held & SHIFT:
        return "" if key.code.removeprefix("Numpad").isdigit() else key.shifted
    return key.plain


def _common(held: int, plain: str, text: str, key: _Key, code: str) -> dict[str, Any]:
    """What WebViewImpl::DispatchKeyEvents() gives every key event."""
    event: dict[str, Any] = {
        "modifiers": held,
        "text": text,
        "unmodifiedText": plain,
        "windowsVirtualKeyCode": key.number,
    }
    if code:
        event["code"] = code
    if held & CONTROL:
        event["commands"] = [(_COMMANDS_WITH_SHIFT if held & SHIFT else _COMMANDS).get(code, "")]
    return event


def _location(value: str) -> int:
    """GetKeyLocation()"""
    number = ord(value[0])
    if 0xE007 <= number <= 0xE00A or number == 0xE03D:
        return 1
    if 0xE050 <= number <= 0xE053:
        return 2
    return 3 if 0xE019 <= number <= 0xE029 or 0xE054 <= number <= 0xE05D else 0
