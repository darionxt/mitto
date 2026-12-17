"""The driver of the Recording Cases of input: it gives Chrome each case's input with SendInput, as a mouse and a keyboard
would, and writes the case's Baseline.

It runs on Windows, in a task on the desktop of whoever is logged in, where SendInput reaches the window in front, and
tools/baselines/record-input.ps1 starts it there. For each case it starts Chrome from a user data directory with the
flags of record.ps1, waits for the page's ready message, plays the case's steps at their times and waits for the page's
record. A run whose input came late, or whose page did not see each report of the mouse as it was sent, runs again. For
the typing cases, it loads a US keyboard layout in its own process, switches Chrome's window to it, and unloads it after
the last case; it checks that the layouts the session has, and the user's settings for them, are as they were.
docs/capture.md, "Recording Cases of input", says what each case does, and docs/baselines.md how to record them.

    python -m tools.capture.input_driver --out DIR --user-data-dir DIR [--case NAME ...]
"""

import argparse
import json
import logging
import math
import subprocess
import sys
import time
from collections.abc import Callable, Iterable, Mapping, Sequence
from dataclasses import dataclass
from itertools import zip_longest
from pathlib import Path
from typing import Final, Protocol, cast

from tools.capture.input_form import InputBaseline, dumps_input_baseline, input_normal_form, is_one_place
from tools.capture.input_gestures import (
    KEYS,
    WHEEL_PIXELS,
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
)
from tools.capture.input_page import CALIBRATION, INPUT_CASES, INPUT_DIRECTORY, InputCase, posted_body, read_posted
from tools.capture.probe import RecordValue
from tools.capture.recording import SCRIPT
from tools.capture.server import CaptureServer

__all__ = [
    "RESULT_NAME",
    "WINDOWS_INPUT_SETTINGS",
    "WINDOW_POSITION",
    "WINDOW_SIZE",
    "ChromeStuckError",
    "Desktop",
    "Typing",
    "chosen_cases",
    "chrome_flags",
    "keep_us_layout",
    "main",
    "origin_of",
    "physical",
    "problems",
    "stall",
    "unusual_input_settings",
    "window_change",
]

WINDOW_POSITION: Final = (40, 40)
"""Where Chrome's window goes on the screen, in device-independent pixels."""

WINDOW_SIZE: Final = (1100, 860)
"""The size of Chrome's window, in device-independent pixels, which gives the viewport of the Baselines."""

RESULT_NAME: Final = "result.json"
"""The file in which the driver says how the recording went, once it has ended."""

WINDOWS_INPUT_SETTINGS: Final[Mapping[str, int]] = {
    "double_click_ms": 500,
    "double_click_width": 4,
    "double_click_height": 4,
    "drag_width": 4,
    "drag_height": 4,
    "wheel_lines": 3,
    "keyboard_delay": 1,
    "keyboard_speed": 31,
}
"""Windows' own settings of the mouse and the keyboard, which the Persona's constants assume: a double click within
500 ms and 4 by 4 pixels, a drag from 4 pixels, 3 lines a notch, and the keyboard's delay and speed of repeat."""

_WINDOW_KEYS: Final = (
    "devicePixelRatio",
    "screenX",
    "screenY",
    "outerWidth",
    "outerHeight",
    "innerWidth",
    "innerHeight",
    "screen",
)
_LATE: Final = 0.001
_STALLED: Final = 0.05
_ATTEMPTS: Final = 6
_READY_SECONDS: Final = 60.0
_RECORD_SECONDS: Final = 30.0
_CLOSE_SECONDS: Final = 60.0
_SEED_SECONDS: Final = 360.0
_REST_SECONDS: Final = 0.5
# The layout is looked at this long before the first key, which comes 0.35 seconds after the click's release, and asked
# for again for this long.
_BEFORE_KEYS_SECONDS: Final = 0.25
_LAYOUT_SECONDS: Final = 0.1
# A MouseEvent's button, and its buttons while that one alone is down.
_BUTTONS: Final = {Button.LEFT: (0, 1), Button.MIDDLE: (1, 4), Button.RIGHT: (2, 2)}
_DESCRIPTION: Final = "Record the Recording Cases of input with SendInput, on Windows' desktop."


