"""Tests of CSS animations in a Page: which ones a style starts, changes and ends, what they do to styles, the objects
that a script gets for them, and their events.

They run in the Page program that MITTO_PAGE_PROGRAM names, as tests/test_page_events.py does. What they hold a Page to
is what Chrome 157 gave for the same scripts. An animation whose styles a test reads is paused, or has a step easing and
lasts 100 seconds, so that no value goes by the clock.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60

# What the scripts below share.
_PRELUDE = """
  const nextFrame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const frames = async (count) => { for (let i = 0; i < count; i++) await nextFrame(); };
  const task = () => new Promise((resolve) => setTimeout(resolve));
  const add = (style = '', parent = document.body) => {
    const div = parent.appendChild(document.createElement('div'));
    div.style.cssText = style;
    return div;
  };
  const sheet = (text, parent = document.head) => {
    const style = document.createElement('style');
    style.textContent = text;
    return parent.appendChild(style).sheet;
  };
  const read = (element, property, pseudo) => getComputedStyle(element, pseudo).getPropertyValue(property);
  const only = (element) => {
    const animations = element.getAnimations();
    if (animations.length !== 1) throw new Error(`${animations.length} animations`);
    return animations[0];
  };
  const names = (animations) => animations.map((animation) => animation.animationName);
  // Keeps the events of CSS animations that reach `target`, as "start name time pseudo-element".
  const listen = (target, log = []) => {
    for (const type of ['start', 'iteration', 'end', 'cancel']) {
      target.addEventListener(`animation${type}`, (event) => {
        log.push(`${type} ${event.animationName} ${event.elapsedTime} ${event.pseudoElement}`.trim());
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


# What a style starts


def test_a_style_starts_an_animation(program: Path) -> None:
    """A script gets it as a CSSAnimation, whose effect has the timing and the target that the style says."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes grow { from { width: 0px } to { width: 100px } }');
        const element = add('animation: grow 100s -50s 3 alternate both linear paused');
        const animation = only(element);
        const { target, pseudoElement, composite } = animation.effect;
        return {
          width: read(element, 'width'),
          classes: [animation.constructor.name, Object.getPrototypeOf(CSSAnimation) === Animation, `${animation}`],
          name: [animation.animationName, animation.id],
          state: [animation.playState, animation.pending, animation.currentTime, animation.startTime],
          same: [animation === document.getAnimations()[0], animation.timeline === document.timeline],
          effect: [target === element, pseudoElement, composite],
          timing: animation.effect.getTiming(),
          noConstructor: (() => { try { new CSSAnimation(); } catch (e) { return e.message; } })(),
        };
        """,
    )
    assert got == {
        "width": "50px",
        "classes": ["CSSAnimation", True, "[object CSSAnimation]"],
        "name": ["grow", ""],
        "state": ["paused", True, 0, None],
        "same": [True, True],
        "effect": [True, None, "replace"],
        "timing": {
            "delay": -50000,
            "direction": "alternate",
            "duration": 100000,
            "easing": "linear",
            "endDelay": 0,
            "fill": "both",
            "iterationStart": 0,
            "iterations": 3,
        },
        "noConstructor": "Failed to construct 'CSSAnimation': Illegal constructor",
    }


def test_lists_of_a_style_repeat_for_its_names(program: Path) -> None:
    """The names say how many animations there are. A shorter list starts again, and what a longer one has more counts
    for nothing."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } } @keyframes b { to { order: 1 } } @keyframes c { to { order: 1 } }');
        const element = add(`animation-name: a, none, b, missing, c; animation-duration: 1s, 2s;
          animation-delay: 1s, 2s, 3s; animation-iteration-count: 1, infinite, 3, 4, 5, 6;
          animation-direction: normal, reverse; animation-fill-mode: none, both, backwards`);
        return element.getAnimations().map((animation) => {
          const { duration, delay, iterations, direction, fill } = animation.effect.getTiming();
          return [animation.animationName, duration, delay, String(iterations), direction, fill];
        });
        """,
    )
    assert got == [
        ["a", 1000, 1000, "1", "normal", "none"],
        ["b", 1000, 3000, "3", "normal", "backwards"],
        ["c", 1000, 2000, "5", "normal", "both"],
    ]


def test_what_starts_no_animation(program: Path) -> None:
    """A name needs its @keyframes rule, and an element its box. Once it has both, the animation starts, though in Chrome
    not by the first sheet of a document."""
    got = _evaluate(
        program,
        """
        sheet('b { order: 0 }');
        const element = add('animation: late 100s');
        const hidden = add('display: none');
        const child = add('animation: late 100s', hidden);
        const own = add('animation: late 100s; display: none');
        const apart = document.createElement('div');
        apart.style.animation = 'late 100s';
        const count = () => [element, child, own, apart].map((each) => each.getAnimations().length);
        const counts = [count()];
        sheet('@keyframes late { to { order: 1 } }');
        counts.push(count());
        hidden.style.display = 'contents';
        own.style.display = '';
        counts.push(count());
        document.body.append(apart);
        counts.push(count());
        element.style.animationName = 'none';
        document.head.lastChild.remove();
        counts.push(count());
        return counts;
        """,
    )
    assert got == [[0, 0, 0, 0], [1, 0, 0, 0], [1, 1, 1, 0], [1, 1, 1, 1], [0, 0, 0, 0]]


def test_names_of_animations(program: Path) -> None:
    """They are told apart by case, may be strings, and the last rule of a name counts, or the one of the last layer."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes Name { to { order: 1 } } @keyframes name { to { order: 2 } }
          @keyframes "none" { to { order: 3 } } @keyframes twice { to { order: 4 } }
          @keyframes twice { to { order: 5 } }
          @layer first, second;
          @layer second { @keyframes layered { to { order: 6 } } }
          @layer first { @keyframes layered { to { order: 7 } } }`);
        const order = (name) => read(add(`animation: ${name} 1s step-start paused`), 'order');
        return ['Name', 'name', '"none"', 'none', 'NAME', 'twice', 'layered'].map(order);
        """,
    )
    assert got == ["1", "2", "3", "0", "0", "5", "6"]


def test_keyframes_of_shadow_trees(program: Path) -> None:
    """A name is looked up in the tree of the rule that has it, and in Chrome not in those around it."""
    got = _evaluate(
        program,
        """
        const host = add();
        host.innerHTML = '<b class="slotted"></b>';
        const root = host.attachShadow({ mode: 'open' });
        root.innerHTML = '<i class="inner"></i><i class="outer"></i><i part="part"></i><slot></slot>';
        sheet(`@keyframes shared { to { order: 1 } } @keyframes outside { to { order: 2 } }
          div::part(part) { animation: shared 1s step-start paused }`);
        sheet(`@keyframes shared { to { order: 3 } } @keyframes inside { to { order: 4 } }
          :host { animation: inside 1s step-start paused }
          .inner { animation: shared 1s step-start paused }
          .outer { animation: outside 1s step-start paused }
          ::slotted(.slotted) { animation: shared 1s step-start paused }`, root);
        const elements = [host, ...root.querySelectorAll('i'), host.firstChild, add('animation: inside 1s paused')];
        return elements.map((element) => read(element, 'order'));
        """,
    )
    assert got == ["4", "3", "0", "1", "3", "0"]


def test_an_inherited_name_keeps_its_tree(program: Path) -> None:
    """It stands for the keyframes that it stands for in the style it comes from, whatever its new tree has."""
    got = _evaluate(
        program,
        """
        const host = add('animation: shared 1s step-start paused');
        const root = host.attachShadow({ mode: 'open' });
        root.innerHTML = '<i><u></u></i><b><u></u></b><slot></slot>';
        host.innerHTML = '<s></s>';
        sheet(`@keyframes shared { to { order: 1 } } s { animation: inherit }`);
        sheet(`@keyframes shared { to { order: 2 } } b, slot { animation: shared 1s step-start paused }
          i, u { animation: inherit }`, root);
        return [host, ...root.querySelectorAll('i, u, b, slot'), host.firstChild].map((element) => read(element, 'order'));
        """,
    )
    assert got == ["1", "1", "1", "2", "2", "2", "2"]


def test_trees_of_names_in_keyframes(program: Path) -> None:
    """A name in `@keyframes` is of the tree of their sheet, whose rules see no names of other trees."""
    got = _evaluate(
        program,
        """
        const parent = add('position: relative; width: 400px; height: 100px');
        add('position: absolute; left: 100px; width: 50px; height: 20px; anchor-name: --a', parent);
        const root = add('', parent).attachShadow({ mode: 'open' });
        const ids = ['anchor', 'inner', 'outer', 'named', 'by-name', 'by-name-outside', 'by-default', 'back'];
        root.innerHTML = ids.map((id) => `<i id="${id}" part="${id}"></i>`).join('');
        const place = '@keyframes place { from, to { left: anchor(--a left, 2px) } }';
        sheet(`${place} @keyframes back { from, to { left: revert-layer } }
          div::part(outer) { animation: place 1s paused }
          div::part(by-name-outside) { left: anchor(--n left, 3px) }
          div::part(back) { animation: back 1s paused }`);
        sheet(`${place} @keyframes name { from, to { anchor-name: --n } }
          @keyframes anchors { from, to { position-anchor: --a } }
          i { position: absolute; top: 0; width: 10px; height: 10px }
          #anchor { left: 200px; anchor-name: --a }
          #inner { animation: place 1s paused }
          #named { left: 70px; animation: name 1s paused }
          #by-name { left: anchor(--n left, 4px) }
          #by-default { left: anchor(left, 5px); animation: anchors 1s paused }
          #back { left: anchor(--a left, 6px) }`, root);
        return ids.map((id) => read(root.getElementById(id), 'left'));
        """,
    )
    assert got == ["200px", "200px", "100px", "70px", "70px", "3px", "200px", "200px"]


def test_counter_styles_of_keyframes(program: Path) -> None:
    """They are looked up in the tree of the sheet with the `@keyframes`, where the page has no style of the name."""
    got = _evaluate(
        program,
        """
        const root = add().attachShadow({ mode: 'open' });
        const ids = ['wide', 'by-keyframes', 'decimal', 'from-outside'];
        root.innerHTML = ids.map((id) => `<b id="${id}" part="${id}"></b>`).join('');
        const list = '@keyframes list { from, to { list-style-type: wide } }';
        sheet(`${list} div::part(from-outside) { animation: list 1s paused }`);
        sheet(`${list} @counter-style wide { system: cyclic; symbols: "WWWWWWWWWW"; suffix: "" }
          b { display: list-item; list-style: decimal inside; counter-set: list-item 1; width: max-content }
          #wide { list-style-type: wide }
          #by-keyframes { animation: list 1s paused }`, root);
        const [wide, byKeyframes, decimal, fromOutside] =
          ids.map((id) => root.getElementById(id).getBoundingClientRect().width);
        return [wide > decimal && decimal > 0, byKeyframes === wide, fromOutside === decimal];
        """,
    )
    assert got == [True, True, True]


def test_numbers_of_siblings_in_keyframes(program: Path) -> None:
    """For a sheet outside of the element's tree it is the first and only one, but not in a function of a transform,
    where Chrome does not ask for the tree."""
    got = _evaluate(
        program,
        """
        const root = add().attachShadow({ mode: 'open' });
        root.innerHTML = '<i></i><i id="inner"></i><i></i><i part="outer"></i>';
        const keyframes = `@keyframes siblings {
          from { width: calc(sibling-index() * 10px); flex-grow: sibling-index(); order: sibling-index();
            translate: calc(sibling-index() * 10px) 10px; transform: translateX(calc(sibling-index() * 10px)) }
          to { width: 100px; flex-grow: 10; translate: 100px 10px; transform: translateX(100px); order: 11 } }`;
        sheet(`${keyframes} div::part(outer) { animation: siblings 1s steps(2, start) paused }`);
        sheet(`${keyframes} i { display: block }
          #inner { animation: siblings 1s steps(2, start) paused }`, root);
        const values = (element) =>
          ['width', 'flex-grow', 'order', 'translate', 'transform'].map((name) => read(element, name));
        return [values(root.getElementById('inner')), values(root.querySelector('[part]'))];
        """,
    )
    assert got == [
        ["60px", "6", "7", "60px 10px", "matrix(1, 0, 0, 1, 60, 0)"],
        ["55px", "5.5", "6", "55px 10px", "matrix(1, 0, 0, 1, 70, 0)"],
    ]


# What an animation does to a style


def test_place_of_an_animation_in_the_cascade(program: Path) -> None:
    """It comes above what rules and the style attribute say, but for what is important, and below those of scripts."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { from, to { order: 1; flex-grow: 1; --x: a; width: 10px !important; tab-size: 1 } }
          @keyframes b { from, to { order: 2; --x: b } }
          div { flex-grow: 5 !important; width: 5px }`);
        const element = add('animation: a 100s, b 100s; order: 7; --x: own; --y: var(--x)');
        const child = add('order: inherit', element);
        const values = (each) => ['order', 'flex-grow', '--x', '--y', 'width', 'tab-size'].map((name) => read(each, name));
        const all = [values(element), values(child)];
        element.animate({ order: ['3', '3'] }, 100000);
        all.push(read(element, 'order'));
        element.style.animationName = 'b, a';
        all.push(read(element, '--x'));
        return all;
        """,
    )
    assert got == [
        ["2", "5", "b", "b", "5px", "1"],
        ["2", "5", "b", "b", "5px", "1"],
        "3",
        "a",
    ]


