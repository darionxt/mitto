"""Tests of the samples that a caller's typing and mouse make, which need no native library: src/mitto/_input.py."""

import itertools
import math
import random
import re
import statistics
import struct
from collections.abc import Callable, Iterator, Sequence
from pathlib import Path
from typing import Any, NamedTuple, cast

import pytest

from mitto._errors import PageInputError
from mitto._input import (
    MAX_INPUT_SAMPLES,
    MAX_INPUT_SECONDS,
    TypingStyle,
    Typist,
    button_samples,
    find_key,
    key_samples,
    move_samples,
    us_keys,
    wheel_samples,
)

_NATIVE = Path(__file__).resolve().parent.parent / "native"
_STYLE = TypingStyle(gap=0.2, hold=0.1)
_CODES = {key.usage: key.code for key in us_keys()}


class _Event(NamedTuple):
    """A sample as a Page's process reads it, with its time from the input's start instead of its wait."""

    at: float
    what: str
    flags: int = 0
    character: str = ""


def _read(samples: bytes) -> Iterator[_Event]:
    at = 0
    offset = 0

    def take(layout: str) -> tuple[Any, ...]:
        nonlocal offset
        fields = struct.unpack_from(layout, samples, offset)
        offset += struct.calcsize(layout)
        return fields

    while offset < len(samples):
        kind, wait = take("<BI")
        at += wait
        match kind:
            case 1:
                yield _Event(at / 1e6, "pause")
            case 2 | 3:
                usage, flags, character = take("<IBI")
                what = f"{'+' if kind == 2 else '-'}{_CODES.get(usage, '')}"
                yield _Event(at / 1e6, what, flags, chr(character) if character else "")
            case 4 | 5:
                (size,) = take("<I")
                text = samples[offset : offset + size].decode()
                offset += size
                yield _Event(at / 1e6, f"{'copy' if kind == 4 else 'focus'} {text}")
            case 16:
                x, y = take("<ii")
                yield _Event(at / 1e6, f"move {x},{y}")
            case 17 | 18:
                (button,) = take("<B")
                yield _Event(at / 1e6, f"{'+' if kind == 17 else '-'}button{button}")
            case 19:
                x, y, flags = take("<iiB")
                yield _Event(at / 1e6, f"wheel {x},{y}", flags)
            case _:
                raise AssertionError(f"no kind {kind}")


def _whats(samples: bytes) -> str:
    return " ".join(event.what for event in _read(samples))


def _times(samples: bytes) -> list[float]:
    return [event.at for event in _read(samples)]


@pytest.fixture
def typist() -> Typist:
    return Typist(_STYLE, random.Random(1))


def test_the_keys_are_those_of_the_page_process() -> None:
    source = (_NATIVE / "dom" / "us_keyboard.cc").read_text(encoding="utf-8")
    rows = re.findall(
        r"""\{(0x[0-9A-F]{6}),\s*u"(\w+)",\s*[^{}]*?,\s*(\{\}|u"\w+"),\s*(u'\\?.'|0x\w\w|0),\s*(u'\\?.'|0x\w\w|0)""",
        source,
    )

    def character(value: str) -> str:
        return value[-2] if value.startswith("u'") else ""

    native = {
        code: (int(usage, 16), character(plain), character(shifted), "" if name == "{}" else name[2:-1])
        for usage, code, name, plain, shifted in rows
    }
    assert native == {key.code: (key.usage, key.character, key.shifted, key.name) for key in us_keys()}


def test_the_limits_are_those_of_the_page_process() -> None:
    header = (_NATIVE / "input_messages.h").read_text(encoding="utf-8")
    assert f"kMaxInputSamples = {MAX_INPUT_SAMPLES};" in header
    assert f"kMaxInputDuration = {MAX_INPUT_SECONDS * 1_000_000:_};".replace("_", "'") in header


