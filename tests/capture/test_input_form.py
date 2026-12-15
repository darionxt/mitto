"""Tests of the Normal Form of a Recording Case of input, and of the Baseline file that holds it."""

import math
from collections.abc import Sequence

import pytest

from tools.capture.input_form import InputBaseline, dumps_input_baseline, input_normal_form, read_input_baseline
from tools.capture.input_gestures import Button, Key, Move, Notch, Press
from tools.capture.probe import RecordValue

type Entry = dict[str, RecordValue]

# Where the viewport lies on the screen, which the Machine decides, in two runs.
_ONE_OFFSET = (80.5, 141.5)
_ANOTHER_OFFSET = (312.0, 96.5)
_SAMPLES = [(200.0 - 7.5 * index, 195.5) for index in range(5)]


def _state(**changes: RecordValue) -> Entry:
    state: Entry = {
        "focus": "body",
        "hasFocus": True,
        "hover": ["html", "body", "#button"],
        "active": [],
        "selection": {"type": "None", "anchor": [None, 0], "focus": [None, 0], "text": ""},
        "scrollY": 0,
        "activation": [False, False],
    }
    return state | changes


def _point(
    x: float, y: float, offset: tuple[float, float], buttons: int = 0, before: tuple[float, float] | None = None
) -> RecordValue:
    """A point of getCoalescedEvents(), whose movement is the way from another place, both rounded down."""
    sx, sy = x + offset[0], y + offset[1]
    from_x, from_y = (sx, sy) if before is None else (before[0] + offset[0], before[1] + offset[1])
    moved = [math.floor(sx) - math.floor(from_x), math.floor(sy) - math.floor(from_y)]
    return [x, y, sx, sy, *moved, buttons, 0.5 if buttons else 0]


def _event(
    kind: str,
    x: float,
    y: float,
    offset: tuple[float, float],
    *,
    pointer: bool = False,
    time: float = 0,
    state: Entry | None = None,
    **more: RecordValue,
) -> Entry:
    sx, sy = x + offset[0], y + offset[1]
    if not pointer:
        # A MouseEvent's places are whole numbers, each rounded down.
        x, y, sx, sy = (math.floor(value) for value in (x, y, sx, sy))
    entry: Entry = {
        "type": kind,
        "class": "PointerEvent" if pointer else "MouseEvent",
        "target": "#button",
        "listener": "window",
        "phase": 1,
        "time": time,
        "trusted": True,
        "client": [x, y],
        "screen": [sx, sy],
        "page": [x, y],
        "offset": [x - 60, y - 175],
        "layer": [x, y],
        "movement": [1.5, 0],
        "buttons": 0,
    }
    if pointer:
        entry |= {"pointerId": 1, "coalesced": [], "predicted": []}
    entry.update(more)
    entry["state"] = state or _state()
    return entry


def _on(kind: str, element: str = "#button") -> Entry:
    return {"type": kind, "target": "#button", "listener": element, "phase": 2}


def _record(events: Sequence[Entry], end: Entry | None = None) -> Entry:
    return {"format": 1, "path": "/input/click", "before": [], "events": list(events), "end": end or _state()}


def _click(frames: Sequence[int], offset: tuple[float, float], *, time: float = 0) -> Entry:
    """A click's record, in which the mouse's reports fell into frames as given."""
    events: list[Entry] = []
    start = 0
    for index, count in enumerate(frames):
        frame = _SAMPLES[start : start + count]
        start += count
        for number, (x, y) in enumerate(frame, start - count):
            point = _point(x, y, offset, before=_SAMPLES[number - 1] if number else None)
            raw = _event("pointerrawupdate", x, y, offset, pointer=True, coalesced=[point])
            events += [raw, _on("pointerrawupdate")]
        x, y = frame[-1]
        time += 16.7
        if index == 0:
            for kind in ("pointerover", "pointerenter"):
                events += [_event(kind, x, y, offset, pointer=True, time=time), _on(kind)]
        coalesced = [_point(x, y, offset) for x, y in frame]
        events += [_event("pointermove", x, y, offset, pointer=True, time=time, coalesced=coalesced)]
        events += [_on("pointermove")]
        if index == 0:
            for kind in ("mouseover", "mouseenter"):
                events += [_event(kind, x, y, offset, time=time), _on(kind)]
        events += [_event("mousemove", x, y, offset, time=time), _on("mousemove")]
    x, y = _SAMPLES[-1]
    pressed = _state(focus="#button", active=["html", "body", "#button"], activation=[True, True])
    down = [_point(x, y, offset, 1)]
    events += [
        _event("pointerdown", x, y, offset, pointer=True, buttons=1, coalesced=down, predicted=down),
        _event("mousedown", x, y, offset, buttons=1, state=pressed),
        _event("pointerup", x, y, offset, pointer=True, state=pressed),
        _event("mouseup", x, y, offset, state=pressed),
        _event("click", x, y, offset, state=_state(focus="#button", activation=[True, True])),
    ]
    return _record(events, _state(focus="#button", activation=[True, True]))