# The keyframes of a rule, those that getKeyframes() gives, each as its offset, its easing, how
# it adds up and what it sets, and more of the style of the element.
_KEYFRAME_CASES: dict[str, tuple[str, str, list[Any]]] = {
    "simple": (
        "from { color: rgb(0, 0, 0) } to { color: rgb(255, 255, 255) }",
        "",
        [[0, "ease", "auto", {"color": "rgb(0, 0, 0)"}], [1, "ease", "auto", {"color": "rgb(255, 255, 255)"}]],
    ),
    "easings": (
        "from { order: 0; animation-timing-function: linear } 50% { order: 1 }"
        " to { order: 2; animation-timing-function: step-end }",
        "animation-timing-function: step-start",
        [
            [0, "linear", "auto", {"order": "0"}],
            [0.5, "steps(1, start)", "auto", {"order": "1"}],
            [1, "steps(1)", "auto", {"order": "2"}],
        ],
    ),
    "shorthands": (
        "from { margin: 8px } to { margin: 16px }",
        "",
        [
            [offset, "ease", "auto", dict.fromkeys(("marginBottom", "marginLeft", "marginRight", "marginTop"), value)]
            for offset, value in ((0, "8px"), (1, "16px"))
        ],
    ),
    "no last keyframe": (
        "from { order: 3 }",
        "order: 7",
        [[0, "ease", "auto", {"order": "3"}], [1, "ease", "replace", {"order": "7"}]],
    ),
    "neither first nor last": (
        "50% { order: 3 }",
        "order: 7",
        [
            [0, "ease", "replace", {"order": "7"}],
            [0.5, "ease", "auto", {"order": "3"}],
            [1, "ease", "replace", {"order": "7"}],
        ],
    ),
    "one that only some have": (
        "from { order: 1; tab-size: 2 } to { order: 2 }",
        "tab-size: 6",
        [[0, "ease", "auto", {"order": "1", "tabSize": "2"}], [1, "ease", "auto", {"order": "2", "tabSize": "6"}]],
    ),
    "important ones do not count": (
        "from { order: 1 } to { order: 2 !important; tab-size: 3 }",
        "order: 9; tab-size: 6",
        [[0, "ease", "auto", {"order": "1", "tabSize": "6"}], [1, "ease", "auto", {"order": "9", "tabSize": "3"}]],
    ),
    "the same offset again": (
        "from { padding-top: 50px } 50%, from { padding-top: 30px } 75%, 85%, 50% { padding-top: 20px }"
        " 100%, 85% { padding-top: 70px } 85.1% { padding-top: 60px } 85% { padding-top: 30px }",
        "",
        [
            [0, "ease", "auto", {"paddingTop": "30px"}],
            [0.5, "ease", "auto", {"paddingTop": "20px"}],
            [0.75, "ease", "auto", {"paddingTop": "20px"}],
            [0.85, "ease", "auto", {"paddingTop": "30px"}],
            [0.851, "ease", "auto", {"paddingTop": "60px"}],
            [1, "ease", "auto", {"paddingTop": "70px"}],
        ],
    ),
    "variables": (
        "to { order: var(--order) }",
        "--order: 4",
        [[0, "ease", "replace", {"order": "0"}], [1, "ease", "auto", {"order": "4"}]],
    ),
}