@pytest.mark.parametrize(
    ("name", "code"),
    [
        ("a", "KeyA"),
        ("A", "KeyA"),
        ("KeyA", "KeyA"),
        ("!", "Digit1"),
        ("1", "Digit1"),
        ("Numpad1", "Numpad1"),
        ("*", "Digit8"),
        ("+", "Equal"),
        ("\\", "Backslash"),
        (" ", "Space"),
        ("Enter", "Enter"),
        ("Control", "ControlLeft"),
        ("ShiftRight", "ShiftRight"),
        ("ArrowLeft", "ArrowLeft"),
        ("F13", "F13"),
    ],
)
def test_find_key_takes_a_code_a_character_or_a_name(name: str, code: str) -> None:
    assert find_key(name).code == code


@pytest.mark.parametrize("name", ["", "é", "enter", "Return", "ab"])
def test_find_key_refuses_what_no_us_keyboard_has(name: str) -> None:
    with pytest.raises(ValueError, match="no key of a US keyboard"):
        find_key(name)


def test_typing_presses_shift_where_a_character_takes_it(typist: Typist) -> None:
    samples = typist.type("aB!c*", gaps=[1, 1, 1, 1], hold=0.5)
    assert _whats(samples) == (
        "+KeyA -KeyA +ShiftLeft +KeyB -KeyB +Digit1 -Digit1 -ShiftLeft +KeyC -KeyC "
        "+ShiftLeft +Digit8 -Digit8 -ShiftLeft"
    )
    assert {(event.flags, event.character) for event in _read(samples)} == {(0, "")}


def test_shift_comes_up_before_a_key_that_does_not_take_it(typist: Typist) -> None:
    samples = typist.type("Ab", gaps=[0.05], hold=0.2)
    assert _whats(samples) == "+ShiftLeft +KeyA -ShiftLeft +KeyB -KeyA -KeyB"
    shift, first, shift_up, second, *_ = _times(samples)
    assert shift < first < shift_up == second


def test_a_first_capital_waits_for_shift(typist: Typist) -> None:
    shift, key, *_ = _times(typist.type("A"))
    assert shift == 0
    assert 0 < key < 0.2


def test_a_key_that_types_twice_comes_up_between(typist: Typist) -> None:
    assert _whats(typist.type("aa", gaps=[0.05], hold=1)) == "+KeyA -KeyA +KeyA -KeyA"
    assert _whats(typist.type("aba", gaps=[0, 0], hold=1)) == "+KeyA -KeyA +KeyB +KeyA -KeyB -KeyA"


def test_line_feeds_tabs_and_spaces_have_keys(typist: Typist) -> None:
    assert _whats(typist.type("\n\t ", gaps=[1, 1], hold=0.1)) == "+Enter -Enter +Tab -Tab +Space -Space"


def test_every_character_of_the_keyboard_can_be_typed(typist: Typist) -> None:
    text = "".join(map(chr, range(0x20, 0x7F)))
    presses = [event.what for event in _read(typist.type(text)) if event.what.startswith("+")]
    assert len(presses) > len(text)
    assert not any("Numpad" in what or "Intl" in what for what in presses)


def test_given_times_are_played_as_they_are(typist: Typist) -> None:
    samples = typist.type("abc", gaps=[0.1, 0.05], hold=0.12)
    assert [(event.what, event.at) for event in _read(samples)] == [
        ("+KeyA", 0),
        ("+KeyB", 0.1),
        ("-KeyA", 0.12),
        ("+KeyC", 0.15),
        ("-KeyB", 0.22),
        ("-KeyC", 0.27),
    ]


def test_rounding_does_not_add_up(typist: Typist) -> None:
    downs = [
        event.at for event in _read(typist.type("ab" * 3000, gaps=[1e-6 / 3] * 5999, hold=0)) if event.what[0] == "+"
    ]
    assert downs[-1] == pytest.approx(5999e-6 / 3, abs=1e-6)


def test_a_selector_comes_first(typist: Typist) -> None:
    assert _whats(typist.type_into("#näme", "a")) == "focus #näme +KeyA -KeyA"


