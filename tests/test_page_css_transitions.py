"""Tests of CSS transitions in a Page: which ones a change of style starts, turns back and ends, what they do to styles,
@starting-style, the objects that a script gets for them, and their events.

They run in the Page program that MITTO_PAGE_PROGRAM names, as tests/test_page_events.py does, but for one that needs a
Page of a Session: a native library with the Page program beside it, as tests/test_page.py does. What they hold a Page to
is what Chrome 157 gave for the same scripts. A transition whose styles a test reads is paused, or has a step easing and
lasts 100 seconds, so that no value goes by the clock.
"""

import http.server
import json
import os
import subprocess
from collections.abc import Generator
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60

# What the scripts below share.
_PRELUDE = """
  const nextFrame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const frames = async (count) => { for (let i = 0; i < count; i++) await nextFrame(); };
  const task = () => new Promise((resolve) => setTimeout(resolve));
  const read = (element, property, pseudo) => getComputedStyle(element, pseudo).getPropertyValue(property);
  // The style of a new element is there at once, so that a transition can start from it. No box is asked for, as most
  // pages ask for none before a transition either.
  const add = (style = '', parent = document.body) => {
    const div = document.createElement('div');
    div.style.cssText = style;
    parent.appendChild(div);
    read(div, 'opacity');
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


@contextmanager
def _served(document: str, **headers: str) -> Generator[str]:
    """Serve an HTML document with these headers, whose names have underscores, and give its URL."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            body = document.encode()
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            for name, value in headers.items():
                self.send_header(name.replace("_", "-"), value)
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    with QuietServer(("127.0.0.1", 0), Handler) as server, ThreadPoolExecutor(1) as pool:
        pool.submit(server.serve_forever)
        try:
            yield f"http://127.0.0.1:{server.server_address[1]}/"
        finally:
            server.shutdown()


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