def _events(form: Entry) -> list[Entry]:
    events = form["events"]
    assert isinstance(events, list)
    return [event for event in events if isinstance(event, dict)]


def _window(form: Entry, kind: str) -> list[Entry]:
    return [event for event in _events(form) if event["type"] == kind and event["listener"] == "window"]


def test_two_runs_whose_frames_fell_apart_have_one_form() -> None:
    one = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    another = input_normal_form(_click([1, 3, 1], _ANOTHER_OFFSET, time=5000))
    assert one == another


def test_a_run_whose_moves_took_one_frame_differs() -> None:
    # The cases' gestures take many frames, so that what the frames decide shows in every run alike.
    assert input_normal_form(_click([2, 3], _ONE_OFFSET)) != input_normal_form(_click([5], _ONE_OFFSET))


def test_the_samples_are_what_the_mouse_reported_and_raw_updates_leave_the_events() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    assert form["samples"] == [[x, y, 0] for x, y in _SAMPLES]
    assert all(event["type"] != "pointerrawupdate" for event in _events(form))


def test_a_stretch_of_moves_is_written_once_as_its_last_events() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    kinds = [(event["type"], event["listener"], event.get("repeated")) for event in _events(form)]
    assert kinds[:12] == [
        ("pointerover", "window", None),
        ("pointerover", "#button", None),
        ("pointerenter", "window", None),
        ("pointerenter", "#button", None),
        ("pointermove", "window", "<run>"),
        ("pointermove", "#button", "<run>"),
        ("mouseover", "window", None),
        ("mouseover", "#button", None),
        ("mouseenter", "window", None),
        ("mouseenter", "#button", None),
        ("mousemove", "window", "<run>"),
        ("mousemove", "#button", "<run>"),
    ]
    # Once past the crossings, the moves of the last frames are one stretch, in the order their kinds first came.
    assert kinds[12:14] == [("pointermove", "window", "<run>"), ("pointermove", "#button", "<run>")]
    assert [kind for kind, _, _ in kinds[14:]] == ["pointerdown", "mousedown", "pointerup", "mouseup", "click"]


def test_moves_that_came_where_the_mouse_rests_keep_their_places() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    first_move, last_move = _window(form, "pointermove")
    x, y = _SAMPLES[-1]
    assert first_move["client"] == first_move["page"] == first_move["offset"] == "<run>"
    assert last_move["client"] == [x, y]
    assert last_move["offset"] == [x - 60, y - 175]
    assert last_move["coalesced"] == last_move["predicted"] == "<run>"
    assert _window(form, "mousedown")[0]["client"] == [math.floor(x), math.floor(y)]


def test_a_crossing_into_an_element_hides_where_the_frame_found_the_mouse() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    for kind in ("pointerover", "pointerenter", "mouseover", "mouseenter"):
        (entry,) = _window(form, kind)
        assert entry["client"] == entry["page"] == entry["offset"] == entry["layer"] == "<run>"


def test_what_the_machine_decides_is_hidden_and_times_are_left_out() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    for entry in _events(form):
        assert "time" not in entry
        if entry["listener"] == "window":
            assert entry["screen"] == entry["movement"] == "<machine>"
    (down,) = _window(form, "pointerdown")
    x, y = _SAMPLES[-1]
    hidden = [x, y, "<machine>", "<machine>", "<machine>", "<machine>", 1, 0.5]
    assert down["coalesced"] == down["predicted"] == [hidden]


def test_the_page_s_state_shows_where_it_changed() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    changed = [(entry["type"], entry["state"]) for entry in _events(form) if "state" in entry]
    assert changed == [
        ("pointerover", _state()),
        ("mousedown", _state(focus="#button", active=["html", "body", "#button"], activation=[True, True])),
        ("click", _state(focus="#button", activation=[True, True])),
    ]
    assert form["end"] == _state(focus="#button", activation=[True, True])


_CHECKS = {
    "screen_follows_client": True,
    "movement_follows_screen": True,
    "page_follows_scroll": True,
    "scroll_goes_one_way": True,
    "moves_carry_samples": True,
}


def test_the_checks_hold_for_chrome_s_places() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    assert form["checks"] == _CHECKS


