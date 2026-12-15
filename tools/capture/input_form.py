"""The Normal Form of a Recording Case of input, and the Baseline file that holds it with the case's input.

The form is the listener's record with what the Machine decides hidden as <machine>, and what changes from run to run
as <run>, so that two recordings of one Chrome Release compare equal and a Page that got the same input compares equal
to them. What a run changes is frame timing: Chrome sends moves, the wheel's scrolling and a drag's events once a frame,
so how many of them come, and where the mouse was at each, depends on when the frames fell. Each stretch of such events
is written once, as the last event of each kind in it, marked "repeated", and the places of the events that the frames
decide are hidden, while those of events that come where the mouse rests, such as a click's, are kept. What the mouse
reported, sample by sample, is kept apart, from the page's pointerrawupdate events. docs/capture.md, "Recording Cases of
input", says what the form hides, keeps and drops, and why.
"""

import json
import math
from collections.abc import Iterable, Iterator, Mapping, Sequence
from dataclasses import dataclass
from itertools import pairwise
from typing import Final, cast

from tools.capture.input_gestures import Step, dumps_steps, read_steps
from tools.capture.normal_form import MACHINE_PLACEHOLDER
from tools.capture.probe import RecordValue
from tools.capture.script_normal_form import RUN_PLACEHOLDER

__all__ = [
    "INPUT_FORMAT",
    "InputBaseline",
    "dumps_input_baseline",
    "input_normal_form",
    "is_one_place",
    "read_input_baseline",
]

INPUT_FORMAT: Final = 1
"""The format of a Baseline of input, and of the listener's record."""

type Entry = dict[str, RecordValue]

_RAW_UPDATE = "pointerrawupdate"
_MOVES = frozenset({"pointermove", "mousemove", "selectionchange"})
_SCROLLS = frozenset({"scroll"})
_DRAGS = frozenset({"drag", "dragover"})
_DRAG_BOUNDARIES = frozenset({"dragenter", "dragleave"})
_FAMILIES = (_MOVES, _SCROLLS, _DRAGS)
_BOUNDARIES = frozenset(
    {"pointerover", "pointerout", "pointerenter", "pointerleave", "mouseover", "mouseout", "mouseenter", "mouseleave"}
    | _DRAG_BOUNDARIES
)
# A drag starts where a frame finds the mouse far enough from the press, so the moves before it end there too.
_UNSETTLED = _BOUNDARIES | {"dragstart"}
# PointerEvents whose places are whole numbers, as a MouseEvent's are.
_WHOLE_POINTER_EVENTS = frozenset({"click", "auxclick", "contextmenu"})
_PLACES = ("client", "page", "offset", "layer")
_SCROLLED_PLACES = ("page", "offset", "layer")
_MACHINE_FIELDS = ("screen", "movement")
# When an event came, and when the page handled it.
_TIMES = frozenset({"time", "handled"})
# The parts of a point of getCoalescedEvents() and getPredictedEvents(): clientX, clientY, screenX, screenY, movementX,
# movementY, buttons and pressure, of which the screen's and the movement's follow the Machine.
_MACHINE_POINT_PARTS = range(2, 6)


def is_one_place(places: Iterable[tuple[float, float]]) -> bool:
    """Whether places are the same but for how Chrome rounds them, to single precision, which shows at a display scale
    such as 1.25. Those of two pixels are never this near."""
    return all(max(axis) - min(axis) < 0.01 for axis in zip(*places, strict=True))


def input_normal_form(record: Mapping[str, RecordValue]) -> dict[str, RecordValue]:
    """Return the Normal Form of the listener's record.

    It holds the events, with each stretch of those that come once a frame written once, the samples that the mouse
    reported, two checks of how the events' places relate, and the page's state at the end.

    Raises:
        ValueError: The record is not of the listener's format.
    """
    match record:
        case {"format": 1, "events": list() as events, "end": end}:
            entries = [_entry(event) for event in events]
        case _:
            raise ValueError("the record is not the input listener's")
    samples = _samples(entries)
    return {
        "events": _formed(entry for entry in entries if entry["type"] != _RAW_UPDATE),
        "samples": _formed_samples(entries),
        "checks": {
            "screen_follows_client": _screen_follows_client(entries),
            "movement_follows_screen": _movement_follows_screen(entries),
            "page_follows_scroll": _page_follows_scroll(entries),
            "scroll_goes_one_way": _scroll_goes_one_way(entries),
            "moves_carry_samples": bool(samples) and _move_points(entries) == samples,
        },
        "end": end,
    }