def chrome_flags(user_data_dir: Path, country: str, server: CaptureServer, case: InputCase) -> list[str]:
    """The command line of a start of Chrome for a case, after the executable: record.ps1's flags, the capture server's
    and the window's place and size, then the page."""
    return [
        f"--user-data-dir={user_data_dir}",
        "--no-first-run",
        "--no-default-browser-check",
        "--lang=en-US",
        f"--variations-override-country={country}",
        *server.chrome_flags(case),
        f"--window-position={WINDOW_POSITION[0]},{WINDOW_POSITION[1]}",
        f"--window-size={WINDOW_SIZE[0]},{WINDOW_SIZE[1]}",
        server.start_url(case),
    ]


def physical(place: tuple[float, float], origin: tuple[float, float], scale: float) -> tuple[int, int]:
    """The screen's pixel of a place in the viewport, given where the viewport's corner lies on the screen in
    device-independent pixels."""
    return round((origin[0] + place[0]) * scale), round((origin[1] + place[1]) * scale)


def origin_of(record: dict[str, RecordValue]) -> tuple[float, float] | None:
    """Where the viewport's corner lies on the screen, in device-independent pixels, from the moves of a record: what
    each PointerEvent's screen and client places differ by. None if they do not agree, or there are none."""
    offsets: list[tuple[float, float]] = []
    events = record.get("events")
    for event in events if isinstance(events, list) else []:
        match event:
            case {
                "type": "pointermove",
                "listener": "window",
                "client": [int() | float() as cx, int() | float() as cy],
                "screen": [int() | float() as sx, int() | float() as sy],
            }:
                offsets.append((round(sx - cx, 4), round(sy - cy, 4)))
            case _:
                pass
    return offsets[0] if offsets and is_one_place(offsets) else None


def problems(record: Mapping[str, RecordValue], seen: Sequence[Step]) -> list[str]:
    """What makes a recording unfit to be a Baseline: the typing came as composition, not as keys, or as other keys than
    were sent, as with Caps Lock on, the wheel's notches did not come one by one, or the page's reports of the mouse are
    not the ones that Chrome on Windows gives for what was sent, each with the buttons that were down.

    Those are the moves, in order, except that:

    - Chrome drops a move with no button down that stays in the whole CSS pixel of the last such move
      (RenderWidgetHostViewAura::OnMouseEvent in content/browser/renderer_host/render_widget_host_view_aura.cc). Only
      a display scale above 1 has moves that small.
    - The first report comes twice, since Chrome tells the page's view that the mouse entered it beside the move itself
      (WindowEventDispatcher::PreDispatchMouseEvent in ui/aura/window_event_dispatcher.cc), and a page gets both as
      moves.
    - Right after a press or a release, Windows may report the mouse's place once more, though it has not moved since. The
      form keeps whether it did.
    - Once a drag starts, Chrome reports the drag's own events instead, and the mouse's place at most once more, after
      the release. It starts where a frame finds the mouse far enough from the press, so how many moves came before it
      is the run's, but at least one does.
    """
    found: list[str] = []
    entries = _window_entries(record)
    if any(str(entry.get("type")).startswith("composition") for entry in entries):
        found.append("the typing came as composition, not as keys")
    elif wrong := _wrong_key(entries, seen):
        found.append(wrong)
    found += filter(
        None, (_wrong_notch(entries, seen), _wrong_report(_seen_mouse(entries), seen), _wrong_buttons(entries, seen))
    )
    return found


_MARKS: Final = {"mousedown": "a press", "mouseup": "a release", "dragstart": "a drag"}


def _window_entries(record: Mapping[str, RecordValue]) -> list[dict[str, RecordValue]]:
    events = record.get("events")
    return [
        event
        for event in (events if isinstance(events, list) else [])
        if isinstance(event, dict) and event.get("listener") == "window"
    ]