@pytest.mark.parametrize(("rule", "style", "expected"), _KEYFRAME_CASES.values(), ids=_KEYFRAME_CASES)
def test_keyframes_that_a_script_gets(program: Path, rule: str, style: str, expected: list[Any]) -> None:
    """They have computed values, and what a first or a last one leaves out is what the element has of its own, in a
    keyframe of its own where the rule has none."""
    got = _evaluate(
        program,
        f"""
        sheet('@keyframes a {{ {rule} }}');
        const element = add('animation-name: a; animation-duration: 100s; {style}');
        return only(element).effect.getKeyframes().map(
          ({{ offset, computedOffset, easing, composite, ...values }}) => {{
            if (offset !== computedOffset) throw new Error(`${{computedOffset}}`);
            return [offset, easing, composite, values];
          }});
        """,
    )
    assert got == expected


def test_two_blocks_at_one_offset(program: Path) -> None:
    """The later one counts from its offset on. The earlier one goes into it, unless it has another easing or adds up in
    another way: then it stays a keyframe of its own, and what is before it goes to its value."""
    got = _evaluate(
        program,
        """
        const frame = (value, more = '') => `50% { width: ${value}px; ${more} }`;
        const cases = {
          same: frame(100) + frame(200),
          easing: frame(100, 'animation-timing-function: ease') + frame(200, 'animation-timing-function: linear'),
          composition: frame(100, 'animation-composition: add') + frame(200),
        };
        sheet(Object.entries(cases).map(([name, blocks]) =>
          `@keyframes ${name} { from { width: 0px } ${blocks} to { width: 300px } }`).join(' '));
        const result = {};
        for (const name of Object.keys(cases)) {
          const element = add(`width: 10px; animation: ${name} 100s linear paused`);
          const animation = only(element);
          const widths = [25, 50, 75].map((percent) => {
            animation.currentTime = percent * 1000;
            return read(element, 'width');
          });
          const keyframes = animation.effect.getKeyframes().map(
            ({ offset, easing, composite, width }) => `${offset} ${easing} ${composite} ${width}`);
          result[name] = [widths, keyframes];
        }
        return result;
        """,
    )
    first, later, last = "0 linear auto 0px", "0.5 linear auto 200px", "1 linear auto 300px"
    assert got == {
        "same": [["100px", "200px", "250px"], [first, later, last]],
        "easing": [["50px", "200px", "250px"], [first, "0.5 ease auto 100px", later, last]],
        "composition": [["55px", "200px", "250px"], [first, "0.5 linear add 100px", later, last]],
    }


def test_what_keyframes_go_by(program: Path) -> None:
    """A value goes by the element as it is at each time: its font size, its variables and its direction."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { from { width: 0px; margin-inline-start: 0px; height: var(--height) }
                              to { width: 10em; margin-inline-start: 20px; height: 100px } }`);
        const element = add('animation: a 100s -50s linear paused; font-size: 10px; --height: 50px');
        const values = () => ['width', 'margin-left', 'margin-right', 'height'].map((name) => read(element, name));
        const animation = only(element);
        const all = [values()];
        element.style.fontSize = '20px';
        all.push(values());
        element.style.direction = 'rtl';
        all.push(values());
        element.style.setProperty('--height', '0px');
        all.push(values());
        all.push(only(element) === animation);
        return all;
        """,
    )
    assert got == [
        ["50px", "10px", "0px", "75px"],
        ["100px", "10px", "0px", "75px"],
        ["100px", "0px", "10px", "75px"],
        ["100px", "0px", "10px", "50px"],
        True,
    ]