def _entry(value: RecordValue) -> Entry:
    if not isinstance(value, dict) or not isinstance(value.get("type"), str):
        raise ValueError(f"{value!r} is no entry of the listener's")
    return value


def _on_window(entry: Entry) -> bool:
    return entry.get("listener") == "window"


def _points(entry: Entry, key: str) -> list[list[RecordValue]]:
    points = entry.get(key)
    if not isinstance(points, list):
        return []
    return [point for point in points if isinstance(point, list)]


def _samples(entries: Iterable[Entry]) -> list[list[RecordValue]]:
    # A pointerrawupdate comes for each report of the mouse, and its coalesced events are the reports it stands for.
    samples: list[list[RecordValue]] = []
    for entry in entries:
        if entry["type"] == _RAW_UPDATE and _on_window(entry):
            samples.extend([point[0], point[1], point[6]] for point in _points(entry, "coalesced") if len(point) == 8)
    return samples


def _formed_samples(entries: Iterable[Entry]) -> list[RecordValue]:
    """The samples, with those between a press and the start of the drag it makes written as one <run>: how many come
    depends on the frame that finds the mouse far enough from the press."""
    samples: list[RecordValue] = []
    pressed = 0
    for entry in entries:
        if not _on_window(entry):
            continue
        if entry["type"] == "mousedown":
            pressed = len(samples)
        elif entry["type"] == "dragstart":
            samples[pressed:] = [RUN_PLACEHOLDER]
        else:
            samples.extend(cast(list[RecordValue], _samples([entry])))
    return samples


def _move_points(entries: Iterable[Entry]) -> list[list[RecordValue]]:
    points: list[list[RecordValue]] = []
    for entry in entries:
        if entry["type"] == "pointermove" and _on_window(entry):
            points.extend([point[0], point[1], point[6]] for point in _points(entry, "coalesced") if len(point) == 8)
    return points


def _pair(value: RecordValue) -> tuple[float, float] | None:
    match value:
        case [int() | float() as x, int() | float() as y] if not isinstance(x, bool) and not isinstance(y, bool):
            return float(x), float(y)
        case _:
            return None


def _screen_follows_client(entries: Iterable[Entry]) -> bool:
    """Whether every event's place on the screen is its place in the viewport moved by one offset.

    A PointerEvent's places are fractions, but for a click's, so it must be that offset exactly; another MouseEvent's are
    whole numbers, each rounded down, so it may be the offset rounded down or one more. An event at 0, 0 on both, as a
    drag's pointercancel is, has no place. While a drag goes on, Chrome may send an event with its two places from
    different moments, so those are left out.
    """
    exact: list[tuple[float, float]] = []
    whole: list[tuple[float, float]] = []
    for entry in entries:
        client, screen = _pair(entry.get("client")), _pair(entry.get("screen"))
        if client is None or screen is None or client == screen == (0, 0):
            continue
        if entry["type"] in _DRAGS | _DRAG_BOUNDARIES:
            continue
        offset = (round(screen[0] - client[0], 4), round(screen[1] - client[1], 4))
        if _has_fractions(entry):
            exact.append(offset)
        else:
            whole.append(offset)
    if not is_one_place(exact) or not (exact or whole):
        return False
    if exact:
        # An offset that is a whole number may be reported just below it.
        low = [math.floor(axis - 0.001) for axis in exact[0]]
        high = [math.floor(axis + 0.001) + 1 for axis in exact[0]]
    else:
        low = [min(axis) for axis in zip(*whole, strict=True)]
        high = [axis + 1 for axis in low]
    return all(low[0] <= x <= high[0] and low[1] <= y <= high[1] for x, y in whole)


def _movement_follows_screen(entries: Iterable[Entry]) -> bool:
    """Whether each report's movement is how far the mouse went on the screen since the report before, with both places
    rounded down. Only pointerrawupdate counts from the report before, pointermove and mousemove also from a press."""
    points: list[list[float]] = []
    for entry in entries:
        if entry["type"] == _RAW_UPDATE and _on_window(entry):
            for point in _points(entry, "coalesced"):
                numbers = [float(part) for part in point if isinstance(part, int | float)]
                if len(numbers) != 8:
                    return False
                points.append(numbers)
    return all(
        here[4:6] == [math.floor(here[axis]) - math.floor(before[axis]) for axis in (2, 3)]
        for before, here in pairwise(points)
    )


def _has_fractions(entry: Entry) -> bool:
    return entry.get("class") == "PointerEvent" and entry["type"] not in _WHOLE_POINTER_EVENTS