@pytest.mark.parametrize(
    ("offset", "whole", "follows"),
    [
        # Just below a whole number, where a MouseEvent's places may differ by it rounded down, or one more.
        (48.9958, 48, True),
        (48.9958, 49, True),
        (48.9958, 50, False),
        # A whole number that single precision makes less.
        (48.9999, 49, True),
        (48.9999, 47, False),
    ],
)
def test_a_mouse_event_may_round_the_viewport_s_offset_either_way(offset: float, whole: int, follows: bool) -> None:
    events = [
        _event("pointermove", 100, 100, (offset, 120), pointer=True),
        _event("mousemove", 100, 100, (whole, 120)),
    ]
    checks = input_normal_form(_record(events))["checks"]
    assert isinstance(checks, dict)
    assert checks["screen_follows_client"] is follows


def test_a_screen_that_does_not_follow_the_viewport_fails_its_check() -> None:
    record = _click([2, 1, 2], _ONE_OFFSET)
    events = record["events"]
    assert isinstance(events, list)
    events.append(_event("pointermove", 100, 100, _ANOTHER_OFFSET, pointer=True))
    assert input_normal_form(record)["checks"] == {**_CHECKS, "screen_follows_client": False}


def test_a_report_whose_movement_is_not_its_way_on_the_screen_fails_its_check() -> None:
    record = _click([2, 1, 2], _ONE_OFFSET)
    events = record["events"]
    assert isinstance(events, list)
    raw = [event for event in events if isinstance(event, dict) and event["type"] == "pointerrawupdate"]
    last = [event for event in raw if event["listener"] == "window"][-1]
    coalesced = last["coalesced"]
    assert isinstance(coalesced, list)
    point = coalesced[0]
    assert isinstance(point, list)
    point[4] = 0.5
    assert input_normal_form(record)["checks"] == {**_CHECKS, "movement_follows_screen": False}


def test_moves_that_lose_a_report_fail_their_check() -> None:
    record = _click([2, 1, 2], _ONE_OFFSET)
    events = record["events"]
    assert isinstance(events, list)
    moves = [event for event in events if isinstance(event, dict) and "coalesced" in event]
    moves = [event for event in moves if event["type"] == "pointermove"]
    moves[1]["coalesced"] = []
    assert input_normal_form(record)["checks"] == {**_CHECKS, "moves_carry_samples": False}


def test_mouse_events_alone_can_show_that_the_screen_follows_the_viewport() -> None:
    x, y = _SAMPLES[-1]
    record = _record([_event("mousemove", x, y, _ONE_OFFSET), _event("click", x, y, _ONE_OFFSET)])
    assert input_normal_form(record)["checks"] == {**_CHECKS, "moves_carry_samples": False}
    assert input_normal_form(_record([]))["checks"] == {
        **_CHECKS,
        "screen_follows_client": False,
        "moves_carry_samples": False,
    }


def _document(kind: str, state: Entry) -> Entry:
    return {"type": kind, "target": "document", "listener": "window", "phase": 1, "state": state}


def _wheel(scrolls: Sequence[Sequence[float]], offset: tuple[float, float]) -> Entry:
    """The wheel's record: a notch down for each list of the scrolls its frames gave, then scrollend."""
    x, y = 850.0, 260.0
    events: list[Entry] = []
    scrolled = 0.0
    for positions in scrolls:
        wheel = _event("wheel", x, y, offset, pointer=True, state=_state(scrollY=scrolled))
        wheel |= {"class": "WheelEvent", "delta": [0, 100, 0], "page": [x, y + scrolled], "offset": [x, y + scrolled]}
        events.append(wheel)
        for scrolled in positions:
            events.append(_document("scroll", _state(scrollY=scrolled)))
    events.append(_document("scrollend", _state(scrollY=scrolled)))
    return _record(events, _state(scrollY=scrolled))


def test_while_the_page_scrolls_how_far_it_has_got_is_hidden() -> None:
    one = input_normal_form(_wheel([[20, 60, 90], [130, 180], [230, 280, 300]], _ONE_OFFSET))
    another = input_normal_form(_wheel([[30, 80], [110, 170, 190], [260, 300]], _ANOTHER_OFFSET))
    assert one == another
    wheels = _window(one, "wheel")
    # The first one too, since it may come after the scroll's first frame.
    assert [wheel["page"] for wheel in wheels] == [[850, "<run>"]] * 3
    assert [wheel["offset"] for wheel in wheels] == [[850, "<run>"]] * 3
    assert wheels[0]["state"] == _state(scrollY="<run>")
    first, *_, last = _window(one, "scroll")
    assert "state" not in first
    # The scrolling that scrollend follows has ended where the input took it.
    assert last["state"] == _state(scrollY=300)
    assert "state" not in _window(one, "scrollend")[0]