@pytest.mark.parametrize(
    ("keys", "whats"),
    [
        ("a", "+KeyA -KeyA"),
        ("A", "+ShiftLeft +KeyA -KeyA -ShiftLeft"),
        ("+", "+ShiftLeft +Equal -Equal -ShiftLeft"),
        ("Enter", "+Enter -Enter"),
        ("Control+A", "+ControlLeft +KeyA -KeyA -ControlLeft"),
        ("Control+Shift+ArrowLeft", "+ControlLeft +ShiftLeft +ArrowLeft -ArrowLeft -ShiftLeft -ControlLeft"),
        ("Control++", "+ControlLeft +Equal -Equal -ControlLeft"),
    ],
)
def test_press_takes_a_key_or_a_chord(typist: Typist, keys: str, whats: str) -> None:
    samples = typist.press(keys)
    assert _whats(samples) == whats
    times = _times(samples)
    assert times[0] == 0
    assert times == sorted(times)


def test_press_holds_its_last_key(typist: Typist) -> None:
    _, down, up, _ = _times(typist.press("Control+A", hold=2))
    assert up - down == pytest.approx(2)


@pytest.mark.parametrize("keys", ["", "+A", "Control+", "Control+é", "++"])
def test_press_refuses_what_is_no_chord(typist: Typist, keys: str) -> None:
    with pytest.raises(ValueError, match="no key of a US keyboard"):
        typist.press(keys)


def test_paste_copies_first(typist: Typist) -> None:
    assert _whats(typist.paste("né\n")) == "copy né\n +ControlLeft +KeyV -KeyV -ControlLeft"


@pytest.mark.parametrize("down", [True, False])
def test_a_key_waits_as_long_as_the_caller_says(down: bool) -> None:
    [event] = _read(key_samples("Shift", down=down, after=0.25))
    assert event == _Event(0.25, "+ShiftLeft" if down else "-ShiftLeft")
    assert _times(key_samples("a", down=down, after=None)) == [0]


def test_a_path_is_in_the_pixels_of_the_display() -> None:
    path = [(10, 20, 0), (10.5, 20.25, 0.008), (-1, -2.5, 0.016)]
    assert list(_read(move_samples(path, 2))) == [
        _Event(0, "move 20,40"),
        _Event(0.008, "move 21,40"),
        _Event(0.016, "move -2,-5"),
    ]
    assert _whats(move_samples([(3, 100, 0), (26_213.6, -26_214.4, 1)], 1.25)) == "move 4,125 move 32767,-32768"


@pytest.mark.parametrize(("button", "number"), [("left", 0), ("middle", 1), ("right", 2)])
def test_a_button_goes_down_and_comes_up(button: str, number: int) -> None:
    assert _whats(button_samples(button, down=True, after=None)) == f"+button{number}"
    assert list(_read(button_samples(button, down=False, after=0.25))) == [_Event(0.25, f"-button{number}")]


def test_a_wheel_turns_in_the_parts_that_windows_counts() -> None:
    assert _whats(wheel_samples(0, 100, after=None)) == "wheel 0,120"
    assert list(_read(wheel_samples(-50, 1, after=0.25))) == [_Event(0.25, "wheel -60,1")]
    assert _whats(wheel_samples(100_000, -100_000, after=None)) == "wheel 120000,-120000"


