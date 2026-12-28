"""The Parity Checks of input: the replay of a case's input into a Page, and how a Page's events compare with a
Baseline's.

Tests that take the page_program fixture need the native library with the Page program beside it, as CI's native job
installs it on every Host, and are skipped elsewhere.
"""

import json
import os
import subprocess
import sys
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto._input import button_samples, wheel_samples
from mitto._persona import WINDOWS_PERSONAS
from tools.capture.input_form import InputBaseline, dumps_input_baseline, input_normal_form
from tools.capture.input_gestures import Button, Key, Move, Notch, Press, Step
from tools.capture.input_page import INPUT_CASES
from tools.capture.probe import RecordValue
from tools.parity import BASELINES_DIRECTORY, BaselineError, dumps_known_gaps, mismatches
from tools.parity import input as input_check
from tools.parity.input import (
    INPUT_KNOWN_GAPS_FILE_NAME,
    InputGap,
    InputRecording,
    MissingInputError,
    ReleaseInputBaseline,
    find_input_gaps,
    input_differences,
    load_input_baselines,
    loads_input_known_gaps,
    replay,
)

_REPOSITORY = Path(__file__).parents[2]
_REGENERATE = "uv run python -m tools.parity --input"


def _list() -> str:
    return (BASELINES_DIRECTORY / INPUT_KNOWN_GAPS_FILE_NAME).read_text(encoding="utf-8")


@pytest.mark.usefixtures("page_program", "both_apis")
def test_a_page_sees_the_baselines_input_as_chrome_did_but_for_the_known_gaps(monkeypatch: pytest.MonkeyPatch) -> None:
    """What M9's input is measured with, through each API, on every Host with one list."""
    monkeypatch.setattr(input_check, "Session", mitto.Session)
    found = mismatches(find_input_gaps(load_input_baselines(BASELINES_DIRECTORY)), loads_input_known_gaps(_list()))

    if found:
        pytest.fail(f"{found}\n\nIf this is what you meant, write the list again: {_REGENERATE}", pytrace=False)


def test_the_known_gaps_list_is_written_the_way_the_command_writes_it() -> None:
    assert dumps_known_gaps(loads_input_known_gaps(_list())) == _list()


def test_each_release_has_a_baseline_of_every_case() -> None:
    baselines = load_input_baselines(BASELINES_DIRECTORY)

    assert [(item.release, item.baseline.case) for item in baselines] == [
        (release, case.name) for release in sorted(WINDOWS_PERSONAS) for case in INPUT_CASES
    ]


def test_the_baselines_hide_what_the_recording_machine_decides_and_type_with_keys() -> None:
    for path in BASELINES_DIRECTORY.glob("*/input/*.json"):
        text = path.read_text(encoding="utf-8")
        assert '"screen": [' not in text
        assert '"movement": [' not in text
        assert "composition" not in text


class _Recorder:
    """A Page's mouse and keyboard that write down how they were called."""

    def __init__(self) -> None:
        self.calls: list[tuple[Any, ...]] = []
        self.mouse = self
        self.keyboard = _Keys(self.calls)

    def move(self, path: list[tuple[float, float, float]]) -> None:
        self.calls.append(("move", path))

    def down(self, *, button: str, after: float) -> None:
        self.calls.append(("down", button, after))

    def up(self, *, button: str, after: float) -> None:
        self.calls.append(("up", button, after))

    def wheel(self, delta_x: float, delta_y: float, *, after: float) -> None:
        self.calls.append(("wheel", delta_x, delta_y, after))

    def _play(self, samples: bytes, timeout: float | None, **options: Any) -> None:
        self.calls.append(("_play", samples, options))


class _Keys:
    def __init__(self, calls: list[tuple[Any, ...]]) -> None:
        self.calls = calls

    def down(self, key: str, *, after: float) -> None:
        self.calls.append(("keydown", key, after))

    def up(self, key: str, *, after: float) -> None:
        self.calls.append(("keyup", key, after))


_STEPS: list[Step] = [
    Move(0, 300, 100),
    Move(0.008, 299.5, 100),
    Move(0.016, 299, 100.5),
    Press(0.3, Button.LEFT, True),
    Press(0.39, Button.LEFT, False),
    Move(0.5, 310, 100),
    Notch(1.0, 1),
    Notch(1.12, -1),
    Key(2.0, "Shift", True),
    Key(2.06, "h", True),
    Key(2.145, "h", False),
    Key(2.195, "Shift", False),
]


def test_the_replay_gives_the_page_each_run_of_moves_at_once_and_each_other_step_after_the_one_before() -> None:
    page = _Recorder()

    replay(page, _STEPS)

    assert page.calls == [
        ("move", [(300, 100, 0), (299.5, 100, 0.008), (299, 100.5, 0.016)]),
        ("down", "left", 0.284),
        ("up", "left", 0.09),
        ("move", [(310, 100, 0.11)]),
        ("_play", wheel_samples(0, 100, after=0.5) + wheel_samples(0, -100, after=0.12), {"after": True}),
        ("keydown", "Shift", 0.88),
        ("keydown", "h", 0.06),
        ("keyup", "h", 0.085),
        ("keyup", "Shift", 0.05),
    ]