def test_a_transition_that_turns_back_beyond_its_ends(program: Path) -> None:
    """One that its easing has taken to the other side of its start has nothing to go back, and gets there at once. One
    that is past its end takes the whole duration."""
    got = _evaluate(
        program,
        """
        const turnBack = (easing, time) => {
          const element = add(`left: 0px; transition: left 100s ${easing}`);
          element.style.left = '100px';
          pauseAt(element, time);
          const from = read(element, 'left');
          element.style.left = '0px';
          const durations = element.getAnimations().map(({ effect }) => Math.round(effect.getTiming().duration));
          return [from, durations, durations.length ? null : read(element, 'left')];
        };
        return [
          turnBack('linear', 40000),
          turnBack('cubic-bezier(0.25, -1, 0.75, 1)', 20000),
          turnBack('cubic-bezier(0.25, -1, 0.75, 1)', 90000),
          turnBack('cubic-bezier(0.25, 0, 0.75, 2)', 90000),
        ];
        """,
    )
    assert got == [
        ["40px", [40000], None],
        ["-27.6617px", [], "0px"],
        ["92.2154px", [92215], None],
        ["123.911px", [100000], None],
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


def test_trees_of_names_that_a_transition_keeps(program: Path) -> None:
    """A name that stays for the first half of a transition is still one of the sheet that gave it."""
    got = _evaluate(
        program,
        """
        const parent = add('position: relative; width: 400px; height: 100px');
        const root = add('', parent).attachShadow({ mode: 'open' });
        root.innerHTML = `<style>
          i { position: absolute; top: 0; width: 10px; height: 10px }
          .go { transition: 100s steps(4, start) allow-discrete;
            transition-property: position-anchor, anchor-name, position-try-fallbacks, list-style-type }
          .late { transition-timing-function: steps(2, start) }
          @position-try --try { left: 20px }
          @counter-style wide { system: cyclic; symbols: "WWWWWWWWWW"; suffix: "" }
          b { display: list-item; list-style: decimal inside; counter-set: list-item 1; width: max-content }
        </style>
        <i style="left: 200px; anchor-name: --a"></i><i style="left: 300px; anchor-name: --b"></i>
        <i class="go" style="left: anchor(left, 5px); position-anchor: --a"></i>
        <i class="go late" style="left: anchor(left, 5px); position-anchor: --a"></i>
        <i class="go" style="left: 70px; anchor-name: --n"></i><i style="left: anchor(--n left, 5px)"></i>
        <i class="go" style="left: 395px; position-try-fallbacks: --try"></i>
        <b class="go" style="list-style-type: wide"></b><b></b>`;
        const [, , anchored, late, named, byName, tried] = root.querySelectorAll('i');
        const [wide, decimal] = root.querySelectorAll('b');
        const width = (element) => element.getBoundingClientRect().width;
        const all = () => [...[anchored, late, byName, tried].map((element) => read(element, 'left')),
          width(wide) > width(decimal)];
        const before = all();
        anchored.style.positionAnchor = late.style.positionAnchor = '--b';
        named.style.anchorName = 'none';
        tried.style.positionTryFallbacks = 'none';
        wide.style.listStyleType = 'decimal';
        return [before, all(), [anchored, late, named, tried, wide].map(properties)];
        """,
    )
    assert got == [
        ["200px", "200px", "70px", "20px", True],
        ["200px", "300px", "70px", "20px", True],
        [["position-anchor"], ["position-anchor"], ["anchor-name"], ["position-try-fallbacks"], ["list-style-type"]],
    ]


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
    """It is inert until the transition is over. A hit test needs a viewport, as a Session's Page has it."""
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


def test_a_transition_of_a_placeholder(program: Path) -> None:
    """It is of an element in the control's own tree, so it shows in the style, but no script gets it or its events."""
    got = _evaluate(
        program,
        """
        document.body.innerHTML = `<style>
          input::placeholder { opacity: 1; transition: opacity 100s steps(2) -50s }
          input.gone::placeholder { opacity: 0 }</style><input placeholder=a>`;
        const log = listen(document);
        const input = document.querySelector('input');
        const seen = [read(input, 'opacity', '::placeholder')];
        input.className = 'gone';
        seen.push(read(input, 'opacity', '::placeholder'));
        await frames(3);
        seen.push(read(input, 'opacity', '::placeholder'));
        return { seen, animations: document.getAnimations().length, log };
        """,
    )
    assert got == {"seen": ["1", "0.5", "0.5"], "animations": 0, "log": []}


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
        read(element, 'opacity');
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


@pytest.mark.parametrize("name", ["clip-path", "shape-outside", "offset-path", "border-shape"])
def test_a_transition_of_a_shape(program: Path, name: str) -> None:
    """The same shape(), written again, is the same value, so it starts no transition and does not disturb one."""
    got = _evaluate(
        program,
        f"""
        const name = {json.dumps(name)};
        const shape = (x) => `shape(from 0px 0px, line to ${{x}}px 0px, curve to 0px 50px with 10px 20px / 30px 40px)`;
        const element = add(`transition: ${{name}} 100s; ${{name}}: ${{shape(10)}}`);
        read(element, name);
        element.style.setProperty(name, 'none');
        element.style.setProperty(name, shape(10));
        const same = properties(element);
        element.style.setProperty(name, shape(30));
        const transition = only(element);
        element.style.color = 'red';
        element.style.setProperty(name, 'none');
        element.style.setProperty(name, shape(30));
        return [same, only(element) === transition];
        """,
    )
    assert got == [[], True]


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(("scale", "expected"), [(1.0, "13px"), (1.5, "12.6667px")])
def test_a_transition_from_the_initial_width_of_a_line(scale: float, expected: str) -> None:
    """It is that of `medium`, 3 CSS pixels, whatever the scale of the display, whose whole pixels it goes over in."""
    script = f"""
      (async () => {{
        {_PRELUDE}
        const names = {{
          borderLeftWidth: 'border-left-width',
          outlineWidth: 'outline-width',
          columnRuleWidth: 'column-rule-width',
        }};
        return Object.entries(names).map(([key, name]) => {{
          const element = add(
              `border-style: solid; outline-style: solid; column-rule-style: solid; ${{name}}: 23px`);
          const seen = [];
          for (const keyframes of [['initial', '23px'], ['medium', '23px']]) {{
            const animation = element.animate({{ [key]: keyframes }}, 100);
            animation.pause();
            animation.currentTime = 50;
            seen.push(read(element, name));
            animation.cancel();
          }}
          element.style.transition = `${{name}} 100s linear`;
          read(element, name);
          element.style.setProperty(name, 'initial');
          pauseAt(element, 50000);
          return [...seen, read(element, name)];
        }});
      }})()
    """
    machine = mitto.Machine.draw(seed=1, scale=scale)
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == [[expected] * 3] * 3


def test_a_transition_from_a_color_that_is_none(program: Path) -> None:
    """`caret-color: auto` computes to a color, but goes over into no other."""
    got = _evaluate(
        program,
        """
        const element = add('color: rgb(0, 0, 0); caret-color: auto; transition: caret-color 100s linear');
        element.style.caretColor = 'rgb(100, 100, 100)';
        const without = properties(element);
        element.style.caretColor = 'auto';
        read(element, 'caret-color');
        element.style.transitionBehavior = 'allow-discrete';
        read(element, 'caret-color');
        element.style.caretColor = 'rgb(100, 100, 100)';
        const transition = pauseAt(element, 40000);
        const early = read(element, 'caret-color');
        transition.currentTime = 60000;
        return [without, early, read(element, 'caret-color')];
        """,
    )
    assert got == [[], "rgb(0, 0, 0)", "rgb(100, 100, 100)"]


def test_trees_of_counter_styles_that_a_transition_compares(program: Path) -> None:
    """Those that no @counter-style can define anew mean the same in every tree, and so start no transition."""
    got = _evaluate(
        program,
        """
        const names = ['circle', 'decimal', 'disc', 'disclosure-closed', 'disclosure-open', 'square', 'lower-roman'];
        const text = (selector, name) => `${selector} { list-style-type: ${name} }`;
        sheet(names.map((name) => text(`.outer.${name}::part(item)`, name)).join(''));
        return names.filter((name) => {
          const host = add();
          host.className = name;
          const root = host.attachShadow({ mode: 'open' });
          root.innerHTML = `<style>#item { display: list-item; transition: list-style-type 100s allow-discrete }
            ${text(':host(:not(.outer)) #item', name)}</style><div id=item part=item></div>`;
          const item = root.getElementById('item');
          read(item, 'list-style-type');
          host.classList.add('outer');
          return read(item, 'list-style-type') !== name || properties(item).length > 0;
        });
        """,
    )
    assert got == ["lower-roman"]


@pytest.mark.usefixtures("page_program")
def test_a_transition_of_an_anchored_box_in_its_fallback() -> None:
    """What the fallback says counts for the values that the box goes to, also where it inherits what goes on around
    it. A box that has to fit needs a viewport, as a Session's Page has it."""
    script = f"""
      (async () => {{
        {_PRELUDE}
        sheet(`body {{ margin: 0 }}
          #outer, #inner {{ transition: 100s steps(2, start); transition-property: color, width; height: 100px }}
          #outer {{ anchor-name: --anchor; width: 100px; color: rgb(200, 0, 0) }}
          #inner {{ width: 100px; position: absolute; position-anchor: --anchor; position-area: left center;
                   position-try-fallbacks: --fallback; color: rgb(0, 0, 0) }}
          #inner.wide {{ width: 300px !important }}
          @position-try --fallback {{ position-area: right center; width: 200px }}
          #outer.on {{ color: rgb(0, 200, 0) }}
          #outer.on #inner {{ color: unset }}`);
        const outer = document.body.appendChild(document.createElement('div'));
        outer.id = 'outer';
        const inner = outer.appendChild(document.createElement('div'));
        inner.id = 'inner';
        inner.className = 'wide';
        const look = () => [inner.offsetLeft, inner.offsetWidth, read(inner, 'color')];
        const seen = [look()];
        outer.className = 'on';
        inner.className = '';
        seen.push(look());
        return seen;
      }})()
    """
    with mitto.Session() as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == [
            [100, 300, "rgb(0, 0, 0)"],
            [100, 250, "rgb(0, 100, 0)"],
        ]


# Boxes that go and come back


def test_transitions_of_what_moves(program: Path) -> None:
    """moveBefore() leaves an element its transitions and the style that others start from."""
    got = _evaluate(
        program,
        """
        sheet(`.target, .target::before { transition: left 100s steps(2, start); left: 0px; position: absolute }
               .target::before { content: 'a' }
               .target.on, .target.on::before { left: 100px }
               .place .late { transition: left 100s steps(2, start); left: 100px }`);
        const place = add();
        place.className = 'place';
        const root = add().attachShadow({ mode: 'open' });
        const target = add();
        target.className = 'target';
        read(target, 'left', '::before');
        const late = add('position: absolute; left: 0px');
        late.removeAttribute('style');
        late.className = 'late';
        sheet('.late { position: absolute; left: 0px }');
        read(late, 'left');
        target.classList.add('on');
        const [own, before] = target.getAnimations({ subtree: true });
        const look = () => [
          read(target, 'left'),
          read(target, 'left', '::before'),
          target.getAnimations({ subtree: true }).map((animation) => animation === own || animation === before),
        ];
        const seen = [look()];
        place.moveBefore(target, null);
        seen.push(look());
        place.moveBefore(late, null);
        seen.push([read(late, 'left'), properties(late)]);
        // In another tree the rules of the sheet are not for it.
        root.moveBefore(target, null);
        seen.push(properties(target));
        // One that is taken out has no style any more.
        late.remove();
        document.body.append(late);
        seen.push([read(late, 'left'), properties(late)]);
        return seen;
        """,
    )
    assert got == [
        ["50px", "50px", [True, True]],
        ["50px", "50px", [True, True]],
        ["50px", ["left"]],
        [],
        ["0px", []],
    ]


def test_transitions_in_hidden_content(program: Path) -> None:
    """They go on, but fire no event and do not finish. What is shown again starts from the style that it had."""
    got = _evaluate(
        program,
        """
        const box = add();
        const element = add('opacity: 1; transition: opacity 50ms', box);
        const other = add('width: 0px; transition: width 100s', box);
        const log = listen(element);
        await frames(2);
        element.style.opacity = '0';
        const transition = only(element);
        await transition.ready;
        await frames(1);
        box.style.contentVisibility = 'hidden';
        await frames(1);
        const hidden = log.splice(0);
        other.style.width = '100px';
        await new Promise((resolve) => setTimeout(resolve, 150));
        await frames(3);
        const seen = [hidden, log.splice(0), transition.playState];
        box.style.contentVisibility = 'visible';
        const { transitionProperty, effect } = only(other);
        seen.push([transitionProperty, effect.getKeyframes()[0].width]);
        await transition.finished;
        await frames(2);
        return [...seen, log];
        """,
    )
    assert got == [
        ["run opacity 0", "start opacity 0"],
        [],
        "finished",
        ["width", "0px"],
        ["end opacity 0.05"],
    ]


@pytest.mark.parametrize(
    ("change", "is_read"),
    [("opacity: 0", False), ("opacity: 0", True), ("width: 100px", False), ("width: 100px", True)],
)
def test_the_end_of_a_transition_that_was_hidden(program: Path, change: str, is_read: bool) -> None:
    """It comes in the frame after the one that shows the element again. The transition asks for that frame itself,
    unless a script's read has taken it past its end since, as in Chrome."""
    got = _evaluate(
        program,
        f"""
        const box = add();
        const element = add('opacity: 1; width: 0px; transition: all 500ms', box);
        element.style.cssText += '{change}';
        const transition = only(element);
        const log = [];
        transition.finished.then(() => log.push('finished'));
        await transition.ready;
        const end = performance.now() + 600;
        box.style.contentVisibility = 'hidden';
        // This frame's styles hide it, long before its end.
        await nextFrame();
        await task();
        while (performance.now() < end);
        // In the same task, as a frame that comes first would have the time that the read then sees.
        if ({json.dumps(is_read)}) read(element, 'opacity');
        const wait = () => new Promise((resolve) => setTimeout(resolve, 100));
        await wait();
        const seen = [log.length];
        box.style.contentVisibility = 'visible';
        if ({json.dumps(is_read)}) {{
          await wait();
          // `playState` reads the style too, so that the other case does not ask for it.
          seen.push(transition.playState, log.length);
          await nextFrame();
        }}
        await transition.finished;
        return [...seen, log.length];
        """,
    )
    assert got == [0, *(["finished", 0] if is_read else []), 1]


def test_animations_in_hidden_content_that_a_script_reads(program: Path) -> None:
    """A read brings the style up to date there too, which starts and ends animations and transitions."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { opacity: 0 } } .on { animation: a 100s } .off { animation: a 100s }');
        const box = add();
        const element = add('width: 0px; transition: width 100s steps(2, start)', box);
        element.className = 'on';
        const animation = only(element);
        box.style.contentVisibility = 'hidden';
        element.className = '';
        const seen = [element.getAnimations().length, animation.playState];
        element.className = 'off';
        seen.push(element.getAnimations().map(({ animationName }) => animationName));
        element.className = '';
        element.style.width = '100px';
        seen.push(read(element, 'width'), properties(element));
        const transition = only(element);
        read(element, 'opacity');
        box.style.contentVisibility = 'visible';
        seen.push(only(element) === transition);
        box.style.contentVisibility = 'hidden';
        read(element, 'opacity');
        element.remove();
        seen.push(transition.playState);
        return seen;
        """,
    )
    assert got == [0, "idle", ["a"], "50px", ["width"], True, "idle"]