_WRONG_ARGUMENTS: dict[str, tuple[Callable[[Any], bytes], type[Exception], str]] = {
    "no-text": (lambda typist: typist.type(""), ValueError, "has to hold a character"),
    "no-key": (lambda typist: typist.type("né"), ValueError, r"'é': paste the text"),
    "text-type": (lambda typist: typist.type(1), TypeError, "text has to be"),
    "gaps": (lambda typist: typist.type("ab", gaps=[]), ValueError, "1 gaps between them, not 0"),
    "negative-gap": (lambda typist: typist.type("ab", gaps=[-1]), ValueError, "a gap has to be"),
    "nan-gap": (lambda typist: typist.type("ab", gaps=[math.nan]), ValueError, "a gap has to be"),
    "gap-type": (lambda typist: typist.type("ab", gaps=["1"]), TypeError, "a gap has to be"),
    "hold": (lambda typist: typist.type("a", hold=math.inf), ValueError, "hold has to be"),
    "hold-type": (lambda typist: typist.type("a", hold=True), TypeError, "hold has to be"),
    "selector": (lambda typist: typist.type_into("", "a"), ValueError, "selector has to be"),
    "selector-type": (lambda typist: typist.type_into(1, "a"), TypeError, "selector has to be"),
    "long-selector": (lambda typist: typist.type_into("é" * 32_769, "a"), ValueError, "65538"),
    "bad-selector": (lambda typist: typist.type_into("\ud800", "a"), ValueError, "surrogate"),
    "many": (lambda typist: typist.type("a" * 32_769), ValueError, "65538 times"),
    "long": (lambda typist: typist.type("ab", gaps=[3600]), ValueError, "3600 seconds"),
    "bad-paste": (lambda typist: typist.paste("\udfff"), ValueError, "surrogate"),
    "keys-type": (lambda typist: typist.press(None), TypeError, "keys has to be"),
    "after": (lambda _: key_samples("a", down=True, after=-1), ValueError, "after has to be"),
    "key-type": (lambda _: key_samples(cast(str, 1), down=True, after=None), TypeError, "key has to be"),
    "wheel-of-text": (lambda _: wheel_samples(0, cast(Any, "1"), after=None), TypeError, "dy has to be a number"),
    "wheel-at-rest": (lambda _: wheel_samples(0, 0.1, after=None), ValueError, "0.83 CSS pixels or more"),
    "far-wheel": (lambda _: wheel_samples(100_001, 0, after=None), ValueError, "dx has to be from -100000 to 100000"),
    "endless-wheel": (lambda _: wheel_samples(0, math.nan, after=None), ValueError, "dy has to be from"),
    "late-wheel": (lambda _: wheel_samples(0, 1, after=-1), ValueError, "after"),
    "no-place": (lambda _: move_samples([], 1), ValueError, "1 to 65536 places, not 0"),
    "many-places": (lambda _: move_samples([(0, 0, 0)] * 65_537, 1), ValueError, "not 65537"),
    "place-of-two": (lambda _: move_samples(cast(Any, [(0, 0)]), 1), TypeError, "its x, its y and its time"),
    "no-tuple": (lambda _: move_samples(cast(Any, [1]), 1), TypeError, "its x, its y and its time"),
    "place-type": (lambda _: move_samples(cast(Any, [("1", 0, 0)]), 1), TypeError, "x has to be"),
    "nan-place": (lambda _: move_samples([(0, math.nan, 0)], 1), ValueError, "y has to be"),
    "far-place": (lambda _: move_samples([(16_384, 0, 0)], 2), ValueError, "x has to be from -16383 to 16383"),
    "negative-time": (lambda _: move_samples([(0, 0, -1)], 1), ValueError, "the time of a place has to be"),
    "long-path": (lambda _: move_samples([(0, 0, 3601)], 1), ValueError, "3600 seconds"),
    "button": (lambda _: button_samples("back", down=True, after=None), ValueError, "'left', 'middle', 'right'"),
    "button-type": (lambda _: button_samples(cast(str, 0), down=True, after=None), TypeError, "button has to be"),
    "button-after": (lambda _: button_samples("left", down=False, after=math.nan), ValueError, "after has to be"),
    "time-goes-back": (lambda _: move_samples([(0, 0, 1), (0, 0, 0.5)], 1), ValueError, "have to go up"),
}


@pytest.mark.parametrize(("call", "error", "message"), _WRONG_ARGUMENTS.values(), ids=_WRONG_ARGUMENTS)
def test_wrong_arguments_say_what_is_wrong(
    typist: Typist, call: Callable[[Any], bytes], error: type[Exception], message: str
) -> None:
    with pytest.raises(error, match=message):
        call(typist)


def test_an_error_does_not_show_a_text(typist: Typist) -> None:
    with pytest.raises(ValueError, match="surrogate") as raised:
        typist.paste("secret\ud800")
    assert "secret" not in str(raised.value)


