"""How a person's hand moves a mouse, presses its buttons and turns its wheel (docs/runtime.md, "Input").

It draws where in an element the mouse goes, the way there, and every time, in the habits of the person that a Session's
Machine belongs to. It waits for nothing and knows no Page. Places are in the pixels of the display, as a mouse has them.
"""

import math
import random
from dataclasses import dataclass, field
from typing import Final, Self

from mitto._draws import deviation, habits, scattered

__all__ = ["MOUSE_PLACES", "Area", "ButtonChange", "Hand", "HandStyle", "MouseMove", "Place", "Screen", "WheelTurn"]

REPORT_SECONDS: Final = 1 / 125
"""How long after one report of an office mouse the next one comes, if it has moved."""

WHEEL_NOTCH: Final = 120
"""What Windows counts for a notch of the wheel."""

MOUSE_PLACES: Final = range(-32_768, 32_768)
"""The pixels that Windows can say the mouse is on, along either axis from the viewport's top left corner."""

# How fast people point with a mouse, in bits a second of Fitts' law: 3.7 to 4.9 in the studies that Soukoreff and
# MacKenzie compare in "Towards a standard for pointing device evaluation" (2004). All else here is mitto's choice.
_BITS_A_SECOND = 4.3
_BITS_A_SECOND_SPREAD = 0.12
# The shortest that a move takes, however near its end is.
_LEAST_MOVE_SECONDS = 0.1
_HOLD_SECONDS = 0.09
_HOLD_SPREAD = 0.15
_PAUSE_SECONDS = 0.12
_PAUSE_SPREAD = 0.25
_CLICK_GAP_SECONDS = 0.1
_CLICK_GAP_SPREAD = 0.15
_NOTCH_GAP_SECONDS = 0.07
_NOTCH_GAP_SPREAD = 0.25
_BEND_SPREAD = 0.04
_AIM_SPREAD = 0.2
# How even one person is from one time to the next.
_SPEED_NOISE = 0.1
_TIME_NOISE = 0.2
_BEND_NOISE = 0.03
# How long the hand takes from the mouse to the keyboard, as the keystroke-level model of Card, Moran and Newell has it.
_TO_KEYBOARD_SECONDS = 0.4
# How long a person takes to see what has changed before the hand moves.
_LOOK_SECONDS = 0.25

# How far a first move ends from where it was to, along its way and across it, in parts of its length. It takes a second
# one if that is more than so many CSS pixels.
_MISS_ALONG = 0.04
_MISS_ACROSS = 0.02
_LEAST_MISS = 4.0
_CORRECTION_PART = 0.3
# The hand is fastest before the middle of a move, not in it.
_EARLY_PEAK = 0.85
# A hand trembles 8 to 12 times a second, and drifts more slowly than that.
_TREMOR_HERTZ = (8.0, 12.0)
_TREMOR_PIXELS = 0.35
_DRIFT_HERTZ = (1.0, 3.0)
_DRIFT_PIXELS = 1.2
# How wide, in CSS pixels, a target is that is a place alone.
_PLACE_SIZE = 12.0
# How far outside the viewport the mouse is before it first comes in, in CSS pixels.
_OUTSIDE = (30.0, 110.0)
# The mouse comes from Chrome's bars above the page more often than from its other sides.
_FROM_ABOVE = 0.6


@dataclass(frozen=True, slots=True)
class Place:
    """A pixel of the display, from the viewport's top left corner."""

    x: int
    y: int