def _wrong_key(entries: Iterable[dict[str, RecordValue]], steps: Iterable[Step]) -> str:
    """The first key that the page did not get as it was sent, or nothing."""
    got = [
        (str(entry["type"]), entry.get("code"), entry.get("key"))
        for entry in entries
        if entry.get("type") in ("keydown", "keyup")
    ]
    due: list[tuple[str, RecordValue, RecordValue]] = []
    shifted = False
    for step in steps:
        if not isinstance(step, Key):
            continue
        if step.key == "Shift":
            shifted = step.down
        is_letter = len(step.key) == 1 and step.key.isalpha()
        key = step.key.upper() if shifted and is_letter else step.key
        due.append(("keydown" if step.down else "keyup", KEYS[step.key].code, key))
    pairs = enumerate(zip_longest(got, due))
    return next(
        (f"key event {index} was {came}, where {sent} was due" for index, (came, sent) in pairs if came != sent), ""
    )


def _wrong_notch(entries: Iterable[dict[str, RecordValue]], steps: Iterable[Step]) -> str:
    """The notches as the page got them, if they are not one wheel event each, as they were sent, or nothing."""
    got = [entry.get("delta") for entry in entries if entry.get("type") == "wheel"]
    due = [[0, step.notches * WHEEL_PIXELS, 0] for step in steps if isinstance(step, Notch)]
    return "" if got == due else f"the wheel's events were {got}, where {due} were due"


def _wrong_buttons(entries: Iterable[dict[str, RecordValue]], steps: Iterable[Step]) -> str:
    """The first press, release or report of the mouse that has other buttons than were sent, or nothing."""
    presses = iter([_BUTTONS[step.button] for step in steps if isinstance(step, Press) and step.down])
    button, held = None, 0
    for entry in entries:
        points = entry.get("coalesced")
        match entry.get("type"):
            case "mousedown":
                button, held = next(presses, (None, 0))
                came = entry.get("button"), entry.get("buttons")
                if came != (button, held):
                    return f"a press had button {came[0]} and buttons {came[1]}, where {button} and {held} were due"
            case "mouseup":
                held = 0
                if entry.get("button") != button:
                    return f"a release had button {entry.get('button')}, where {button} was due"
            case "dragstart":
                held = 0
            case "pointerrawupdate" if isinstance(points, list):
                for point in points:
                    buttons = point[6] if isinstance(point, list) and len(point) > 6 else None
                    if buttons != held:
                        return f"the mouse was reported with buttons {buttons}, where {held} were down"
            case _:
                pass
    return ""


def _came(got: Sequence[tuple[float, float] | str], index: int, place: tuple[float, float] | None) -> bool:
    """Whether the mouse was reported next at a place."""
    came = got[index] if index < len(got) else None
    if place is None or came is None or isinstance(came, str):
        return False
    return is_one_place([came, place])


def _seen_mouse(entries: Iterable[dict[str, RecordValue]]) -> list[tuple[float, float] | str]:
    """The places that the mouse reported, with the presses, the releases and the start of a drag between them."""
    seen: list[tuple[float, float] | str] = []
    for entry in entries:
        kind = entry.get("type")
        if isinstance(kind, str) and kind in _MARKS:
            seen.append(_MARKS[kind])
        points = entry.get("coalesced")
        # A pointerrawupdate's coalesced events are the reports it stands for.
        for point in points if kind == "pointerrawupdate" and isinstance(points, list) else []:
            match point:
                case [int() | float() as x, int() | float() as y, *_]:
                    seen.append((float(x), float(y)))
                case _:
                    pass
    return seen


