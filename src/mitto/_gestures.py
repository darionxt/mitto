"""What a person does with the mouse in a Page, step by step: looks where an element is, scrolls until it shows, moves the
mouse there, rests, looks whether it still is there, and presses.

A gesture is a generator of steps, which Page and AsyncPage carry out in their own way and answer. It waits for nothing
itself.
"""

import math
from collections.abc import Generator, Sequence
from dataclasses import dataclass
from typing import Final, cast

from mitto._arguments import require_type
from mitto._errors import PageError, PageInputError
from mitto._hand import Area, ButtonChange, Hand, MouseMove, Place, Screen
from mitto._input import Typist, display_place, find_button, hand_samples, pause_samples, require_seconds
from mitto._native import PageInputOutcome, PageInputPlayed, PageLocated

__all__ = ["Gesture", "Gestures", "Locate", "Play", "Target", "require_played"]

type Target = str | tuple[float, float]
"""What a gesture goes to: the first element that a selector matches, or a place in CSS pixels from the viewport's top left
corner."""

# How many CSS pixels a notch scrolls by with Windows' defaults, and how many of them a hand turns before it looks again.
_NOTCH_PIXELS: Final = 100
_MOST_NOTCHES = 10
# How often a hand turns the wheel in vain before it gives up, in a row and in all since the element was last nearer than
# ever, and how often it goes after an element that moves.
_MOST_VAIN_TURNS = 3
_MOST_SETBACKS = 8
_MOST_CHASES = 5
_MOST_SCROLL_NOTCHES = 1_000
_MOST_CLICKS = 10
# The box that a turn of the wheel scrolls keeps the turns that follow it within this time, whatever is under the mouse.
_SAME_SCROLL_SECONDS = 0.5
# What stands for the page while a gesture goes to a place, and asks where the mouse is alone.
_ANY_ELEMENT = ":root"


@dataclass(frozen=True, slots=True)
class Locate:
    """Look where the first element that `selector` matches is, and where the mouse is, once no scroll by the wheel runs."""

    selector: str


@dataclass(frozen=True, slots=True)
class Play:
    """Play the samples of an input, `after` one before if the first one's time counts from its end."""

    samples: bytes
    after: bool = False


type Gesture = Generator[Locate | Play, PageLocated | PageInputPlayed]
"""The steps of a gesture, each of which gets its result: a PageLocated for a Locate, a PageInputPlayed for a Play."""


def require_played(outcome: PageInputOutcome, message: str) -> None:
    """Return if an input has been played, or an element found, or raise why it has not.

    Raises:
        PageInputError: If no element matches a selector, or the mouse can't go where it has to.
        ValueError: If a selector is none, or an input presses a button that is down or releases one that is up.
        PageError: If the window has closed first.
    """
    match outcome:
        case PageInputOutcome.PLAYED:
            pass
        case (
            PageInputOutcome.NO_ELEMENT
            | PageInputOutcome.OUTSIDE_VIEWPORT
            | PageInputOutcome.NEEDS_POINTER
            | PageInputOutcome.COVERED
        ):
            raise PageInputError(message)
        case PageInputOutcome.BAD_SELECTOR | PageInputOutcome.BUTTON_STATE:
            raise ValueError(message)
        case PageInputOutcome.WINDOW_CLOSED:
            raise PageError(message)


