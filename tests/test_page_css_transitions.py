"""Tests of CSS transitions in a Page: which ones a change of style starts, turns back and ends, what they do to styles,
@starting-style, the objects that a script gets for them, and their events.

They run in the Page program that MITTO_PAGE_PROGRAM names, as tests/test_page_events.py does, but for one that needs a
Page of a Session: a native library with the Page program beside it, as tests/test_page.py does. What they hold a Page to
is what the standard says, what Blink's own code does, the web-platform-tests of CSS transitions that Chrome passes, and
for the frames in which events come what Chrome 157 gave for the same scripts. A transition whose styles a test reads is
paused, or has a step easing and lasts 100 seconds, so that no value goes by the clock.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60

# What the scripts below share.
_PRELUDE = """
  const nextFrame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const frames = async (count) => { for (let i = 0; i < count; i++) await nextFrame(); };
  const task = () => new Promise((resolve) => setTimeout(resolve));
  const read = (element, property, pseudo) => getComputedStyle(element, pseudo).getPropertyValue(property);
  // The style of a new element is there at once, so that a transition can start from it.
  const add = (style = '', parent = document.body) => {
    const div = document.createElement('div');
    div.style.cssText = style;
    parent.appendChild(div);
    read(div, 'width');
    return div;
  };
  const sheet = (text) => {
    const style = document.createElement('style');
    style.textContent = text;
    return document.head.appendChild(style).sheet;
  };
  const only = (element, options) => {
    const animations = element.getAnimations(options);
    if (animations.length !== 1) throw new Error(`${animations.length} animations`);
    return animations[0];
  };
  const properties = (element) => element.getAnimations().map((animation) => animation.transitionProperty);
  // Pauses the element's one transition at `time`.
  const pauseAt = (element, time) => {
    const transition = only(element);
    transition.pause();
    transition.currentTime = time;
    return transition;
  };
  // Keeps the events of CSS transitions that reach `target`, as "run property time pseudo-element".
  const listen = (target, log = []) => {
    for (const type of ['run', 'start', 'end', 'cancel']) {
      target.addEventListener(`transition${type}`, (event) => {
        log.push(`${type} ${event.propertyName} ${event.elapsedTime} ${event.pseudoElement}`.trim());
      });
    }
    return log;
  };