def _scroll(entry: Entry) -> float | None:
    state = entry.get("state")
    scroll = state.get("scrollY") if isinstance(state, dict) else None
    return float(scroll) if isinstance(scroll, int | float) and not isinstance(scroll, bool) else None


def _page_follows_scroll(entries: Iterable[Entry]) -> bool:
    """Whether every event's place on the page is its place in the viewport moved by how far the page has scrolled, the
    ones that the form hides too; rounded down where the event's places are whole numbers."""
    for entry in entries:
        client, page, scroll = _pair(entry.get("client")), _pair(entry.get("page")), _scroll(entry)
        if client is None or page is None or scroll is None:
            continue
        y = client[1] + scroll
        if page != (client[0], y if _has_fractions(entry) else math.floor(y)):
            return False
    return True


def _scroll_goes_one_way(entries: Iterable[Entry]) -> bool:
    """Whether the page's scroll, until each scrollend, only ever goes on in one direction, so that each place that the
    form hides lies between the ones before and after it."""
    last: float | None = None
    direction = 0
    for entry in entries:
        scroll = _scroll(entry)
        if scroll is None or not _on_window(entry):
            continue
        if last is not None and scroll != last:
            step = 1 if scroll > last else -1
            if direction not in (0, step):
                return False
            direction = step
        last = scroll
        if entry["type"] == "scrollend":
            direction = 0
    return True


def _family(entry: Entry) -> frozenset[str] | None:
    kind = entry["type"]
    return next((family for family in _FAMILIES if kind in family), None)


def _formed(entries: Iterable[Entry]) -> list[RecordValue]:
    listed = list(entries)
    formed: list[Entry] = []
    scrolling = False
    index = 0
    while index < len(listed):
        family = _family(listed[index])
        if family is None:
            entry = _hidden(listed[index])
            if entry["type"] == "scrollend" and _on_window(entry):
                scrolling = False
            if entry["type"] in _BOUNDARIES:
                # Where the mouse was as it crossed into an element is where the frame found it.
                _put(entry, _PLACES, RUN_PLACEHOLDER)
            elif scrolling or entry["type"] == "wheel":
                # A wheel event that starts to scroll the page may come after the scroll's first frame.
                _hide_scrolled(entry)
            formed.append(entry)
            index += 1
            continue
        end = index
        while end < len(listed) and _family(listed[end]) is family:
            end += 1
        following = listed[end] if end < len(listed) else None
        if family is _SCROLLS:
            scrolling = True
        before = next((entry["state"] for entry in reversed(listed[:index]) if "state" in entry), None)
        formed.extend(_stretch(listed[index:end], family, before, following, scrolling=scrolling))
        index = end
    return cast(list[RecordValue], _states_where_changed(formed))


def _stretch(
    entries: Sequence[Entry], family: frozenset[str], before: RecordValue, following: Entry | None, *, scrolling: bool
) -> Iterator[Entry]:
    """Write a stretch of events that come once a frame as the last of each kind in it, in the order they first came.

    The stretch is settled if what follows it shows that the frames have caught up with the input: moves followed by
    any event but a crossing into an element or a drag's start, or scrolling followed by scrollend. A drag's events keep coming while the
    mouse rests, so they never settle. The places of a stretch that has not settled are hidden, and so is what they
    changed: how far the page has scrolled, and the selection, if it changed from the page's state before the stretch.
    """
    last: dict[tuple[RecordValue, ...], Entry] = {}
    for entry in entries:
        last[tuple(entry.get(key) for key in ("type", "target", "listener", "phase"))] = entry
    if family is _MOVES:
        settled = following is None or following["type"] not in _UNSETTLED
    elif family is _SCROLLS:
        settled = following is not None and following["type"] == "scrollend"
    else:
        settled = False
    for entry in last.values():
        formed = {"repeated": RUN_PLACEHOLDER, **_hidden(entry)}
        if not settled:
            _put(formed, _PLACES, RUN_PLACEHOLDER)
            if family is _SCROLLS:
                _put_state(formed, "scrollY")
            elif family is _MOVES and _changes(entries, before, "selection"):
                _put_state(formed, "selection")
        if scrolling and family is not _SCROLLS:
            _hide_scrolled(formed)
        yield formed


def _changes(entries: Iterable[Entry], before: RecordValue, key: str) -> bool:
    def part(state: RecordValue) -> RecordValue:
        return state.get(key) if isinstance(state, dict) else None

    seen = part(before)
    return any(part(entry["state"]) != seen for entry in entries if "state" in entry)