class Gestures:
    """The gestures of the person at a Page: their hand on the mouse, and on the keyboard.

    Args:
        hand: The hand on the mouse.
        typist: The person who types.
        scale: The display's pixels to a CSS pixel.
    """

    def __init__(self, hand: Hand, typist: Typist, scale: float) -> None:
        self._hand = hand
        self._typist = typist
        self._scale = scale

    def click(self, target: Target, *, button: str = "left", count: int = 1, hold: float | None = None) -> Gesture:
        """Move the mouse to `target` and click it `count` times in a row.

        Raises:
            TypeError: If an argument is not of its type.
            ValueError: If `button` is no button, `count` is not from 1 to 10, or `hold` is negative or not finite.
        """
        number = find_button(button)
        require_type("count", count, int, "a whole number")
        if not 1 <= count <= _MOST_CLICKS:
            raise ValueError(f"count has to be from 1 to {_MOST_CLICKS}, not {count}")
        held = None if hold is None else require_seconds("hold", hold)
        yield from self._reach(target, presses=True)
        yield from _played(Play(hand_samples(self._hand.click(number, count, hold=held))))

    def hover(self, target: Target) -> Gesture:
        """Move the mouse to `target`."""
        yield from self._reach(target)

    def drag(self, start: Target, end: Target) -> Gesture:
        """Move the mouse to `start`, press the left button, move to `end` and let go. Both have to show at once.

        What covers `end` ends nothing, since what is dragged often does.
        """
        begin = yield from self._reach(start, presses=True)
        seen, goal, area = yield from self._place_of(end)
        press, release = self._hand.click(find_button("left"), 1)
        moves = self._hand.move(begin, goal, area, self._screen(seen))
        # A hand that has pressed starts to move after a moment, and lets go a moment after it has arrived.
        held = release.at - press.at
        moving = [MouseMove(release.at + move.at, move.place) for move in moves]
        end_of_moves = moving[-1].at if moving else release.at
        let_go = ButtonChange(end_of_moves + held, False, release.button)
        yield from _played(Play(hand_samples([press, *moving, let_go])))

    def scroll(self, notches: int, *, at: Target | None = None) -> Gesture:
        """Turn the wheel by so many notches, down, or up below 0, where the mouse is or at `at`.

        Raises:
            TypeError: If an argument is not of its type.
            ValueError: If `notches` is 0, or further than 1,000 from it.
        """
        require_type("notches", notches, int, "a whole number")
        if not 1 <= abs(notches) <= _MOST_SCROLL_NOTCHES:
            raise ValueError(f"notches has to be from 1 to {_MOST_SCROLL_NOTCHES}, or below 0, not {notches}")
        if at is not None:
            yield from self._reach(at)
        else:
            seen = yield from self._look(_ANY_ELEMENT, needs_element=False)
            page = self._screen(seen).area
            if seen.mouse not in page:
                yield from self._go(seen, self._hand.aim(page), page)
        yield from _played(Play(hand_samples(self._hand.turn(notches)), after=True))

    def type(
        self, selector: str, text: str, *, gaps: Sequence[float] | None = None, hold: float | None = None
    ) -> Gesture:
        """Type `text` into the first element that `selector` matches, and click it first if it lacks the focus.

        Raises:
            TypeError: As Typist.type_into() does.
            ValueError: As Typist.type_into() does.
        """
        played = yield Play(self._typist.type_into(selector, text, gaps=gaps, hold=hold))
        if isinstance(played, PageInputPlayed) and played.outcome is PageInputOutcome.NEEDS_POINTER:
            yield from self.click(selector)
            lead = self._hand.to_keyboard()
            played = yield Play(self._typist.type_into(selector, text, gaps=gaps, hold=hold, lead=lead), after=True)
        require_played(played.outcome, played.message)

    def _reach(
        self, target: Target, *, presses: bool = False
    ) -> Generator[Locate | Play, PageLocated | PageInputPlayed, Place]:
        """Move the mouse to `target`, scroll to it before if it does not show, and return where the mouse is then.

        A hand that `presses` next rests there first. What it has seen of an element last is then as new as it can be, also
        where a script of the page answers the mouse by moving or covering it.

        Raises:
            TypeError: If `target` is neither text nor two numbers.
            ValueError: If it is no selector, or a place too far out for a mouse.
            PageInputError: If no element matches it, the element can't be scrolled into view, moves away or is behind
                another one where the mouse is, or the place is outside the viewport.
        """
        if not isinstance(target, str):
            seen, place, _ = yield from self._place_of(target)
            yield from self._go(seen, place, None)
            if presses:
                yield from self._rest()
            return place
        chases = vain_turns = setbacks = 0
        has_rested = False
        left = nearest = math.inf
        turned_over: Area | None = None
        while True:
            seen = yield from self._look(target)
            # The mouse may have been there before, over what covers the element in that place alone. A place that the hand
            # has drawn may be one that the element does not fill, such as the corner of a round one: its middle decides.
            has_missed = seen.outcome is PageInputOutcome.COVERED and chases > 0
            if has_missed and (seen.mouse == seen.area.middle or chases == _MOST_CHASES):
                raise PageInputError(seen.message)
            if any(seen.scroll):
                before, left = left, abs(seen.scroll[0]) + abs(seen.scroll[1])
                has_stayed = left >= before
                vain_turns = vain_turns + 1 if has_stayed else 0
                # The next box may have further to go, and one that snaps can go to and fro for ever.
                if left < nearest:
                    nearest, setbacks = left, 0
                elif has_stayed:
                    setbacks += 1
                if vain_turns == _MOST_VAIN_TURNS or setbacks == _MOST_SETBACKS:
                    raise PageInputError(f"the wheel does not scroll the element that matches {target!r} into view")
                # Another box than the last one, or one that did not scroll, takes a turn of its own.
                waits = turned_over is not None and (turned_over != seen.area or has_stayed)
                yield from self._scroll_towards(seen, lead=_SAME_SCROLL_SECONDS + self._hand.look() if waits else 0.0)
                turned_over = seen.area
                has_rested = False
                continue
            if seen.outcome is PageInputOutcome.PLAYED and seen.mouse in seen.area:
                if has_rested or not presses:
                    return seen.mouse
                yield from self._rest()
                has_rested = True
                continue
            if chases == _MOST_CHASES:
                raise PageInputError(f"the element that matches {target!r} moves away from the mouse")
            # A person has to see what has moved before the hand can go there.
            lead = self._hand.look() if turned_over or chases else 0.0
            place = seen.area.middle if has_missed else self._hand.aim(seen.area)
            yield from self._go(seen, place, seen.area, lead=lead)
            has_rested = False
            chases += 1

    def _rest(self) -> Gesture:
        """Let the hand rest as before a press, from the last thing that it has done."""
        yield from _played(Play(pause_samples(self._hand.rest()), after=True))

    def _place_of(
        self, target: Target
    ) -> Generator[Locate | Play, PageLocated | PageInputPlayed, tuple[PageLocated, Place, Area | None]]:
        """Return what is seen of `target`, a place in it, and the part of an element that shows.

        Raises:
            TypeError: As _reach() does.
            ValueError: As _reach() does.
            PageInputError: If no element matches it, or it is outside the viewport.
        """
        if isinstance(target, str):
            seen = yield from self._look(target)
            if any(seen.scroll):
                raise PageInputError(f"the element that matches {target!r} is outside the viewport")
            return seen, self._hand.aim(seen.area), seen.area
        place = display_place(target, self._scale)
        seen = yield from self._look(_ANY_ELEMENT, needs_element=False)
        if place not in self._screen(seen).area:
            raise PageInputError(f"the place {target[0]},{target[1]} is outside the viewport")
        return seen, place, None

    def _look(
        self, selector: str, *, needs_element: bool = True
    ) -> Generator[Locate | Play, PageLocated | PageInputPlayed, PageLocated]:
        """Return where the first element that `selector` matches is, and the mouse.

        Raises:
            PageInputError: If no element matches it, or it can't be brought into view.
            ValueError: If it is no selector.
            PageError: If the window has closed.
        """
        seen = cast(PageLocated, (yield Locate(selector)))
        if seen.outcome is PageInputOutcome.WINDOW_CLOSED or (
            needs_element and seen.outcome is not PageInputOutcome.COVERED
        ):
            require_played(seen.outcome, seen.message)
        return seen

    def _screen(self, seen: PageLocated) -> Screen:
        width, height = seen.viewport
        return Screen(width, height, self._scale)

    def _scroll_towards(self, seen: PageLocated, *, lead: float = 0.0) -> Gesture:
        """Turn the wheel over the box that has to scroll, whose part that shows is the area that has been `seen`.

        `lead` are the seconds to wait before the first turn.
        """
        after = seen.mouse not in seen.area
        if after:
            yield from self._go(seen, self._hand.aim(seen.area), seen.area)
        dx, dy = seen.scroll
        distance = dy or dx
        notches = min(max(round(abs(distance) / (_NOTCH_PIXELS * self._scale)), 1), _MOST_NOTCHES)
        turns = self._hand.turn(notches if distance > 0 else -notches, sideways=not dy)
        yield from _played(Play(hand_samples(turns, lead=lead), after=after))

    def _go(self, seen: PageLocated, place: Place, area: Area | None, *, lead: float = 0.0) -> Gesture:
        """Move the mouse from where it has been `seen` to `place`, or from outside if it is not in the viewport."""
        screen = self._screen(seen)
        start = seen.mouse if seen.mouse in screen.area else self._hand.outside(place, screen)
        if moves := self._hand.move(start, place, area, screen):
            yield from _played(Play(hand_samples(moves, lead=lead)))


def _played(step: Play) -> Gesture:
    """Play `step`, with the errors of require_played()."""
    played = yield step
    require_played(played.outcome, played.message)