"""


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


def _evaluate(program: Path, body: str) -> Any:
    """Return what the body of an async function returns, as JSON keeps it."""
    result = subprocess.run(
        [program, "-"],
        input=f"(async () => {{ {_PRELUDE} {body} }})().then((value) => JSON.stringify(value))",
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return json.loads(result.stdout)


# What a change starts


def test_a_change_starts_a_transition(program: Path) -> None:
    """A script gets it as a CSSTransition, whose effect goes from the old value to the new one."""
    got = _evaluate(
        program,
        """
        const element = add('width: 0px; transition: width 100s steps(2, start) -10s');
        element.style.width = '100px';
        const transition = only(element);
        const { target, pseudoElement, composite } = transition.effect;
        return {
          width: read(element, 'width'),
          classes: [transition.constructor.name, Object.getPrototypeOf(CSSTransition) === Animation, `${transition}`],
          name: [transition.transitionProperty, transition.id],
          state: [transition.playState, transition.pending, transition.currentTime, transition.startTime],
          same: [transition === document.getAnimations()[0], transition.timeline === document.timeline],
          effect: [target === element, pseudoElement, composite],
          timing: transition.effect.getTiming(),
          keyframes: transition.effect.getKeyframes(),
          noConstructor: (() => { try { new CSSTransition(); } catch (e) { return e.message; } })(),
        };
        """,
    )
    assert got == {
        "width": "50px",
        "classes": ["CSSTransition", True, "[object CSSTransition]"],
        "name": ["width", ""],
        "state": ["running", True, 0, None],
        "same": [True, True],
        "effect": [True, None, "replace"],
        "timing": {
            "delay": -10000,
            "direction": "normal",
            "duration": 100000,
            "easing": "steps(2, start)",
            "endDelay": 0,
            "fill": "backwards",
            "iterationStart": 0,
            "iterations": 1,
        },
        "keyframes": [
            {"offset": 0, "computedOffset": 0, "easing": "linear", "composite": "auto", "width": "0px"},
            {"offset": 1, "computedOffset": 1, "easing": "linear", "composite": "auto", "width": "100px"},
        ],
        "noConstructor": "Failed to construct 'CSSTransition': Illegal constructor",
    }


@pytest.mark.parametrize(
    ("transition", "before", "after", "expected"),
    [
        pytest.param("all 1s", "left: 0px; width: 0px", "width: 1px; left: 1px", ["left", "width"], id="all"),
        pytest.param("1s", "opacity: 0", "opacity: 1", ["opacity"], id="all without its name"),
        pytest.param("none 1s", "width: 0px", "width: 1px", [], id="none"),
        pytest.param("width 1s", "left: 0px; width: 0px", "left: 1px; width: 1px", ["width"], id="one"),
        pytest.param(
            "margin 1s",
            "margin: 0px",
            "margin: 1px",
            ["margin-bottom", "margin-left", "margin-right", "margin-top"],
            id="a shorthand",
        ),
        pytest.param(
            "margin-inline-start 1s", "margin-left: 0px", "margin-left: 1px", ["margin-left"], id="a logical name"
        ),
        pytest.param("-webkit-transform 1s", "", "transform: scale(2)", ["transform"], id="an alias"),
        pytest.param("missing 1s, width 1s", "width: 0px", "width: 1px", ["width"], id="an unknown name"),
        pytest.param("width 1s, width 0s", "width: 0px", "width: 1px", [], id="the last of two counts"),
        pytest.param("width 0s, width 1s", "width: 0px", "width: 1px", ["width"], id="the last of two has time"),
        pytest.param(
            "all 1s, width 0s", "left: 0px; width: 0px", "left: 1px; width: 1px", ["left"], id="one out of all"
        ),
        pytest.param("width 0s 1s", "width: 0px", "width: 1px", ["width"], id="only a delay"),
        pytest.param("width 1s -1s", "width: 0px", "width: 1px", [], id="over at its start"),
        pytest.param("width 1s", "width: 1px", "width: calc(0.5px * 2)", [], id="the same value"),
        pytest.param("width 1s", "width: auto", "width: 1px", [], id="no value in between"),
        pytest.param("width 1s allow-discrete", "width: auto", "width: 1px", ["width"], id="a jump"),
        pytest.param("all 1s", "float: left", "float: right", [], id="a discrete property"),
        pytest.param("all 1s allow-discrete", "float: left", "float: right", ["float"], id="a jump of all"),
        pytest.param("display 1s", "display: block", "display: none", [], id="display"),
        pytest.param(
            "display 1s allow-discrete", "display: block", "display: none", ["display"], id="a jump of display"
        ),
        pytest.param("all 1s", "visibility: hidden", "visibility: visible", ["visibility"], id="visibility"),
        pytest.param(
            "all 1s", "transform: scale(2)", "transform: matrix(0, 0, 0, 0, 0, 0)", [], id="a matrix without inverse"
        ),
        pytest.param("all 1s", "color: red", "color: blue", ["color"], id="currentcolor stays"),
        pytest.param("all 1s", "zoom: 1; width: 9px", "zoom: 2", ["zoom"], id="a zoomed length stays"),
        pytest.param(
            "all 1s",
            "grid-template-rows: 0fr",
            "grid-template-rows: 1fr",
            ["grid-template-rows"],
            id="the tracks of a grid",
        ),
        pytest.param(
            "all 1s", "grid-template-rows: 1fr", "grid-template-rows: 1fr 1fr", [], id="another number of tracks"
        ),
        pytest.param(
            "column-rule 1s",
            "column-rule: 1px solid red",
            "column-rule: 2px dotted blue",
            ["column-rule-color", "column-rule-width"],
            id="the rule of a gap",
        ),
        pytest.param("--x 1s", "--x: a", "--x: b", [], id="a custom property"),
        pytest.param("--x 1s allow-discrete", "--x: a", "--x: b", ["--x"], id="a jump of a custom property"),
        pytest.param("--x 1s allow-discrete", "", "--x: b", ["--x"], id="a custom property that had none"),
        pytest.param("all 1s", "transition-delay: 0s", "transition-delay: 1s", [], id="the lists themselves"),
    ],
)
def test_properties_that_a_transition_is_for(
    program: Path, transition: str, before: str, after: str, expected: list[str]
) -> None:
    """What `transition` says counts for the properties whose values change, and which have values in between."""
    got = _evaluate(
        program,
        f"""
        const element = add('transition: {transition}; {before}');
        element.style.cssText += '; {after}';
        return properties(element);
        """,
    )
    assert got == expected


def test_a_change_without_a_style_before(program: Path) -> None:
    """A transition starts from a style that the element had with its box, in the document."""
    got = _evaluate(
        program,
        """
        const style = 'width: 0px; transition: width 100s';
        const change = (element) => { element.style.width = '100px'; };
        const fresh = document.createElement('div');
        fresh.style.cssText = style;
        change(fresh);
        const apart = properties(fresh);
        const hidden = add(`${style}; display: none`);
        const inHidden = add(style, add('display: none'));
        const moved = add(style);
        const shown = add(`${style}; display: none`);
        // From here on nothing may be read before all of them have changed, as that updates the styles of all.
        moved.remove();
        document.body.append(moved);
        shown.style.display = 'block';
        const unread = document.body.appendChild(document.createElement('div'));
        unread.style.cssText = style;
        const elements = [hidden, inHidden, moved, shown, unread];
        elements.forEach(change);
        return [apart, ...elements.map(properties)];
        """,
    )
    assert got == [[], [], [], [], [], []]


def test_a_transition_from_the_style_that_starts_it(program: Path) -> None:
    """The lists of the new style count, not those of the old one."""
    got = _evaluate(
        program,
        """
        const element = add('width: 0px');
        element.style.cssText = 'width: 100px; transition: width 100s steps(4, start)';
        const on = [read(element, 'width'), properties(element)];
        const other = add('width: 0px; transition: width 100s');
        other.style.cssText = 'width: 100px';
        return [on, [read(other, 'width'), properties(other)]];
        """,
    )
    assert got == [["25px", ["width"]], ["100px", []]]


def test_place_of_a_transition_in_the_cascade(program: Path) -> None:
    """It is above important rules, but none starts for what an animation has."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes grow { from { width: 7px } to { width: 7px } }');
        const important = add('width: 0px; transition: width 100s steps(2, start)');
        important.style.setProperty('width', '100px', 'important');
        const animated = add('width: 0px; animation: grow 100s paused; transition: width 100s');
        animated.style.width = '100px';
        const scripted = add('width: 0px; transition: width 100s steps(2, start)');
        scripted.style.width = '100px';
        only(scripted);
        const grow = scripted.animate({ width: ['7px', '7px'] }, 100000);
        const over = read(scripted, 'width');
        grow.cancel();
        return [
          read(important, 'width'),
          read(animated, 'width'), animated.getAnimations().map((animation) => animation.constructor.name),
          over, read(scripted, 'width'),
        ];
        """,
    )
    assert got == ["50px", "7px", ["CSSAnimation"], "7px", "50px"]


# What another change does to one that runs


def test_a_transition_that_turns_back(program: Path) -> None:
    """The way back takes as much of the duration as the way there took."""
    got = _evaluate(
        program,
        """
        const element = add('width: 0px; transition: width 100s linear');
        const log = [];
        const note = () => {
          const { effect } = only(element);
          log.push([effect.getTiming().delay, effect.getTiming().duration, ...effect.getKeyframes().map((k) => k.width)]);
        };
        element.style.width = '100px';
        note();
        pauseAt(element, 25000);
        element.style.width = '0px';
        note();
        pauseAt(element, 12500);
        element.style.width = '100px';
        note();
        // Another value is no way back.
        pauseAt(element, 0);
        element.style.width = '200px';
        note();
        const delayed = add('width: 0px; transition: width 100s linear -20s');
        delayed.style.width = '100px';
        pauseAt(delayed, 0);
        delayed.style.width = '0px';
        const { delay, duration } = only(delayed).effect.getTiming();
        pauseAt(delayed, 0);
        log.push([delay, duration, read(delayed, 'width')]);
        return log;
        """,
    )
    assert got == [
        [0, 100000, "0px", "100px"],
        [0, 25000, "25px", "0px"],
        [0, 87500, "12.5px", "100px"],
        [0, 100000, "12.5px", "200px"],
        [-4000, 20000, "16px"],
    ]


def test_what_changes_and_ends_a_transition(program: Path) -> None:
    """One that runs to a value that stays goes on as it was. Without its property, its box or its element's place it
    ends."""
    got = _evaluate(
        program,
        """
        const start = () => {
          const element = add('width: 0px; transition: width 100s steps(2, start)');
          element.style.width = '100px';
          return [element, only(element)];
        };
        const [element, transition] = start();
        element.style.cssText = 'width: 100px; transition: width 1s linear 5s; color: red';
        const stays = [only(element) === transition, transition.effect.getTiming().duration, read(element, 'width')];
        const ends = {
          property: (element) => { element.style.transitionProperty = 'height'; },
          none: (element) => { element.style.transition = 'none'; },
          'display: none': (element) => { element.style.display = 'none'; },
          'display: none around it': (element) => {
            const parent = document.body.appendChild(document.createElement('p'));
            parent.style.display = 'none';
            parent.append(element);
          },
          removed: (element) => element.remove(),
          moved: (element) => { document.body.prepend(element); },
          'no time': (element) => { element.style.cssText = 'width: 50px; transition: width 0s'; },
        };
        const ended = {};
        for (const [name, end] of Object.entries(ends)) {
          const [element, transition] = start();
          end(element);
          ended[name] = [transition.playState, element.getAnimations().length, read(element, 'width')];
        }
        return { stays, ended };
        """,
    )
    assert got == {
        "stays": [True, 100000, "50px"],
        "ended": {
            "property": ["idle", 0, "100px"],
            "none": ["idle", 0, "100px"],
            "display: none": ["idle", 0, "100px"],
            "display: none around it": ["idle", 0, "100px"],
            "removed": ["idle", 0, ""],
            "moved": ["idle", 0, "100px"],
            "no time": ["idle", 0, "50px"],
        },
    }


def test_what_a_script_does_to_a_transition(program: Path) -> None:
    """It can seek, end and cancel one. The next change starts another from what the style has then."""
    got = _evaluate(
        program,
        """
        const element = add('width: 0px; transition: width 100s linear');
        const widths = [];
        element.style.width = '100px';
        const first = pauseAt(element, 40000);
        widths.push(read(element, 'width'));
        first.finish();
        widths.push(read(element, 'width'), element.getAnimations().length);
        element.style.width = '200px';
        const second = pauseAt(element, 50000);
        widths.push(read(element, 'width'));
        second.cancel();
        widths.push(read(element, 'width'), element.getAnimations().length);
        element.style.width = '300px';
        widths.push(only(element).effect.getKeyframes()[0].width);
        only(element).effect.setKeyframes({ width: ['7px', '7px'] });
        widths.push(read(element, 'width'));
        return widths;
        """,
    )
    assert got == ["40px", "100px", 0, "150px", "200px", 0, "200px", "7px"]


# What a transition starts from and goes to


def test_inherited_values_of_a_transition(program: Path) -> None:
    """A child follows its parent's transition. One with a transition of its own goes to where the parent goes."""
    got = _evaluate(
        program,
        """
        sheet('.moves { transition: color 1000s steps(2, start) }');
        const outer = add('color: red');
        outer.className = 'moves';
        const plain = add('', add('', outer));
        const own = add('', add('', outer));
        own.className = 'moves';
        const other = add('color: black', outer);
        other.className = 'moves';
        read(other, 'color');
        outer.style.color = 'lime';
        other.style.color = '';
        return [outer, plain, own, other].map((element) => [read(element, 'color'), element.getAnimations().length]);
        """,
    )
    assert got == [["rgb(128, 128, 0)", 1], ["rgb(128, 128, 0)", 0], ["rgb(128, 128, 0)", 1], ["rgb(0, 128, 0)", 1]]