def test_anchors_of_keyframes(program: Path) -> None:
    """A place or a size that goes by another box turns into a percentage: halfway there is half of each."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes leave { from { left: anchor(--a right) } to { left: 10% } }
          @keyframes arrive { from { left: 10% } to { left: anchor(--a right) } }
          @keyframes grow { from { width: anchor-size(--a width) } to { width: 50% } }
          @keyframes fall { from { left: anchor(--none right, 30px) } to { left: 10% } }`);
        const parent = add('position: relative; width: 400px; height: 100px');
        const box = 'position: absolute; width: 10px; height: 10px;';
        add('position: absolute; left: 100px; width: 50px; height: 20px; anchor-name: --a', parent);
        const halfway = (name, property) =>
          read(add(`${box} animation: ${name} 100s steps(2, start)`, parent), property);
        return [halfway('leave', 'left'), halfway('arrive', 'left'), halfway('grow', 'width'), halfway('fall', 'left')];
        """,
    )
    assert got == ["95px", "95px", "125px", "35px"]


def test_compositions_of_a_style(program: Path) -> None:
    """`animation-composition` says how an animation adds up with what is below it, and a keyframe may say it too."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { from, to { width: 10px } }
          @keyframes own { from, to { width: 10px; animation-composition: replace } }`);
        const width = (style) => read(add(`width: 100px; animation: a 100s; ${style}`), 'width');
        const element = add('animation: a 100s; animation-composition: add');
        return [
          width(''),
          width('animation-composition: add'),
          width('animation-composition: accumulate'),
          width('animation-name: own; animation-composition: add'),
          width('animation-name: a, a; animation-duration: 100s; animation-composition: add'),
          only(element).effect.composite,
          only(element).effect.getKeyframes()[0].composite,
        ];
        """,
    )
    assert got == ["10px", "110px", "110px", "10px", "120px", "add", "auto"]


def test_an_animation_of_display(program: Path) -> None:
    """One that takes the element's box away goes on. One that gives it a box starts only if the element has one without
    it, and then keeps it."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes hide { from, to { display: none; order: 3 } }
          @keyframes show { from, to { display: block } }`);
        const hides = add('animation: hide 100s');
        const child = add('animation: hide 100s', hides);
        const values = [read(hides, 'display'), hides.getClientRects().length, hides.getAnimations().length];
        await frames(2);
        const animation = only(hides);
        values.push(animation.playState, read(hides, 'order'), child.getAnimations().length);
        const shows = add('display: none; animation: show 100s');
        values.push(read(shows, 'display'), shows.getAnimations().length);
        shows.style.display = 'inline';
        values.push(read(shows, 'display'));
        shows.style.display = 'none';
        values.push(read(shows, 'display'), shows.getAnimations().length);
        animation.cancel();
        values.push(read(hides, 'display'), hides.getClientRects().length);
        return values;
        """,
    )
    assert got == ["none", 0, 1, "running", "3", 0, "none", 0, "block", "block", 1, "block", 1]


# What a style changes


def test_a_style_changes_an_animation_that_runs(program: Path) -> None:
    """One whose name stays is the same animation, with its time, whatever else changes. A name that goes cancels it."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } } @keyframes b { to { order: 1 } }');
        const element = add('animation: a 100s paused');
        const first = only(element);
        first.currentTime = 30000;
        const log = [];
        const say = () => {
          const animations = element.getAnimations();
          const { duration, iterations } = first.effect.getTiming();
          log.push([names(animations), animations.indexOf(first), first.currentTime, duration, iterations]);
        };
        element.style.animationDuration = '200s';
        element.style.animationIterationCount = '4';
        say();
        element.style.animationName = 'b, a';
        say();
        element.style.animationName = 'a, a';
        say();
        element.style.animationName = 'a';
        say();
        element.style.animationName = 'b';
        say();
        log.push(first.playState);
        element.style.animationName = 'a';
        log.push(only(element) === first);
        return log;
        """,
    )
    assert got == [
        [["a"], 0, 30000, 200000, 4],
        [["b", "a"], 1, 30000, 200000, 4],
        [["a", "a"], 0, 30000, 200000, 4],
        [["a"], 0, 30000, 200000, 4],
        [["b"], -1, None, 200000, 4],
        "idle",
        False,
    ]


def test_what_a_style_changes_only_with_something_else(program: Path) -> None:
    """A running animation takes over a new `animation-composition` with its next other change. And names that change
    places keep their play states: a state counts as new if it is not the one that this place in the list had before."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes fixed { from, to { width: 10px } }
          @keyframes a { to { order: 1 } } @keyframes b { to { order: 1 } }`);
        const element = add('width: 100px; animation: fixed 100s');
        const animation = only(element);
        const look = () => [read(element, 'width'), animation.effect.composite, only(element) === animation];
        const composition = [look()];
        element.style.animationComposition = 'add';
        composition.push(look());
        await frames(2);
        composition.push(look());
        element.style.animationDuration = '200s';
        composition.push(look());

        const pair = add('animation-name: a, b; animation-duration: 100s; animation-play-state: paused, running');
        const states = () => pair.getAnimations().map((one) => `${one.animationName} ${one.playState}`).join();
        const places = [states()];
        pair.style.animationName = 'b, a';
        places.push(states());
        await frames(2);
        places.push(states());
        for (const state of ['running, paused', 'paused, running']) {
          pair.style.animationPlayState = state;
          places.push(states());
        }
        return { composition, places };
        """,
    )
    kept = ["10px", "replace", True]
    assert got == {
        "composition": [kept, kept, kept, ["110px", "add", True]],
        "places": [
            "a paused,b running",
            "b running,a paused",
            "b running,a paused",
            "b running,a paused",
            "b paused,a running",
        ],
    }


def test_a_rule_changes_an_animation_that_runs(program: Path) -> None:
    """Other keyframes count at once: those of a rule that changes, and of one that comes above it or goes."""
    got = _evaluate(
        program,
        """
        const rules = sheet('@keyframes a { from, to { order: 1 } }').cssRules;
        const element = add('animation: a 100s');
        const animation = only(element);
        const orders = [];
        const say = () => orders.push(element.getAnimations()[0] === animation ? read(element, 'order') : 'none');
        say();
        rules[0].cssRules[0].style.order = '2';
        say();
        rules[0].deleteRule('0%, 100%');
        say();
        rules[0].appendRule('from, to { order: 3 }');
        say();
        const later = sheet('@keyframes a { from, to { order: 4 } }');
        say();
        later.disabled = true;
        say();
        rules[0].name = 'b';
        say();
        orders.push(animation.playState);
        return orders;
        """,
    )
    assert got == ["1", "2", "0", "3", "4", "3", "none", "idle"]