def _wrong_report(got: Sequence[tuple[float, float] | str], steps: Sequence[Step]) -> str:
    """The first report of the mouse that was not due, or a due one that did not come, or nothing. problems says which
    are due."""
    index = 0
    held = False
    held_moves = 0
    place: tuple[float, float] | None = None
    last_plain: tuple[int, int] | None = None

    def wrong(due: object) -> str:
        reports = sum(not isinstance(item, str) for item in got[:index])
        came = got[index] if index < len(got) else "nothing"
        return f"after {reports} reports of the mouse, {came} came where {due} was due"

    for step in steps:
        dragging = index < len(got) and got[index] == "a drag"
        match step:
            case Move():
                first = place is None
                place = (float(step.x), float(step.y))
                if dragging:
                    if not held_moves:
                        return wrong(place)
                    continue
                pixel = (math.floor(step.x), math.floor(step.y))
                if not held:
                    if pixel == last_plain:
                        continue
                    last_plain = pixel
                for _ in range(2 if first else 1):
                    if not _came(got, index, place):
                        return wrong(place)
                    index += 1
                held_moves += held
            case Press():
                held = step.down
                held_moves = 0
                if dragging:
                    # No mouseup comes after a drag.
                    index += 1
                else:
                    due = "a press" if held else "a release"
                    if list(got[index : index + 1]) != [due]:
                        return wrong(due)
                    index += 1
                if _came(got, index, place):
                    index += 1
                    if not held and place is not None:
                        last_plain = (math.floor(place[0]), math.floor(place[1]))
            case _:
                pass
    return "" if index == len(got) else wrong("nothing")


def window_change(before: Mapping[str, RecordValue], now: RecordValue) -> str:
    """What of the window and the display is not as the page measured it before, or nothing. Chrome may lay out a bar
    above the page after it has loaded, which moves the viewport and makes it less high."""
    if not isinstance(now, dict):
        return "the page did not measure it"
    changes = ((key, before.get(key), now.get(key)) for key in _WINDOW_KEYS)
    return ", ".join(f"{key} {value}, was {was}" for key, was, value in changes if value != was)


class ChromeStuckError(RuntimeError):
    """Chrome did not close, so that no other start of it can begin."""


class Typing(Protocol):
    """What the driver asks of the keyboard layouts of a window on Windows' desktop."""

    def use_us_layout(self, window: int, seconds: float = ...) -> bool: ...
    def has_us_layout(self, window: int) -> bool: ...
    def composes(self, window: int) -> bool: ...
    def typing_state(self, window: int) -> str: ...


class Desktop(Typing, Protocol):
    """What the driver does on Windows' desktop."""

    def move(self, x: int, y: int) -> None: ...
    def check_aim(self) -> None: ...
    def press(self, button: Button, down: bool) -> None: ...
    def wheel(self, notches: int) -> None: ...
    def key(self, name: str, down: bool) -> None: ...
    def window_of(self, process_id: int, title: str) -> int | None: ...
    def foreground(self, window: int) -> bool: ...
    def close(self, process_id: int) -> None: ...
    def screen(self) -> tuple[int, int]: ...
    def settings(self) -> dict[str, object]: ...
    def input_settings(self) -> dict[str, int]: ...
    def load_us_layout(self) -> None: ...
    def unload_us_layout(self) -> None: ...


@dataclass(frozen=True, slots=True)
class _Place:
    """Where the viewport lies, from the calibration start, and what its page said when it was ready."""

    origin: tuple[float, float]
    scale: float
    viewport: tuple[float, float]
    ready: dict[str, RecordValue]


def keep_us_layout(desktop: Typing, window: int) -> None:
    """Check, before the first key, that the US layout takes a window's typing as keys, now that the click has put the
    focus in the field. Ask for the layout once more if the window has another. The log says what would take the typing.

    Raises:
        RuntimeError: The window has another layout, or would compose the typing though it has the US one.
    """
    logging.info("Before the first key: %s", desktop.typing_state(window))
    if not desktop.has_us_layout(window):
        taken = desktop.use_us_layout(window, _LAYOUT_SECONDS)
        logging.info("Asked for the US layout again: %s", desktop.typing_state(window))
        if not taken:
            raise RuntimeError("the keyboard layout changed once the field had the focus, so no key was sent")
    if desktop.composes(window):
        raise RuntimeError("the typing would come as composition, not as keys, so no key was sent")