def test_what_a_read_does_in_hidden_content(program: Path) -> None:
    """It gives all that is hidden with the element its style, but not what something in there hides once more."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { opacity: 0 } } .on { animation: a 100s }');
        const box = add('content-visibility: hidden');
        const make = (style, parent = box) => {
          const div = document.createElement('div');
          div.style.cssText = style;
          return parent.appendChild(div);
        };
        const names = (element, options) =>
          element.getAnimations(options).map((animation) => animation.animationName ?? animation.transitionProperty);
        const moving = 'width: 0px; transition: width 100s';
        const element = make(moving);
        const beside = make(moving);
        const inner = make('content-visibility: hidden');
        const inside = make(moving, inner);
        const seen = [names(element)];
        for (const each of [element, beside, inside]) each.style.width = '100px';
        seen.push(names(element), names(beside), names(inside));
        inside.style.width = '200px';
        seen.push(names(inside));
        make('', element).className = 'on';
        seen.push(names(element, { subtree: true }));
        make('', inner).className = 'on';
        seen.push(names(box, { subtree: true }));
        return seen;
        """,
    )
    assert got == [
        [],
        ["width"],
        ["width"],
        [],
        ["width"],
        ["width", "a"],
        ["width", "width", "width", "a"],
    ]


def test_styles_that_hidden_content_keeps(program: Path) -> None:
    """What is hidden starts from the style that it had, whatever that says of transitions, unless it lost its style with
    what hid it."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { to { opacity: 0 } } .on { animation: a 100s }
               .start { width: 0px } .late { transition: width 100s; width: 100px }`);
        const box = add();
        const make = () => {
          const element = add('', box);
          element.className = 'start on';
          return [element, only(element)];
        };
        const [element, animation] = make();
        box.style.contentVisibility = 'hidden';
        await frames(2);
        element.className = 'start late on';
        box.style.contentVisibility = 'visible';
        const seen = [element.getAnimations().map(({ transitionProperty }) => transitionProperty ?? 'a'), animation.playState];
        const [other, last] = make();
        box.style.contentVisibility = 'hidden';
        await frames(2);
        box.style.display = 'none';
        await frames(2);
        seen.push(last.playState);
        other.className = 'start late';
        box.style.cssText = '';
        seen.push(properties(other));

        sheet(`.before::before { content: 'a'; opacity: 1 }
               .late::before { opacity: 0; transition: opacity 100s }`);
        const host = add();
        host.className = 'before';
        await frames(2);
        host.style.contentVisibility = 'hidden';
        await frames(2);
        host.className = 'before late';
        host.style.contentVisibility = 'visible';
        seen.push(host.getAnimations({ subtree: true }).map(({ transitionProperty }) => transitionProperty));
        return seen;
        """,
    )
    assert got == [["width", "a"], "running", "idle", [], ["opacity"]]