def test_a_seed_gives_one_style_and_none_gives_any() -> None:
    assert TypingStyle.draw(7) == TypingStyle.draw(7)
    assert TypingStyle.draw(7) != TypingStyle.draw(8)
    assert TypingStyle.draw(None) != TypingStyle.draw(None)


def test_the_style_of_a_seed_stays() -> None:
    # What a Machine saved with one version types like in the next.
    assert (round(TypingStyle.draw(1).gap, 6), round(TypingStyle.draw(1).hold, 6)) == (0.242085, 0.095134)


def test_people_type_as_fast_as_the_study_says() -> None:
    styles = [TypingStyle.draw(seed) for seed in range(4000)]
    words_a_minute = [60 / (style.gap * 5) for style in styles]
    assert statistics.fmean(words_a_minute) == pytest.approx(52, abs=1)
    assert min(words_a_minute) >= 20
    assert max(words_a_minute) <= 120.001
    assert statistics.median(style.hold for style in styles) == pytest.approx(0.1, abs=0.005)


def test_the_rhythm_is_the_persons_and_never_the_same() -> None:
    text = "the quick brown fox " * 50
    typists = [Typist(_STYLE) for _ in range(2)]

    def gaps(typist: Typist) -> Sequence[float]:
        downs = [event.at for event in _read(typist.type(text)) if event.what.startswith("+")]
        return [after - before for before, after in itertools.pairwise(downs)]

    first, second = map(gaps, typists)
    assert first != second
    for drawn in (first, second):
        assert statistics.median(drawn) == pytest.approx(_STYLE.gap, rel=0.1)
        assert min(drawn) > 0


def _action(kind: str, value: str) -> dict[str, object]:
    return {"type": kind, "value": value}


def _keys(*actions: dict[str, object], kind: str = "key") -> dict[str, object]:
    return {"type": kind, "id": kind, "actions": actions}


def _pause(milliseconds: object) -> dict[str, object]:
    return {"type": "pause", "duration": milliseconds}


def _perform(typist: Typist, *sources: dict[str, object], scale: float = 1, places: Sequence[object] = ()) -> bytes:
    """Return the samples of all the steps of WebDriver's actions, in a viewport of 1000 by 600 CSS pixels, where the
    middle of what shows of each element that a pointer moves from is at the next of `places`."""
    found = iter(places)
    steps = typist.perform(sources, scale)
    samples: list[bytes] = []
    answer: object = None
    while True:
        try:
            step = steps.send(answer)
        except StopIteration:
            return b"".join(samples)
        if isinstance(step, bytes):
            samples.append(step)
            answer = None
        else:
            answer = [1000, 600] if step.startswith("[") else next(found)


def test_actions_are_played_tick_by_tick(typist: Typist) -> None:
    sources = [
        _keys(_action("keyDown", "\ue008"), _pause(20), _action("keyDown", "a"), _action("keyUp", "a")),
        _keys(_pause(10), _pause(30), _pause(0), {"type": "pause"}, _pause(50), kind="none"),
    ]
    assert list(_read(_perform(typist, *sources))) == [
        _Event(0, "+ShiftLeft", 2),
        _Event(0.01, "pause"),
        _Event(0.04, "pause"),
        _Event(0.04, "+KeyA", 2, "A"),
        _Event(0.04, "-KeyA", 2, "A"),
        _Event(0.09, "pause"),
    ]


def test_each_action_is_a_step_of_its_own(typist: Typist) -> None:
    keys = _keys(_action("keyDown", "a"), _action("keyDown", "b"))
    steps = [step for step in typist.perform([keys, _keys(_pause(10), kind="none")], 1) if isinstance(step, bytes)]
    assert [_whats(step) for step in steps] == ["+KeyA", "pause", "+KeyB"]


