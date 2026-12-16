"""Tests of the input of the Recording Cases of input: where each gesture goes, and when."""

import itertools

import pytest

from tools.capture.input_gestures import (
    KEYS,
    MOUSE_RATE,
    Button,
    Key,
    Layout,
    Move,
    Notch,
    Press,
    Step,
    dumps_steps,
    inside,
    plan,
    read_steps,
)
from tools.capture.input_page import CALIBRATION, INPUT_CASES
from tools.capture.probe import RecordValue

_VIEWPORT = (1084.0, 742.0)
_WORDS = ["The", "quick", "brown", "fox", "jumps", "over", "the", "lazy", "dog."]
# The widths of the words in 20px Arial, near enough; a space is 5.6 wide.
_WIDTHS = (36.7, 46.7, 56.7, 31.1, 55.6, 41.1, 30.0, 37.8, 42.2)


def _ready(scale: float = 2.0) -> dict[str, RecordValue]:
    """A page's ready message, with the boxes where the page's style puts them."""
    left = 60.0
    words: list[RecordValue] = []
    for word, width in zip(_WORDS, _WIDTHS, strict=True):
        words.append([word, left, 242.5, width, 23.0])
        left += width + 5.6
    elements: dict[str, RecordValue] = {
        "target": [60, 30, 240, 120],
        "inner": [120, 60, 120, 60],
        "button": [60, 175, 160, 40],
        "text": [60, 240, left - 5.6 - 60, 28],
        "drag": [60, 300, 140, 60],
        "drop": [400, 290, 260, 90],
        "field": [60, 410, 300, 30],
        "edit": [400, 470, 300, 80],
    }
    return {
        "devicePixelRatio": scale,
        "innerWidth": _VIEWPORT[0],
        "innerHeight": _VIEWPORT[1],
        "elements": elements,
        "words": words,
    }


_LAYOUT = Layout.from_ready(_ready())
_CASES = [case.name for case in INPUT_CASES]


def _moves(steps: list[Step]) -> list[Move]:
    return [step for step in steps if isinstance(step, Move)]


def _under(move: Move) -> set[str]:
    return {
        name
        for name, (x, y, width, height) in _LAYOUT.elements.items()
        if x <= move.x < x + width and y <= move.y < y + height
    }


def test_reads_the_layout_from_the_ready_message() -> None:
    assert _LAYOUT.scale == 2
    assert _LAYOUT.viewport == _VIEWPORT
    assert _LAYOUT.element("button") == (60, 175, 160, 40)
    assert _LAYOUT.word("fox")[0] == pytest.approx(60 + 36.7 + 46.7 + 56.7 + 3 * 5.6)


@pytest.mark.parametrize("missing", ["devicePixelRatio", "innerWidth", "elements", "words"])
def test_a_ready_message_without_a_part_has_no_layout(missing: str) -> None:
    ready = _ready()
    del ready[missing]
    with pytest.raises(ValueError, match="no layout"):
        Layout.from_ready(ready)


def test_a_box_that_threw_is_no_box() -> None:
    ready = _ready()
    elements = ready["elements"]
    assert isinstance(elements, dict)
    elements["button"] = "threw TypeError"
    with pytest.raises(ValueError, match="no box"):
        Layout.from_ready(ready)


@pytest.mark.parametrize("case", [*_CASES, CALIBRATION.name])
def test_each_case_is_the_same_every_time(case: str) -> None:
    assert plan(case, _LAYOUT) == plan(case, Layout.from_ready(_ready()))


@pytest.mark.parametrize("case", _CASES)
def test_each_case_starts_outside_the_viewport_on_its_right(case: str) -> None:
    first = plan(case, _LAYOUT)[0]
    assert isinstance(first, Move)
    assert (first.at, first.x) == (0, _VIEWPORT[0] + 30)
    assert 0 <= first.y < _VIEWPORT[1]


@pytest.mark.parametrize("case", _CASES)
def test_the_mouse_reports_at_its_rate_and_on_the_display_s_pixels(case: str) -> None:
    steps = plan(case, _LAYOUT)
    times = [step.at for step in steps]
    assert times == sorted(times)
    moves = _moves(steps)
    for before, after in itertools.pairwise(moves):
        assert after.at - before.at >= 1 / MOUSE_RATE - 1e-9
        assert (before.x, before.y) != (after.x, after.y)
    assert all((move.x * 2).is_integer() and (move.y * 2).is_integer() for move in moves)


@pytest.mark.parametrize("case", _CASES)
def test_every_button_and_key_comes_up(case: str) -> None:
    held: set[Button | str] = set()
    for step in plan(case, _LAYOUT):
        match step:
            case Press(button=button, down=True) | Key(key=button, down=True):
                assert button not in held
                held.add(button)
            case Press(button=button, down=False) | Key(key=button, down=False):
                held.remove(button)
            case _:
                pass
    assert not held


@pytest.mark.parametrize(
    ("case", "elements"),
    [
        ("move_path", {"target", "inner"}),
        ("click", {"button"}),
        ("click_text", {"text"}),
        ("dblclick", {"text"}),
        ("right_click", {"target"}),
        ("drag", {"drag", "drop"}),
        ("drag_select", {"text"}),
        ("wheel", set[str]()),
        ("type_field", {"field"}),
        ("type_editing_host", {"edit"}),
    ],
)
def test_each_gesture_passes_over_its_own_elements_alone(case: str, elements: set[str]) -> None:
    under = set[str]().union(*(_under(move) for move in _moves(plan(case, _LAYOUT))))
    assert under == elements