def _hidden(entry: Entry) -> Entry:
    """Return a copy of an entry without its times, with what the Machine decides hidden, and with a move's coalesced and
    predicted events, which frame timing decides, hidden."""
    formed = {key: value for key, value in entry.items() if key not in _TIMES}
    _put(formed, _MACHINE_FIELDS, MACHINE_PLACEHOLDER)
    for key in ("coalesced", "predicted"):
        if key not in formed:
            continue
        if entry["type"] == "pointermove":
            formed[key] = RUN_PLACEHOLDER
        else:
            formed[key] = [_hidden_point(point) for point in _points(entry, key)]
    return formed


def _hidden_point(point: list[RecordValue]) -> RecordValue:
    return [MACHINE_PLACEHOLDER if index in _MACHINE_POINT_PARTS else part for index, part in enumerate(point)]


def _put(entry: Entry, keys: Iterable[str], placeholder: str) -> None:
    for key in keys:
        if key in entry:
            entry[key] = placeholder


def _put_state(entry: Entry, key: str) -> None:
    state = entry.get("state")
    if isinstance(state, dict) and key in state:
        entry["state"] = {**state, key: RUN_PLACEHOLDER}


def _hide_scrolled(entry: Entry) -> None:
    # While the page scrolls smoothly, how far it has got is where the frame found it. It only scrolls up and down.
    for key in _SCROLLED_PLACES:
        place = entry.get(key)
        if isinstance(place, list) and len(place) == 2:
            entry[key] = [place[0], RUN_PLACEHOLDER]
    _put_state(entry, "scrollY")


def _states_where_changed(entries: Iterable[Entry]) -> list[Entry]:
    """Keep the page's state on an entry only where it differs from the one the entry before it showed."""
    kept: list[Entry] = []
    shown: RecordValue = None
    for entry in entries:
        if "state" in entry:
            if entry["state"] == shown:
                entry = {key: value for key, value in entry.items() if key != "state"}
            else:
                shown = entry["state"]
        kept.append(entry)
    return kept


@dataclass(frozen=True, slots=True)
class InputBaseline:
    """A Baseline of a Recording Case of input: the input a page got, and the Normal Form of what it saw.

    Attributes:
        case: The case's name, such as "click".
        scale: The display's scale, the page's devicePixelRatio.
        viewport: The viewport's width and height in CSS pixels.
        steps: The input from the first move inside the viewport on, at times from it.
        form: The Normal Form of the listener's record.
    """

    case: str
    scale: float
    viewport: tuple[float, float]
    steps: tuple[Step, ...]
    form: dict[str, RecordValue]


def dumps_input_baseline(baseline: InputBaseline) -> str:
    """Write a Baseline of input as JSON's text, with each step, event and sample on a line of its own, so that two
    Baselines differ by lines."""

    def text(value: RecordValue) -> str:
        return json.dumps(value, ensure_ascii=False)

    def listed(key: str, items: Iterable[RecordValue]) -> str:
        return f'"{key}": [\n' + ",\n".join(text(item) for item in items) + "\n]"

    form = baseline.form
    parts = [
        f'"format": {INPUT_FORMAT}',
        f'"case": {text(baseline.case)}',
        f'"display": {text({"scale": baseline.scale, "viewport": list(baseline.viewport)})}',
        listed("input", dumps_steps(baseline.steps)),
        listed("events", _items(form["events"])),
        listed("samples", _items(form["samples"])),
        f'"checks": {text(form["checks"])}',
        f'"end": {text(form["end"])}',
    ]
    return "{\n" + ",\n".join(parts) + "\n}\n"


def _items(value: RecordValue) -> list[RecordValue]:
    return value if isinstance(value, list) else []


def read_input_baseline(text: str) -> InputBaseline:
    """Read what dumps_input_baseline() wrote.

    Raises:
        ValueError: The text is no Baseline of input of this format.
    """
    match cast(RecordValue, json.loads(text)):
        case {
            "format": 1,
            "case": str() as case,
            "display": {
                "scale": int() | float() as scale,
                "viewport": [int() | float() as width, int() | float() as height],
            },
            "input": steps,
            "events": list() as events,
            "samples": list() as samples,
            "checks": dict() as checks,
            "end": end,
        }:
            form: dict[str, RecordValue] = {"events": events, "samples": samples, "checks": checks, "end": end}
            return InputBaseline(case, float(scale), (float(width), float(height)), tuple(read_steps(steps)), form)
        case _:
            raise ValueError("the text is no Baseline of input")