@pytest.mark.parametrize(
    ("value", "event"),
    [
        ("a", _Event(0, "+KeyA", 2, "a")),
        ("A", _Event(0, "+KeyA", 3, "A")),
        ("*", _Event(0, "+Digit8", 3, "*")),
        ("é", _Event(0, "+", 2, "é")),
        ("\ue007", _Event(0, "+NumpadEnter", 2)),
        ("\ue01b", _Event(0, "+Numpad1", 2, "1")),
        ("\ue056", _Event(0, "+Numpad1", 2)),
        ("\ue050", _Event(0, "+ShiftRight", 2)),
        ("\ue05d", _Event(0, "+NumpadDecimal", 2)),
        ("\n", _Event(0, "+Enter", 2)),
    ],
)
def test_actions_take_the_values_that_chromedriver_does(typist: Typist, value: str, event: _Event) -> None:
    assert list(_read(_perform(typist, _keys(_action("keyDown", value))))) == [event]


@pytest.mark.parametrize("shift", ["\ue008", "\ue050"])
@pytest.mark.parametrize(("value", "typed"), [("a", "A"), ("A", "A"), ("8", "*"), ("\ue018", ":"), ("é", "é")])
def test_a_key_types_its_second_character_while_its_source_holds_shift(
    typist: Typist, shift: str, value: str, typed: str
) -> None:
    held = _perform(typist, _keys(_action("keyDown", shift), _action("keyDown", value)))
    assert [event.character for event in _read(held)] == ["", typed]
    (up, release) = _read(_perform(typist, _keys(_action("keyUp", shift), _action("keyUp", value))))
    assert (up.character, release.character) == ("", {"\ue018": ";"}.get(value, value))


def test_shift_counts_for_its_own_source_alone(typist: Typist) -> None:
    _perform(typist, {**_keys(_action("keyDown", "\ue008")), "id": "left"})
    (event,) = _read(_perform(typist, {**_keys(_action("keyDown", "a")), "id": "right"}))
    assert event.character == "a"


def test_actions_release_only_what_is_down(typist: Typist) -> None:
    release = _keys(_action("keyUp", "a"))
    assert not _perform(typist, release)
    _perform(typist, _keys(_action("keyDown", "a")))
    assert _whats(_perform(typist, release)) == "-KeyA"
    assert not _perform(typist, release)


def test_actions_release_only_what_their_own_source_pressed(typist: Typist) -> None:
    _perform(typist, {**_keys(_action("keyDown", "a")), "id": "left"})
    assert not _perform(typist, {**_keys(_action("keyUp", "a")), "id": "right"})
    assert _whats(_perform(typist, {**_keys(_action("keyUp", "a")), "id": "left"})) == "-KeyA"


def test_refused_actions_press_nothing(typist: Typist) -> None:
    with pytest.raises(ValueError, match="U\\+E000"):
        next(typist.perform([_keys(_action("keyDown", "a"), _action("keyDown", "\ue000"))], 1))
    assert not _perform(typist, _keys(_action("keyUp", "a")))


def test_no_actions_play_nothing(typist: Typist) -> None:
    assert not _perform(typist)
    assert not _perform(typist, _keys(_action("keyDown", "\r")))


def _pointer(*actions: dict[str, object], kind: str | None = None) -> dict[str, object]:
    parameters = {} if kind is None else {"parameters": {"pointerType": kind}}
    return {"type": "pointer", "id": "mouse", "actions": actions, **parameters}


def _move(x: float, y: float, **fields: object) -> dict[str, object]:
    return {"type": "pointerMove", "x": x, "y": y, **fields}


def _button(kind: str, button: object = 0) -> dict[str, object]:
    return {"type": kind, "button": button}


def _from(*selectors: str) -> dict[str, object]:
    return {"selectors": list(selectors)}


def test_a_pointer_moves_and_clicks(typist: Typist) -> None:
    pointer = _pointer(
        _move(10.7, 20, duration=100),
        _button("pointerDown"),
        _move(5, -3, origin="pointer"),
        _button("pointerUp"),
        _button("pointerDown", 4),
        kind="mouse",
    )
    keys = _keys(_action("keyDown", "a"), _pause(30))
    assert list(_read(_perform(typist, keys, pointer, scale=2))) == [
        _Event(0, "+KeyA", 2, "a"),
        _Event(0, "move 20,40"),
        _Event(0.1, "pause"),
        _Event(0.1, "+button0"),
        _Event(0.13, "pause"),
        _Event(0.13, "move 30,34"),
        _Event(0.13, "-button0"),
        _Event(0.13, "+button4"),
    ]