def test_play_state_of_a_style(program: Path) -> None:
    """`animation-play-state` pauses an animation and has it go on, until a script has done one of both."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const states = [];
        const start = () => {
          const element = add('animation: a 100s');
          return [element, only(element), () => states.push(only(element).playState)];
        };
        {
          const [element, animation, say] = start();
          say();
          element.style.animationPlayState = 'paused';
          say();
          element.style.animationPlayState = 'running';
          say();
          element.style.animationPlayState = 'paused';
          animation.play();
          say();
          element.style.animationPlayState = 'running';
          say();
          element.style.animationPlayState = 'paused';
          say();
        }
        {
          const [element, animation, say] = start();
          animation.pause();
          element.style.animationPlayState = 'paused';
          say();
          element.style.animationPlayState = 'running';
          say();
        }
        {
          const [element, animation, say] = start();
          animation.cancel();
          element.style.animationPlayState = 'paused';
          states.push(animation.playState, element.getAnimations().length);
          animation.play();
          say();
        }
        return states;
        """,
    )
    assert got == [
        "running",
        "paused",
        "running",
        "running",
        "running",
        "running",
        "paused",
        "paused",
        "idle",
        0,
        "running",
    ]


def test_what_a_script_sets_stays(program: Path) -> None:
    """A member of the timing, the keyframes or an effect that a script has set no longer goes by the style. As in Blink,
    the update that brings a change of the style still shows the style's own keyframes, until time goes on."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { from, to { order: 1 } } @keyframes b { from, to { order: 2 } }');
        const element = add('animation: a 100s');
        const { effect } = only(element);
        effect.updateTiming({ duration: 5000 });
        element.style.animation = 'a 200s 7s 3 reverse';
        const values = [];
        const say = () => {
          const { duration, delay, iterations, direction } = only(element).effect.getTiming();
          values.push([duration, delay, iterations, direction]);
        };
        say();
        element.style.animationDelay = '0s';
        effect.setKeyframes({ order: ['8', '8'] });
        element.style.animationIterationCount = '9';
        say();
        document.head.lastChild.sheet.cssRules[0].cssRules[0].style.order = '5';
        values.push(read(element, 'order'));

        const other = add('animation: b 100s');
        only(other).effect = new KeyframeEffect(other, { order: ['6', '6'] }, 3000);
        other.style.animationDuration = '50s';
        values.push(read(other, 'order'), only(other).effect.getTiming().duration);
        // The first frames can have the time that the clock already had in a script that ran for longer than a frame.
        const animation = only(element);
        do { await nextFrame(); } while (animation.currentTime === 0);
        values.push(read(element, 'order'), read(other, 'order'));
        return values;
        """,
    )
    assert got == [[5000, 7000, 3, "reverse"], [5000, 0, 9, "reverse"], "5", "2", 3000, "8", "6"]


def test_what_ends_the_animations_of_an_element(program: Path) -> None:
    """They end with its box, and in a removal, after which they start anew. A move that keeps the state keeps them."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { from, to { order: 1 } }');
        const parent = add();
        const element = add('animation: a 100s', parent);
        const target = add();
        let animation = only(element);
        const states = [];
        const say = () => {
          const before = animation;
          states.push(before.playState);
          animation = element.getAnimations()[0];
          states.push(!animation ? 'none' : animation === before ? 'same' : 'new');
          animation ??= before;
        };
        element.style.visibility = 'hidden';
        say();
        parent.style.display = 'none';
        say();
        parent.style.display = '';
        say();
        target.append(element);
        say();
        parent.moveBefore(element, null);
        say();
        element.remove();
        say();
        return states;
        """,
    )
    assert got == ["running", "same", "idle", "none", "idle", "new", "idle", "new", "running", "same", "idle", "none"]


# Pseudo-elements


def test_an_animation_that_hides_its_pseudo_element(program: Path) -> None:
    """It goes on without the box, where one of a pseudo-element that a rule hides ends."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes hide { from, to { display: none; order: 3 } }
          .with::before { content: "x" } .hide::before { animation: hide 100s } .gone::before { display: none }`);
        const element = add();
        const styles = () => ['display', 'order'].map((name) => read(element, name, '::before'));
        element.className = 'with';
        const values = [styles()];
        element.className = 'with hide';
        values.push(styles());
        await frames(2);
        const [animation] = document.getAnimations();
        values.push(animation.playState, styles());
        element.className = 'with hide gone';
        values.push(styles(), animation.playState, document.getAnimations().length);
        return values;
        """,
    )
    assert got == [["inline", "0"], ["none", "3"], "running", ["none", "3"], ["none", "0"], "idle", 0]


def test_an_animation_that_hides_a_new_pseudo_element(program: Path) -> None:
    """It never starts if the first style of the pseudo-element gives no box. One that hides a pseudo-element which is
    there goes on, but not without its `content`."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes hide { from, to { display: none; order: 4 } }
          @keyframes empty { from, to { content: none; order: 4 } }
          @keyframes appear { from { display: none } to { display: block; order: 4 } }
          .box { float: left } .box::before { content: "x"; display: block; width: 20px }
          .item { display: list-item } .item::marker { content: "x" }
          .hide::before, .hide::marker, dialog::backdrop { animation: hide 100s }
          .empty::before, .empty::marker { animation: empty 100s }
          .appear::before { animation: appear 100s }
          .halfway::before { animation: appear 100s -50s linear paused }
          .delayed::before { animation: hide 100s 100s }
          .filled::before { animation: hide 100s 100s backwards }`);
        const started = new Set();
        document.addEventListener('animationstart', ({ target }) => started.add(target));
        const count = (element) => element.getAnimations({ subtree: true }).length;
        const host = (first, then = '') => {
          const element = add();
          element.className = first;
          if (then) {
            count(element);
            element.className += ` ${then}`;
          }
          return element;
        };
        const hosts = {
          hide: host('box hide'), empty: host('box empty'), appear: host('box appear'), halfway: host('box halfway'),
          delayed: host('box delayed'), filled: host('box filled'),
          hideLater: host('box', 'hide'), emptyLater: host('box', 'empty'), again: host('box', 'hide'),
          marker: host('item empty'), markerLater: host('item', 'empty'), markerWithoutDisplay: host('item hide'),
          backdrop: document.body.appendChild(document.createElement('dialog')),
        };
        hosts.backdrop.showModal();
        const again = [count(hosts.again)];
        hosts.again.style.display = 'none';
        again.push(count(hosts.again));
        hosts.again.style.display = '';

        const state = (name) => {
          const element = hosts[name];
          if (name.startsWith('marker')) return [count(element), read(element, 'content', '::marker')];
          const pseudo = name === 'backdrop' ? '::backdrop' : '::before';
          const values = [count(element), read(element, 'display', pseudo), read(element, 'order', pseudo)];
          return name === 'backdrop' ? values : [...values, read(element, 'content', pseudo), element.offsetWidth];
        };
        const states = () => Object.fromEntries(Object.keys(hosts).map((name) => [name, state(name)]));
        const first = states();
        await frames(3);
        const last = states();
        return {
          again, first, isSame: JSON.stringify(first) === JSON.stringify(last),
          started: Object.keys(hosts).filter((name) => started.has(hosts[name])),
        };
        """,
    )
    never = [0, "block", "0", '"x"', 0]
    assert got == {
        "again": [1, 0],
        "first": {
            "hide": never,
            "empty": never,
            "appear": never,
            "halfway": [1, "block", "2", '"x"', 20],
            "delayed": [1, "block", "0", '"x"', 20],
            "filled": never,
            "hideLater": [1, "none", "4", '"x"', 0],
            "emptyLater": never,
            "again": never,
            "marker": [0, '"x"'],
            "markerLater": [0, '"x"'],
            # Nothing hides a marker by its `display`.
            "markerWithoutDisplay": [1, '"x"'],
            "backdrop": [0, "block", "0"],
        },
        "isSame": True,
        "started": ["halfway", "hideLater", "markerWithoutDisplay"],
    }