def test_pseudo_elements_of_what_hides_its_content(program: Path) -> None:
    """Their animations wait like those of all that it hides, while its own goes on."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { to { opacity: 0 } } .on::before { content: 'a' } .on, .on::before { animation: a 50ms }`);
        const element = add();
        const log = [];
        element.addEventListener('animationend', ({ pseudoElement }) => log.push(pseudoElement));
        element.className = 'on';
        const seen = [element.getAnimations({ subtree: true }).length];
        element.style.contentVisibility = 'hidden';
        await new Promise((resolve) => setTimeout(resolve, 150));
        await frames(3);
        seen.push(log.splice(0));
        element.style.contentVisibility = 'visible';
        await frames(3);
        return [...seen, log];
        """,
    )
    assert got == [2, [""], ["::before"]]


def test_animations_that_hidden_content_ends(program: Path) -> None:
    """What is in the top layer ends its own there, as its box goes, and so does the ::backdrop of what hides its
    content. All that is in something with `display: none` does so once it gets its style."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { opacity: 0 } } .on, .on::backdrop, .mark::before { animation: a 100s } .mark::before { content: "a" }');
        const make = (tag, parent, className = 'on') =>
          parent.appendChild(Object.assign(document.createElement(tag), { className }));
        const of = (element, pseudo = null) => element.getAnimations({ subtree: true }).find(({ effect }) =>
          effect.target === element && effect.pseudoElement === pseudo);
        const states = (animations) => animations.map(({ playState }) => playState);
        const seen = [];
        const hide = async (element) => { element.style.contentVisibility = 'hidden'; await frames(2); };
        const box = add();
        const [plain, dialog] = [make('div', box), make('dialog', box)];
        const inner = make('div', dialog);
        dialog.showModal();
        const inside = [of(plain), of(dialog), of(dialog, '::backdrop'), of(inner)];
        await hide(box);
        seen.push(states(inside));

        const other = make('dialog', document.body, 'on mark');
        other.showModal();
        const own = [of(other), of(other, '::before'), of(other, '::backdrop')];
        await hide(other);
        seen.push(states(own));

        for (const reads of [false, true]) {
          const content = add();
          const beside = make('div', content);
          const around = make('div', content);
          const deep = [of(make('div', around)), of(beside)];
          await hide(content);
          around.style.display = 'none';
          await frames(2);
          if (reads) read(beside, 'opacity'); else content.style.contentVisibility = 'visible';
          await frames(2);
          seen.push(states(deep));
        }
        return seen;
        """,
    )
    assert got == [
        ["running", "idle", "idle", "idle"],
        ["running", "running", "idle"],
        ["idle", "running"],
        ["idle", "running"],
    ]


@pytest.mark.parametrize(
    ("show", "hide", "is_open"),
    [
        pytest.param(
            "element.popover = 'manual'; element.showPopover();",
            "element.hidePopover();",
            "element.matches(':popover-open')",
            id="popover",
        ),
        pytest.param("element.showModal();", "element.close();", "element.matches(':modal')", id="dialog"),
    ],
)
def test_a_transition_out_of_the_top_layer(program: Path, show: str, hide: str, is_open: str) -> None:
    """What closes stays there as long as a transition of `overlay` says so."""
    got = _evaluate(
        program,
        f"""
        const element = document.body.appendChild(document.createElement('dialog'));
        const look = () => [{is_open}, read(element, 'overlay'), read(element, 'display'), properties(element)];
        const seen = [];
        const open = () => {{ {show} }};
        const close = () => {{ {hide} }};
        open();
        seen.push(look());
        close();
        seen.push(look());
        element.style.transition = 'overlay 100s allow-discrete, display 100s allow-discrete';
        open();
        seen.push(look());
        element.getAnimations().forEach((transition) => transition.finish());
        close();
        seen.push(look());
        open();
        seen.push(look());
        close();
        look();
        // A frame ends them.
        element.getAnimations().forEach((transition) => {{ transition.currentTime = 99999; }});
        await frames(3);
        seen.push(look());
        open();
        element.getAnimations().forEach((transition) => transition.finish());
        close();
        look();
        element.remove();
        document.body.append(element);
        seen.push(look());
        return seen;
        """,
    )
    assert got == [
        [True, "auto", "block", []],
        [False, "none", "none", []],
        [True, "auto", "block", []],
        [False, "auto", "block", ["display", "overlay"]],
        [True, "auto", "block", []],
        [False, "none", "none", []],
        [False, "none", "none", []],
    ]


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


_OPACITY_LAST = "element.style.transition = 'opacity 100s'; element.style.opacity = '0';"