def test_a_pointer_moves_from_an_element(typist: Typist) -> None:
    pointer = _pointer(_move(-0.5, 3, origin=_from("#é", "a")), _move(2, 0, origin="pointer"))
    assert _whats(_perform(typist, pointer, scale=2, places=[[10.5, 20.9]])) == "move 18,46 move 22,46"


def test_an_element_is_looked_for_as_its_tick_comes(typist: Typist) -> None:
    pointer = _pointer(_button("pointerDown"), _move(0, 0, origin=_from("#é", 'a"b')))
    played = typist.perform([pointer], 1)
    assert isinstance(next(played), str)
    assert [_whats(cast(bytes, played.send([1000, 600]))), _whats(cast(bytes, next(played)))] == [
        "move 0,0",
        "+button0",
    ]
    script = next(played)
    assert isinstance(script, str)
    assert script.endswith(r"""(["#\u00e9", "a\"b"])""")
    assert _whats(cast(bytes, played.send([3, 4]))) == "move 3,4"


def test_a_pointer_moves_from_no_element_without_a_selector(typist: Typist) -> None:
    with pytest.raises(ValueError, match=r"'a', '\[' is not a valid selector"):
        _perform(typist, _pointer(_move(0, 0, origin=_from("a", "["))), places=[None])


def test_what_came_before_an_action_that_fails_stays_pressed(typist: Typist) -> None:
    missing = _pointer(_button("pointerDown"), _move(0, 0, origin=_from("a")), _button("pointerUp"))
    with pytest.raises(PageInputError, match="nothing here"):
        _perform(typist, _keys(_action("keyDown", "a")), missing, places=["nothing here"])
    release = _keys(_action("keyUp", "a")), _pointer(_button("pointerUp"))
    assert _whats(_perform(typist, *release)) == "-KeyA -button0"


@pytest.mark.parametrize(
    "moves",
    [
        pytest.param([_move(1000.5, 0)], id="right"),
        pytest.param([_move(0, 601)], id="below"),
        pytest.param([_move(-0.5, 0)], id="left"),
        pytest.param([_move(5, 5), _move(0, -6, origin="pointer")], id="from-the-pointer"),
        pytest.param([_move(0, 600, origin=_from("a"))], id="from-an-element"),
    ],
)
def test_a_pointer_stays_in_the_viewport(typist: Typist, moves: list[dict[str, object]]) -> None:
    with pytest.raises(PageInputError, match="outside the viewport"):
        _perform(typist, _pointer(*moves), places=[[1, 1]])
    assert _whats(_perform(typist, _pointer(_move(1000, 600)))) == "move 1000,600"


def test_a_pointer_keeps_no_fractions(typist: Typist) -> None:
    pointer = _pointer(_move(5.75, 10.25), _move(0.75, 0.75, origin="pointer"))
    assert _whats(_perform(typist, pointer)) == "move 5,10 move 5,10"


def test_a_pointer_stays_where_it_was(typist: Typist) -> None:
    _perform(typist, _pointer(_move(10, 20), _button("pointerDown")))
    release = _pointer(_button("pointerUp"), _button("pointerUp"), _move(1, 1, origin="pointer"))
    assert _whats(_perform(typist, release)) == "-button0 move 11,21"


def test_a_pointer_starts_in_the_corner(typist: Typist) -> None:
    press = _pointer(_button("pointerDown", 2), _button("pointerDown", 2))
    assert _whats(_perform(typist, press)) == "move 0,0 +button2"


def test_each_pointer_presses_where_it_is(typist: Typist) -> None:
    first = _pointer(_move(1, 1), _pause(0), _button("pointerDown"), _button("pointerUp"))
    second = {**_pointer(_pause(0), _move(2, 2), _pause(0), _pause(0), _button("pointerDown", 2)), "id": "second"}
    assert _whats(_perform(typist, first, second)) == ("move 1,1 move 2,2 move 1,1 +button0 -button0 move 2,2 +button2")