@pytest.mark.parametrize("case", _CASES)
def test_the_mouse_stays_over_each_element_it_crosses_for_two_frames(case: str) -> None:
    # Chrome sends moves once a frame, at 60 a second, so an element that the mouse crosses within a frame may see none
    # of them in one run and one in the next.
    moves = _moves(inside(plan(case, _LAYOUT), _VIEWPORT))
    spans = [
        (under, group[-1].at - group[0].at)
        for under, group in ((key, list(items)) for key, items in itertools.groupby(moves, key=_under))
    ]
    for under, span in spans[1:-1]:
        assert span >= 2 / 60, under


def test_a_press_comes_where_the_mouse_rests() -> None:
    steps = plan("click", _LAYOUT)
    (down, up) = [step for step in steps if isinstance(step, Press)]
    last = _moves(steps)[-1]
    assert down.at - last.at >= 0.25
    assert (down.button, up.button) == (Button.LEFT, Button.LEFT)
    assert _under(last) == {"button"}


def test_a_double_click_is_two_clicks_within_windows_time() -> None:
    presses = [step for step in plan("dblclick", _LAYOUT) if isinstance(step, Press)]
    assert [press.down for press in presses] == [True, False, True, False]
    # Windows' default: the second click must come within 500 ms.
    assert presses[2].at - presses[0].at < 0.5


def test_a_right_click_presses_the_right_button() -> None:
    presses = [step for step in plan("right_click", _LAYOUT) if isinstance(step, Press)]
    assert {press.button for press in presses} == {Button.RIGHT}


def test_a_drag_moves_far_enough_with_the_button_down() -> None:
    steps = plan("drag", _LAYOUT)
    (down, up) = [step for step in steps if isinstance(step, Press)]
    held = [move for move in _moves(steps) if down.at < move.at < up.at]
    assert _under(held[0]) == {"drag"}
    assert _under(held[-1]) == {"drop"}
    # Windows starts a drag once the mouse has gone 4 pixels.
    assert held[-1].x - held[0].x > 4


def test_the_wheel_turns_three_notches_down_and_one_up() -> None:
    notches = [step for step in plan("wheel", _LAYOUT) if isinstance(step, Notch)]
    assert [notch.notches for notch in notches] == [1, 1, 1, -1]
    assert notches[3].at - notches[2].at > 1


def test_typing_holds_shift_for_a_capital() -> None:
    keys = [(step.key, step.down) for step in plan("type_field", _LAYOUT) if isinstance(step, Key)]
    assert keys[:4] == [("Shift", True), ("h", True), ("h", False), ("Shift", False)]
    typed = "".join(key for key, down in keys if down and len(key) == 1)
    assert typed == "hi a1."
    assert [key for key, down in keys if down and len(key) > 1] == [
        "Shift",
        "Backspace",
        "ArrowLeft",
        "Enter",
        "Tab",
    ]


def test_every_key_is_in_the_table() -> None:
    for case in _CASES:
        assert all(step.key in KEYS for step in plan(case, _LAYOUT) if isinstance(step, Key))


def test_a_case_with_no_room_says_so() -> None:
    ready = _ready()
    ready["innerWidth"] = 800
    with pytest.raises(ValueError, match="no room"):
        plan("wheel", Layout.from_ready(ready))


def test_the_input_a_page_sees_starts_at_the_first_move_inside_it() -> None:
    steps = plan("click", _LAYOUT)
    seen = inside(steps, _VIEWPORT)
    first = seen[0]
    assert isinstance(first, Move)
    assert first.at == 0
    assert first.x < _VIEWPORT[0]
    outside = len(steps) - len(seen)
    assert all(isinstance(step, Move) and step.x >= _VIEWPORT[0] for step in steps[:outside])
    assert seen[-1].at == pytest.approx(steps[-1].at - steps[outside].at)


def test_a_move_that_leaves_the_viewport_is_refused() -> None:
    steps: list[Step] = [Move(0, 10, 10), Move(0.008, 2000, 10)]
    with pytest.raises(ValueError, match="leaves the viewport"):
        inside(steps, _VIEWPORT)
    with pytest.raises(ValueError, match="no move enters"):
        inside([Move(0, 2000, 10)], _VIEWPORT)


def test_steps_are_written_and_read_back() -> None:
    for case in _CASES:
        steps = inside(plan(case, _LAYOUT), _VIEWPORT)
        written = dumps_steps(steps)
        assert read_steps(written) == [_at_tenths(step) for step in steps]


def _at_tenths(step: Step) -> Step:
    at = round(step.at, 4)
    match step:
        case Move():
            return Move(at, step.x, step.y)
        case Press():
            return Press(at, step.button, step.down)
        case Notch():
            return Notch(at, step.notches)
        case Key():
            return Key(at, step.key, step.down)


def test_a_notch_is_written_as_its_pixels() -> None:
    assert dumps_steps([Notch(0.5, -1), Key(1, "Shift", True), Press(2, Button.RIGHT, False)]) == [
        [0.5, "wheel", -100],
        [1, "keydown", "Shift"],
        [2, "up", "right"],
    ]


@pytest.mark.parametrize(
    "step",
    [
        [0, "wheel", 50],
        [0, "wheel", 0],
        [0, "keydown", "F13"],
        [0, "down", "back"],
        [0, "move", 1],
        ["0", "move", 1, 2],
        [0, "tap", "a"],
        "move",
    ],
)
def test_a_step_of_another_shape_is_refused(step: RecordValue) -> None:
    with pytest.raises(ValueError, match="no step"):
        read_steps([step])