@pytest.mark.parametrize(
    ("change", "expected"),
    [
        pytest.param(f"read(element, 'opacity'); {_OPACITY_LAST}", ["opacity 1"], id="read"),
        pytest.param(
            "read(element, 'opacity'); element.style.opacity = '0'; element.style.transition = 'opacity 100s';",
            ["opacity 1"],
            id="read, then the value first",
        ),
        pytest.param(f"read(document.body, 'opacity'); {_OPACITY_LAST}", [], id="another one read"),
        pytest.param(
            f"read(element, 'opacity'); element.style.opacity = '0.5'; read(document.body, 'opacity'); {_OPACITY_LAST}",
            ["opacity 1"],
            id="read, then another one",
        ),
        pytest.param(
            """
            read(element, 'opacity');
            element.style.opacity = '0.5';
            await frames(2);
            document.body.className = 'other';
            element.style.transition = 'opacity 100s';
            """,
            [],
            id="read before a frame",
        ),
        pytest.param(
            """
            read(element, 'width');
            element.style.opacity = '0.5';
            await frames(2);
            document.body.className = 'other';
            element.style.transition = 'opacity 100s';
            """,
            [],
            id="laid out before a frame",
        ),
        pytest.param(
            """
            read(element, 'width');
            const detached = document.createElement('div');
            detached.style.color = 'red';
            await frames(2);
            detached.style.color = 'blue';
            element.style.transition = 'opacity 100s';
            element.style.opacity = '0';
            """,
            ["opacity 1"],
            id="laid out, and something outside the document changed",
        ),
        pytest.param(
            f"sheet('.other {{ color: red }}'); element.offsetWidth; {_OPACITY_LAST}",
            ["opacity 1"],
            id="laid out after a new sheet",
        ),
        pytest.param(
            f"element.offsetWidth; element.style.color = 'red'; await task(); {_OPACITY_LAST}",
            ["opacity 1"],
            id="laid out, changed and in the next task",
        ),
        pytest.param(
            f"element.offsetWidth; element.style.color = 'red'; await nextFrame(); {_OPACITY_LAST}",
            ["opacity 1"],
            id="laid out, changed and in the next frame",
        ),
        pytest.param(
            f"element.offsetWidth; sheet('.other {{ color: red }}'); await nextFrame(); {_OPACITY_LAST}",
            ["opacity 1"],
            id="laid out, then a new sheet and in the next frame",
        ),
        pytest.param(
            """
            sheet(`.row { display: flex; width: 200px } .row > :first-child { flex: 1; container-type: inline-size }
                   .row > :last-child { flex: none; width: 150px }
                   @container (width > 100px) { .row div div { opacity: 0 } }`);
            const row = add();
            row.className = 'row';
            const container = add('', row);
            const sibling = add('', row);
            container.append(element);
            element.offsetWidth;
            sibling.remove();
            await frames(2);
            document.body.className = 'other';
            element.style.transition = 'opacity 100s';
            """,
            [],
            id="laid out, then its container grew before a frame",
        ),
        pytest.param(
            """
            const rules = sheet('.other { color: red }');
            element.offsetWidth;
            rules.insertRule('div { opacity: 0.5 }');
            await frames(2);
            await task();
            rules.insertRule('.more { color: blue }');
            await nextFrame();
            element.style.transition = 'opacity 100s';
            """,
            [],
            id="laid out, then a rule before a frame and another after it",
        ),
        pytest.param(f"await frames(2); {_OPACITY_LAST}", ["opacity 1"], id="shown"),
        pytest.param(
            "await frames(2); element.style.cssText = 'opacity: 0; transition: opacity 100s';",
            ["opacity 1"],
            id="shown, then both at once",
        ),
        pytest.param(
            "await frames(2); element.setAttribute('style', 'opacity: 0; transition: opacity 100s');",
            ["opacity 1"],
            id="shown, then the attribute",
        ),
        pytest.param(
            "read(element, 'opacity'); sheet('div { opacity: 0; transition: opacity 100s }');",
            ["opacity 1"],
            id="read, then a sheet",
        ),
        pytest.param(
            """
            read(element, 'width');
            element.style.opacity = '0.5';
            read(element, 'opacity');
            element.style.transition = 'opacity 100s';
            element.style.opacity = '1';
            """,
            ["opacity 0.5"],
            id="read since its layout",
        ),
        pytest.param(_OPACITY_LAST, [], id="new"),
        pytest.param(
            """
            element.style.display = 'none';
            read(element, 'opacity');
            element.style.cssText = 'opacity: 0; transition: opacity 100s';
            """,
            [],
            id="had no box",
        ),
        pytest.param(
            """
            document.body.style.display = 'none';
            read(element, 'opacity');
            document.body.style.display = '';
            element.style.cssText = 'opacity: 0; transition: opacity 100s';
            """,
            [],
            id="was in something without a box",
        ),
        pytest.param(
            f"read(element, 'opacity'); element.remove(); document.body.append(element); {_OPACITY_LAST}",
            [],
            id="moved",
        ),
    ],
)
def test_the_first_transition_of_a_document(program: Path, change: str, expected: list[str]) -> None:
    """The style from before the document had any transition counts as the last one, if a script read it or a frame was
    made with it. A read of another element, which was up to date, gives it none."""
    got = _evaluate(
        program,
        f"""
        const element = document.body.appendChild(document.createElement('div'));
        {change}
        return element.getAnimations().map(({{ transitionProperty, effect }}) =>
          `${{transitionProperty}} ${{effect.getKeyframes()[0].opacity}}`);
        """,
    )
    assert got == expected


def test_a_change_that_only_an_animation_makes(program: Path) -> None:
    """It starts no transition, though the effect of one that runs may do something else by now. The next change of the
    element's own style does."""
    got = _evaluate(
        program,
        """
        const element = add(`width: 0px; height: 0px;
                             transition: width 100s steps(2, start), height 100s steps(2, start)`);
        element.style.width = '100px';
        pauseAt(element, 10000).effect.setKeyframes({ height: ['7px', '7px'] });
        const look = () => [read(element, 'height'), properties(element)];
        const result = [look()];
        await frames(2);
        result.push(look());
        element.style.order = '1';
        result.push(look());
        return result;
        """,
    )
    assert got == [["7px", ["width"]], ["7px", ["width"]], ["3.5px", ["width", "height"]]]


def test_a_transition_keeps_its_way(program: Path) -> None:
    """Whether a keyword goes over into a length is settled when the transition starts."""
    got = _evaluate(
        program,
        """
        const element = add('width: auto; interpolate-size: allow-keywords; transition: width 100s linear',
                            add('width: 300px'));
        element.style.width = '100px';
        pauseAt(element, 25000);
        const first = read(element, 'width');
        element.style.interpolateSize = 'numeric-only';
        return [first, read(element, 'width'), properties(element)];
        """,
    )
    assert got == ["250px", "250px", ["width"]]