@dataclass(frozen=True, slots=True)
class Area:
    """A part of the viewport, in the display's pixels."""

    x: int
    y: int
    width: int
    height: int

    @property
    def middle(self) -> Place:
        return Place(self.x + self.width // 2, self.y + self.height // 2)

    def __contains__(self, place: Place) -> bool:
        return self.x <= place.x < self.x + self.width and self.y <= place.y < self.y + self.height


@dataclass(frozen=True, slots=True)
class Screen:
    """The viewport of a Page's window: its size in the display's pixels, and how many of them a CSS pixel has."""

    width: int
    height: int
    scale: float

    @property
    def area(self) -> Area:
        return Area(0, 0, self.width, self.height)


@dataclass(frozen=True, slots=True)
class MouseMove:
    """The mouse is at a place, `at` so many seconds from the start."""

    at: float
    place: Place


@dataclass(frozen=True, slots=True)
class ButtonChange:
    """A button goes down or comes up, by its MouseEvent.button."""

    at: float
    down: bool
    button: int


@dataclass(frozen=True, slots=True)
class WheelTurn:
    """The wheel turns to the right and down, as Windows counts it: 120 for a notch."""

    at: float
    dx: int
    dy: int


@dataclass(frozen=True, slots=True)
class HandStyle:
    """The habits of a person's hand on a mouse.

    Attributes:
        speed: The bits a second that it points with.
        hold: The seconds that a button stays down in a click.
        pause: The seconds between the mouse's arrival and a press.
        click_gap: The seconds from a release to the next press in a double click.
        notch_gap: The seconds from a notch of the wheel to the next one.
        bend: How far its way goes to the left of the straight one, in parts of the length, or to the right below 0.
        aim: How far from the middle of a target it ends, in parts of half its size.
    """

    speed: float
    hold: float
    pause: float
    click_gap: float
    notch_gap: float
    bend: float
    aim: float

    @classmethod
    def draw(cls, seed: int | None) -> Self:
        """Return the style of the person at a Machine: from its seed, or at random for a Machine with none."""
        source = habits("hand", seed)
        return cls(
            speed=scattered(_BITS_A_SECOND, _BITS_A_SECOND_SPREAD, source),
            hold=scattered(_HOLD_SECONDS, _HOLD_SPREAD, source),
            pause=scattered(_PAUSE_SECONDS, _PAUSE_SPREAD, source),
            click_gap=scattered(_CLICK_GAP_SECONDS, _CLICK_GAP_SPREAD, source),
            notch_gap=scattered(_NOTCH_GAP_SECONDS, _NOTCH_GAP_SPREAD, source),
            bend=_BEND_SPREAD * deviation(source),
            aim=scattered(_AIM_SPREAD, _TIME_NOISE, source),
        )


@dataclass(frozen=True, slots=True)
class _Shake:
    """What a hand adds to a move across one axis: a slow drift and a tremor, in CSS pixels."""

    waves: tuple[tuple[float, float, float], ...]

    @classmethod
    def draw(cls, source: random.Random) -> Self:
        def wave(hertz: tuple[float, float], pixels: float) -> tuple[float, float, float]:
            least, most = hertz
            frequency = least + (most - least) * source.random()
            return pixels * abs(deviation(source)), 2 * math.pi * frequency, 2 * math.pi * source.random()

        return cls((wave(_DRIFT_HERTZ, _DRIFT_PIXELS), wave(_TREMOR_HERTZ, _TREMOR_PIXELS)))

    def at(self, seconds: float) -> float:
        return sum(size * math.sin(speed * seconds + phase) for size, speed, phase in self.waves)


@dataclass(frozen=True, slots=True)
class _Sweep:
    """One move of a hand between two places, from rest to rest."""

    start: tuple[float, float]
    end: tuple[float, float]
    seconds: float
    bend: float
    shakes: tuple[_Shake, _Shake]
    scale: float

    def at(self, seconds: float) -> tuple[float, float]:
        """Return where the hand is so many seconds from the start."""
        part = min(max(seconds / self.seconds, 0.0), 1.0) ** _EARLY_PEAK
        # The way of least jerk, which a hand's own is close to.
        done = part**3 * (10 - 15 * part + 6 * part**2)
        dx, dy = self.end[0] - self.start[0], self.end[1] - self.start[1]
        # Neither the bend nor the shakes move the two ends.
        aside = self.bend * math.sin(math.pi * done)
        loose = math.sin(math.pi * done) * self.scale
        across_x, across_y = self.shakes
        return (
            self.start[0] + dx * done + dy * aside + across_x.at(seconds) * loose,
            self.start[1] + dy * done - dx * aside + across_y.at(seconds) * loose,
        )


@dataclass
class Hand:
    """The hand on the mouse of a Page: works out the samples of what a caller asks for.

    Two gestures are never quite alike, whatever the Machine's seed is.

    Attributes:
        style: The person's habits.
        source: Where the rest comes from: the system's source, or another for a test.
    """

    style: HandStyle
    source: random.Random = field(default_factory=random.SystemRandom)

    def aim(self, area: Area) -> Place:
        """Draw the place in `area` that the mouse goes to."""

        def along(start: int, size: int) -> int:
            half = size / 2
            # Never on the edge, but for an area of one or two pixels.
            offset = min(max(self.style.aim * deviation(self.source), -0.9), 0.9) * half
            return min(max(math.floor(start + half + offset), start), start + size - 1)

        return Place(along(area.x, area.width), along(area.y, area.height))

    def outside(self, near: Place, screen: Screen) -> Place:
        """Draw where the mouse is before it first comes into the viewport to go to `near`."""
        least, most = _OUTSIDE
        away = round((least + (most - least) * self.source.random()) * screen.scale)
        x = round(near.x + screen.width / 4 * deviation(self.source) / 2)
        y = round(near.y + screen.height / 4 * deviation(self.source) / 2)
        x, y = min(max(x, 0), screen.width - 1), min(max(y, 0), screen.height - 1)
        side = self.source.random()
        if side < _FROM_ABOVE:
            return Place(x, -away)
        other = (side - _FROM_ABOVE) / (1 - _FROM_ABOVE)
        if other < 1 / 3:
            return Place(-away, y)
        if other < 2 / 3:
            return Place(min(screen.width + away, MOUSE_PLACES[-1]), y)
        return Place(x, min(screen.height + away, MOUSE_PLACES[-1]))

    def move(self, start: Place, end: Place, target: Area | None, screen: Screen) -> list[MouseMove]:
        """Return the reports of a mouse that goes from `start` to `end`, whose last is at `end`.

        Args:
            start: Where the mouse is.
            end: Where it goes.
            target: What it goes for, which says how careful it has to be, or None for the place alone.
            screen: What the places are on.
        """
        if start == end:
            return []
        sweeps = self._sweeps(start, end, target, screen.scale)
        stays = start in screen.area and end in screen.area
        moves: list[MouseMove] = []
        begin = 0.0
        before = start
        # A mouse has a clock of its own, which a move doesn't start.
        report = REPORT_SECONDS * (1 - self.source.random())
        for sweep in sweeps:
            while report < begin + sweep.seconds:
                x, y = sweep.at(report - begin)
                place = Place(round(x), round(y))
                if stays:
                    place = Place(min(max(place.x, 0), screen.width - 1), min(max(place.y, 0), screen.height - 1))
                # A mouse that has not moved says nothing.
                if place != before:
                    moves.append(MouseMove(report, place))
                    before = place
                report += REPORT_SECONDS
            begin += sweep.seconds
        if before != end:
            moves.append(MouseMove(report, end))
        return moves

    def click(self, button: int, count: int, *, hold: float | None = None) -> list[ButtonChange]:
        """Return `count` clicks in a row of `button` where the mouse is, the first at once.

        Args:
            button: The button's MouseEvent.button.
            count: How many clicks.
            hold: The seconds that the button stays down each time, or None to draw them.
        """
        changes: list[ButtonChange] = []
        at = 0.0
        for index in range(count):
            if index:
                at += self._around(self.style.click_gap)
            changes.append(ButtonChange(at, True, button))
            at += self._around(self.style.hold) if hold is None else hold
            changes.append(ButtonChange(at, False, button))
        return changes

    def turn(self, notches: int, *, sideways: bool = False) -> list[WheelTurn]:
        """Return the notches of a wheel that turns so many down, or up below 0, or to the right or the left."""
        step = WHEEL_NOTCH if notches > 0 else -WHEEL_NOTCH
        turns: list[WheelTurn] = []
        at = self._around(self.style.pause)
        for index in range(abs(notches)):
            if index:
                at += self._around(self.style.notch_gap)
            turns.append(WheelTurn(at, step if sideways else 0, 0 if sideways else step))
        return turns

    def rest(self) -> float:
        """Draw how long the hand rests on a target before it presses."""
        return self._around(self.style.pause)

    def to_keyboard(self) -> float:
        """Draw how long the hand takes from the mouse to the keyboard."""
        return self._around(_TO_KEYBOARD_SECONDS)

    def look(self) -> float:
        """Draw how long the person takes to see where something is now."""
        return self._around(_LOOK_SECONDS)

    def _around(self, seconds: float) -> float:
        return scattered(seconds, _TIME_NOISE, self.source)

    def _sweeps(self, start: Place, end: Place, target: Area | None, scale: float) -> list[_Sweep]:
        """Return the moves that the hand makes to `end`: one, or a second one if the first ends too far from it."""
        dx, dy = end.x - start.x, end.y - start.y
        length = math.hypot(dx, dy)
        width = min(target.width, target.height) if target else _PLACE_SIZE * scale
        bits = math.log2(length / max(width, scale) + 1)
        seconds = _LEAST_MOVE_SECONDS + bits / scattered(self.style.speed, _SPEED_NOISE, self.source)
        along, across = _MISS_ALONG * deviation(self.source), _MISS_ACROSS * deviation(self.source)
        miss = (dx * along + dy * across, dy * along - dx * across)
        if math.hypot(*miss) <= _LEAST_MISS * scale:
            return [self._sweep((start.x, start.y), (end.x, end.y), seconds, scale)]
        first = (end.x + miss[0], end.y + miss[1])
        correction = max(seconds * _CORRECTION_PART, _LEAST_MOVE_SECONDS)
        return [
            self._sweep((start.x, start.y), first, seconds - correction / 2, scale),
            self._sweep(first, (end.x, end.y), correction, scale),
        ]

    def _sweep(self, start: tuple[float, float], end: tuple[float, float], seconds: float, scale: float) -> _Sweep:
        bend = self.style.bend + _BEND_NOISE * deviation(self.source)
        return _Sweep(start, end, seconds, bend, (_Shake.draw(self.source), _Shake.draw(self.source)), scale)
