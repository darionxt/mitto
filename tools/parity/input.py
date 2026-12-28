"""The Parity Checks of input: give a Page the input that real Chrome got in a Recording Case of input, and find the gaps
between what the two pages saw.

docs/parity.md, "Input", says what a check does.
"""

import difflib
import json
from collections.abc import Callable, Iterable, Iterator, Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Final, Protocol, cast

from mitto import Machine, Session
from mitto._input import button_samples, wheel_samples
from mitto._native import PrivateSettings
from mitto._persona import WINDOWS_PERSONAS
from tools.capture import CaptureServer
from tools.capture.input_driver import problems
from tools.capture.input_form import InputBaseline, input_normal_form, read_input_baseline
from tools.capture.input_gestures import WHEEL_PIXELS, Key, Move, Notch, Press, Step
from tools.capture.input_page import INPUT_CASES, INPUT_DIRECTORY, InputCase, posted_body, read_posted
from tools.capture.probe import RecordValue
from tools.capture.recording import SCRIPT
from tools.capture.script_normal_form import RUN_PLACEHOLDER
from tools.parity.check import BaselineError
from tools.parity.gaps import KnownGapsError

__all__ = [
    "INPUT_KNOWN_GAPS_FILE_NAME",
    "PAGE_SECONDS",
    "InputGap",
    "InputRecording",
    "InputRecordingError",
    "MissingInputError",
    "ReleaseInputBaseline",
    "find_input_gaps",
    "input_differences",
    "input_machine",
    "load_input_baselines",
    "loads_input_known_gaps",
    "record_input",
    "replay",
]

INPUT_KNOWN_GAPS_FILE_NAME: Final = "input_known_gaps.json"
"""The known-gaps list of input, beside the Baselines."""

PAGE_SECONDS: Final = 120.0
"""How long a check waits for a Page to load the case's page, and then for the page to post its record, which it does
two seconds after the input's last event."""

_CASES = {case.name: case for case in INPUT_CASES}
# Common displays, smallest first, in pixels, and how much wider and taller than its viewport a window is, with room for
# the taskbar, in CSS pixels.
_DISPLAYS: Final = ((1920, 1080), (2560, 1440), (3840, 2160), (5120, 2880))
_FRAME: Final = (40, 200)
_NOTHING = "(nothing)"
_TAKEN = "taken"
_AS_SENT = "as sent"


class InputRecordingError(Exception):
    """A Page's page did not get ready, or posted no record."""


@dataclass(frozen=True, slots=True)
class ReleaseInputBaseline:
    """A Baseline of input with its Chrome Release.

    Attributes:
        release: The Chrome Release, such as "157".
        baseline: The case's input and the Normal Form of what real Chrome's page saw.
    """

    release: str
    baseline: InputBaseline


@dataclass(frozen=True, slots=True)
class InputRecording:
    """What a Page's page saw of a case's input.

    Attributes:
        record: The listener's record, or None if the Page took no input.
        refused: Why the Page took no input: the method it lacks, or the type of what it raised. None if it took it.
    """

    record: dict[str, RecordValue] | None
    refused: str | None = None


type InputRecorder = Callable[[ReleaseInputBaseline], InputRecording]
"""What gives a Page the input of a Baseline, and returns what its page saw."""


@dataclass(frozen=True, slots=True)
class InputGap:
    """One place in which what a Page's page saw of a case's input differs from a Baseline.

    Attributes:
        release: The Baseline's Chrome Release, such as "157".
        case: The Baseline's Recording Case, such as "click".
        field: Where the two differ, such as "events 12 pointerdown on window: buttons".
        baseline: The Baseline's value, or None if it has no such field.
        mitto: The Page's value, or None if it has no such field.
    """

    release: str
    case: str
    field: str
    baseline: RecordValue
    mitto: RecordValue

    def __str__(self) -> str:
        return (
            f"Chrome {self.release}, {self.case}, {self.field}\n"
            f"  Baseline: {_shown(self.baseline)}\n"
            f"  mitto:    {_shown(self.mitto)}"
        )


def _shown(value: RecordValue) -> str:
    return _NOTHING if value is None else json.dumps(value, ensure_ascii=False)


def loads_input_known_gaps(text: str) -> list[InputGap]:
    """Read a known-gaps list of input, which tools.parity.gaps.dumps_known_gaps() writes.

    Raises:
        KnownGapsError: The text is not such a list.
    """
    try:
        entries = json.loads(text)
        if not isinstance(entries, list):
            raise TypeError("it is not a list")
        return [InputGap(**entry) for entry in cast(list[dict[str, Any]], entries)]
    except (ValueError, TypeError) as error:
        raise KnownGapsError(f"not a known-gaps list of input: {error}") from error