def test_transitions_of_registered_properties(program: Path) -> None:
    """Values that go over by the property's syntax have a transition without `allow-discrete`."""
    got = _evaluate(
        program,
        """
        let count = 0;
        const look = (syntax, from, to, behavior = '', property) => {
          const name = `--x${++count}`;
          CSS.registerProperty({ name, syntax, inherits: false, initialValue: from });
          const element = add(`${name}: ${from}; transition: ${property ?? name} 100s linear ${behavior}`);
          element.style.setProperty(name, to);
          const value = read(element, name);
          const transitions = element.getAnimations();
          if (!transitions.length) return `none ${value}`;
          pauseAt(element, 40000);
          return read(element, name);
        };
        return {
          length: look('<length>', '10px', '20px'),
          percentage: look('<length-percentage>', '10px', '20%'),
          color: look('<color>', 'rgb(0, 0, 0)', 'rgb(100, 100, 100)'),
          transform: look('<transform-function>', 'scale(1)', 'scale(2)'),
          transforms: look('<transform-list>', 'scale(1) rotate(0deg)', 'scale(2) rotate(10deg)'),
          list: look('<number>#', '1, 2', '2, 4'),
          // Blink starts one also where the matrix would wait for the box, which then changes in one step.
          boxes: look('<transform-list>', 'translateX(50%)', 'scale(4)'),
          ident: look('<custom-ident>', 'a', 'b'),
          fewer: look('<number>#', '1, 2', '2'),
          flat: look('<transform-list>', 'scale(0)', 'rotate(90deg)'),
          discreteIdent: look('<custom-ident>', 'a', 'b', 'allow-discrete'),
          discreteFewer: look('<number>#', '1, 2', '2', 'allow-discrete'),
          discreteFlat: look('<transform-list>', 'scale(0)', 'rotate(90deg)', 'allow-discrete'),
          // Chrome takes no custom property for one of all.
          all: look('<length>', '10px', '20px', '', 'all'),
        };
        """,
    )
    assert got == {
        "length": "14px",
        "percentage": "calc(8% + 6px)",
        "color": "rgb(40, 40, 40)",
        "transform": "scale(1.4)",
        "transforms": "scale(1.4) rotate(4deg)",
        "list": "1.4, 2.8",
        "boxes": "translateX(50%)",
        "ident": "none b",
        "fewer": "none 2",
        "flat": "none rotate(90deg)",
        "discreteIdent": "a",
        "discreteFewer": "1, 2",
        "discreteFlat": "scale(0)",
        "all": "none 20px",
    }


def test_a_transition_keeps_the_type_that_it_started_with(program: Path) -> None:
    """A new syntax of the property changes only animations of other kinds."""
    got = _evaluate(
        program,
        """
        const rule = (name, syntax) => `@property ${name} { syntax: '${syntax}'; inherits: false; initial-value: 0px }`
          .replace('0px', syntax.includes('length') ? '0px' : '0');
        let count = 0;
        const look = (before, from, to, after, animates = false) => {
          const name = `--x${++count}`;
          const rules = sheet(rule(name, before));
          const element = add(`${name}: ${from}`);
          if (animates) {
            element.animate({ [name]: [from, to] }, 100000);
          } else {
            element.style.transition = `${name} 100s linear`;
            read(element, name);
            element.style.setProperty(name, to);
          }
          pauseAt(element, 25000);
          const values = [read(element, name)];
          rules.deleteRule(0);
          if (after) rules.insertRule(rule(name, after));
          values.push(read(element, name), element.getAnimations().length);
          return values;
        };
        return {
          fromIntegers: look('<integer>', '0', '10', '<number>'),
          toIntegers: look('<number>', '0', '10', '<integer>'),
          toAnother: look('<length>', '10px', '20px', '<length-percentage>'),
          toAnything: look('<length>', '10px', '20px', '*'),
          toNone: look('<number>', '0', '10', null),
          animated: look('<integer>', '0', '10', '<number>', true),
        };
        """,
    )
    assert got == {
        "fromIntegers": ["3", "3", 1],
        "toIntegers": ["2.5", "2.5", 1],
        "toAnother": ["12.5px", "12.5px", 1],
        "toAnything": ["12.5px", "20px", 0],
        "toNone": ["2.5", "10", 1],
        "animated": ["3", "2.5", 1],
    }


def test_a_transition_of_a_registered_property_that_turns_back(program: Path) -> None:
    """It goes back from where it is, in the time that it has taken so far, and events name it."""
    got = _evaluate(
        program,
        """
        CSS.registerProperty({ name: '--x', syntax: '<length>', inherits: true, initialValue: '0px' });
        const element = add('--x: 10px; transition: --x 100s linear');
        const child = add('width: var(--x)', element);
        element.style.setProperty('--x', '20px');
        pauseAt(element, 25000);
        const there = [read(element, '--x'), read(child, 'width')];
        element.style.setProperty('--x', '10px');
        const back = only(element);
        const { duration } = back.effect.getComputedTiming();
        const keyframes = back.effect.getKeyframes().map((keyframe) => keyframe['--x']);
        pauseAt(element, 12500);
        return [...there, back.transitionProperty, duration, keyframes, read(element, '--x'), read(child, 'width')];
        """,
    )
    assert got == ["12.5px", "12.5px", "--x", 25000, ["12.5px", "10px"], "11.25px", "11.25px"]


_FROM_ATTRIBUTES = """
  sheet(`@property --string { syntax: "<string>"; inherits: false; initial-value: "" }
         @property --any { syntax: "*"; inherits: false }`);
  const values = { a: '"data:,a"', b: '"data:,b"', attribute: 'attr(data-url)' };
  // An element that goes over between two of the values, of which it tries to make an image.
  const start = (name, from, to) => {
    const element = document.createElement('div');
    element.dataset.url = 'data:,c';
    element.style.cssText = `${name}: ${values[from]}; transition: ${name} 100s linear allow-discrete;
                             background-image: image-set(var(${name}))`;
    document.body.append(element);
    read(element, 'opacity');
    element.style.setProperty(name, values[to]);
    return element;
  };
  const look = (element) => read(element, 'background-image') === 'none' ? 'none' : 'image';
  const lookAt = (element, times) => times.map((time) => {
    pauseAt(element, time);
    return look(element);
  });
"""


def test_a_transition_of_a_value_from_an_attribute(program: Path) -> None:
    """No URL is made of what attr() gave, also on the way. That of a registered custom property counts as such a value in
    both halves if it comes from one or goes to one, and that of another only while it is one."""
    got = _evaluate(
        program,
        _FROM_ATTRIBUTES
        + """
        const run = (...way) => lookAt(start(...way), [10000, 90000]).join(' ');
        return ['--string', '--any', '--free'].map((name) =>
          [run(name, 'a', 'attribute'), run(name, 'attribute', 'a'), run(name, 'a', 'b')]);
        """,
    )
    assert got == [
        ["none none", "none none", "image image"],
        ["none none", "none none", "image image"],
        ["image none", "none image", "image image"],
    ]