def _wheel(*actions: dict[str, object]) -> dict[str, object]:
    return {"type": "wheel", "id": "wheel", "actions": actions}


def _scroll(dx: object, dy: object, **fields: object) -> dict[str, object]:
    return {"type": "scroll", "x": 10, "y": 20, "deltaX": dx, "deltaY": dy, **fields}


def test_a_wheel_turns_where_its_action_says(typist: Typist) -> None:
    wheel = _wheel(_scroll(0, 30, duration=100), _scroll(-5, 0, origin=_from("#a")))
    assert list(_read(_perform(typist, wheel, scale=2, places=[[100.5, 200.5]]))) == [
        _Event(0, "move 20,40"),
        _Event(0, "wheel 0,30", 1),
        _Event(0.1, "pause"),
        _Event(0.1, "move 220,440"),
        _Event(0.1, "wheel -5,0", 1),
    ]


def test_a_wheel_that_does_not_turn_moves_the_mouse(typist: Typist) -> None:
    assert _whats(_perform(typist, _wheel(_scroll(0, 0)))) == "move 10,20"


def test_a_wheel_turns_in_the_viewport(typist: Typist) -> None:
    with pytest.raises(PageInputError, match="1001,20, which is outside the viewport"):
        _perform(typist, _wheel(_scroll(0, 1, x=1001)))


@pytest.mark.parametrize("source", [_pointer(kind="touch"), _pointer(kind="pen")])
def test_actions_wait_for_what_a_page_lacks(typist: Typist, source: dict[str, object]) -> None:
    with pytest.raises(NotImplementedError, match="yet"):
        next(typist.perform([source], 1))


@pytest.mark.parametrize(
    "source",
    [
        pytest.param(_keys(kind="touch"), id="source"),
        pytest.param(_keys(_action("keyPress", "a")), id="action"),
        pytest.param(_keys({"type": "keyDown"}), id="no-value"),
        pytest.param(_keys(_action("keyDown", "ab")), id="two-characters"),
        pytest.param(_keys(_pause("1")), id="duration"),
        pytest.param(_keys(_pause(-1)), id="negative"),
        pytest.param(_keys(_move(0, 0)), id="key-that-moves"),
        pytest.param(_pointer(_action("keyDown", "a")), id="pointer-that-types"),
        pytest.param(_pointer(_button("pointerDown", 5)), id="button"),
        pytest.param(_pointer({"type": "pointerDown"}), id="no-button"),
        pytest.param(_pointer({"type": "pointerCancel"}), id="cancel"),
        pytest.param(_pointer({"type": "pointerMove", "x": 1}), id="no-y"),
        pytest.param(_pointer(_move(math.inf, 0)), id="endless"),
        pytest.param(_pointer(_move(0, 0, origin="window")), id="origin"),
        pytest.param(_pointer(_scroll(0, 1)), id="pointer-that-scrolls"),
        pytest.param(_wheel(_move(0, 0)), id="wheel-that-moves"),
        pytest.param(_wheel(_scroll(0, 1, origin="pointer")), id="wheel-at-the-pointer"),
        pytest.param(_wheel(_scroll(0, 1.5)), id="part-of-a-pixel"),
        pytest.param(_wheel(_scroll(0, 120_001)), id="far-scroll"),
        pytest.param(_wheel({"type": "scroll", "deltaX": 0, "deltaY": 1}), id="no-place"),
        pytest.param(_pointer(_move(0, 0, origin=_from())), id="no-selector"),
        pytest.param(_pointer(_move(0, 0, duration="1")), id="move-duration"),
        pytest.param(_pointer(kind="finger"), id="pointer-type"),
    ],
)
def test_actions_that_are_not_webdrivers_are_refused(typist: Typist, source: dict[str, object]) -> None:
    with pytest.raises(ValueError, match=r"\w"):
        next(typist.perform([source], 1))