def test_the_replay_gives_the_page_clicks_in_a_row_as_one_input() -> None:
    page = _Recorder()
    clicks = [Press(0.3 + at, Button.LEFT, down) for at, down in ((0, True), (0.08, False), (0.2, True), (0.28, False))]

    replay(page, [Move(0, 300, 100), *clicks, Move(1, 310, 100)])

    waits = [("left", True, 0.3), ("left", False, 0.08), ("left", True, 0.12), ("left", False, 0.08)]
    samples = b"".join(button_samples(button, down=down, after=after) for button, down, after in waits)
    assert page.calls == [("move", [(300, 100, 0)]), ("_play", samples, {"after": True}), ("move", [(310, 100, 0.42)])]


class _OnlyMouse:
    def __init__(self) -> None:
        self.mouse = _Recorder()


def test_a_page_takes_the_input_up_to_the_first_method_that_it_lacks() -> None:
    with pytest.raises(MissingInputError, match=r"^page\.mouse\.move$"):
        replay(object(), _STEPS)
    page = _OnlyMouse()
    with pytest.raises(MissingInputError, match=r"^page\.keyboard\.down$"):
        replay(page, _STEPS)
    assert len(page.mouse.calls) == 6


def test_a_page_that_plays_no_samples_gets_each_step_of_a_row_as_a_call() -> None:
    page = _OnlyMouse()
    presses = [Press(at, Button.LEFT, down) for at, down in ((0, True), (0.08, False), (0.2, True))]

    replay(page, [*presses, Notch(0.5, 1), Notch(0.62, -1)])

    assert page.mouse.calls == [
        ("down", "left", 0),
        ("up", "left", 0.08),
        ("down", "left", 0.12),
        ("wheel", 0, 100, 0.3),
        ("wheel", 0, -100, 0.12),
    ]


_ONE: dict[str, RecordValue] = {
    "type": "pointerdown",
    "target": "#button",
    "listener": "window",
    "phase": 1,
    "buttons": 1,
}
_FORM: dict[str, RecordValue] = {
    "events": [
        _ONE,
        {"type": "pointerdown", "target": "#button", "listener": "#button", "phase": 2},
        {"type": "mousedown", "target": "#button", "listener": "window", "phase": 1, "buttons": 1},
    ],
    "samples": [[300, 100, 0], [299.5, 100, 0]],
    "checks": {"screen_follows_client": True, "moves_carry_samples": True},
    "end": {"focus": "#button", "scrollY": 0},
}


def _changed(**parts: RecordValue) -> dict[str, RecordValue]:
    return json.loads(json.dumps(_FORM)) | parts


def test_an_attribute_that_differs_is_one_difference() -> None:
    events = _changed()["events"]
    assert isinstance(events, list)
    events[2] = {**_ONE, "type": "mousedown", "buttons": 0}
    differences = list(input_differences(_FORM, _changed(events=events)))

    assert differences == [("events 2 mousedown at #button on window: buttons", 1, 0)]


def test_true_is_not_one() -> None:
    flag, number = _changed(end={"parts": [{"trusted": True}]}), _changed(end={"parts": [{"trusted": 1}]})

    assert list(input_differences(flag, flag)) == []
    assert list(input_differences(flag, number)) == [("end: parts", [{"trusted": True}], [{"trusted": 1}])]


def test_an_attribute_that_is_null_is_not_one_that_is_missing() -> None:
    null, missing = _changed(end={"data": None}), _changed(end={})

    assert list(input_differences(null, null)) == []
    assert list(input_differences(null, missing)) == [("end: data", "null", None)]
    assert list(input_differences(missing, null)) == [("end: data", None, "null")]


def test_an_event_that_one_side_lacks_is_one_difference() -> None:
    events = _changed()["events"]
    assert isinstance(events, list)
    missing = list(input_differences(_FORM, _changed(events=[events[0], events[2]])))
    extra = list(input_differences(_FORM, _changed(events=[*events, {"type": "click", "listener": "window"}])))

    twice = list(input_differences(_FORM, _changed(events=[*events, events[1], events[1]])))
    assert [field for field, _, _ in twice] == [f"events +3.{k} pointerdown at #button on #button" for k in (0, 1)]
    assert missing == [("events 1 pointerdown at #button on #button", events[1], None)]
    assert extra == [("events +3.0 click at None on window", None, {"type": "click", "listener": "window"})]