def test_keyframes_of_a_transition_from_a_transform_on_its_way(program: Path) -> None:
    """Between functions that do not match there is only a matrix, which has the percentages of the element's box."""
    got = _evaluate(
        program,
        """
        const element = add(`width: 200px; height: 200px; transform: translate(100%, 0%);
          transition: transform 100s steps(2, start)`);
        read(element, 'transform');
        element.style.transform = 'scale(3)';
        const halfway = read(element, 'transform');
        element.style.transform = 'none';
        return [halfway, only(element).effect.getKeyframes().map((keyframe) => keyframe.transform)];
        """,
    )
    assert got == ["matrix(2, 0, 0, 2, 100, 0)", ["matrix(2, 0, 0, 2, 100, 0)", "none"]]


def test_a_transition_from_and_to_an_anchor(program: Path) -> None:
    """It goes between places that layout has worked out, so that halfway is half of the pixels and of the percentage."""
    got = _evaluate(
        program,
        """
        const parent = add('position: relative; width: 400px; height: 100px');
        add('position: absolute; left: 100px; width: 50px; height: 20px; anchor-name: --a', parent);
        const change = (property, from, to) => {
          const element = add(`position: absolute; width: 10px; height: 10px; ${property}: ${from};
            transition: ${property} 100s steps(2, start)`, parent);
          const before = read(element, property);
          element.style.setProperty(property, to);
          return [before, read(element, property), properties(element)];
        };
        return [
          change('left', 'anchor(--a right)', '10%'),
          change('left', '10%', 'anchor(--a right)'),
          change('width', 'anchor-size(--a width)', '50%'),
        ];
        """,
    )
    assert got == [["150px", "95px", ["left"]], ["40px", "95px", ["left"]], ["50px", "125px", ["width"]]]