class _Driver:
    def __init__(self, desktop: Desktop, args: argparse.Namespace, out: Path) -> None:
        self._desktop = desktop
        self._chrome = Path(args.chrome)
        self._user_data_dir = Path(args.user_data_dir).resolve()
        self._country = str(args.country)
        self._out = out

    def wait_for_seed(self) -> None:
        """Start Chrome once on an empty page if the user data directory has no variations seed yet, until it has one."""
        if _has_seed(self._user_data_dir):
            return
        logging.info("Waiting for the variations seed")
        command = [str(self._chrome), *_base_flags(self._user_data_dir, self._country), "about:blank"]
        process = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            _wait_until("the variations seed", _SEED_SECONDS, lambda: _has_seed(self._user_data_dir))
        finally:
            self._close(process)
        if not _has_seed(self._user_data_dir):
            raise RuntimeError("Local State lost the variations seed when Chrome closed")

    def calibrate(self) -> _Place:
        """Find where the viewport lies on the screen, again if the window changed meanwhile, which would make every case
        unfit after it."""
        for attempt in range(1, _ATTEMPTS + 1):
            found = self._calibrate()
            if isinstance(found, _Place):
                return found
            logging.info("Calibration, attempt %d: %s", attempt, found)
        raise RuntimeError("Chrome's window did not keep its size and place in any calibration")

    def _calibrate(self) -> _Place | str:
        """Where the viewport lies, from the moves of a start that aims by the window's size, or what changed."""
        width, height = self._desktop.screen()
        self._desktop.move(width - 10, height // 2)
        with CaptureServer() as server:
            process = self._start(server, CALIBRATION)
            try:
                ready = self._ready(server, CALIBRATION)
                layout = Layout.from_ready(ready)
                guess = _guessed_origin(ready)
                self._front(process, CALIBRATION)
                late = self._play(plan(CALIBRATION.name, layout), guess, layout.scale)
                record = self._record(server, CALIBRATION)
            finally:
                self._close(process)
        if changed := window_change(ready, record.get("window")):
            return f"Chrome's window or display changed during it: {changed}"
        origin = origin_of(record)
        if origin is None:
            raise RuntimeError("the calibration's moves do not say where the viewport lies")
        logging.info(
            "Viewport at %s at scale %s, %s wide and high; late by %.4f s", origin, layout.scale, layout.viewport, late
        )
        return _Place(origin, layout.scale, layout.viewport, ready)

    def record(self, case: InputCase, place: _Place, attempt: int) -> list[str]:
        """Record a case once. Returns what made the recording unfit, or nothing once its files are written.

        What the page posted is kept either way, for an unfit recording as CASE.unfit-ATTEMPT.raw.json.
        """
        width, height = place.viewport
        self._desktop.move(*physical((width + 30, height / 2), place.origin, place.scale))
        with CaptureServer() as server:
            process = self._start(server, case)
            try:
                ready = self._ready(server, case)
                if changed := window_change(place.ready, ready):
                    return [f"Chrome's window or display is not as it was in the calibration: {changed}"]
                layout = Layout.from_ready(ready)
                steps = plan(case.name, layout)
                window = self._front(process, case)
                if case.typing and not self._desktop.use_us_layout(window):
                    return ["Chrome's window did not take the US layout"]
                if case.typing:
                    logging.info("After the switch: %s", self._desktop.typing_state(window))
                late = self._play(steps, place.origin, place.scale, lambda: keep_us_layout(self._desktop, window))
                if case.typing:
                    logging.info("After the last key: %s", self._desktop.typing_state(window))
                record = self._record(server, case)
            finally:
                self._close(process)
        directory = self._out / INPUT_DIRECTORY
        raw: dict[str, RecordValue] = {"ready": ready, "steps": dumps_steps(steps), "record": record}
        # Under this name until it proves fit, so that what made a case unfit can be looked into.
        unfit = directory / f"{case.name}.unfit-{attempt}.raw.json"
        unfit.write_text(json.dumps(raw, ensure_ascii=False), encoding="utf-8")
        seen = inside(steps, layout.viewport)
        form = input_normal_form(record)
        found = problems(record, seen)
        if changed := window_change(ready, record.get("window")):
            found.append(f"Chrome's window or display changed during it: {changed}")
        if late > _LATE:
            found.append(f"a step came {late * 1000:.1f} ms late")
        if (stalled := stall(record)) > _STALLED:
            found.append(f"the page took a press or a key {stalled * 1000:.0f} ms late")
        if found:
            return found
        baseline = InputBaseline(case.name, layout.scale, layout.viewport, tuple(seen), form)
        (directory / f"{case.name}.json").write_text(dumps_input_baseline(baseline), encoding="utf-8")
        unfit.replace(directory / f"{case.name}.raw.json")
        return []

    def _start(self, server: CaptureServer, case: InputCase) -> subprocess.Popen[bytes]:
        command = [str(self._chrome), *chrome_flags(self._user_data_dir, self._country, server, case)]
        return subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def _ready(self, server: CaptureServer, case: InputCase) -> dict[str, RecordValue]:
        if not server.wait_for_page(SCRIPT, _READY_SECONDS, done_path=case.ready_path):
            raise RuntimeError(f"the page of {case.name} did not get ready")
        return read_posted(posted_body(server.recording(SCRIPT, host=case.host), case.ready_path) or b"")

    def _record(self, server: CaptureServer, case: InputCase) -> dict[str, RecordValue]:
        if not server.wait_for_page(SCRIPT, _RECORD_SECONDS, done_path=case.record_path):
            raise RuntimeError(f"the page of {case.name} posted no record")
        return read_posted(posted_body(server.recording(SCRIPT, host=case.host), case.record_path) or b"")

    def _front(self, process: subprocess.Popen[bytes], case: InputCase) -> int:
        # The page's title is in the window's once Chrome has drawn it, which can come after the ready message.
        title = f"mitto input {case.name}"
        found: list[int] = []

        def has_window() -> bool:
            window = self._desktop.window_of(process.pid, title)
            if window is not None:
                found.append(window)
            return window is not None

        _wait_until(f"the window of {case.name}", 10, has_window)
        if not self._desktop.foreground(found[-1]):
            raise RuntimeError(f"the window of {case.name} did not come to the front")
        return found[-1]

    def _play(
        self,
        steps: Sequence[Step],
        origin: tuple[float, float],
        scale: float,
        before_keys: Callable[[], None] | None = None,
    ) -> float:
        """Send each step at its time, with a call of before_keys a moment before the first key. Returns how late the
        latest came."""
        first, *rest = steps
        if not isinstance(first, Move):
            raise ValueError("a case starts with a move")
        self._desktop.move(*physical((first.x, first.y), origin, scale))
        time.sleep(_REST_SECONDS)
        start = time.perf_counter() - first.at
        latest = 0.0
        for step in rest:
            due = start + step.at
            if isinstance(step, Key) and before_keys is not None:
                _sleep_until(due - _BEFORE_KEYS_SECONDS)
                before_keys()
                before_keys = None
            _sleep_until(due)
            latest = max(latest, time.perf_counter() - due)
            match step:
                case Move():
                    self._desktop.move(*physical((step.x, step.y), origin, scale))
                case Press():
                    self._desktop.press(step.button, step.down)
                case Notch():
                    self._desktop.wheel(step.notches)
                case Key():
                    self._desktop.key(step.key, step.down)
        return latest

    def _close(self, process: subprocess.Popen[bytes]) -> None:
        # A clean exit, as record.ps1's: a forced one counts towards Chrome's crash streak, which can cost its seed.
        deadline = time.monotonic() + _CLOSE_SECONDS
        while process.poll() is None:
            if time.monotonic() > deadline:
                raise ChromeStuckError(f"Chrome did not close within {_CLOSE_SECONDS:g} seconds")
            self._desktop.close(process.pid)
            try:
                process.wait(timeout=15)
            except subprocess.TimeoutExpired:
                continue


def _base_flags(user_data_dir: Path, country: str) -> list[str]:
    return [
        f"--user-data-dir={user_data_dir}",
        "--no-first-run",
        "--no-default-browser-check",
        "--lang=en-US",
        f"--variations-override-country={country}",
    ]


def _has_seed(user_data_dir: Path) -> bool:
    # As record.ps1's Test-SeedArrived: Chrome writes the serial number once it has stored a seed whose signature holds.
    try:
        state = cast(RecordValue, json.loads((user_data_dir / "Local State").read_text(encoding="utf-8")))
    except (OSError, ValueError):
        return False
    return isinstance(state, dict) and any(
        state.get(key) for key in ("variations_seed_serial_number", "variations_country")
    )


def _guessed_origin(ready: dict[str, RecordValue]) -> tuple[float, float]:
    # The window's frame is as wide at its left, right and bottom, and the rest of its height is above the viewport.
    match ready:
        case {
            "screenX": int() | float() as x,
            "screenY": int() | float() as y,
            "outerWidth": int() | float() as outer_width,
            "outerHeight": int() | float() as outer_height,
            "innerWidth": int() | float() as width,
            "innerHeight": int() | float() as height,
        }:
            border = (outer_width - width) / 2
            return x + border, y + outer_height - height - border
        case _:
            raise ValueError("the page's ready message has no window")


def _wait_until(what: str, seconds: float, condition: Callable[[], bool]) -> None:
    deadline = time.monotonic() + seconds
    while not condition():
        if time.monotonic() > deadline:
            raise TimeoutError(f"gave up after {seconds:g} seconds waiting for {what}")
        time.sleep(0.25)


def _sleep_until(due: float) -> None:
    # Sleeping is good to a millisecond or two, so the last of the wait spins.
    while (left := due - time.perf_counter()) > 0.003:
        time.sleep(left - 0.003)
    while time.perf_counter() < due:
        pass


def _parse(argv: Sequence[str] | None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(prog="python -m tools.capture.input_driver", description=_DESCRIPTION)
    parser.add_argument("--out", required=True, help="where the recording goes; it gets input/CASE.json")
    parser.add_argument("--user-data-dir", required=True, help="Chrome's user data directory, as record.ps1 left it")
    parser.add_argument("--chrome", default=str(Path.home() / "AppData/Local/Google/Chrome/Application/chrome.exe"))
    parser.add_argument("--country", default="us", help="the country Chrome evaluates its field trials for")
    names = [case.name for case in INPUT_CASES]
    parser.add_argument("--case", action="append", choices=names, dest="cases", help="only this case; may repeat")
    parser.add_argument(
        "--us-layout",
        action="store_true",
        help="record the typing cases too, while the whole desktop has a US keyboard layout",
    )
    return parser.parse_args(argv)


def chosen_cases(names: Iterable[str] | None, us_layout: bool) -> list[InputCase]:
    """Return the cases with these names, or all, but the typing cases only with us_layout: they change the keyboard
    layout of the whole desktop, which whoever looks after the machine decides.

    Raises:
        ValueError: A typing case is named without us_layout.
    """
    chosen = set(names or ())
    cases = [case for case in INPUT_CASES if not chosen or case.name in chosen]
    typing = ", ".join(case.name for case in cases if case.typing)
    if us_layout or not typing:
        return cases
    if chosen:
        raise ValueError(f"only --us-layout records {typing}: the whole desktop then has a US keyboard layout")
    logging.info("Left out without --us-layout: %s", typing)
    return [case for case in cases if not case.typing]


def main(argv: Sequence[str] | None = None) -> int:
    """Record the cases. Writes driver.log and, once done, result.json beside the cases' files."""
    args = _parse(argv)
    out = Path(args.out).resolve()
    directory = out / INPUT_DIRECTORY
    directory.mkdir(parents=True, exist_ok=True)
    logging.basicConfig(filename=directory / "driver.log", level=logging.INFO, format="%(asctime)s %(message)s")
    result: dict[str, RecordValue] = {"ok": False}
    try:
        if sys.platform != "win32":
            raise RuntimeError("SendInput needs Windows")
        from tools.capture.input_desktop import WindowsDesktop

        # The capture server's threads would otherwise hold a step up for as long as Python's 5 ms.
        sys.setswitchinterval(0.0005)
        with WindowsDesktop() as desktop:
            _run(_Driver(desktop, args, out), desktop, chosen_cases(args.cases, args.us_layout), result)
    except Exception as error:
        logging.exception("The recording stopped")
        result["error"] = f"{type(error).__name__}: {error}"
    # The script that waits for the result reads it as soon as a file has its name.
    written = directory / f"{RESULT_NAME}.part"
    written.write_text(json.dumps(result, indent=1) + "\n", encoding="utf-8")
    written.replace(directory / RESULT_NAME)
    logging.info("Done: %s", "ok" if result["ok"] else "failed")
    return 0 if result["ok"] else 1


def stall(record: Mapping[str, RecordValue]) -> float:
    """How long the page took, at most, to handle a press, a release or a key after it came, in seconds.

    Chrome sends selectionchange in the next frame. A page that is busy for as long as a press or a key is held sends
    it after the release instead, or once for two changes, so two recordings would differ.
    """
    latest = 0.0
    events = record.get("events")
    for event in events if isinstance(events, list) else []:
        match event:
            case {
                "listener": "window",
                "type": "pointerdown" | "pointerup" | "keydown" | "keyup",
                "time": int() | float() as time_,
                "handled": int() | float() as handled,
            }:
                latest = max(latest, (handled - time_) / 1000)
            case _:
                pass
    return latest


def unusual_input_settings(settings: Mapping[str, int]) -> list[str]:
    """Each of Windows' input settings that is not its own, as "name: value"."""
    return [
        f"{name}: {settings.get(name)}" for name, value in WINDOWS_INPUT_SETTINGS.items() if settings.get(name) != value
    ]


def _run(driver: _Driver, desktop: Desktop, cases: Sequence[InputCase], result: dict[str, RecordValue]) -> None:
    """Record the cases into result, which says how each went, and whether the US layout was loaded and unloaded and the
    session's layouts are as they were, also when the recording stops."""
    before = desktop.settings()
    outcome: dict[str, RecordValue] = {}
    result["cases"] = outcome
    result["us_layout"] = "not loaded"
    try:
        settings = desktop.input_settings()
        result["input_settings"] = dict[str, RecordValue](settings)
        if unusual := unusual_input_settings(settings):
            raise RuntimeError(f"Windows' input settings are not its own, which the Persona assumes: {unusual}")
        driver.wait_for_seed()
        desktop.check_aim()
        place = driver.calibrate()
        for case in cases:
            if case.typing and result["us_layout"] == "not loaded":
                # Only for the typing cases, which come last.
                desktop.load_us_layout()
                result["us_layout"] = "loaded"
            outcome[case.name] = _attempts(driver, case, place)
    finally:
        if result["us_layout"] == "loaded":
            try:
                desktop.unload_us_layout()
                result["us_layout"] = "unloaded"
            except OSError as error:
                result["us_layout"] = f"not unloaded: {error}"
        same = desktop.settings() == before
        result["layouts_as_before"] = same
        logging.info("US layout %s; the session's layouts and their settings as before: %s", result["us_layout"], same)
    recorded = all(isinstance(case, dict) and case.get("recorded") for case in outcome.values())
    result["ok"] = recorded and same and result["us_layout"] in {"not loaded", "unloaded"}


def _attempts(driver: _Driver, case: InputCase, place: _Place) -> dict[str, RecordValue]:
    attempts: list[RecordValue] = []
    for attempt in range(1, _ATTEMPTS + 1):
        try:
            found = driver.record(case, place, attempt)
        except ChromeStuckError:
            raise
        except (RuntimeError, TimeoutError, ValueError) as error:
            found = [f"{type(error).__name__}: {error}"]
        logging.info("%s, attempt %d: %s", case.name, attempt, "; ".join(found) or "recorded")
        attempts.append(list[RecordValue](found))
        if not found:
            break
    return {"recorded": not attempts[-1], "attempts": attempts}


if __name__ == "__main__":
    sys.exit(main())