def test_samples_checks_and_the_end_compare_in_parts() -> None:
    page = _changed(
        samples=[[300, 100, 0], [299, 100, 0], [298, 100, 0]],
        checks={"screen_follows_client": True, "moves_carry_samples": False},
        end={"focus": "body", "scrollY": 0},
    )

    assert list(input_differences(_FORM, page)) == [
        ("samples: number", 2, 3),
        ("samples 1", [299.5, 100, 0], [299, 100, 0]),
        ("checks: moves_carry_samples", True, False),
        ("end: focus", "#button", "body"),
    ]


def _baseline(case: str) -> InputBaseline:
    return InputBaseline(case, 2.0, (1084.0, 742.0), tuple(_STEPS), _FORM)


def test_a_page_that_takes_no_input_gives_one_gap_for_each_case() -> None:
    baselines = [ReleaseInputBaseline("157", _baseline("click")), ReleaseInputBaseline("157", _baseline("wheel"))]

    gaps = find_input_gaps(baselines, lambda _: InputRecording(None, "no page.mouse.move"))

    assert gaps == [
        InputGap("157", "click", "input", "taken", "not taken: no page.mouse.move"),
        InputGap("157", "wheel", "input", "taken", "not taken: no page.mouse.move"),
    ]


def test_the_samples_that_a_drag_s_form_hides_are_still_the_input_s() -> None:
    def record(*places: float) -> dict[str, RecordValue]:
        def event(kind: str, *points: list[RecordValue]) -> RecordValue:
            return {"type": kind, "listener": "window", "coalesced": list[RecordValue](points)}

        before = [event("pointerrawupdate", [100, 50, 100, 50, 0, 0, 0, 0]) for _ in range(2)]
        held = [event("pointerrawupdate", [x, 50, x, 50, 0, 0, 1, 0.5]) for x in places]
        press: RecordValue = {"type": "mousedown", "listener": "window", "button": 0, "buttons": 1}
        return {"format": 1, "events": [*before, press, *held, event("dragstart")], "end": {}}

    moves = (Move(0.4, 102, 50), Move(0.408, 104, 50))
    steps = (Move(0, 100, 50), Press(0.3, Button.LEFT, True), *moves, Press(0.5, Button.LEFT, False))
    form = input_normal_form(record(102, 104))
    baselines = [ReleaseInputBaseline("157", InputBaseline("drag", 2.0, (1084.0, 742.0), steps, form))]

    def found(page: dict[str, RecordValue]) -> list[InputGap]:
        return [gap for gap in find_input_gaps(baselines, lambda _: InputRecording(page)) if "samples" in gap.field]

    assert found(record(102)) == []
    wrong = "after 2 reports of the mouse, (103.0, 50.0) came where (102.0, 50.0) was due"
    assert found(record(103)) == [InputGap("157", "drag", "samples: before the drag", "as sent", wrong)]


def test_the_baselines_are_read_by_release_in_the_order_of_the_cases(tmp_path: Path) -> None:
    for release in ("157", "156"):
        (tmp_path / release / "input").mkdir(parents=True)
        for case in ("wheel", "click"):
            text = dumps_input_baseline(_baseline(case))
            (tmp_path / release / "input" / f"{case}.json").write_text(text, encoding="utf-8")
    (tmp_path / "157" / "input" / "click.raw.json").write_text("{}", encoding="utf-8")

    loaded = load_input_baselines(tmp_path)

    assert [(item.release, item.baseline.case) for item in loaded] == [
        ("156", "click"),
        ("156", "wheel"),
        ("157", "click"),
        ("157", "wheel"),
    ]
    assert loaded[0].baseline == _baseline("click")


@pytest.mark.parametrize(
    ("name", "text", "message"),
    [
        ("nothing", dumps_input_baseline(_baseline("click")), "unknown Recording Case"),
        ("wheel", dumps_input_baseline(_baseline("click")), "holds the case click"),
        ("click", '{"format": 9}', "not a Baseline of input"),
    ],
)
def test_a_file_that_is_no_baseline_of_its_case_is_refused(tmp_path: Path, name: str, text: str, message: str) -> None:
    (tmp_path / "157" / "input").mkdir(parents=True)
    (tmp_path / "157" / "input" / f"{name}.json").write_text(text, encoding="utf-8")

    with pytest.raises(BaselineError, match=message):
        load_input_baselines(tmp_path)


def test_the_command_refuses_a_bad_list_and_leaves_it_alone(tmp_path: Path) -> None:
    known = tmp_path / INPUT_KNOWN_GAPS_FILE_NAME
    known.write_text("not a list")

    result = subprocess.run(
        [sys.executable, "-m", "tools.parity", "--input", "--baselines", str(tmp_path)],
        cwd=_REPOSITORY,
        env=dict(os.environ),
        capture_output=True,
        text=True,
        check=False,
    )

    assert result.returncode == 1
    assert "known-gaps list of input" in result.stderr
    assert known.read_text() == "not a list"