def test_starting_style(program: Path) -> None:
    """The first style of an element goes over from what @starting-style gives it."""
    got = _evaluate(
        program,
        """
        sheet(`.box { width: 100px; height: 100px; transition: width 100s steps(2, start) }
          @starting-style { .box { width: 0px; height: 0px } }
          .nested { width: 100px; transition: width 100s steps(2, start); @starting-style { width: 60px } }
          .hidden { width: 100px; transition: width 100s; @starting-style { width: 0px; display: none } }
          .before::before { content: ''; width: 100px; transition: width 100s steps(2, start) }
          @starting-style { .before::before { width: 0px } }`);
        const make = (name) => {
          const element = document.body.appendChild(document.createElement('div'));
          element.className = name;
          return element;
        };
        const box = make('box');
        const first = [read(box, 'width'), read(box, 'height'), properties(box),
                       only(box).effect.getKeyframes().map((keyframe) => keyframe.width)];
        // It counts once.
        box.style.width = '100px';
        const same = only(box).effect.getKeyframes()[0].width;
        box.style.display = 'none';
        const off = [read(box, 'width'), box.getAnimations().length];
        // The style attribute stands above @starting-style too.
        box.style.width = '';
        box.style.display = '';
        const again = [read(box, 'width'), box.getAnimations().length];
        const hidden = make('hidden');
        const before = make('before');
        return {
          first, same, off, again,
          nested: read(make('nested'), 'width'),
          hidden: [read(hidden, 'width'), hidden.getAnimations().length, hidden.getClientRects().length],
          before: [read(before, 'width', '::before'), only(before, { subtree: true }).effect.pseudoElement],
        };
        """,
    )
    assert got == {
        "first": ["50px", "100px", ["width"], ["0px", "100px"]],
        "same": "0px",
        "off": ["100px", 0],
        "again": ["50px", 1],
        "nested": "80px",
        "hidden": ["100px", 0, 0],
        "before": ["50px", "::before"],
    }


