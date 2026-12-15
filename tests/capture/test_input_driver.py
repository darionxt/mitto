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
    chrome_flags,
    main,
    origin_of,
    physical,
    problems,
    stall,
    unusual_input_settings,
    window_change,
)
from tools.capture.input_gestures import Button, Move, Press, Step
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


_SENT: list[Step] = [Move(0, 100, 50), Move(0.008, 99.5, 50), Press(0.3, Button.LEFT, True)]


def test_a_recording_is_fit_when_the_page_saw_each_report_of_the_mouse() -> None:
    form: dict[str, RecordValue] = {"events": [{"type": "keydown"}], "samples": [[100, 50, 0], [99.5, 50, 0]]}
    assert problems(form, _SENT) == []


def test_a_recording_is_unfit_if_the_page_missed_a_report_or_an_input_method_composed() -> None:
    form: dict[str, RecordValue] = {"events": [{"type": "compositionstart"}], "samples": [[100, 50, 0]]}
    assert problems(form, _SENT) == [
        "an input method composed the typing",
        "the page saw 1 reports of the mouse for 2 sent, or others",
    ]


def test_a_drag_is_fit_when_the_page_saw_each_report_until_it_started() -> None:
    sent: list[Step] = [
        Move(0, 100, 50),
        Press(0.2, Button.LEFT, True),
        Move(0.3, 105, 50),
        Move(0.308, 110, 50),
        Move(0.316, 115, 50),
        Press(0.5, Button.LEFT, False),
    ]

    def form(*samples: list[RecordValue]) -> dict[str, RecordValue]:
        return {"events": [{"type": "dragstart"}], "samples": list[RecordValue](samples)}

    assert problems(form([100, 50, 0], [105, 50, 1]), sent) == []
    assert problems(form([100, 50, 0], [105, 50, 1], [110, 50, 1]), sent) == []
    # Nothing of the drag's own, a report missing in between, and the same with no drag.
    assert problems(form([100, 50, 0]), sent) == ["the page saw 1 reports of the mouse for 2 sent, or others"]
    assert problems(form([100, 50, 0], [110, 50, 1]), sent) == [
        "the page saw 2 reports of the mouse for 2 sent, or others"
    ]
    assert problems({"events": [], "samples": [[100, 50, 0], [105, 50, 1]]}, sent) == [
        "the page saw 2 reports of the mouse for 4 sent, or others"
    ]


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
