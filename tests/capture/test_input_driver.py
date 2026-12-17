"""Tests of the parts of the box's driver of the Recording Cases of input that run on any system."""

import json
import sys
from pathlib import Path

import pytest

from tools.capture import CaptureServer
from tools.capture.input_desktop import absolute
from tools.capture.input_driver import (
    RESULT_NAME,
    WINDOW_POSITION,
    WINDOW_SIZE,
    WINDOWS_INPUT_SETTINGS,
    chosen_cases,
    chrome_flags,
    keep_us_layout,
    main,
    origin_of,
    physical,
    problems,
    stall,
    unusual_input_settings,
    window_change,
)
from tools.capture.input_gestures import Button, Key, Move, Notch, Press, Step
from tools.capture.input_page import INPUT_CASES
from tools.capture.probe import RecordValue


@pytest.mark.parametrize("size", [3840, 2160, 1920, 1080, 1366])
def test_an_absolute_move_lands_on_the_pixel_it_aims_at(size: int) -> None:
    # Windows takes the pixel that holds the coordinate's place, at size / 65536 pixels a step.
    assert all(absolute(pixel, size) * size // 65536 == pixel for pixel in range(size))


def test_a_place_in_the_viewport_is_a_pixel_of_the_screen() -> None:
    assert physical((10.5, 20.0), (100.5, 50.5), 2.0) == (222, 141)
    assert physical((0.0, 0.0), (48.0, 120.0), 1.0) == (48, 120)


def _move(client: list[RecordValue], screen: list[RecordValue], kind: str = "pointermove") -> RecordValue:
    return {"type": kind, "listener": "window", "client": client, "screen": screen}


def test_the_moves_of_the_calibration_say_where_the_viewport_lies() -> None:
    record: dict[str, RecordValue] = {
        "events": [
            _move([600.5, 400.0], [649.0, 520.5]),
            _move([620.0, 410.5], [668.5, 531.0]),
            _move([0, 0], [0, 0], kind="pointercancel"),
        ]
    }
    assert origin_of(record) == (48.5, 120.5)
    record["events"] = [_move([600.5, 400.0], [649.0, 520.5]), _move([620.0, 410.5], [669.0, 531.0])]
    assert origin_of(record) is None
    assert origin_of({"events": []}) is None
    # Two places at a scale of 1.75, in single precision.
    record["events"] = [_move([0, 0], [121.1428, 60]), _move([4, 0], [125.1429, 60])]
    assert origin_of(record) == (121.1428, 60)


type _Seen = tuple[float, float] | str


def _record(*seen: _Seen) -> dict[str, RecordValue]:
    """A record of the mouse's reports, each a place, with the other events between them."""
    events: list[RecordValue] = []
    held = 0
    for item in seen:
        if isinstance(item, str):
            held = {"mousedown": 1, "mouseup": 0, "dragstart": 0}.get(item, held)
            events.append({"type": item, "listener": "window", "button": 0, "buttons": held})
        else:
            point: list[RecordValue] = [*item, 0, 0, 0, 0, held, 0]
            events.append({"type": "pointerrawupdate", "listener": "window", "coalesced": [point]})
    return {"events": events}


_DOWN = Press(0.3, Button.LEFT, True)
_UP = Press(0.4, Button.LEFT, False)


def test_a_recording_is_fit_when_the_page_saw_each_move_and_the_first_one_twice() -> None:
    sent: list[Step] = [Move(0, 100, 50), Move(0.008, 97, 50), _DOWN, _UP]
    assert problems(_record((100, 50), (100, 50), (97, 50), "mousedown", "mouseup"), sent) == []
    # Once only, one missing, one that was not sent, and one after the last.
    assert problems(_record((100, 50), (97, 50), "mousedown", "mouseup"), sent) == [
        "after 1 reports of the mouse, (97.0, 50.0) came where (100.0, 50.0) was due"
    ]
    assert problems(_record((100, 50), (100, 50), "mousedown", "mouseup"), sent) == [
        "after 2 reports of the mouse, a press came where (97.0, 50.0) was due"
    ]
    assert problems(_record((100, 50), (100, 50), (97, 50), (97, 50), "mousedown", "mouseup"), sent) == [
        "after 3 reports of the mouse, (97.0, 50.0) came where a press was due"
    ]
    assert problems(_record((100, 50), (100, 50), (97, 50), "mousedown", "mouseup", (97, 50), (97, 50)), sent) == [
        "after 4 reports of the mouse, (97.0, 50.0) came where nothing was due"
    ]
    assert problems(_record((100, 50), (100, 50), (97, 50), "mousedown"), sent) == [
        "after 3 reports of the mouse, nothing came where a release was due"
    ]


def test_chrome_drops_a_move_within_a_css_pixel_unless_a_button_is_down() -> None:
    plain: list[Step] = [Move(0, 100, 50), Move(0.1, 99.5, 50), Move(0.2, 99, 50), Move(0.3, 98.5, 50.5)]
    # 99 lies in the pixel of 99.5, and 98.5 in another.
    assert problems(_record((100, 50), (100, 50), (99.5, 50), (98.5, 50.5)), plain) == []
    assert problems(_record((100, 50), (100, 50), (99.5, 50), (99, 50), (98.5, 50.5)), plain) == [
        "after 3 reports of the mouse, (99.0, 50.0) came where (98.5, 50.5) was due"
    ]
    held: list[Step] = [Move(0, 100, 50), _DOWN, Move(0.35, 100.5, 50), Move(0.36, 101, 50), _UP, Move(0.5, 101.5, 50)]
    # The last one is not in the pixel of the last move with no button down, 100, though the mouse was in it.
    seen: list[_Seen] = [(100, 50), (100, 50), "mousedown", (100.5, 50), (101, 50), "mouseup", (101.5, 50)]
    assert problems(_record(*seen), held) == []


def test_a_press_or_a_release_may_have_the_mouse_s_place_reported_once_more() -> None:
    sent: list[Step] = [Move(0, 99.5, 50), Move(0.008, 99, 50), _DOWN, _UP, Move(0.5, 98.5, 50), Move(0.6, 98, 50)]
    start: list[_Seen] = [(99.5, 50), (99.5, 50), "mousedown"]
    assert problems(_record(*start, "mouseup", (98.5, 50)), sent) == []
    assert problems(_record(*start, (99, 50), "mouseup", (99, 50), (98.5, 50)), sent) == []
    # Not at the place of the last report, which is not the mouse's own.
    assert problems(_record(*start, (99.5, 50), "mouseup", (98.5, 50)), sent) == [
        "after 2 reports of the mouse, (99.5, 50.0) came where a release was due"
    ]


def test_a_recording_is_unfit_if_the_typing_was_composed() -> None:
    sent: list[Step] = [Move(0, 100, 50), Key(0.5, "a", True)]
    assert problems(_record((100, 50), (100, 50), "keydown", "compositionstart"), sent) == [
        "the typing came as composition, not as keys"
    ]


def test_the_mouse_is_where_it_was_sent_to_single_precision() -> None:
    sent: list[Step] = [Move(0, 100.8, 50), _DOWN]
    place = (100.80000305175781, 50)
    assert problems(_record(place, place, "mousedown"), sent) == []
    assert problems(_record(place, (101.6, 50), "mousedown"), sent) == [
        "after 1 reports of the mouse, (101.6, 50.0) came where (100.8, 50.0) was due"
    ]


def test_each_notch_of_the_wheel_is_one_event() -> None:
    sent: list[Step] = [Move(0, 100, 50), Notch(0.5, 1), Notch(1, -1)]

    def record(*deltas: int) -> dict[str, RecordValue]:
        mouse = _record((100, 50), (100, 50))["events"]
        assert isinstance(mouse, list)
        return {"events": [*mouse, *({"type": "wheel", "listener": "window", "delta": [0, y, 0]} for y in deltas)]}

    assert problems(record(100, -100), sent) == []
    for wrong in ((), (100,), (200, -100), (100, 100, -100)):
        assert len(problems(record(*wrong), sent)) == 1


def test_a_press_a_release_and_a_report_have_the_buttons_that_were_sent() -> None:
    def record(index: int, **parts: RecordValue) -> dict[str, RecordValue]:
        events = _record((100, 50), (100, 50), "mousedown", (105, 50), "mouseup")["events"]
        assert isinstance(events, list)
        event = events[index]
        assert isinstance(event, dict)
        event.update(parts)
        return {"events": events}

    sent: list[Step] = [Move(0, 100, 50), _DOWN, Move(0.35, 105, 50), _UP]
    assert problems(record(0), sent) == []
    # What a left press gives where Windows' buttons are swapped.
    assert problems(record(2, button=2, buttons=2), sent) == [
        "a press had button 2 and buttons 2, where 0 and 1 were due"
    ]
    assert problems(record(4, button=2), sent) == ["a release had button 2, where 0 was due"]
    up: RecordValue = [[105, 50, 0, 0, 0, 0, 0, 0]]
    assert problems(record(3, coalesced=up), sent) == ["the mouse was reported with buttons 0, where 1 were down"]


def _key(kind: str, code: str, key: str) -> RecordValue:
    return {"type": kind, "listener": "window", "code": code, "key": key}


def test_a_recording_is_unfit_if_a_key_came_as_another_than_was_sent() -> None:
    sent: list[Step] = [
        Move(0, 100, 50),
        Key(0.5, "Shift", True),
        Key(0.6, "h", True),
        Key(0.7, "h", False),
        Key(0.8, "Shift", False),
        Key(0.9, "i", True),
        Key(1, "i", False),
    ]

    def record(*keys: RecordValue) -> dict[str, RecordValue]:
        mouse = _record((100, 50), (100, 50))["events"]
        assert isinstance(mouse, list)
        return {"events": [*mouse, *keys]}

    shift, unshift = _key("keydown", "ShiftLeft", "Shift"), _key("keyup", "ShiftLeft", "Shift")
    capital = _key("keydown", "KeyH", "H"), _key("keyup", "KeyH", "H")
    small = _key("keydown", "KeyI", "i"), _key("keyup", "KeyI", "i")
    assert problems(record(shift, *capital, unshift, *small), sent) == []
    # With Caps Lock on, Shift gives a small letter and no Shift a capital one.
    locked = _key("keydown", "KeyH", "h"), _key("keyup", "KeyH", "h")
    assert problems(record(shift, *locked, unshift, *small), sent) == [
        "key event 1 was ('keydown', 'KeyH', 'h'), where ('keydown', 'KeyH', 'H') was due"
    ]
    # A key held until it repeats, and one whose release the page did not get.
    assert problems(record(shift, *capital, unshift, small[0], *small), sent) == [
        "key event 5 was ('keydown', 'KeyI', 'i'), where ('keyup', 'KeyI', 'i') was due"
    ]
    assert problems(record(shift, *capital, unshift, small[0]), sent) == [
        "key event 5 was None, where ('keyup', 'KeyI', 'i') was due"
    ]


class _Window:
    """A desktop with one window, whose layout is another one, or the US one if it takes that."""

    def __init__(self, us: bool, takes: bool, composing: bool = False) -> None:
        self.us = us
        self.takes = takes
        self.composing = composing
        self.asked = 0

    def composes(self, window: int) -> bool:
        return self.composing

    def has_us_layout(self, window: int) -> bool:
        return self.us

    def use_us_layout(self, window: int, seconds: float = 0) -> bool:
        self.asked += 1
        self.us = self.takes
        return self.us

    def typing_state(self, window: int) -> str:
        return "a layout"


def test_the_us_layout_is_asked_for_again_once_the_field_has_the_focus() -> None:
    kept = _Window(us=True, takes=False)
    keep_us_layout(kept, 1)
    assert kept.asked == 0
    again = _Window(us=False, takes=True)
    keep_us_layout(again, 1)
    assert again.asked == 1
    with pytest.raises(RuntimeError, match="the keyboard layout changed"):
        keep_us_layout(_Window(us=False, takes=False), 1)


@pytest.mark.parametrize("us", [True, False])
def test_no_key_is_sent_when_the_typing_would_be_composed(us: bool) -> None:
    with pytest.raises(RuntimeError, match="would come as composition"):
        keep_us_layout(_Window(us=us, takes=True, composing=True), 1)


def test_a_drag_is_fit_when_the_page_saw_each_report_until_it_started() -> None:
    sent: list[Step] = [
        Move(0, 100, 50),
        Press(0.2, Button.LEFT, True),
        Move(0.3, 105, 50),
        Move(0.308, 110, 50),
        Move(0.316, 115, 50),
        Press(0.5, Button.LEFT, False),
    ]
    start: list[_Seen] = [(100, 50), (100, 50), "mousedown", (105, 50)]
    # No report of a move at all before it started, which the mouse's place once more after the press is not.
    for before in ([], [(100, 50)]):
        assert problems(_record(*start[:3], *before, "dragstart"), sent) == [
            f"after {2 + len(before)} reports of the mouse, a drag came where (105.0, 50.0) was due"
        ]
    assert problems(_record(*start, "dragstart"), sent) == []
    assert problems(_record(*start, (110, 50), "dragstart", (115, 50)), sent) == []
    # A report missing in between, one of the drag's way, and the same with no drag.
    assert problems(_record(*start, (115, 50), "dragstart"), sent) == [
        "after 3 reports of the mouse, (115.0, 50.0) came where (110.0, 50.0) was due"
    ]
    assert problems(_record(*start, "dragstart", (110, 50)), sent) == [
        "after 3 reports of the mouse, (110.0, 50.0) came where nothing was due"
    ]
    assert problems(_record(*start), sent) == ["after 3 reports of the mouse, nothing came where (110.0, 50.0) was due"]


def test_a_window_that_chrome_still_laid_out_is_named_by_what_changed() -> None:
    before: dict[str, RecordValue] = {
        "devicePixelRatio": 2,
        "screenX": 40,
        "screenY": 40,
        "outerWidth": 1100,
        "outerHeight": 860,
        "innerWidth": 1084,
        "innerHeight": 773,
        "screen": [1920, 1080, 1920, 1032],
    }
    # A ready message also says other things, which are not the window's.
    assert window_change({**before, "hasFocus": True}, before) == ""
    assert window_change(before, {**before, "innerHeight": 660}) == "innerHeight 660, was 773"
    assert window_change(before, None) == "the page did not measure it"


def test_chrome_starts_with_record_ps1_s_flags_and_a_window_of_the_baselines_size() -> None:
    case = INPUT_CASES[0]
    with CaptureServer() as server:
        flags = chrome_flags(Path("profile"), "us", server, case)
        assert flags[:5] == [
            "--user-data-dir=profile",
            "--no-first-run",
            "--no-default-browser-check",
            "--lang=en-US",
            "--variations-override-country=us",
        ]
        assert flags[5:-3] == server.chrome_flags(case)
        assert flags[-3:] == [
            f"--window-position={WINDOW_POSITION[0]},{WINDOW_POSITION[1]}",
            f"--window-size={WINDOW_SIZE[0]},{WINDOW_SIZE[1]}",
            server.start_url(case),
        ]
    assert not any("remote-debugging" in flag for flag in flags)


@pytest.mark.skipif(sys.platform == "win32", reason="on Windows, the driver would take the desktop")
def test_elsewhere_the_driver_says_it_needs_windows(tmp_path: Path) -> None:
    assert main(["--out", str(tmp_path), "--user-data-dir", str(tmp_path / "profile")]) == 1
    result = json.loads((tmp_path / "input" / RESULT_NAME).read_text(encoding="utf-8"))
    assert result == {"ok": False, "error": "RuntimeError: SendInput needs Windows"}


def test_the_typing_cases_are_recorded_only_with_the_us_layout_that_they_need() -> None:
    mouse = [case for case in INPUT_CASES if not case.typing]

    assert chosen_cases(None, us_layout=True) == list(INPUT_CASES)
    assert chosen_cases(None, us_layout=False) == mouse
    assert chosen_cases(["wheel"], us_layout=False) == [case for case in mouse if case.name == "wheel"]
    assert [case.name for case in chosen_cases(["type_field"], us_layout=True)] == ["type_field"]
    with pytest.raises(ValueError, match="only --us-layout records type_field"):
        chosen_cases(["type_field", "wheel"], us_layout=False)


def test_windows_own_input_settings_are_usual_and_any_other_is_named() -> None:
    changed = {**WINDOWS_INPUT_SETTINGS, "double_click_ms": 700}
    del changed["wheel_lines"]

    assert unusual_input_settings(WINDOWS_INPUT_SETTINGS) == []
    assert unusual_input_settings(changed) == ["double_click_ms: 700", "wheel_lines: None"]


def test_a_page_stalls_for_as_long_as_it_took_to_handle_a_press_or_a_key() -> None:
    def event(kind: str, time: float, handled: float, listener: str = "window") -> RecordValue:
        return {"type": kind, "listener": listener, "time": time, "handled": handled}

    record: dict[str, RecordValue] = {
        "events": [
            event("pointermove", 100, 900),
            event("pointerdown", 1000, 1001.5),
            event("keydown", 2000, 2080),
            event("selectionchange", 2001, 2500),
            {"type": "keyup", "target": "#field", "listener": "#field", "phase": 2},
        ]
    }

    assert stall(record) == pytest.approx(0.08)
    assert stall({"events": []}) == 0