def test_a_transition_of_display(program: Path) -> None:
    """What goes to `display: none` shows until the end."""
    got = _evaluate(
        program,
        """
        const element = add('opacity: 1; transition: opacity 100s steps(2, start), display 100s allow-discrete');
        const log = listen(element);
        const seen = [];
        const note = () => seen.push([read(element, 'display'), read(element, 'opacity'), properties(element)]);
        note();
        element.style.opacity = '0';
        element.style.display = 'none';
        note();
        await frames(3);
        // A frame ends them, where finish() would leave them to the next update of the styles, which cancels them.
        element.getAnimations().forEach((transition) => { transition.currentTime = 99999; });
        await frames(3);
        note();
        // It has no style to start from now.
        element.style.display = 'block';
        element.style.opacity = '1';
        note();
        return { seen, log };
        """,
    )
    assert got == {
        "seen": [
            ["block", "1", []],
            ["block", "0.5", ["display", "opacity"]],
            ["none", "0", []],
            ["block", "1", []],
        ],
        "log": [
            "run display 0",
            "start display 0",
            "run opacity 0",
            "start opacity 0",
            "end display 100",
            "end opacity 100",
        ],
    }


@pytest.mark.usefixtures("page_program")
def test_nothing_hits_a_box_that_only_a_transition_of_display_keeps() -> None:
    """It is inert until the transition is over. A hit test needs the window of a Session's Page."""
    script = f"""
      (async () => {{
        {_PRELUDE}
        const element = add('transition: display 100s allow-discrete');
        const inner = add('height: 10px', element);
        const look = () => {{
          const {{ x, y, height }} = inner.getBoundingClientRect();
          return [height, document.elementFromPoint(x + 1, y + 1) === inner];
        }};
        const seen = [look()];
        element.style.display = 'none';
        seen.push(look());
        element.style.display = 'block';
        seen.push(look());
        return seen;
      }})()
    """
    with mitto.Session() as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == [[10, True], [10, False], [10, True]]