def test_a_transition_from_an_image_to_an_attribute(program: Path) -> None:
    """The first half has the value of the start, also where what a script reads of it would parse as none."""
    got = _evaluate(
        program,
        """
        sheet(`@property --image { syntax: "<image> | <string>"; inherits: false; initial-value: "initial" }`);
        const element = add(`--image: image-set('data:,a' 1x); transition: --image 100s linear allow-discrete`);
        element.dataset.url = 'data:,c';
        const start = read(element, '--image');
        element.style.setProperty('--image', 'attr(data-url)');
        return [start, ...[10000, 90000].map((time) => {
          pauseAt(element, time);
          return read(element, '--image');
        })];
        """,
    )
    assert got == ['url("data:,a") 1x', 'url("data:,a") 1x', '"data:,c"']


def test_a_transition_from_an_image_set(program: Path) -> None:
    """Its options stay as they are written."""
    got = _evaluate(
        program,
        """
        sheet(`@property --image { syntax: "<image>"; inherits: false; initial-value: linear-gradient(red, blue) }`);
        const options = `'data:,a' 1x, 'data:,b' 96dpi, 'data:,c' 40dpcm type('image/png')`;
        const element = add(`--image: image-set(${options}); transition: --image 100s linear allow-discrete`);
        const start = read(element, '--image');
        element.style.setProperty('--image', `image-set('data:,d' 192dpi)`);
        return [start, ...[10000, 90000].map((time) => {
          pauseAt(element, time);
          return read(element, '--image');
        })];
        """,
    )
    start = 'url("data:,a") 1x, url("data:,b") 96dpi, url("data:,c") 40dpcm type("image/png")'
    assert got == [start, start, 'url("data:,d") 192dpi']


def test_a_transition_back_of_a_value_from_an_attribute(program: Path) -> None:
    """One that turns back past the half counts from end to end again, and no longer once it is over. Before the half
    the property has the value that it goes back to, so that nothing starts. What it turns back from is the value of the
    last style, which is that of the start where no script has read one since."""
    got = _evaluate(
        program,
        _FROM_ATTRIBUTES
        + """
        const turn = (name, from, to, time, reads) => {
          const element = start(name, from, to);
          pauseAt(element, time);
          if (reads) look(element);
          element.style.setProperty(name, values[from]);
          const [transition] = element.getAnimations();
          if (!transition) return `over ${look(element)}`;
          const way = lookAt(element, [10000, 60000]);
          transition.finish();
          return [...way, look(element)].join(' ');
        };
        return ['--string', '--any', '--free'].map((name) => [['a', 'attribute'], ['attribute', 'a']].map((way) =>
          [turn(name, ...way, 75000, true), turn(name, ...way, 75000, false), turn(name, ...way, 25000, true)]));
        """,
    )
    registered = [
        ["none none image", "none none image", "over image"],
        ["none none none", "none none none", "over none"],
    ]
    assert got == [
        registered,
        registered,
        [["none image image", "image image image", "over image"], ["image none none", "none none none", "over none"]],
    ]


def test_styles_that_a_transition_commits(program: Path) -> None:
    """They have nothing of the animations, all of which are above it, and nothing of the transition itself."""
    got = _evaluate(
        program,
        """
        const element = add('width: 0px; transition: width 100s linear');
        element.style.width = '100px';
        const transition = pauseAt(element, 25000);
        const before = read(element, 'width');
        element.animate({ width: ['7px', '7px'] }, 100000);
        transition.commitStyles();
        return [before, element.style.width];
        """,
    )
    assert got == ["25px", "100px"]


def test_what_brings_a_transition_up_to_date(program: Path) -> None:
    """`playState` takes in what changed since the last styles, as `pending` does only for a CSS animation."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 5 } }');
        const element = add('width: 0px; transition: width 100s; animation: a 100s');
        element.style.width = '100px';
        const [transition, animation] = element.getAnimations();
        element.style.transitionProperty = 'none';
        const first = [transition.pending, transition.playState, transition.pending];
        element.style.animationName = 'none';
        return [first, [animation.pending, animation.playState]];
        """,
    )
    assert got == [[True, "idle", False], [False, "idle"]]


def test_events_of_a_transition_that_a_script_plays_again(program: Path) -> None:
    """One that a style has ended still fires them, unlike a CSS animation."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 5 } }');
        const element = add('width: 0px; transition: width 100s; animation: a 100s');
        const log = [];
        for (const type of ['transitionrun', 'transitionstart', 'transitioncancel', 'animationstart', 'animationcancel'])
          element.addEventListener(type, (event) => log.push(event.type));
        element.style.width = '100px';
        const all = element.getAnimations();
        await frames(3);
        element.style.transitionProperty = element.style.animationName = 'none';
        await frames(3);
        for (const animation of all) animation.play();
        await frames(3);
        return log;
        """,
    )
    assert got == [
        "transitionrun",
        "transitionstart",
        "animationstart",
        "animationcancel",
        "transitioncancel",
        "transitionrun",
        "transitionstart",
    ]


@pytest.mark.parametrize(
    ("owner", "effects", "expected"),
    [
        pytest.param(
            "transition",
            "[animation.effect, own('width')]",
            ["animationend a 100 two", "transitionrun width 0 two", "transitionstart width 0 two"],
            id="that of a CSS animation in a transition",
        ),
        pytest.param(
            "animation",
            "[transition.effect, own('order')]",
            ["animationstart a 0 one", "transitionend width 100 one"],
            id="that of a transition in a CSS animation",
        ),
        pytest.param(
            "transition",
            "[own('width'), own('width')]",
            ["transitionrun width 0 one", "transitionstart width 0 one"],
            id="that of a script in a transition",
        ),
        pytest.param(
            "animation",
            "[own('order'), own('order')]",
            ["animationstart a 0 two"],
            id="that of a script in a CSS animation",
        ),
    ],
)
def test_events_after_an_effect_of_another_kind(program: Path, owner: str, effects: str, expected: list[str]) -> None:
    """An animation without an effect gets one of another kind, and then a third. That starts anew, for the target of the
    second."""
    got = _evaluate(
        program,
        f"""
        sheet('@keyframes a {{ to {{ order: 5 }} }}');
        const one = add('width: 0px; transition: width 100s');
        const two = add('animation: a 100s');
        one.id = 'one';
        two.id = 'two';
        let log = [];
        for (const type of ['run', 'start', 'end', 'cancel'])
          document.addEventListener(`transition${{type}}`, ({{ type, propertyName, elapsedTime, target }}) =>
            log.push(`${{type}} ${{propertyName}} ${{elapsedTime}} ${{target.id}}`));
        for (const type of ['start', 'end', 'cancel'])
          document.addEventListener(`animation${{type}}`, ({{ type, animationName, elapsedTime, target }}) =>
            log.push(`${{type}} ${{animationName}} ${{elapsedTime}} ${{target.id}}`));
        one.style.width = '100px';
        const transition = only(one);
        const animation = only(two);
        const own = (property) => new KeyframeEffect({owner} === transition ? one : two,
                                                     {{ [property]: ['1', '2'] }}, 100000);
        await frames(3);
        const effects = {effects};
        {owner}.effect = null;
        await frames(3);
        log = [];
        for (const effect of effects) {owner}.effect = effect;
        await frames(3);
        return log.sort();
        """,
    )
    assert got == expected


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