def test_what_a_change_leaves_behind(program: Path) -> None:
    """In Chrome too, an element keeps what an animation gave it until another change of its own style, or longer."""
    got = _evaluate(
        program,
        """
        const rules = sheet(`@keyframes order { from, to { order: 1 } } @keyframes empty { from, to { order: 1 } }
          @keyframes move { to { transform: translateX(10px) } }`).cssRules;
        const restyle = (element) => element.style.setProperty('color', 'red');

        // The keyframes lose their only block.
        const emptied = add('animation: empty 100s paused');
        const ofEmptied = [read(emptied, 'order')];
        rules[1].deleteRule('0%, 100%');
        ofEmptied.push(read(emptied, 'order'));
        restyle(emptied);
        ofEmptied.push(read(emptied, 'order'));

        // An animation goes whose effect a script has given to another element.
        const owner = add('animation: order 100s paused');
        const target = add();
        only(owner).effect.target = target;
        const ofTarget = [read(owner, 'order'), read(target, 'order')];
        owner.style.animation = '';
        ofTarget.push(read(owner, 'order'), read(target, 'order'));
        restyle(target);
        ofTarget.push(read(target, 'order'));

        // One of a transform ends in its delay, in which it holds what is fixed.
        const mover = add('margin-left: 50px; animation: move 100s 100s');
        const fixed = add('position: fixed; left: 0', mover);
        const isHeld = () => fixed.getBoundingClientRect().left === mover.getBoundingClientRect().left;
        const ofMover = [isHeld()];
        only(mover).cancel();
        ofMover.push(isHeld());
        await frames(2);
        ofMover.push(isHeld());
        restyle(mover);
        ofMover.push(isHeld());
        return [ofEmptied, ofTarget, ofMover];
        """,
    )
    assert got == [["1", "0", "1"], ["0", "1", "0", "1", "0"], [True, True, True, False]]


def test_animations_of_pseudo_elements(program: Path) -> None:
    """Those of ::marker, ::before, ::after and ::backdrop, as Chrome gave them for the same script."""
    got = _evaluate(
        program,
        """
        document.body.innerHTML = `<style>
          @keyframes shade { from { color: rgb(0, 0, 0); opacity: 0; background-color: rgb(0, 0, 0) }
                             to { color: rgb(100, 100, 100); opacity: 1; background-color: rgb(100, 100, 100) } }
          li, li::before, li::after, li::marker, dialog::backdrop { animation: shade 100s -50s linear paused }
          li::before, li::after { content: "x" }
          li.gone::before { content: none }
          li.plain::marker { animation: none }</style><ol><li>a</li></ol><dialog>b</dialog>`;
        const item = document.querySelector('li');
        const dialog = document.querySelector('dialog');
        dialog.showModal();
        await frames(2);
        const list = () => document.getAnimations().map((animation) =>
          `${animation.effect.target.localName}${animation.effect.pseudoElement ?? ''} ${animation.playState}`);
        const styles = (element, pseudo) => {
          const style = getComputedStyle(element, pseudo);
          return [style.color, style.opacity, style.backgroundColor, style.animationName].join(' | ');
        };
        const result = {
          all: list(),
          own: item.getAnimations().length,
          subtree: item.getAnimations({ subtree: true }).map((animation) => animation.effect.pseudoElement),
          marker: styles(item, '::marker'),
          before: styles(item, '::before'),
          backdrop: styles(dialog, '::backdrop'),
        };
        const [marker, before] = ['::marker', '::before'].map((pseudo) =>
          item.getAnimations({ subtree: true }).find((animation) => animation.effect.pseudoElement === pseudo));
        item.className = 'gone';
        result.withoutBefore = [list(), before.playState, styles(item, '::before')];
        item.className = 'plain';
        result.withoutMarker = [list(), marker?.playState ?? 'none', styles(item, '::marker')];
        dialog.close();
        result.closed = [list(), styles(dialog, '::backdrop')];
        item.style.listStyle = 'none';
        item.className = '';
        result.noMarkerBox = [list(), styles(item, '::marker')];
        return result;
        """,
    )
    halfway = "rgb(50, 50, 50) | 0.5 | rgb(50, 50, 50) | shade"
    # A marker takes the color alone.
    marker = "rgb(50, 50, 50) | 1 | rgba(0, 0, 0, 0)"
    item, item_marker, before, after, backdrop = (
        f"{name} paused" for name in ("li", "li::marker", "li::before", "li::after", "dialog::backdrop")
    )
    assert got == {
        "all": [item, item_marker, before, after, backdrop],
        "own": 1,
        "subtree": [None, "::marker", "::before", "::after"],
        "marker": f"{marker} | shade",
        "before": halfway,
        "backdrop": halfway,
        "withoutBefore": [[item, item_marker, after, backdrop], "idle", f"{marker} | shade"],
        "withoutMarker": [[item, before, after, backdrop], "idle", f"{marker} | none"],
        "closed": [[item, before, after], "rgb(0, 0, 0) | 1 | rgba(0, 0, 0, 0) | shade"],
        "noMarkerBox": [[item, before, after], f"{marker} | shade"],
    }