def test_transitions_of_pseudo_elements(program: Path) -> None:
    """Those of a pseudo-element are of its element, whose own come first. One goes on without its `transition` as long
    as the value that it goes to stays, and ends with its pseudo-element. A list item has its ::marker from the start, so
    that its color goes to red first and turns to lime halfway there."""
    got = _evaluate(
        program,
        """
        sheet(`.of { transition: left 100s steps(2, start) }
          .of::before { content: 'a'; width: 0px; transition: width 100s steps(2, start) }
          .of::after { content: 'b'; opacity: 0; transition: opacity 100s steps(2, start) }
          .of::marker { color: red; transition: color 100s steps(2, start) }
          .on { left: 100px }
          .on::before { width: 100px }
          .on::after { opacity: 1 }
          .on::marker { color: lime }`);
        const element = add('display: list-item; left: 0px');
        element.className = 'of';
        read(element, 'width');
        // The events of a start are made with it, for the listeners that are there by then.
        const log = listen(document.body);
        element.style.left = '';
        element.className = 'of on';
        const all = document.getAnimations().map(({ transitionProperty, effect }) =>
          [transitionProperty, effect.target === element, effect.pseudoElement]);
        const values = [read(element, 'width', '::before'), read(element, 'opacity', '::after'),
                        read(element, 'color', '::marker')];
        document.getAnimations().forEach((transition) => { transition.pause(); transition.currentTime = 0; });
        await frames(3);
        const events = log.splice(0).filter((event) => event.startsWith('run')).sort();
        element.className = 'on';
        await frames(3);
        const left = document.getAnimations().map((transition) => transition.transitionProperty);
        return { left, all, values, events, ended: log.sort() };
        """,
    )
    assert got == {
        "left": ["left", "color"],
        "all": [
            ["left", True, None],
            ["color", True, "::marker"],
            ["width", True, "::before"],
            ["opacity", True, "::after"],
        ],
        "values": ["50px", "0.5", "rgb(64, 128, 0)"],
        "events": ["run color 0 ::marker", "run left 0", "run opacity 0 ::after", "run width 0 ::before"],
        "ended": ["cancel opacity 0 ::after", "cancel width 0 ::before"],
    }