def test_order_of_transitions_of_custom_properties(program: Path) -> None:
    """Their names do not count: those of one change go by which was made first, as Blink's hash table has them."""
    got = _evaluate(
        program,
        """
        const names = ['--a', '--b', '--c', '--d', '--e', '--f'];
        const element = add(names.map((name) => `${name}: 0; `).join('') +
                            `transition: 100s allow-discrete; transition-property: ${names}`);
        for (const name of names) element.style.setProperty(name, '1');
        return properties(element);
        """,
    )
    assert got == ["--a", "--f", "--c", "--b", "--d", "--e"]


def test_order_of_transitions_of_a_custom_property_and_another(program: Path) -> None:
    """Which of the two was made first counts here too."""
    got = _evaluate(
        program,
        """
        return ['--a', '--b', '--c', '--d', '--e', '--f'].map((custom) => ['opacity', 'width'].map((other) => {
          const element = add(`${custom}: 0; ${other}: 0; transition: 100s allow-discrete;
                               transition-property: ${custom}, ${other}`);
          element.style.setProperty(custom, '1');
          element.style.setProperty(other, other === 'width' ? '1px' : '1');
          return properties(element).join(' ');
        }));
        """,
    )
    assert got == [
        ["--a opacity", "--a width"],
        ["opacity --b", "width --b"],
        ["--c opacity", "width --c"],
        ["--d opacity", "width --d"],
        ["--e opacity", "width --e"],
        ["--f opacity", "width --f"],
    ]


@pytest.mark.parametrize(
    ("names", "orders"),
    [
        pytest.param("--a, opacity, width", {"--a opacity width"}, id="the custom property first"),
        pytest.param("--b, opacity, width", {"opacity width --b"}, id="the custom property last"),
        pytest.param(
            "--c, opacity, width",
            {"--c opacity width", "opacity width --c", "width --c opacity"},
            id="a circle of three",
        ),
        pytest.param(
            "--a, --b, opacity, width",
            {"--a --b opacity width", "--a opacity width --b", "--a width --b opacity"},
            id="a circle of four",
        ),
    ],
)
def test_order_of_transitions_of_custom_properties_and_others(program: Path, names: str, orders: set[str]) -> None:
    """Between two others the names count, and else which was made first. Where that goes round in a circle, Chrome gives
    each of these orders to some of 400 elements in one document, so that any of them will do."""
    got = _evaluate(
        program,
        f"const names = '{names}'.split(', ');"
        """
        const element = add(names.map((name) => `${name}: 0; `).join('') +
                            `transition: 100s allow-discrete; transition-property: ${names}`);
        for (const name of names) element.style.setProperty(name, name === 'width' ? '1px' : '1');
        return properties(element).join(' ');
        """,
    )
    assert got in orders


@pytest.mark.usefixtures("page_program")
def test_a_transition_that_a_load_listener_starts() -> None:
    """The document has its styles by then, as Chrome updates them once the document is parsed."""
    document = """<!doctype html><style>div { width: 100px; transition: width 100s }</style><div></div><script>
      addEventListener('load', () => {
        const element = document.querySelector('div');
        element.style.width = '200px';
        window.found = element.getAnimations().map(({ transitionProperty, effect }) =>
          [transitionProperty, effect.getKeyframes()[0].width]);
      });
    </script>"""
    with (
        _served(document) as url,
        mitto.Session() as session,
        session._open_page(url) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        assert page.evaluate("found", timeout=_TIMEOUT_SECONDS) == [["width", "100px"]]


@pytest.mark.usefixtures("page_program")
def test_a_transition_in_a_style_attribute_that_a_policy_refuses() -> None:
    """The one violation is reported, and nothing starts. A meta element's policy counts only in a window with a frame, as
    a Session's Page has it."""
    script = f"""
      (async () => {{
        {_PRELUDE}
        const element = add();
        const meta = document.createElement('meta');
        meta.httpEquiv = 'Content-Security-Policy';
        meta.content = "style-src-attr 'none'";
        document.head.append(meta);
        const log = [];
        document.addEventListener('securitypolicyviolation', (event) => log.push(event.effectiveDirective));
        element.setAttribute('style', 'opacity: 0; transition: opacity 100s');
        const seen = [read(element, 'opacity'), properties(element)];
        await frames(2);
        return [...seen, log];
      }})()
    """
    with mitto.Session() as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == ["1", [], ["style-src-attr"]]


@pytest.mark.usefixtures("page_program")
def test_a_transition_in_a_style_attribute_that_a_policy_reports() -> None:
    """It starts from the style that a frame showed, as with no policy, and there is one report."""
    script = f"""
      (async () => {{
        {_PRELUDE}
        const log = [];
        document.addEventListener('securitypolicyviolation', (event) =>
          log.push(`${{event.effectiveDirective}} ${{event.disposition}}`));
        const element = document.body.appendChild(document.createElement('div'));
        await frames(2);
        element.setAttribute('style', 'opacity: 0; transition: opacity 100s');
        const transitions = element.getAnimations().map(({{ transitionProperty, effect }}) =>
          `${{transitionProperty}} ${{effect.getKeyframes()[0].opacity}}`);
        await frames(2);
        return [transitions, log];
      }})()
    """
    with (
        _served(
            "<!doctype html><title>a</title><body>", Content_Security_Policy_Report_Only="style-src-attr 'none'"
        ) as url,
        mitto.Session() as session,
        session._open_page(url) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == [["opacity 1"], ["style-src-attr report"]]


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