def test_a_marker_of_no_list_item(program: Path) -> None:
    """Its animations end with it, though the rule that starts them still matches."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes fade { to { color: red } } .item::marker { animation: fade 100s }');
        const item = add('display: list-item');
        item.className = 'item';
        const [first] = document.getAnimations();
        const seen = [first.playState];
        for (const display of ['block', 'list-item']) {
          item.style.display = display;
          seen.push(document.getAnimations().map((animation) => animation === first), first.playState);
        }
        return seen;
        """,
    )
    assert got == ["running", [], "idle", [False], "idle"]


def test_an_animation_of_a_placeholder(program: Path) -> None:
    """It is of an element in the control's own tree, so it shows in the style, but no script gets it or its events."""
    got = _evaluate(
        program,
        """
        document.body.innerHTML = `<style>
          @keyframes fade { from { opacity: 0 } to { opacity: 1 } }
          input::placeholder, div { animation: fade 100s -50s linear paused }</style><input placeholder=a><div></div>`;
        const log = listen(document);
        await frames(3);
        const input = document.querySelector('input');
        const { animationName, opacity } = getComputedStyle(input, '::placeholder');
        const targets = (animations) => animations.map((animation) => animation.effect.target.localName);
        return {
          style: [animationName, opacity],
          animations: [targets(document.getAnimations()), targets(input.getAnimations({ subtree: true }))],
          log,
        };
        """,
    )
    assert got == {"style": ["fade", "0.5"], "animations": [["div"], []], "log": ["start fade 50"]}


# Events


def test_events_of_an_animation(program: Path) -> None:
    """Each fires in the frame after the time that calls for it, with the time that the animation had run for."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const element = add('animation: a 100s 100s 3 paused');
        const log = listen(document.body);
        const animation = only(element);
        const steps = [];
        const step = async (time) => {
          if (time !== undefined) animation.currentTime = time;
          log.length = 0;
          await frames(3);
          steps.push(log.join(', '));
        };
        await step();
        for (const time of [100000, 150000, 300000, 400000, 100000, 0, 400000]) await step(time);
        element.style.display = 'none';
        await step();
        element.style.display = '';
        await step();
        only(element).currentTime = 150000;
        await step();
        only(element).currentTime = 125000;
        element.style.animation = 'none';
        await step();
        return steps;
        """,
    )
    assert got == [
        "",
        "start a 0",
        "",
        "iteration a 200",
        "end a 300",
        "start a 300",
        "end a 0",
        "start a 0, end a 300",
        "",
        "",
        "start a 0",
        "cancel a 125",
    ]


def test_events_of_an_animation_without_a_script_that_reads(program: Path) -> None:
    """A Page updates the styles of such a document in its frames, so an animation starts, runs and ends by itself."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { to { width: 10px } } @keyframes b { to { opacity: 0.5 } }
          @keyframes c { from, to { order: 1 } }
          .on { animation: a 40ms 2 } .on::before { content: "x"; animation: b 40ms 10ms } .last { animation: c 10ms }`);
        const element = add();
        const log = listen(document.body);
        await frames(2);
        const once = (type, count) => new Promise((resolve) => {
          document.body.addEventListener(type, () => { if (!--count) resolve(); });
        });
        const both = once('animationend', 2);
        element.className = 'on';
        await both;
        log.sort();
        const last = once('animationend', 1);
        element.className = 'last';
        await last;
        return log.filter((entry) => !entry.startsWith('iteration'));
        """,
    )
    assert got == ["end a 0.08", "end b 0.04 ::before", "start a 0", "start b 0 ::before", "start c 0", "end c 0.01"]


def test_what_an_event_has(program: Path) -> None:
    """An AnimationEvent bubbles, is trusted and names its animation, and a script can make one."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const element = add();
        const event = await new Promise((resolve) => {
          document.body.onanimationstart = resolve;
          element.style.animation = 'a 100s -1s';
        });
        const say = ({ type, bubbles, cancelable, composed, isTrusted, animationName, elapsedTime, pseudoElement }) =>
          [type, bubbles, cancelable, composed, isTrusted, animationName, elapsedTime, pseudoElement];
        return [
          event.constructor.name,
          event.target === element,
          say(event),
          event.animation === only(element),
          say(new AnimationEvent('x')),
          say(new AnimationEvent('y', { animationName: 'n', elapsedTime: 0.5, pseudoElement: '::q', bubbles: true })),
        ];
        """,
    )
    assert got == [
        "AnimationEvent",
        True,
        ["animationstart", True, True, False, True, "a", 1, ""],
        True,
        ["x", False, False, False, False, "", 0, ""],
        ["y", True, False, False, False, "n", 0.5, "::q"],
    ]


def test_prefixed_names_of_events(program: Path) -> None:
    """A trusted event goes to the listeners of its prefixed name on a target that has none of its own name."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const log = [];
        const hear = (target, name, type) => target.addEventListener(type, (event) => log.push(`${name} ${event.type}`));
        const element = add();
        hear(element, 'element', 'webkitAnimationStart');
        hear(document.body, 'body', 'webkitAnimationStart');
        hear(document.body, 'body', 'animationstart');
        document.onwebkitanimationstart = (event) => log.push(`document ${event.type}`);
        element.style.animation = 'a 100s';
        await frames(3);
        element.dispatchEvent(new AnimationEvent('animationstart', { bubbles: true }));
        element.dispatchEvent(new AnimationEvent('webkitAnimationStart'));
        return log;
        """,
    )
    assert got == [
        "element webkitAnimationStart",
        "body animationstart",
        "document webkitAnimationStart",
        "body animationstart",
        "element webkitAnimationStart",
    ]


def test_what_a_script_does_fires_events(program: Path) -> None:
    """finish(), cancel(), a null effect and another effect fire the events of the times that they give."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const run = async (f) => {
          const element = add('animation: a 100s paused');
          const log = listen(element);
          await frames(3);
          log.length = 0;
          await f(only(element), element);
          await frames(3);
          element.remove();
          return log.slice();
        };
        return [
          await run((animation) => animation.finish()),
          await run((animation) => { animation.currentTime = 50; animation.cancel(); }),
          await run((animation) => { animation.cancel(); animation.play(); }),
          await run((animation) => { animation.effect = null; }),
          await run((animation, element) => {
            animation.currentTime = 2000;
            animation.effect = new KeyframeEffect(element, null, 1000);
          }),
          await run((animation) => { animation.currentTime = 150000; animation.currentTime = 50000; }),
        ];
        """,
    )
    assert got == [["end a 100"], ["cancel a 0.05"], ["cancel a 0", "start a 0"], ["end a 100"], ["end a 1"], []]


