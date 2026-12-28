"""Tests of what a hand does with the mouse, which need no native library: src/mitto/_hand.py and src/mitto/_gestures.py."""

import itertools
import math
import random
import statistics
import struct
from collections.abc import Callable, Mapping, Sequence
from dataclasses import dataclass, field
from typing import Any

import pytest

from mitto._errors import PageError, PageInputError
from mitto._gestures import Gesture, Gestures, Locate, Play, Target
from mitto._hand import REPORT_SECONDS, Area, Hand, HandStyle, Place, Screen
from mitto._input import TypingStyle, Typist
from mitto._native import PageErrorCode, PageInputOutcome, PageInputPlayed, PageLocated

_STYLE = HandStyle(speed=4.3, hold=0.09, pause=0.12, click_gap=0.1, notch_gap=0.07, bend=0.04, aim=0.2)
_SCREEN = Screen(2400, 1600, 2.0)
_BUTTON = Area(1200, 900, 200, 64)
_OUTSIDE = Place(-1, -1)


@dataclass
class _Page:
    """A page that plays a gesture's samples at once and says where things are, in the display's pixels.

    Attributes:
        areas: Where each element is in the document, by its selector.
        height: How far the document goes down.
        mouse: Where the mouse is in the viewport.
        focused: The element that has the focus.
        covered: The elements that something covers.
        open_parts: The only part of an element that nothing covers.
        notch: How far a notch scrolls.
        snap: What the page's place is a multiple of once it has scrolled, on in the direction of the wheel.
        jumps: How far an element goes to the right behind each input that moves the mouse, one after the other.
        at_rest: What the page does while the mouse rests, one after the other.
        clicks_focus: Whether an element gets the focus from a press.
        log: What has been played: "move", "rest", "+0", "-0", "wheel 120" and "keys", with the seconds since the call began.
    """

    areas: dict[str, Area]
    height: int = 1600
    mouse: Place = _OUTSIDE
    focused: str | None = None
    covered: set[str] = field(default_factory=set[str])
    open_parts: dict[str, Area] = field(default_factory=dict[str, Area])
    notch: int = 200
    snap: int = 1
    jumps: dict[str, list[int]] = field(default_factory=dict[str, list[int]])
    at_rest: list[Callable[[], None]] = field(default_factory=list[Callable[[], None]])
    clicks_focus: bool = True
    scrolled: int = 0
    log: list[tuple[str, float]] = field(default_factory=list[tuple[str, float]])
    path: list[Place] = field(default_factory=list[Place])
    afters: list[bool] = field(default_factory=list[bool])
    closed: bool = False

    def carry_out(self, gesture: Gesture) -> None:
        try:
            step = next(gesture)
            while True:
                assert len(self.afters) < 1000
                step = gesture.send(self._locate(step.selector) if isinstance(step, Locate) else self._play(step))
        except StopIteration:
            pass

    def _locate(self, selector: str) -> PageLocated:
        def located(
            outcome: PageInputOutcome, message: str = "", area: Area | None = None, down: int = 0
        ) -> PageLocated:
            return PageLocated(
                call=1,
                error=PageErrorCode.NONE,
                outcome=outcome,
                message=message,
                viewport=(_SCREEN.width, _SCREEN.height),
                mouse=self.mouse,
                area=area or Area(0, 0, 0, 0),
                scroll=(0, down),
            )

        if self.closed:
            return located(PageInputOutcome.WINDOW_CLOSED, "Execution context was destroyed.")
        if selector == ":root":
            return located(PageInputOutcome.PLAYED, area=_SCREEN.area)
        if (area := self.areas.get(selector)) is None:
            return located(PageInputOutcome.NO_ELEMENT, f"no element matches '{selector}'")
        shown = Area(area.x, area.y - self.scrolled, area.width, area.height)
        middle = shown.y + shown.height // 2
        if not 0 <= middle < _SCREEN.height:
            most = self.height - _SCREEN.height
            down = min(max(self.scrolled + middle - _SCREEN.height // 2, 0), most) - self.scrolled
            return located(PageInputOutcome.PLAYED, area=_SCREEN.area, down=down)
        is_covered = selector in self.covered or self.mouse not in self.open_parts.get(selector, shown)
        if self.mouse in shown and is_covered:
            return located(PageInputOutcome.COVERED, "<div id=veil> covers it", shown)
        return located(PageInputOutcome.PLAYED, area=shown)

    def _play(self, step: Play) -> PageInputPlayed:
        self.afters.append(step.after)
        samples, offset, at = step.samples, 0, 0
        moved = False
        turned = 0
        while offset < len(samples):
            kind, wait = struct.unpack_from("<BI", samples, offset)
            offset += 5
            at += wait
            match kind:
                case 1:
                    self.log.append(("rest", at / 1e6))
                    if self.at_rest:
                        self.at_rest.pop(0)()
                case 16:
                    self.mouse = Place(*struct.unpack_from("<ii", samples, offset))
                    self.path.append(self.mouse)
                    self.log.append(("move", at / 1e6))
                    offset += 8
                    moved = True
                case 17 | 18:
                    self.log.append((f"{'+' if kind == 17 else '-'}{samples[offset]}", at / 1e6))
                    offset += 1
                    if kind == 17 and self.clicks_focus:
                        self.focused = next((name for name, area in self.areas.items() if self.mouse in area), None)
                case 19:
                    _, dy = struct.unpack_from("<ii", samples, offset)
                    self.log.append((f"wheel {dy}", at / 1e6))
                    self.scrolled = min(max(self.scrolled + dy * self.notch // 120, 0), self.height - _SCREEN.height)
                    turned = dy
                    offset += 9
                case 5:
                    [size] = struct.unpack_from("<I", samples, offset)
                    selector = samples[offset + 4 : offset + 4 + size].decode()
                    if self.focused != selector:
                        return self._played(PageInputOutcome.NEEDS_POINTER, f"'{selector}' doesn't have the focus")
                    self.log.append(("keys", at / 1e6))
                    break
                case _:
                    raise AssertionError(kind)
        if turned:
            self.scrolled = (self.scrolled + (self.snap - 1 if turned > 0 else 0)) // self.snap * self.snap
        if moved:
            for name, jumps in self.jumps.items():
                area = self.areas[name]
                self.areas[name] = Area(area.x + (jumps.pop(0) if jumps else 0), area.y, area.width, area.height)
        return self._played(PageInputOutcome.PLAYED)

    def _played(self, outcome: PageInputOutcome, message: str = "") -> PageInputPlayed:
        return PageInputPlayed(call=1, error=PageErrorCode.NONE, outcome=outcome, message=message)

    def names(self) -> list[str]:
        """Return what has been played, with a run of moves as one."""
        return [name for name, _ in itertools.groupby(name for name, _ in self.log)]


@pytest.fixture(params=range(5))
def hand(request: pytest.FixtureRequest) -> Hand:
    return Hand(_STYLE, random.Random(request.param))


@pytest.fixture
def gestures(hand: Hand) -> Gestures:
    return Gestures(hand, Typist(TypingStyle(gap=0.2, hold=0.1), random.Random(1)), _SCREEN.scale)


@pytest.fixture
def page() -> _Page:
    return _Page({"#button": _BUTTON})


def test_one_seed_gives_one_hand() -> None:
    assert HandStyle.draw(7) == HandStyle.draw(7)
    assert HandStyle.draw(7) != HandStyle.draw(8)
    assert HandStyle.draw(None) != HandStyle.draw(None)


def test_hands_keep_to_what_people_do() -> None:
    styles = [HandStyle.draw(seed) for seed in range(300)]
    assert 3.7 < statistics.fmean(style.speed for style in styles) < 4.9
    for style in styles:
        assert 3 < style.speed < 6
        assert 0.05 < style.hold < 0.15
        # Two presses are well within the 500 ms of Windows' double click.
        assert style.hold + style.click_gap < 0.3
        assert abs(style.bend) <= 0.1


def test_a_place_in_an_area_is_near_its_middle_and_differs(hand: Hand) -> None:
    places = [hand.aim(_BUTTON) for _ in range(500)]
    assert all(place in _BUTTON for place in places)
    assert len(set(places)) > 100
    assert statistics.fmean(place.x for place in places) == pytest.approx(1300, abs=6)
    assert statistics.fmean(place.y for place in places) == pytest.approx(932, abs=2)
    assert hand.aim(Area(5, 6, 1, 1)) == Place(5, 6)


def test_a_way_is_a_mouses(hand: Hand) -> None:
    start, end = Place(300, 200), Place(1300, 932)
    moves = hand.move(start, end, _BUTTON, _SCREEN)
    assert moves[-1].place == end
    assert all(before.place != after.place for before, after in itertools.pairwise(moves))
    # Each report comes so many of the mouse's own ticks after the one before.
    for before, after in itertools.pairwise(moves):
        ticks = (after.at - before.at) / REPORT_SECONDS
        assert ticks == pytest.approx(round(ticks), abs=1e-6)
        assert round(ticks) >= 1
    assert 0 < moves[0].at <= 10 * REPORT_SECONDS
    # Fitts' law gives 0.1 + 4.0 / 4.3 seconds, and one move is up to a third from the hand's own.
    assert 0.7 < moves[-1].at < 1.5
    lengths = [math.dist((a.place.x, a.place.y), (b.place.x, b.place.y)) for a, b in itertools.pairwise(moves)]
    # Slow at both ends, and fastest before the middle.
    assert max(lengths) > 4 * statistics.fmean(lengths[:5])
    assert max(lengths) > 4 * statistics.fmean(lengths[-5:])
    fastest = max(range(len(lengths)), key=lambda index: lengths[index])
    assert moves[fastest].at < 0.55 * moves[-1].at
    # Not straight, and never far from it.
    length = math.dist((start.x, start.y), (end.x, end.y))
    aside = [
        abs((end.x - start.x) * (move.place.y - start.y) - (end.y - start.y) * (move.place.x - start.x)) / length
        for move in moves
    ]
    assert 2 < max(aside) < 0.2 * length


def test_a_mouse_comes_from_where_windows_can_say_it_is(hand: Hand) -> None:
    wide, high = Screen(32_767, 1000, 1.0), Screen(1000, 32_767, 1.0)
    for screen in [wide, high] * 100:
        place = hand.outside(Place(500, 500), screen)
        assert place not in screen.area
        assert {place.x, place.y} <= set(range(-32_768, 32_768))


def test_no_way_is_like_another(hand: Hand) -> None:
    ways = [tuple(hand.move(Place(300, 200), Place(1300, 932), _BUTTON, _SCREEN)) for _ in range(20)]
    assert len(set(ways)) == 20


def test_a_way_within_the_viewport_stays_there(hand: Hand) -> None:
    for _ in range(50):
        moves = hand.move(Place(1200, 800), Place(2399, 0), Area(2395, 0, 5, 4), _SCREEN)
        assert all(move.place in _SCREEN.area for move in moves)


def test_a_longer_way_and_a_smaller_target_take_longer(hand: Hand) -> None:
    def seconds(end: Place, target: Area) -> float:
        ways = [hand.move(Place(100, 100), end, target, _SCREEN) for _ in range(100)]
        return statistics.fmean(way[-1].at for way in ways)

    near, far = Place(300, 100), Place(2100, 100)
    wide = Area(0, 0, 200, 200)
    assert seconds(near, wide) < seconds(far, wide) < seconds(far, Area(0, 0, 20, 20))


def test_a_click_goes_to_the_element_and_presses_there(gestures: Gestures, page: _Page) -> None:
    page.carry_out(gestures.click("#button"))
    assert page.names() == ["move", "rest", "+0", "-0"]
    assert page.mouse in _BUTTON
    # From outside the viewport.
    assert page.path[0] not in _SCREEN.area
    [(_, rest), (_, down), (_, up)] = page.log[-3:]
    assert 0.05 < rest < 0.3
    assert down == 0
    assert 0.05 < up < 0.2
    # The rest counts from the last move, whatever looking takes, and the button stays down as long as it says.
    assert page.afters == [False, True, False]


def test_a_double_click_is_within_windows_time(gestures: Gestures, page: _Page) -> None:
    for _ in range(50):
        page.log.clear()
        page.carry_out(gestures.click("#button", count=2))
        assert page.names()[-4:] == ["+0", "-0", "+0", "-0"]
        [first, _, second, _] = [at for _, at in page.log[-4:]]
        assert second - first < 0.5


def test_a_click_has_its_button_and_hold(gestures: Gestures, page: _Page) -> None:
    page.carry_out(gestures.click("#button", button="right", hold=0.5))
    assert page.names() == ["move", "rest", "+2", "-2"]
    assert page.log[-1][1] - page.log[-2][1] == pytest.approx(0.5, abs=2e-6)


def test_a_mouse_that_is_there_only_presses(gestures: Gestures, page: _Page) -> None:
    page.mouse = Place(1300, 930)
    page.carry_out(gestures.click("#button"))
    assert page.names() == ["rest", "+0", "-0"]


def test_a_place_is_hit_exactly(gestures: Gestures, page: _Page) -> None:
    page.carry_out(gestures.click((412.5, 230)))
    assert page.mouse == Place(825, 460)
    assert page.names() == ["move", "rest", "+0", "-0"]


def test_hovering_presses_nothing(gestures: Gestures, page: _Page) -> None:
    page.carry_out(gestures.hover("#button"))
    assert page.names() == ["move"]
    assert page.mouse in _BUTTON


@pytest.mark.parametrize("y", [5000, 30_000])
def test_an_element_below_is_scrolled_to(gestures: Gestures, page: _Page, y: int) -> None:
    page.areas["#below"] = Area(400, y, 300, 60)
    page.height = 40_000
    page.carry_out(gestures.click("#below"))
    assert page.names() == ["move", "wheel 120", "move", "rest", "+0", "-0"]
    assert page.mouse in Area(400, y - page.scrolled, 300, 60)
    # And back up.
    page.log.clear()
    page.carry_out(gestures.hover("#button"))
    assert page.names() == ["wheel -120", "move"]


def test_a_box_that_keeps_the_wheel_lets_go_of_it(gestures: Gestures, page: _Page) -> None:
    page.areas["#below"], page.height, page.notch = Area(400, 9000, 300, 60), 20_000, 0
    with pytest.raises(PageInputError):
        page.carry_out(gestures.click("#below"))
    # Behind each turn that scrolled nothing comes a wait that is longer than Windows' and Chrome's 500 ms.
    turns = [at for name, at in page.log if name == "wheel 120"]
    assert len(turns) == 30
    assert turns[10] > 0.5
    assert turns[20] > 0.5


def test_an_element_that_no_wheel_brings_is_refused(gestures: Gestures, page: _Page) -> None:
    page.areas["#below"] = Area(400, 9000, 300, 60)
    page.height, page.notch = 20_000, 0
    with pytest.raises(PageInputError, match="'#below' into view"):
        page.carry_out(gestures.click("#below"))
    assert "+0" not in page.names()


def test_a_page_that_snaps_to_and_fro_is_given_up(gestures: Gestures, page: _Page) -> None:
    # Shows in neither of the places that the page stays at, 900 pixels below the one and 2,500 above the other.
    page.areas["#between"], page.height, page.snap = Area(400, 1670, 300, 60), 20_000, 3400
    with pytest.raises(PageInputError, match="'#between' into view"):
        page.carry_out(gestures.click("#between"))
    assert {"wheel 120", "wheel -120"} < set(page.names())
    assert "+0" not in page.names()


def test_a_place_that_the_element_does_not_fill_is_mended_in_its_middle(gestures: Gestures, page: _Page) -> None:
    middle = Area(1298, 930, 4, 4)
    page.open_parts["#button"] = middle
    page.carry_out(gestures.click("#button"))
    assert page.mouse in middle
    assert page.names() == ["move", "rest", "+0", "-0"]


def test_what_covers_an_element_is_named(gestures: Gestures, page: _Page) -> None:
    page.covered.add("#button")
    with pytest.raises(PageInputError, match="<div id=veil> covers it"):
        page.carry_out(gestures.click("#button"))
    assert page.names() == ["move"]


def test_an_element_that_moves_is_followed(gestures: Gestures, page: _Page) -> None:
    page.jumps = {"#button": [500, 0, -300]}
    page.carry_out(gestures.click("#button"))
    assert page.mouse in Area(1700, 900, 200, 64)
    assert page.names() == ["move", "rest", "+0", "-0"]


def test_an_element_that_moves_under_a_hand_at_rest_is_followed(gestures: Gestures, page: _Page) -> None:
    moved = Area(200, 200, 100, 40)
    page.at_rest = [lambda: page.areas.update({"#button": moved})]
    page.carry_out(gestures.click("#button"))
    assert page.mouse in moved
    assert page.names() == ["move", "rest", "move", "rest", "+0", "-0"]


@pytest.mark.parametrize("name", ["click", "drag"])
def test_what_covers_an_element_under_a_hand_at_rest_is_named(gestures: Gestures, page: _Page, name: str) -> None:
    page.areas["#bin"] = Area(200, 200, 300, 300)
    page.at_rest = [lambda: page.covered.add("#button")]
    with pytest.raises(PageInputError, match="<div id=veil> covers it"):
        page.carry_out(gestures.click("#button") if name == "click" else gestures.drag("#button", "#bin"))
    assert "+0" not in page.names()


def test_an_element_that_flees_is_given_up(gestures: Gestures) -> None:
    page = _Page({"#flees": Area(100, 100, 40, 40)}, jumps={"#flees": [60] * 100})
    with pytest.raises(PageInputError, match="moves away"):
        page.carry_out(gestures.click("#flees"))
    assert "+0" not in page.names()


def test_a_drag_holds_the_button_all_the_way(gestures: Gestures, page: _Page) -> None:
    page.areas["#bin"] = Area(200, 200, 300, 300)
    page.carry_out(gestures.drag("#button", "#bin"))
    assert page.names() == ["move", "rest", "+0", "move", "-0"]
    assert page.mouse in page.areas["#bin"]
    names = [name for name, _ in page.log]
    [down, *moves, up] = [at for _, at in page.log[names.index("+0") :]]
    # A moment after the press and before the release.
    assert moves[0] - down > 0.05
    assert up - moves[-1] > 0.05
    # All in one input, so that a caller that waits no longer leaves no button down.
    assert page.afters == [False, True, False]


def test_a_drag_to_what_does_not_show_is_refused(gestures: Gestures, page: _Page) -> None:
    page.areas["#below"], page.height = Area(400, 5000, 300, 60), 9000
    with pytest.raises(PageInputError, match="'#below' is outside the viewport"):
        page.carry_out(gestures.drag("#button", "#below"))
    assert "+0" not in page.names()


def test_the_wheel_turns_notch_by_notch(gestures: Gestures, page: _Page) -> None:
    page.height = 9000
    page.carry_out(gestures.scroll(3))
    # The mouse has to be over the page.
    assert page.names() == ["move", "wheel 120"]
    assert page.scrolled == 600
    times = [at for name, at in page.log if name == "wheel 120"]
    assert len(times) == 3
    assert all(0.02 < after - before < 0.2 for before, after in itertools.pairwise(times))
    page.log.clear()
    page.carry_out(gestures.scroll(-1, at=(100, 100)))
    assert page.names() == ["move", "wheel -120"]
    assert page.mouse == Place(200, 200)


def test_typing_clicks_what_lacks_the_focus(gestures: Gestures, page: _Page) -> None:
    page.carry_out(gestures.type("#button", "ab"))
    assert page.names() == ["move", "rest", "+0", "-0", "keys"]
    # The hand goes to the keyboard first.
    assert 0.2 < page.log[-1][1] < 0.8
    page.log.clear()
    page.carry_out(gestures.type("#button", "ab"))
    assert page.names() == ["keys"]


def test_typing_into_what_takes_no_focus_is_refused(gestures: Gestures, page: _Page) -> None:
    page.clicks_focus = False
    with pytest.raises(PageInputError, match="doesn't have the focus"):
        page.carry_out(gestures.type("#button", "ab"))
    assert "keys" not in page.names()


@pytest.mark.parametrize(
    ("name", "arguments", "options", "error"),
    [
        ("click", ["#nothing"], {}, PageInputError),
        ("click", [(1300, 10)], {}, PageInputError),
        ("click", [(-1, 10)], {}, PageInputError),
        ("click", [(math.nan, 10)], {}, ValueError),
        ("click", [(1, 2, 3)], {}, TypeError),
        ("click", [5], {}, TypeError),
        ("click", ["#button"], {"button": "back"}, ValueError),
        ("click", ["#button"], {"count": 0}, ValueError),
        ("click", ["#button"], {"count": 11}, ValueError),
        ("click", ["#button"], {"count": 1.0}, TypeError),
        ("click", ["#button"], {"hold": -1}, ValueError),
        ("scroll", [0], {}, ValueError),
        ("scroll", [1001], {}, ValueError),
        ("scroll", [1.5], {}, TypeError),
        ("type", ["#button", ""], {}, ValueError),
    ],
)
def test_wrong_arguments_are_refused_before_anything_moves(
    gestures: Gestures,
    page: _Page,
    name: str,
    arguments: Sequence[Any],
    options: Mapping[str, Any],
    error: type[Exception],
) -> None:
    gesture = getattr(gestures, name)
    with pytest.raises(error):
        page.carry_out(gesture(*arguments, **options))
    assert page.log == []


@pytest.mark.parametrize("target", ["#button", (10, 10)])
def test_a_closed_window_ends_a_gesture(gestures: Gestures, page: _Page, target: Target) -> None:
    page.closed = True
    with pytest.raises(PageError, match="destroyed"):
        page.carry_out(gestures.click(target))