def test_the_places_that_the_form_hides_while_the_page_scrolls_are_checked() -> None:
    assert input_normal_form(_wheel([[20, 60], [90.5, 100]], _ONE_OFFSET))["checks"] == {
        **_CHECKS,
        "moves_carry_samples": False,
    }
    back = input_normal_form(_wheel([[20, 60], [50, 100]], _ONE_OFFSET))["checks"]
    assert isinstance(back, dict)
    assert back["scroll_goes_one_way"] is False
    record = _wheel([[20, 60.5], [90, 100]], _ONE_OFFSET)
    events = record["events"]
    assert isinstance(events, list)
    wheel = [event for event in events if isinstance(event, dict) and event["type"] == "wheel"][1]
    wheel["page"] = [850, 260]
    checks = input_normal_form(record)["checks"]
    assert isinstance(checks, dict)
    assert checks["page_follows_scroll"] is False


def test_where_a_drag_started_and_how_many_reports_came_before_it_are_hidden() -> None:
    def record(*places: float) -> Entry:
        def report(kind: str, x: float, buttons: int) -> Entry:
            point = _point(x, 330, _ONE_OFFSET, buttons)
            event = _event(kind, x, 330, _ONE_OFFSET, pointer=True)
            event.update({"coalesced": [point], "buttons": buttons})
            return event

        events = [report("pointerrawupdate", 123, 0), report("pointermove", 123, 0)]
        events.append(_event("mousedown", 123, 330, _ONE_OFFSET))
        for x in places:
            events += [report("pointerrawupdate", x, 1), report("pointermove", x, 1)]
        events.append(_event("dragstart", 123, 330, _ONE_OFFSET))
        events += [report("pointerrawupdate", 530, 0), report("pointermove", 530, 0)]
        return _record(events)

    one, another = input_normal_form(record(124, 125)), input_normal_form(record(124, 125, 125.5))
    assert one == another
    assert one["samples"] == [[123, 330, 0], "<run>", [530, 330, 0]]
    assert [move["client"] for move in _window(one, "pointermove")] == [[123, 330], "<run>", [530, 330]]


def test_a_drag_never_settles() -> None:
    x, y = 530.0, 335.0
    events = [
        _event("dragstart", 123, 330, _ONE_OFFSET),
        *(_event(kind, x, y, _ONE_OFFSET) for kind in ("drag", "dragover", "drag", "dragover")),
        _event("drop", x, y, _ONE_OFFSET),
        _event("dragend", x, y, _ONE_OFFSET),
    ]
    form = input_normal_form(_record(events))
    assert [entry["client"] for entry in _events(form)] == [[123, 330], "<run>", "<run>", [x, y], [x, y]]


def test_a_drag_crosses_into_each_element_in_its_order() -> None:
    def form(*kinds: str) -> list[RecordValue]:
        events = [_event(kind, 530, 335, _ONE_OFFSET) for kind in ("dragstart", *kinds, "drop")]
        return [entry["type"] for entry in _events(input_normal_form(_record(events)))]

    once = form("drag", "dragenter", "dragover", "drag", "dragover", "drag")
    assert once == ["dragstart", "drag", "dragenter", "dragover", "drag", "drop"]
    # How often the events between came is the frames', but not that the mouse left and entered again.
    assert form("drag", "drag", "dragenter", "dragover", "drag") == once
    assert form("drag", "dragenter", "dragover", "drag", "dragleave", "dragenter", "dragover", "drag") != once


@pytest.mark.parametrize(
    "record",
    [{"format": 2, "events": [], "end": {}}, {"format": 1, "events": [{"type": 1}], "end": {}}, {"format": 1}],
)
def test_a_record_of_another_shape_is_refused(record: Entry) -> None:
    with pytest.raises(ValueError, match="listener"):
        input_normal_form(record)


def test_a_baseline_is_written_a_line_for_each_step_event_and_sample_and_read_back() -> None:
    form = input_normal_form(_click([2, 1, 2], _ONE_OFFSET))
    steps = (Move(0, 200, 195.5), Press(0.3, Button.LEFT, True), Notch(0.5, 1), Key(0.6, "a", True))
    baseline = InputBaseline("click", 2.0, (1084.0, 742.0), steps, form)
    text = dumps_input_baseline(baseline)
    assert read_input_baseline(text) == baseline
    lines = text.splitlines()
    assert lines[:5] == [
        "{",
        '"format": 1,',
        '"case": "click",',
        '"display": {"scale": 2.0, "viewport": [1084.0, 742.0]},',
        '"input": [',
    ]
    assert lines[5:9] == [
        '[0, "move", 200, 195.5],',
        '[0.3, "down", "left"],',
        '[0.5, "wheel", 100],',
        '[0.6, "keydown", "a"]',
    ]
    assert len(lines) == 5 + len(steps) + 2 + len(_events(form)) + 2 + len(_SAMPLES) + 4


def test_a_baseline_of_another_format_is_refused() -> None:
    with pytest.raises(ValueError, match="no Baseline of input"):
        read_input_baseline('{"format": 2}')