def test_events_come_in_the_order_of_their_elements(program: Path) -> None:
    """Those of one frame go by the names of a style, with an element's pseudo-elements after it. Between elements the
    order is that of their addresses, as in Blink, wherever they are in the tree."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { to { order: 1 } } @keyframes b { to { order: 1 } } @keyframes c { to { color: red } }
          .p { display: list-item } .p::marker { animation: c 100s }
          .p::before, .p::after { content: "x"; animation: a 100s }`);
        const log = [];
        document.addEventListener('animationstart', ({ target, pseudoElement, animationName }) => {
          log.push(`${target.id}${pseudoElement} ${animationName}`);
        });
        const elements = [0, 1, 2].map(() => document.createElement('div'));
        // Elements that are in no tree compare by their addresses.
        elements.sort((a, b) => (a.compareDocumentPosition(b) & Node.DOCUMENT_POSITION_PRECEDING ? 1 : -1));
        elements.forEach((element, i) => {
          element.id = i;
          element.style.animation = i === 1 ? 'b 100s, a 100s' : 'a 100s';
          document.body.prepend(element);
        });
        elements[1].className = 'p';
        await frames(3);
        return log;
        """,
    )
    assert got == ["0 a", "1 b", "1 a", "1::marker c", "1::before a", "1::after a", "2 a"]


# Order and time


def test_order_of_animations(program: Path) -> None:
    """Those of styles come by the tree, before those that scripts made and those that no longer go by a style."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } } @keyframes b { to { order: 1 } } @keyframes c { to { order: 1 } }');
        const first = add();
        const second = add('animation: b 100s');
        const script = first.animate({ order: '1' }, 100000);
        script.id = 'script';
        first.style.animation = 'c 100s, a 100s';
        const list = () => document.getAnimations().map((animation) => animation.id || animation.animationName);
        const lists = [list()];
        second.after(first);
        lists.push(list());
        const free = second.getAnimations()[0];
        second.style.animation = 'none';
        read(second, 'order');
        free.play();
        lists.push(list());
        return lists;
        """,
    )
    assert got == [["c", "a", "b", "script"], ["b", "c", "a", "script"], ["c", "a", "script", "b"]]


def test_timelines_of_a_style(program: Path) -> None:
    """One with `animation-timeline: none` stays at its start. One that goes by scrolling has no behaviour here, so an
    animation with it changes nothing."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { from, to { order: 1 } }');
        const orders = ['auto', 'none', 'scroll()', 'view()'].map((timeline) => {
          const element = add(`animation: a 100s; animation-timeline: ${timeline}`);
          const [animation] = element.getAnimations();
          return [read(element, 'order'), animation?.timeline === document.timeline];
        });
        const element = add('animation: a 100s; animation-timeline: scroll()');
        read(element, 'order');
        element.style.animationTimeline = 'auto';
        orders.push(read(element, 'order'));
        return orders;
        """,
    )
    assert got == [["1", True], ["1", False], ["0", False], ["0", False], "1"]


def test_times_and_promises_of_a_css_animation(program: Path) -> None:
    """It starts in the frame after the style, `ready` and `finished` tell what goes on, and a new one has its own."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const element = add('animation: a 100s');
        const animation = only(element);
        const all = [[animation.pending, animation.startTime]];
        all.push(await animation.ready === animation, animation.pending);
        // The two are rounded in ways of their own, as in Blink, so that they can differ in the last digit.
        all.push(Math.round((animation.startTime - document.timeline.currentTime) * 1000) <= 0);
        const { finished } = animation;
        element.style.animation = 'none';
        read(element, 'order');
        all.push(await finished.then(() => 'finished', (error) => error.name), animation.startTime);
        element.style.animation = 'a 100s';
        const next = only(element);
        all.push(next === animation);
        next.finish();
        all.push(await next.finished === next, next.playState, element.getAnimations().length);
        element.style.animationDuration = '200s';
        all.push(only(element) === next, next.playState);
        return all;
        """,
    )
    assert got == [[True, None], True, False, True, "AbortError", None, False, True, "finished", 0, True, "running"]


def test_ready_goes_by_the_play_state_of_the_style(program: Path) -> None:
    """It is a new promise once the style plays or pauses the animation, which nothing else has to read before."""
    got = _evaluate(
        program,
        """
        sheet('@keyframes a { to { order: 1 } }');
        const element = add('animation: a 100s paused');
        const animation = only(element);
        const all = [];
        for (const state of ['running', 'paused', 'paused']) {
          const { ready } = animation;
          await ready;
          element.style.animationPlayState = state;
          const next = animation.ready;
          all.push([next === ready, animation.pending, next === animation.ready]);
        }
        const { ready } = animation;
        animation.pause();
        return [...all, animation.ready === ready];
        """,
    )
    assert got == [[False, True, True], [False, True, True], [True, False, True], True]


@pytest.mark.parametrize(
    ("rule", "style", "expected"),
    [
        ("to { width: 90px }", "", "within a frame"),
        ("to { opacity: 0 }", "", "long"),
        ("from, to { width: 90px }", "", "long"),
        ("to { opacity: 0 }", "display: none", "long"),
    ],
)
def test_idle_time_beside_an_animation(program: Path, rule: str, style: str, expected: str) -> None:
    """As in Chrome, no frame ends an idle period for what the compositor runs, or for what changes nothing."""
    got = _evaluate(
        program,
        f"""
        sheet('@keyframes a {{ {rule} }}');
        add('animation: a 100s; {style}');
        await frames(3);
        await new Promise((resolve) => setTimeout(resolve, 100));
        let longest = 0;
        for (let i = 0; i < 20; i++) {{
          longest = Math.max(longest, await new Promise((resolve) =>
            requestIdleCallback((deadline) => resolve(deadline.timeRemaining()))));
          await new Promise((resolve) => setTimeout(resolve, 5));
        }}
        return longest > 17 ? 'long' : 'within a frame';
        """,
    )
    assert got == expected


def test_a_style_that_animations_were_told_of_in_a_container(program: Path) -> None:
    """A query of a container's size can name the animation, and the units of the container go by its size."""
    got = _evaluate(
        program,
        """
        sheet(`@keyframes a { from, to { margin-left: 10cqw } }
          .outer { container-type: inline-size; width: 100px }
          @container (width > 150px) { .inner { animation: a 100s } }`);
        const outer = add();
        outer.className = 'outer';
        const inner = add('', outer);
        inner.className = 'inner';
        const values = [read(inner, 'margin-left'), inner.getAnimations().length];
        outer.style.width = '200px';
        values.push(read(inner, 'margin-left'), inner.getAnimations().length);
        const animation = only(inner);
        outer.style.width = '300px';
        values.push(read(inner, 'margin-left'), only(inner) === animation);
        outer.style.width = '100px';
        values.push(read(inner, 'margin-left'), animation.playState);
        return values;
        """,
    )
    assert got == ["0px", 0, "20px", 1, "30px", True, "0px", "idle"]