def load_input_baselines(directory: Path) -> list[ReleaseInputBaseline]:
    """Read the Baselines of input, RELEASE/input/CASE.json under directory, by Chrome Release and in the cases' order.

    Raises:
        BaselineError: A file is not a Baseline of input, or holds a case that no recording records, or another than its
            name says.
    """
    found: list[tuple[str, int, ReleaseInputBaseline]] = []
    order = list(_CASES)
    for path in directory.glob(f"*/{INPUT_DIRECTORY}/*.json"):
        if path.name.endswith(".raw.json"):
            continue
        if path.stem not in _CASES:
            raise BaselineError(f"{path} holds an unknown Recording Case of input: {path.stem}")
        try:
            baseline = read_input_baseline(path.read_text(encoding="utf-8"))
        except ValueError as error:
            raise BaselineError(f"{path} is not a Baseline of input: {error}") from error
        if baseline.case != path.stem:
            raise BaselineError(f"{path} holds the case {baseline.case}")
        release = path.relative_to(directory).parts[0]
        found.append((release, order.index(path.stem), ReleaseInputBaseline(release, baseline)))
    return [baseline for _, _, baseline in sorted(found, key=lambda item: item[:2])]


class _Mouse(Protocol):
    def move(self, path: Sequence[tuple[float, float, float]]) -> object: ...
    def down(self, *, button: str, after: float) -> object: ...
    def up(self, *, button: str, after: float) -> object: ...
    def wheel(self, delta_x: float, delta_y: float, *, after: float) -> object: ...


class _Keyboard(Protocol):
    def down(self, key: str, *, after: float) -> object: ...
    def up(self, key: str, *, after: float) -> object: ...


class _InputPage(Protocol):
    @property
    def mouse(self) -> _Mouse: ...
    @property
    def keyboard(self) -> _Keyboard: ...


class MissingInputError(Exception):
    """The Page lacks a method that gives it a kind of input. The message names it, such as "page.mouse.move"."""


def _need(page: object, device: str, method: str) -> None:
    if not callable(getattr(getattr(page, device, None), method, None)):
        raise MissingInputError(f"page.{device}.{method}")


def replay(page: object, steps: Sequence[Step]) -> None:
    """Give a Page the input of a Baseline, as the driver gave it to Chrome.

    Each run of moves is one call with the samples and their times, in seconds from the call's start; every other step
    is a call whose `after` is the seconds since the last sample or event of the call before it, with the Persona's pixels
    for a notch of the wheel. But two clicks in a row are one input of a Page, and so are two notches, as the page counts
    clicks and goes on with a scroll by the time between them, which a busy machine would stretch between calls.

    Raises:
        MissingInputError: The Page lacks the method that the next step needs.
        NotImplementedError: The Page cannot give a kind of input.
    """
    target = cast(_InputPage, page)
    end = 0.0
    index = 0
    while index < len(steps):
        step = steps[index]
        after = round(step.at - end, 4)
        match step:
            case Move():
                moves: list[Move] = []
                while index < len(steps) and isinstance(moved := steps[index], Move):
                    moves.append(moved)
                    index += 1
                _need(page, "mouse", "move")
                target.mouse.move([(move.x, move.y, round(move.at - end, 4)) for move in moves])
                end = moves[-1].at
                continue
            case Press(down=True) | Notch() if hasattr(page, "_play") and (row := _in_a_row(steps[index:])):
                samples: list[bytes] = []
                for item in row:
                    wait = round(item.at - end, 4)
                    if isinstance(item, Notch):
                        samples.append(wheel_samples(0, item.notches * WHEEL_PIXELS, after=wait))
                    else:
                        samples.append(button_samples(item.button.value, down=item.down, after=wait))
                    end = item.at
                cast(Any, page)._play(b"".join(samples), None, after=True)
                index += len(row)
                continue
            case Press(down=True):
                _need(page, "mouse", "down")
                target.mouse.down(button=step.button.value, after=after)
            case Press():
                _need(page, "mouse", "up")
                target.mouse.up(button=step.button.value, after=after)
            case Notch():
                _need(page, "mouse", "wheel")
                target.mouse.wheel(0, step.notches * WHEEL_PIXELS, after=after)
            case Key(down=True):
                _need(page, "keyboard", "down")
                target.keyboard.down(step.key, after=after)
            case Key():
                _need(page, "keyboard", "up")
                target.keyboard.up(step.key, after=after)
        end = step.at
        index += 1