# Events


def test_events_of_a_transition(program: Path) -> None:
    """Each fires in the frame after the time that calls for it, with how far into the duration it is."""
    got = _evaluate(
        program,
        """
        const log = listen(document.body);
        const steps = [];
        const step = async (change) => {
          change?.();
          await frames(3);
          steps.push(log.splice(0).join(', '));
        };
        const element = add('width: 0px; transition: width 100s 100s');
        await step(() => { element.style.width = '100px'; });
        const transition = only(element);
        transition.pause();
        await step();
        for (const time of [100000, 150000, 200000, 100000, 0, 200000, 0]) {
          await step(() => { transition.currentTime = time; });
        }
        await step(() => { element.style.display = 'none'; });
        const early = add('width: 0px; transition: width 100s -50s');
        await step(() => { early.style.width = '100px'; });
        pauseAt(early, 25000);
        await step(() => { early.style.transition = 'none'; });
        const over = add('width: 0px; transition: width 100s');
        await step(() => { over.style.width = '100px'; over.getAnimations()[0].finish(); });
        await step(() => { over.remove(); });
        return steps;
        """,
    )
    assert got == [
        "run width 0",
        "",
        "start width 0",
        "",
        "end width 100",
        "start width 100",
        "end width 0",
        "start width 0, end width 100",
        "start width 100, end width 0",
        "cancel width 0",
        "run width 50, start width 50",
        "cancel width 75",
        "run width 0, start width 0, end width 100",
        "",
    ]


@pytest.mark.parametrize(
    ("wait", "expected"),
    [
        pytest.param("", ["run before callback 1", "start before callback 1"], id="in a frame"),
        pytest.param("await task();", ["run before callback 2", "start before callback 2"], id="in a task"),
    ],
)
def test_frames_of_the_events(program: Path, wait: str, expected: list[str]) -> None:
    """The events of the start are in the frame after the one that finds the change, before its callbacks."""
    got = _evaluate(
        program,
        f"""
        const element = add('width: 0px; transition: width 50ms');
        await frames(3);
        {wait}
        const log = [];
        let number = 0;
        const tick = () => {{ number++; if (log.length < 3) requestAnimationFrame(tick); }};
        for (const type of ['run', 'start', 'end']) {{
          element.addEventListener(`transition${{type}}`, () => log.push(`${{type}} before callback ${{number + 1}}`));
        }}
        requestAnimationFrame(tick);
        element.style.width = '100px';
        while (log.length < 3) await nextFrame();
        return [log.slice(0, 2), log[2].startsWith('end')];
        """,
    )
    assert got == [expected, True]