def _in_a_row(steps: Sequence[Step]) -> list[Press | Notch]:
    """Return the presses and releases, or the notches, that `steps` start with, or none if they are a single click or
    notch."""
    row: list[Press | Notch] = []
    for step in steps:
        if not isinstance(step, (Press, Notch)) or type(step) is not type(steps[0]):
            break
        row.append(step)
    return row if sum(isinstance(step, Notch) or step.down for step in row) > 1 else []


def record_input(item: ReleaseInputBaseline, play: Callable[[object, Sequence[Step]], None] = replay) -> InputRecording:
    """Give a Page on a new Session, at a new capture server, the input of a Baseline.

    The Session presents the Persona of the Baseline's Chrome Release, with a Machine drawn for the Baseline's display:
    its scale and its viewport, as the box's Chrome had them. Its Page loads the case's page, and once the page is ready
    gets the input through `play`, which is replay() for the whole of it. If the Page lacks a method for it, or says that it cannot give it, nothing waits for
    the page's record. Anything else that a method raises is a fault, and goes on to the caller.

    Raises:
        BaselineError: No Persona presents the Baseline's Chrome Release.
        InputRecordingError: The page did not get ready, or posted no record, in time.
        RequestError: The Page could not load the case's page.
        PageError: The Page ended, or did not load the case's page in time.
        NativeLibraryError: The native library cannot be used.
        OSError: The Page could not start, such as with no Page program beside the library.
    """
    baseline = item.baseline
    persona = WINDOWS_PERSONAS.get(item.release)
    if persona is None:
        raise BaselineError(f"no Persona presents Chrome {item.release}, so its Baselines cannot be checked")
    case = _CASES[baseline.case]
    machine = input_machine(baseline.scale, baseline.viewport)
    with CaptureServer() as server:
        settings = PrivateSettings(
            ignore_certificate_errors_spki_list=[server.spki_hash], host_resolver_rules=server.host_resolver_rules
        )
        url = server.start_url(case)
        with (
            Session(persona=persona, machine=machine, _settings=settings) as session,
            session._open_page(url, timeout=PAGE_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            _wait(server, case, case.ready_path, "got ready")
            try:
                play(page, baseline.steps)
            except MissingInputError as error:
                return InputRecording(None, f"no {error}")
            except NotImplementedError as error:
                return InputRecording(None, type(error).__name__)
            _wait(server, case, case.record_path, "posted its record")
        body = posted_body(server.recording(SCRIPT, host=case.host), case.record_path)
    try:
        return InputRecording(read_posted(body or b""))
    except ValueError as error:
        raise InputRecordingError(f"{case.label}: the page posted no record: {error}") from error


def input_machine(scale: float, viewport: tuple[float, float]) -> Machine:
    """A Machine with a display of a scale and a viewport, as a Baseline of input has them.

    The table may have no row with them, and a Baseline holds nothing else of the display of the machine that recorded
    it, so the display is the smallest of the common ones that holds a window around the viewport at that scale.

    Raises:
        ValueError: No common display holds such a window.
    """
    width, height = round(viewport[0]), round(viewport[1])
    try:
        return Machine.draw(scale=scale, viewport_width=width, viewport_height=height)
    except ValueError:
        pass
    for display_width, display_height in _DISPLAYS:
        if display_width / scale >= width + _FRAME[0] and display_height / scale >= height + _FRAME[1]:
            return Machine.draw(
                display_width=display_width,
                display_height=display_height,
                scale=scale,
                viewport_width=width,
                viewport_height=height,
            )
    raise ValueError(f"no common display holds a viewport of {width} by {height} at a scale of {scale:g}")


def _wait(server: CaptureServer, case: InputCase, path: str, what: str) -> None:
    if not server.wait_for_page(SCRIPT, PAGE_SECONDS, done_path=path):
        raise InputRecordingError(f"{case.label}: the page never {what} in {PAGE_SECONDS:g} seconds")


def find_input_gaps(
    baselines: Iterable[ReleaseInputBaseline], recorder: InputRecorder = record_input
) -> list[InputGap]:
    """Give a Page the input of each Baseline, and return every gap, in the order of the Baselines.

    A Page that takes no input gives one gap for the case, which names what it raised.

    Raises:
        BaselineError: No Persona presents the Chrome Release of a Baseline.
        InputRecordingError: A page did not get ready, or posted no record.
        NativeLibraryError: The native library cannot be used.
    """
    gaps: list[InputGap] = []
    for item in baselines:
        recording = recorder(item)
        if recording.record is None:
            found = [("input", _TAKEN, f"not taken: {recording.refused}")]
        else:
            found = list(input_differences(item.baseline.form, input_normal_form(recording.record)))
            # The form hides how many samples came before a drag, but the Page must have seen the input's own.
            if RUN_PLACEHOLDER in _list(item.baseline.form.get("samples")):
                found += [
                    ("samples: before the drag", _AS_SENT, wrong)
                    for wrong in problems(recording.record, item.baseline.steps)
                ]
        gaps += [InputGap(item.release, item.baseline.case, *difference) for difference in found]
    return gaps


type _Difference = tuple[str, RecordValue, RecordValue]


def input_differences(baseline: dict[str, RecordValue], page: dict[str, RecordValue]) -> Iterator[_Difference]:
    """Yield the (field, Baseline's value, Page's value) of each place where two Normal Forms of input differ.

    The events line up by their type, target, listener and phase, so that an event that one side lacks is one
    difference, and the others compare attribute by attribute. The samples compare by their number and the first that
    differs, and the checks and the page's state at the end key by key.
    """
    yield from _event_differences(_list(baseline.get("events")), _list(page.get("events")))
    yield from _sample_differences(_list(baseline.get("samples")), _list(page.get("samples")))
    for part in ("checks", "end"):
        yield from _key_differences(part, baseline.get(part), page.get(part))


def _same(one: RecordValue, other: RecordValue) -> bool:
    """Whether two values are the same JSON. To Python, true is 1 and false is 0."""
    match one, other:
        case dict(), dict():
            return one.keys() == other.keys() and all(_same(value, other[key]) for key, value in one.items())
        case list(), list():
            return len(one) == len(other) and all(_same(*pair) for pair in zip(one, other, strict=True))
        case _:
            return isinstance(one, bool) == isinstance(other, bool) and one == other


def _list(value: RecordValue) -> list[RecordValue]:
    return value if isinstance(value, list) else []


def _identity(event: RecordValue) -> tuple[RecordValue, ...]:
    if not isinstance(event, dict):
        return (event,)
    return tuple(event.get(key) for key in ("type", "target", "listener", "phase", "repeated"))


def _described(event: RecordValue) -> str:
    if not isinstance(event, dict):
        return json.dumps(event)
    repeated = " repeated" if "repeated" in event else ""
    return f"{event.get('type')}{repeated} at {event.get('target')} on {event.get('listener')}"


def _event_differences(baseline: list[RecordValue], page: list[RecordValue]) -> Iterator[_Difference]:
    matcher = difflib.SequenceMatcher(None, [_identity(e) for e in baseline], [_identity(e) for e in page], False)
    for tag, start, end, page_start, page_end in matcher.get_opcodes():
        if tag == "equal":
            for index, page_index in zip(range(start, end), range(page_start, page_end), strict=True):
                field = f"events {index} {_described(baseline[index])}"
                yield from _key_differences(field, baseline[index], page[page_index])
            continue
        yield from (
            (f"events {index} {_described(baseline[index])}", baseline[index], None) for index in range(start, end)
        )
        # What the Page saw and Chrome's did not is named by where it comes among the Baseline's events, and by its place
        # there, so that two of one kind are two gaps.
        yield from (
            (f"events +{start}.{index - page_start} {_described(page[index])}", None, page[index])
            for index in range(page_start, page_end)
        )


def _key_differences(field: str, baseline: RecordValue, page: RecordValue) -> Iterator[_Difference]:
    if _same(baseline, page):
        return
    if not isinstance(baseline, dict) or not isinstance(page, dict):
        yield field, baseline, page
        return
    for key in dict.fromkeys([*baseline, *page]):
        was, is_now = baseline.get(key), page.get(key)
        if key in baseline and key in page:
            if not _same(was, is_now):
                yield f"{field}: {key}", was, is_now
        elif key in baseline:
            # None stands for the side without the attribute, so one that is null is written out.
            yield f"{field}: {key}", "null" if was is None else was, None
        else:
            yield f"{field}: {key}", None, "null" if is_now is None else is_now


def _sample_differences(baseline: list[RecordValue], page: list[RecordValue]) -> Iterator[_Difference]:
    if len(baseline) != len(page):
        yield "samples: number", len(baseline), len(page)
    first = next((index for index, pair in enumerate(zip(baseline, page, strict=False)) if not _same(*pair)), None)
    if first is not None:
        yield f"samples {first}", baseline[first], page[first]