def test_order_of_one_frame(program: Path) -> None:
    """In the frame in which a script's animation, a CSS animation and a transition end, the promises come first, then
    the events of the transition and of the CSS animation, then those of the animations, then the callbacks."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes grow { to { height: 50px } }
          div { width: 10px; height: 10px; transition: width 95ms }
          .on { width: 20px; animation: grow 95ms }`);
        const element = add();
        await frames(3);
        const log = [];
        let ended = false;
        const say = (what) => { log.push(what); Promise.resolve().then(() => log.push(`microtask of ${what}`)); };
        const script = element.animate({ opacity: [0, 1] }, 95);
        element.className = 'on';
        const [move, grow] = [CSSTransition, CSSAnimation].map((type) =>
          document.getAnimations().find((animation) => animation instanceof type));
        const all = [['script', script], ['animation', grow], ['transition', move]];
        for (const [what, animation] of all) {
          animation.onfinish = () => say(`finish of ${what}`);
          animation.finished.then(() => { ended = true; say(`finished of ${what}`); });
        }
        element.addEventListener('animationend', () => say('animationend'));
        element.addEventListener('transitionend', () => say('transitionend'));
        const tick = () => { if (ended) log.push('callback'); else requestAnimationFrame(tick); };
        requestAnimationFrame(tick);
        await Promise.all(all.map(([, animation]) => animation.ready));
        const start = document.timeline.currentTime;
        all.forEach(([, animation]) => { animation.startTime = start; });
        await Promise.all(all.map(([, animation]) => animation.finished));
        await frames(3);
        return log;
        """,
    )
    assert got == [
        "finished of transition",
        "finished of animation",
        "finished of script",
        "microtask of finished of transition",
        "microtask of finished of animation",
        "microtask of finished of script",
        "transitionend",
        "microtask of transitionend",
        "animationend",
        "microtask of animationend",
        "finish of transition",
        "microtask of finish of transition",
        "finish of animation",
        "microtask of finish of animation",
        "finish of script",
        "microtask of finish of script",
        "callback",
    ]


def test_what_a_transition_event_has(program: Path) -> None:
    """The members of the Page's own events, of a script's, and the events of the prefixed name."""
    got = _evaluate(
        program,
        """
        const element = add('width: 0px; transition: width 100s -50s');
        const members = (event) => [event.constructor.name, event.type, event.bubbles, event.cancelable, event.isTrusted,
                                    event.propertyName, event.elapsedTime, event.pseudoElement];
        const events = [];
        document.addEventListener('transitionrun', (event) =>
          events.push([...members(event), event.target === element, event.animation === only(element)]));
        element.onwebkittransitionend = (event) => events.push([event.type, event.isTrusted]);
        element.style.width = '100px';
        await frames(3);
        only(element).finish();
        await frames(3);
        const own = new TransitionEvent('a', { propertyName: 'b', elapsedTime: 1.5, pseudoElement: '::c', bubbles: true });
        return { events, own: members(own), empty: members(new TransitionEvent('a')) };
        """,
    )
    assert got == {
        "events": [
            ["TransitionEvent", "transitionrun", True, True, True, "width", 50, "", True, True],
            ["webkitTransitionEnd", True],
        ],
        "own": ["TransitionEvent", "a", True, False, False, "b", 1.5, "::c"],
        "empty": ["TransitionEvent", "a", False, False, False, "", 0, ""],
    }


def test_order_of_transitions(program: Path) -> None:
    """Transitions go by the change that starts them, then by name, and are below all other animations."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const element = add('width: 0px; left: 0px; height: 0px; transition: all 100s');
        const script = element.animate({ color: 'red' }, 100000);
        element.style.animation = 'a 100s';
        element.style.width = '1px';
        properties(element);
        element.style.left = '1px';
        element.style.height = '1px';
        return element.getAnimations().map((animation) =>
          animation.transitionProperty ?? animation.animationName ?? 'script');
        """,
    )
    assert got == ["width", "height", "left", "a", "script"]


def test_a_transition_that_nothing_reads(program: Path) -> None:
    """A frame brings the styles up to date where a sheet has a transition, so that its events come."""
    got = _evaluate(
        program,
        """
        const element = add();
        sheet('div { width: 0px; transition: width 50ms } .on { width: 100px }');
        const log = listen(element);
        await frames(3);
        element.className = 'on';
        await new Promise((resolve) => element.addEventListener('transitionend', resolve));
        return log;
        """,
    )
    assert got == ["run width 0", "start width 0", "end width 0.05"]
