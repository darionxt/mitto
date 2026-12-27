"""Tests of what script-made animations do to the styles of a Page: the values that getComputedStyle() and layout read
while one runs, the order in which several add up, and commitStyles().

They run in the Page program that MITTO_PAGE_PROGRAM names, as tests/test_page_events.py does. What they hold a Page to
is what the standard says, what Blink's own tests of the same classes hold Chrome to, and the web-platform-tests of Web
Animations and CSS that Chrome passes. An animation is paused at the time that a test reads it at, unless the test is
about time passing.
"""

import base64
import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

from tests.page_fonts import font

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
# For hit tests, which find nothing in a viewport without a size, as the program's is unless it is given one.
_WITH_VIEWPORT = ("--html=<!DOCTYPE html><body>", "--viewport=800x600")

# What the scripts below share.
_PRELUDE = """
  const error = (f) => { try { f(); return null; } catch (e) { return `${e.name}: ${e.message}`; } };
  const nextFrame = () => new Promise((resolve) => requestAnimationFrame(resolve));
  const add = (style = '', parent = document.body) => {
    const div = parent.appendChild(document.createElement('div'));
    div.style.cssText = style;
    return div;
  };
  const read = (element, property, pseudo) => getComputedStyle(element, pseudo).getPropertyValue(property);
  // An animation of 1 second that stands still at `progress`.
  const still = (element, keyframes, progress, options = {}) => {
    const animation = element.animate(keyframes, { duration: 1000, fill: 'both', ...options });
    animation.pause();
    animation.currentTime = progress * 1000;
    return animation;
  };
"""


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _evaluate(program: Path, body: str, *options: str) -> Any:
    """Return what the body of an async function returns, as JSON keeps it, from the program with `options`."""
    result = subprocess.run(
        [program, *options, "-"],
        input=f"(async () => {{ {_PRELUDE} {body} }})().then((value) => JSON.stringify(value))",
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return json.loads(result.stdout)


# Values between keyframes

# A property, its keyframes, the element's own style, and the value at some points of the way.
_VALUE_CASES: list[tuple[str, str, str, dict[float, str]]] = [
    ("opacity", "['0', '1']", "", {0: "0", 0.25: "0.25", 1: "1"}),
    ("opacity", "['0.5', '1', '0']", "", {0.25: "0.75", 0.5: "1", 0.75: "0.5"}),
    ("flex-grow", "['1', 'calc(1 + 2)']", "", {0.5: "2"}),
    ("z-index", "['-3', '-2']", "position: relative", {0.4: "-3", 0.5: "-2"}),
    ("z-index", "['auto', '4']", "position: relative", {0.4: "auto", 0.5: "4"}),
    ("position", "['static', 'relative']", "", {0.4: "static", 0.5: "relative"}),
    ("--x", "['a', 'b']", "", {0.4: "a", 0.5: "b"}),
    # What a keyframe leaves out is the element's own value.
    ("opacity", "['1']", "opacity: 0.2", {0: "0.2", 0.5: "0.6", 1: "1"}),
    ("opacity", "['inherit', 'initial']", "", {0.5: "1"}),
    ("opacity", "['var(--from)', '1']", "--from: 0.5", {0.5: "0.75"}),
    ("opacity", "['revert-layer', '1']", "opacity: 0.5", {0.5: "0.75"}),
    # Lengths.
    ("width", "['100px', '200px']", "", {0: "100px", 0.25: "125px", 1: "200px"}),
    ("margin-left", "['1em', '40px']", "font-size: 20px", {0.5: "30px"}),
    ("letter-spacing", "['normal', '10px']", "", {0.5: "5px"}),
    ("line-height", "['1', '2']", "font-size: 10px", {0.5: "15px"}),
    ("line-height", "['1', '40px']", "font-size: 10px", {0.4: "10px", 0.5: "40px"}),
    ("tab-size", "['4', '8']", "", {0.5: "6"}),
    ("max-width", "['none', '100px']", "", {0.4: "none", 0.5: "100px"}),
    # Colors, as css/css-color/animation/color-interpolation.html has them.
    ("color", "['black', 'orange']", "", {0.3: "rgb(77, 50, 0)", 0.6: "rgb(153, 99, 0)"}),
    ("color", "['green']", "color: rgb(255, 255, 0)", {0.3: "rgb(179, 217, 0)", 1: "rgb(0, 128, 0)"}),
    ("background-color", "['transparent', 'blue']", "", {0.5: "rgba(0, 0, 255, 0.5)"}),
    # In Chrome 157, a legacy color underneath is one of oklab() only on its way.
    ("background-color", "['oklch(45% 0.2 264)']", "background-color: red", {0: "rgb(255, 0, 0)"}),
    ("border-top-color", "['currentcolor', 'rgb(100, 0, 0)']", "color: rgb(0, 0, 100)", {0.5: "rgb(50, 0, 50)"}),
    ("fill", "['none', 'red']", "", {0.4: "none", 0.5: "rgb(255, 0, 0)"}),
    ("stroke", "['black', 'orange']", "", {0.3: "rgb(77, 50, 0)"}),
    # Transforms, whose computed style is their matrix for the box.
    ("transform", "['none', 'translate(100px, 40px)']", "", {0.25: "matrix(1, 0, 0, 1, 25, 10)"}),
    ("transform", "['translateX(10px)', 'scale(3)']", "", {0.5: "matrix(2, 0, 0, 2, 5, 0)"}),
    ("transform", "['scale(2)', 'translate(50%)']", "width: 100px", {0.5: "matrix(1.5, 0, 0, 1.5, 25, 0)"}),
    ("transform", "['scale(0)', 'translate(10px)']", "", {0.4: "matrix(0, 0, 0, 0, 0, 0)"}),
    ("rotate", "['none', '30deg']", "", {0.25: "7.5deg"}),
    ("rotate", "['x 90deg', 'x 180deg']", "", {0.5: "x 135deg"}),
    ("scale", "['1', '3 2']", "", {0.5: "2 1.5"}),
    ("translate", "['10px', '50% 20px']", "", {0.5: "calc(25% + 5px) 10px"}),
    ("transform-origin", "['left top', 'right bottom']", "width: 100px; height: 40px", {0.5: "50px 20px"}),
    # Lists of lengths, and sizes that may have keywords.
    ("background-position-x", "['left', 'right']", "", {0.25: "25%"}),
    ("background-size", "['10px 10px', '30px 20px']", "", {0.5: "20px 15px"}),
    ("background-size", "['10px 10px', 'auto 20px']", "", {0.4: "10px 10px", 0.5: "auto 20px"}),
    ("border-top-left-radius", "['10px', '30px 50px']", "", {0.5: "20px 30px"}),
    ("object-position", "['50% 50%', 'left top']", "", {0.5: "25% 25%"}),
    (
        "clip",
        "['rect(0px, 10px, 20px, auto)', 'rect(10px, 30px, 20px, auto)']",
        "",
        {0.5: "rect(5px, 20px, 20px, auto)"},
    ),
    ("stroke-dasharray", "['10px, 20px', '30px']", "", {0.5: "20px, 25px"}),
    ("offset-rotate", "['auto', 'auto 90deg']", "", {0.5: "auto 45deg"}),
    ("zoom", "['1', '3']", "", {0.5: "2"}),
    # Shapes and paths.
    ("clip-path", "['circle(10px at 0% 0%)', 'circle(30px at 50% 50%)']", "", {0.5: "circle(20px at 25% 25%)"}),
    (
        "clip-path",
        "['inset(10px)', 'xywh(20px 20px 100% 100%)']",
        "",
        {0.5: "inset(15px calc(0% - 5px) calc(0% - 5px) 15px)"},
    ),
    ("clip-path", "['circle(10px)', 'ellipse(10px 20px)']", "", {0.4: "circle(10px)", 0.5: "ellipse(10px 20px)"}),
    (
        "clip-path",
        "['shape(from 0px 0px, line to 10px 10px)', 'shape(from 10px 0px, line to 30px 10%)']",
        "",
        {0.5: "shape(from 5px 0px, line to 20px calc(5% + 5px))"},
    ),
    ("shape-outside", "['circle(10px)', 'circle(30px)']", "float: left", {0.5: "circle(20px)"}),
    # A path underneath goes over into another path() alone.
    (
        "clip-path",
        "['shape(from 0px 0px, line by 80px 0px, line by 0px 80px, close)']",
        "clip-path: path('m 0 0 l 40 0 l 0 40 z')",
        {
            0.4: 'path("M 0 0 L 40 0 L 40 40 Z")',
            0.5: "shape(from 0px 0px, line by 80px 0px, line by 0px 80px, close)",
        },
    ),
    ("offset-path", "['ray(10deg)', 'ray(20deg)']", "", {0.5: "ray(15deg)"}),
    # In Chrome 157, a zoom of the element's own counts twice for a center in a keyframe.
    ("offset-path", "['ray(0deg at 10px 10%)', 'ray(0deg at 30px 30%)']", "zoom: 2", {0.5: "ray(0deg at 40px 20%)"}),
    ("offset-path", "['ray(0deg at 30px)']", "zoom: 2; offset-path: ray(0deg at 10px)", {0.5: "ray(0deg at 35px 50%)"}),
    ("d", "['path(\"M 0 0 h 10\")', 'path(\"M 10 0 H 40\")']", "", {0.5: 'path("M 5 0 H 25")'}),
    ("corner-top-left-shape", "['round', 'scoop']", "", {0.5: "superellipse(0)"}),
    # Shadows and filters, of which the shorter list gets more that change nothing.
    ("box-shadow", "['none', 'rgb(0, 0, 200) 20px 10px']", "", {0.5: "rgba(0, 0, 200, 0.5) 10px 5px 0px 0px"}),
    ("text-shadow", "['red 0px 0px', 'red 10px 20px 4px']", "", {0.5: "rgb(255, 0, 0) 5px 10px 2px"}),
    ("filter", "['none', 'opacity(0.5) blur(10px)']", "", {0.5: "opacity(0.75) blur(5px)"}),
    ("filter", "['blur(4px)', 'sepia(1)']", "", {0.4: "blur(4px)", 0.5: "sepia(1)"}),
    ("filter", "['brightness(calc(-1))', 'brightness(1)']", "", {0.5: "brightness(0)", 0.75: "brightness(0.5)"}),
    ("filter", "['saturate(calc(-100%))', 'saturate(100%)']", "", {0.75: "saturate(0.5)"}),
    ("backdrop-filter", "['hue-rotate(0deg)', 'hue-rotate(180deg)']", "", {0.25: "hue-rotate(45deg)"}),
    # The tracks of a grid, and the rules in its gaps.
    (
        "grid-template-columns",
        "['1fr [a] 10px auto', '2fr [b] 20px min-content']",
        "",
        {0.4: "1.4fr [a] 14px auto", 0.5: "1.5fr [b] 15px min-content"},
    ),
    ("grid-template-columns", "['10px 30px', '30px 40px']", "display: grid", {0.5: "20px 35px"}),
    ("grid-template-rows", "['10px 20px', '10px']", "", {0.4: "10px 20px", 0.5: "10px"}),
    ("column-rule-color", "['repeat(2, red)', 'blue']", "", {0.3: "rgb(179, 0, 77), rgb(179, 0, 77)"}),
    ("row-rule-width", "['10px, 20px', '30px']", "row-rule-style: solid", {0.5: "20px, 25px"}),
    # Images, of which Chrome shows a cross-fade() that a sheet may not have yet, and only of a url() in a background.
    (
        "border-image-source",
        "['url(data:,a)', 'linear-gradient(red, blue)']",
        "",
        {
            0: 'url("data:,a")',
            0.25: 'cross-fade(url("data:,a") 75%, linear-gradient(rgb(255, 0, 0), rgb(0, 0, 255)))',
        },
    ),
    ("list-style-image", "['none', 'url(data:,b)']", "", {0.4: "none", 0.5: 'url("data:,b")'}),
    (
        "background-image",
        "['url(data:,a), url(data:,b)', 'url(data:,c)']",
        "",
        {0.25: ", ".join(f'cross-fade(url("data:,{name}") 75%, url("data:,c"))' for name in "ab")},
    ),
    (
        "background-image",
        "['linear-gradient(red, blue)', 'url(data:,b)']",
        "",
        {0.4: "linear-gradient(rgb(255, 0, 0), rgb(0, 0, 255))", 0.5: 'url("data:,b")'},
    ),
    ("mask-image", "['url(data:,a)', 'url(data:,b)']", "", {0.4: 'url("data:,a")', 0.5: 'url("data:,b")'}),
    ("border-image-slice", "['0', '1 fill']", "", {0.4: "0", 0.5: "1 fill"}),
    ("border-image-slice", "['0 10%', '1 20%']", "", {0.25: "0.25 12.5%"}),
    ("border-image-slice", "['calc(-10)', '20']", "", {0: "0", 0.5: "5"}),
    # An animated number of the image's pixels is zoomed, unlike a declared one.
    ("border-image-slice", "['10', '30']", "zoom: 2", {0.5: "40"}),
    ("border-image-slice", "['30']", "zoom: 2; border-image-slice: 10", {0: "10", 0.5: "35"}),
    ("border-image-width", "['10px 20% 30 40px', '80px 70% 60 50px']", "", {0.3: "31px 35% 39 43px"}),
    ("border-image-width", "['10%', '20px']", "", {0: "10%", 0.3: "calc(7% + 6px)", 1: "calc(0% + 20px)"}),
    ("border-image-outset", "['1 2px', '3 4px']", "", {0.5: "2 3px"}),
    # Fonts, whose sizes and palettes are lengths and mixes of palettes on the way.
    ("font-size", "['10px', '20px']", "", {0.3: "13px"}),
    ("font-size", "['initial', '23px']", "font-family: monospace", {0: "13px", 0.5: "18px"}),
    ("font-weight", "['bold', '900']", "", {0.5: "800"}),
    # Unlike a stretch, a weight that a calculation takes out of the range is brought back into it first.
    ("font-weight", "['calc(2000)', '500']", "", {0.5: "750"}),
    ("font-weight", "['calc(-500)', '500']", "", {0.5: "250.5"}),
    ("font-stretch", "['ultra-condensed', 'condensed']", "", {0.5: "62.5%"}),
    ("font-stretch", "['calc(50% - 100%)', '100%']", "", {0: "0%", 0.5: "25%"}),
    ("font-style", "['normal', 'oblique 10deg']", "", {0: "normal", 0.25: "oblique 2.5deg", 1: "oblique 10deg"}),
    ("font-style", "['oblique', 'oblique 14deg']", "", {0.4: "oblique", 0.5: "oblique 14deg"}),
    ("font-style", "['italic', 'oblique 20deg']", "", {0.4: "italic", 0.5: "oblique 20deg"}),
    ("font-variation-settings", '[\'"wght" 1, "wdth" 2\', \'"wdth" 4, "wght" 3\']', "", {0.5: '"wdth" 3, "wght" 2'}),
    ("font-size-adjust", "['cap-height 0.4', 'cap-height 0.8']", "", {0.5: "cap-height 0.6"}),
    ("font-size-adjust", "['calc(1 - 2)', '1']", "", {0: "0", 0.75: "0.5"}),
    ("font-palette", "['light', 'dark']", "", {0.3: "palette-mix(in oklab, light 70%, dark 30%)", 1: "dark"}),
    # Single properties.
    ("aspect-ratio", "['1 / 2', '2 / 1']", "", {0: "0.5 / 1", 0.5: "1 / 1"}),
    ("aspect-ratio", "['auto', '2']", "", {0.4: "auto", 0.5: "2 / 1"}),
    ("contain-intrinsic-width", "['auto 10px', 'auto 20px']", "zoom: 2", {0.5: "auto 15px"}),
    (
        "dynamic-range-limit",
        "['no-limit', 'standard']",
        "",
        {0.25: "dynamic-range-limit-mix(standard 25%, no-limit 75%)", 1: "standard"},
    ),
    ("text-size-adjust", "['60%', '50%']", "", {0.5: "55%"}),
    ("interest-delay-start", "['1.25s']", "", {0: "0.25s", 0.5: "0.75s"}),
    ("interest-delay-end", "['normal', '2s']", "", {0.4: "normal", 0.5: "2s"}),
    ("text-indent", "['10%', '30px']", "", {0.5: "calc(5% + 15px)"}),
    ("text-indent", "['0px hanging', '50px hanging']", "", {0.5: "25px hanging"}),
    # Chrome takes a keyframe that is left out for one without a keyword.
    ("text-indent", "['40px']", "text-indent: 10px hanging", {0: "0px", 0.5: "20px"}),
    ("text-decoration-inset", "['auto', '11px 21px']", "font-size: 16px", {0: "1px", 0.5: "6px 11px"}),
    ("text-decoration-inset", "['auto', '0px']", "text-decoration-thickness: 3px; zoom: 2", {0.5: "0.5px"}),
    # Chrome has no color for currentcolor here, and mixes the numbers of two color spaces as they are.
    ("scrollbar-color", "['black white', 'white black']", "", {0.2: "rgb(51, 51, 51) rgb(204, 204, 204)"}),
    ("scrollbar-color", "['currentcolor red', 'blue red']", "", {0.5: "rgba(0, 0, 255, 0.5) rgb(255, 0, 0)"}),
    ("scrollbar-color", "['rgb(200, 0, 0) red', 'oklab(0.5 0 0) red']", "", {0.5: "rgb(100, 0, 0) rgb(255, 0, 0)"}),
]


@pytest.mark.parametrize(("name", "keyframes", "style", "expected"), _VALUE_CASES)
def test_values_between_keyframes(
    program: Path, name: str, keyframes: str, style: str, expected: dict[float, str]
) -> None:
    """Values that go over into each other do so step by step, and the others halfway."""
    member = name if name.startswith("--") else "".join(name.split("-")[:1] + [s.title() for s in name.split("-")[1:]])
    got = _evaluate(
        program,
        f"""
        const element = add({json.dumps(style)});
        const animation = still(element, {{ {json.dumps(member)}: {keyframes} }}, 0);
        return {json.dumps(list(expected))}.map((progress) => {{
          animation.currentTime = progress * 1000;
          return read(element, {json.dumps(name)});
        }});
        """,
    )
    assert dict(zip(expected, got, strict=True)) == expected


# The syntax and the initial value of a registered custom property, its keyframes, the element's own style, and the value
# at some points of the way.
_REGISTERED_VALUE_CASES: list[tuple[str, str, str, str, dict[float, str]]] = [
    ("<angle>", "0deg", "['100deg', '0.5turn']", "", {0.25: "120deg"}),
    ("<color>", "black", "['rgb(100, 100, 100)', 'rgb(200, 200, 200)']", "", {0.5: "rgb(150, 150, 150)"}),
    # An angle beyond the largest is taken back to it only once it is between two.
    ("<angle>", "0deg", "['4e15deg', '0deg']", "", {0: "2.86708e+15deg", 0.5: "2e+15deg"}),
    ("<angle>", "0deg", "['calc(infinity * 1deg)', '0deg']", "", {0.5: "2.86708e+15deg", 1: "0deg"}),
    ("<color>", "black", "['currentcolor', 'rgb(100, 0, 0)']", "color: rgb(0, 0, 100)", {0.5: "rgb(50, 0, 50)"}),
    # Halves go away from zero, unlike those of an integer property.
    ("<integer>", "0", "['1', '4']", "", {0.4: "2", 0.5: "3"}),
    ("<integer>", "0", "['-3', '-2']", "", {0.4: "-3", 0.5: "-3", 0.6: "-2"}),
    ("<number>", "0", "['1', 'calc(1 + 2)']", "", {0.25: "1.5"}),
    ("<percentage>", "0%", "['10%', '20%']", "", {0.5: "15%"}),
    ("<resolution>", "1dppx", "['96dpi', '3dppx']", "", {0.5: "2dppx"}),
    ("<time>", "0s", "['500ms', '1.5s']", "", {0.5: "1s"}),
    ("<length>", "0px", "['1em', '36px']", "font-size: 20px", {0.25: "24px"}),
    ("<length>", "0px", "['1em', '30px']", "font-size: 10px; zoom: 2", {0.5: "20px"}),
    (
        "<length-percentage>",
        "0px",
        "['100px', '50%']",
        "",
        {0: "calc(0% + 100px)", 0.5: "calc(25% + 50px)", 1: "50%"},
    ),
    ("<transform-function>", "scale(1)", "['rotate(10deg)', 'rotate(30deg)']", "", {0.5: "rotate(20deg)"}),
    (
        "<transform-list>",
        "scale(1)",
        "['translateX(100px) scale(2)', 'translateX(200px) scale(4)']",
        "",
        {0.5: "translateX(150px) scale(3)"},
    ),
    (
        "<transform-list>",
        "scale(1)",
        "['translateX(1em)', 'translateX(30px)']",
        "font-size: 10px; zoom: 2",
        {0.5: "translateX(20px)"},
    ),
    # A matrix that waits for the box is no value of a custom property.
    (
        "<transform-function>",
        "scale(1)",
        "['translateX(50%)', 'scale(4)']",
        "",
        {0.4: "translateX(50%)", 0.5: "scale(4)"},
    ),
    # Lists go over value by value if they are of one length.
    ("<length>+", "1px", "['10px 20px', '30px 60px']", "", {0.25: "15px 30px"}),
    ("<length>+", "1px", "['10px 20px', '30px']", "", {0.4: "10px 20px", 0.5: "30px"}),
    ("<color>#", "black", "['red, lime', 'blue, blue']", "", {0.5: "rgb(128, 0, 128), rgb(0, 128, 128)"}),
    # So do two values that the same part of a syntax takes.
    ("<number> | <length>", "0", "['10px', '20px']", "", {0.5: "15px"}),
    ("<number> | <length>", "0", "['10', '20px']", "", {0.4: "10", 0.5: "20px"}),
    ("<custom-ident>", "z", "['a', 'b']", "", {0.4: "a", 0.5: "b"}),
    ("*", "z", "['1px', '2px']", "", {0.4: "1px", 0.5: "2px"}),
    # What a keyframe says about the property itself, whose initial value is not the element's.
    ("<length>", "40px", "['20px']", "--x: 10px", {0.5: "15px"}),
    ("<length>", "40px", "['initial', '20px']", "--x: 10px", {0.5: "30px"}),
    ("<length>", "40px", "['revert-layer', '20px']", "--x: 10px", {0.5: "15px"}),
    ("<length>", "40px", "['var(--none)', '20px']", "--x: 10px", {0.5: "30px"}),
    ("<length>", "40px", "['var(--y)', '20px']", "--y: 60px", {0.5: "40px"}),
    ("<length>", "40px", "['red', '20px']", "--x: 10px", {0.4: "40px", 0.5: "20px"}),
    # A keyframe that refers to its own property unsets it all the way to the next one.
    ("<length>", "40px", "['var(--x)', '20px']", "--x: 10px", {0: "40px", 0.9: "40px", 1: "40px"}),
]


@pytest.mark.parametrize(("syntax", "initial_value", "keyframes", "style", "expected"), _REGISTERED_VALUE_CASES)
def test_registered_values_between_keyframes(
    program: Path, syntax: str, initial_value: str, keyframes: str, style: str, expected: dict[float, str]
) -> None:
    """The syntax of a registered custom property says how its values go over."""
    got = _evaluate(
        program,
        f"""
        CSS.registerProperty({{
          name: '--x', syntax: {json.dumps(syntax)}, inherits: false, initialValue: {json.dumps(initial_value)},
        }});
        const element = add({json.dumps(style)});
        const animation = still(element, {{ '--x': {keyframes} }}, 0);
        return {json.dumps(list(expected))}.map((progress) => {{
          animation.currentTime = progress * 1000;
          return read(element, '--x');
        }});
        """,
    )
    assert dict(zip(expected, got, strict=True)) == expected


def test_registered_values_that_add_to_what_is_underneath(program: Path) -> None:
    """Halfway between two keyframes that add to the initial value, as the web-platform-tests of each type have it."""
    got = _evaluate(
        program,
        """
        let count = 0;
        const halfway = (syntax, initialValue, keyframes, composite = 'add') => {
          const name = `--x${++count}`;
          CSS.registerProperty({ name, syntax, inherits: false, initialValue });
          const element = add();
          still(element, { [name]: keyframes }, 0.5, { composite });
          return read(element, name);
        };
        const list = ['translateX(100px) scale(2)', ['translateX(200px) scale(3)', 'translateX(300px) scale(4)']];
        return {
          color: halfway('<color>', 'rgb(50, 50, 50)', ['rgb(100, 100, 100)', 'rgb(200, 200, 200)']),
          integer: halfway('<integer>', '10', ['1', '2']),
          length: halfway('<length>', '100px', ['200px', '300px']),
          percentage: halfway('<length-percentage>', '100px', ['200%', '300%']),
          function: halfway('<transform-function>', 'translateX(100px)', ['translateX(200px)', 'translateX(300px)']),
          added: halfway('<transform-list>', ...list),
          accumulated: halfway('<transform-list>', ...list, 'accumulate'),
          values: halfway('<length>+', '1px 2px', ['10px 20px', '30px 40px']),
          percentages: halfway('<length-percentage>#', '1px, 2%', ['10%, 20px', '30%, 40px']),
          fewer: halfway('<length>+', '1px', ['10px 20px', '30px 40px']),
          none: halfway('<transform-list> | none', 'none', ['scale(2)', 'scale(4)']),
          other: halfway('<number> | <length>', '5', ['10px', '20px']),
        };
        """,
    )
    assert got == {
        "color": "rgb(200, 200, 200)",
        "integer": "12",
        "length": "350px",
        "percentage": "calc(250% + 100px)",
        "function": "translateX(350px)",
        "added": "translateX(100px) scale(2) translateX(250px) scale(3.5)",
        "accumulated": "translateX(350px) scale(4.5)",
        "values": "21px 32px",
        "percentages": "calc(20% + 1px), calc(2% + 30px)",
        # Nothing that they could add to.
        "fewer": "20px 30px",
        "none": "scale(3)",
        "other": "15px",
    }


def test_what_leads_back_to_an_animated_registered_property(program: Path) -> None:
    """Each keyframe counts, so that all in the circle have no value, whichever comes first."""
    got = _evaluate(
        program,
        """
        CSS.registerProperty({ name: '--x', syntax: '<length>', inherits: false, initialValue: '10px' });
        return [['var(--x)', 'var(--y)'], ['var(--y)', 'var(--x)'], ['var(--x)', '30px']].map((keyframes) => {
          const element = add('--x: 20px; --y: var(--x); width: var(--x); height: var(--y, 5px)');
          still(element, { '--x': keyframes }, 0.5);
          return ['--x', '--y', 'width', 'height'].map((property) => read(element, property));
        });
        """,
    )
    assert got == [["10px", "", "10px", "5px"], ["10px", "", "10px", "5px"], ["10px", "10px", "10px", "10px"]]


@pytest.mark.parametrize("is_registered", [True, False])
def test_others_go_by_an_animated_custom_property(program: Path, is_registered: bool) -> None:
    """All but the properties of animations and transitions, for which an animated value is none."""
    got = _evaluate(
        program,
        f"""
        if ({json.dumps(is_registered)}) {{
          CSS.registerProperty({{ name: '--x', syntax: '<time>', inherits: true, initialValue: '0s' }});
        }}
        """
        """
        const style = `interest-delay-start: var(--x, 5s); transition-property: none; transition-delay: var(--x);
                       transition-duration: var(--x, 5s)`;
        const look = (element) => ['--x', 'interest-delay-start', 'transition-delay', 'transition-duration'].map(
          (property) => read(element, property));
        const element = add(`--x: 1s; ${style}`);
        const child = add(style, element);
        const before = look(child);
        const animation = still(element, { '--x': ['3s', '3s'] }, 0.5);
        const during = [look(element), look(child)];
        animation.cancel();
        return [before, ...during, look(child)];
        """,
    )
    without = ["1s", "1s", "1s", "1s"]
    # The element's own go by the value without the animation.
    assert got == [without, ["3s", "3s", "1s", "1s"], ["3s", "3s", "0s", "5s"], without]


# How `--x` comes to a value that attr() has a part in, of which an element tries to make a URL.
_FROM_ATTRIBUTES = """
  let count = 0;
  const url = (syntax, initialValue, underlying, keyframes, composite = 'replace') => {
    const name = `--x${++count}`;
    CSS.registerProperty({ name, syntax, inherits: false, initialValue });
    const element = document.createElement('div');
    element.dataset.x = '42';
    element.style.cssText = `${name}: ${underlying}; background-image: if(style(${name}): url(data:,a); else: none)`;
    document.body.append(element);
    still(element, { [name]: keyframes }, 0.5, { composite });
    return read(element, 'background-image') === 'none' ? 'none' : 'url';
  };
  const look = (syntax, initialValue, plain, attribute) => [
    url(syntax, initialValue, plain, [plain, plain]),
    url(syntax, initialValue, attribute, [plain, plain]),
    url(syntax, initialValue, plain, [attribute, plain]),
    url(syntax, initialValue, plain, [plain, attribute]),
    url(syntax, initialValue, attribute, [plain]),
    url(syntax, initialValue, plain, [attribute]),
    url(syntax, initialValue, attribute, [plain, plain], 'add'),
    url(syntax, initialValue, plain, [attribute, plain], 'add'),
  ].join(' ');
"""


def test_registered_values_from_attributes(program: Path) -> None:
    """No URL is made of a value that attr() has a part in."""
    got = _evaluate(
        program,
        _FROM_ATTRIBUTES
        + """
        return [
          look('<integer>', '0', '7', 'attr(data-x type(<number>))'),
          look('<number>', '0', '7', 'attr(data-x type(<number>))'),
          look('<length>', '0px', '7px', 'attr(data-x px)'),
        ];
        """,
    )
    assert got == ["url url none none none none none none"] * 3


def test_registered_values_from_attributes_that_add_up_first(program: Path) -> None:
    """Of two values that a type adds up before it interpolates, Chrome 157 goes by the keyframe's, and in a list by the
    one underneath."""
    got = _evaluate(
        program,
        _FROM_ATTRIBUTES
        + """
        return [
          look('<length-percentage>', '0px', '7%', 'attr(data-x px)'),
          look('<transform-function>', 'scale(1)', 'translateX(7px)', 'translateX(attr(data-x px))'),
          look('<transform-list>', 'scale(1)', 'translateX(7px)', 'translateX(attr(data-x px))'),
          look('<number>+', '0', '7 8', '8 attr(data-x type(<number>))'),
        ];
        """,
    )
    assert got == [*["url url none none url none url none"] * 3, "url url none none none none none url"]


def test_values_that_add_to_what_is_underneath(program: Path) -> None:
    """Values add up as the composition tests of each property in the web-platform-tests have them."""
    got = _evaluate(
        program,
        """
        const values = (property, style, keyframes, progresses) => {
          const element = add(style);
          const animation = still(element, keyframes, 0);
          return progresses.map((progress) => {
            animation.currentTime = progress * 1000;
            return read(element, property);
          });
        };
        return {
          both: values('width', 'width: 50px', { width: ['100px', '200px'], composite: 'add' }, [0, 0.5, 1]),
          one: values('width', 'width: 100px', [
            { width: '10px', composite: 'add' }, { width: '100px', composite: 'replace' },
          ], [0, 0.5, 1]),
          color: values('color', 'color: rgb(50, 50, 50)', [
            { color: 'rgb(10, 10, 10)', composite: 'add' }, { color: 'rgb(30, 30, 30)', composite: 'replace' },
          ], [0, 0.2, 1]),
          added: values('transform', 'transform: scale(2)', {
            transform: ['translateX(10px)', 'translateX(20px)'], composite: 'add',
          }, [0, 0.5, 1]),
          accumulated: values('transform', 'transform: translateX(10px) scale(2)', {
            transform: ['translateX(10px)', 'translateX(20px)'], composite: 'accumulate',
          }, [0, 0.5, 1]),
          rotate: values('rotate', 'rotate: 100deg', { rotate: ['10deg', '30deg'], composite: 'add' }, [0, 0.25, 1]),
          scale: values('scale', 'scale: 2 1', { scale: ['3 1', '4 1'], composite: 'add' }, [0, 0.5, 1]),
          translate: values('translate', 'translate: 80px 20px', [
            { translate: 'none', composite: 'add' }, { translate: '0px 40px 60px', composite: 'replace' },
          ], [0, 0.25, 1]),
          shape: values('clip-path', 'clip-path: circle(100px at 25px 25%)', {
            clipPath: ['circle(10px at 25px 75%)', 'circle(50px at 50px 50%)'], composite: 'add',
          }, [0, 0.6, 1]),
          shadow: values('box-shadow', 'box-shadow: rgb(10, 20, 30) 1px 2px 3px 4px', {
            boxShadow: ['rgb(1, 1, 1) 10px 20px', 'rgb(1, 1, 1) 20px 40px'], composite: 'add',
          }, [0.5]),
          filter: values('filter', 'filter: brightness(0.5)', {
            filter: ['brightness(1)', 'brightness(1.5)'], composite: 'accumulate',
          }, [0, 0.5, 1]),
          tracks: values('grid-template-columns', 'grid-template-columns: 1fr [x] 1fr', {
            gridTemplateColumns: ['1fr [a] 1fr', '3fr [b] auto'], composite: 'add',
          }, [0, 0.5, 1]),
          rule: values('column-rule-color', 'column-rule-color: rgb(10, 20, 30)', {
            columnRuleColor: ['rgb(1, 1, 1), rgb(2, 2, 2)', 'rgb(3, 3, 3), rgb(4, 4, 4)'], composite: 'add',
          }, [0.5]),
        };
        """,
    )
    assert got == {
        "both": ["150px", "200px", "250px"],
        "one": ["110px", "105px", "100px"],
        "color": ["rgb(60, 60, 60)", "rgb(54, 54, 54)", "rgb(30, 30, 30)"],
        "added": ["matrix(2, 0, 0, 2, 20, 0)", "matrix(2, 0, 0, 2, 30, 0)", "matrix(2, 0, 0, 2, 40, 0)"],
        "accumulated": ["matrix(2, 0, 0, 2, 20, 0)", "matrix(2, 0, 0, 2, 25, 0)", "matrix(2, 0, 0, 2, 30, 0)"],
        "rotate": ["110deg", "115deg", "130deg"],
        "scale": ["6 1", "7 1", "8 1"],
        "translate": ["80px 20px", "60px 25px 15px", "0px 40px 60px"],
        "shape": ["circle(110px at 50px 100%)", "circle(134px at 65px 85%)", "circle(150px at 75px 75%)"],
        "shadow": ["rgb(10, 20, 30) 1px 2px 3px 4px, rgb(1, 1, 1) 15px 30px 0px 0px"],
        # Where a filter is at 1, it changes nothing, so amounts add up from there.
        "filter": ["brightness(0.5)", "brightness(0.75)", "brightness(1)"],
        "tracks": ["2fr [a] 2fr", "3fr [b] auto", "4fr [b] auto"],
        "rule": ["rgb(12, 22, 32), rgb(13, 23, 33)"],
    }


def test_shadows_of_two_color_spaces_that_accumulate(program: Path) -> None:
    """Chrome 157 adds their components up as they are, and leaves a list alone that does not go with the other."""
    got = _evaluate(
        program,
        """
        return [
          ['boxShadow', 'rgb(100, 0, 0) 1px 1px', 'oklab(0.4 0.1 0.1) 1px 1px'],
          ['filter', 'drop-shadow(rgb(100, 0, 0) 1px 1px)', 'drop-shadow(oklab(0.4 0.1 0.1) 1px 1px)'],
          ['boxShadow', 'oklab(0.4 0.1 0.1) 1px 1px, black 1px 1px inset', 'red 3px 3px, black 3px 3px'],
        ].map(([property, underneath, value]) => {
          const element = add();
          element.style[property] = underneath;
          still(element, { [property]: [value, value], composite: 'accumulate' }, 0);
          return getComputedStyle(element)[property];
        });
        """,
    )
    assert got == [
        "rgb(100, 0, 0) 2px 2px 0px 0px",
        "drop-shadow(rgb(100, 0, 0) 2px 2px 0px)",
        "rgb(255, 0, 0) 3px 3px 0px 0px, rgb(0, 0, 0) 3px 3px 0px 0px",
    ]


def test_what_a_keyframe_inherits(program: Path) -> None:
    """In Chrome 157, a parent's blur counts at the zoom of the element in a keyframe, and at its own without one.

    A parent's path goes over into a shape() by the commands that it is written with, which its text does not have.
    """
    got = _evaluate(
        program,
        """
        const halfway = (property, underneath, style, value) => {
          const parent = add();
          parent.style[property] = underneath;
          const element = add(style, parent);
          element.style[property] = 'inherit';
          const before = getComputedStyle(element)[property];
          still(element, { [property]: ['inherit', value] }, 0.5);
          return [before, getComputedStyle(element)[property]];
        };
        return [
          halfway('filter', 'blur(10px)', 'zoom: 2', 'blur(30px)'),
          halfway('clipPath', "path('m 0 0 l 40 0 l 0 40 z')", '',
                  'shape(from 0px 0px, line by 80px 0px, line by 0px 80px, close)'),
        ];
        """,
    )
    assert got == [
        ["blur(10px)", "blur(17.5px)"],
        ['path("M 0 0 L 40 0 L 40 40 Z")', "shape(from 0px 0px, line by 60px 0px, line by 0px 60px, close)"],
    ]


def test_what_an_animated_shape_covers(program: Path) -> None:
    """Chrome 157 counts more of a shape than its text has.

    A circle or an ellipse without a center is one at 50% 50% to it, so two that add up are at 100% 100%. An arc between
    one radius and two has the first on top of both of the others: here 30px and 40px.
    """
    got = _evaluate(
        program,
        """
        const covered = (style, keyframes, points) => {
          const element = add(`position: fixed; left: 0; top: 0; width: 100px; height: 100px; ${style}`);
          still(element, keyframes, 0.5);
          const hits = points.map(([x, y]) => document.elementFromPoint(x, y) === element);
          const text = read(element, 'clip-path');
          element.remove();
          return [text, ...hits];
        };
        const twice = (shape) => covered(
          `clip-path: ${shape}`, { clipPath: [shape, shape], composite: 'add' }, [[50, 50], [95, 95]]);
        const arc = (radius) => `shape(from 30px 90px, arc to 70px 90px of ${radius} cw large, close)`;
        return [
          twice('circle(20px)'),
          twice('ellipse(20px 10px)'),
          twice('circle(20px at 25% 25%)'),
          covered('', { clipPath: [arc('20px'), arc('40px 60px')] }, [[50, 40], [50, 15]]),
        ];
        """,
        *_WITH_VIEWPORT,
    )
    assert got == [
        ["circle(40px)", False, True],
        ["ellipse(40px 20px)", False, True],
        ["circle(40px at 50% 50%)", True, False],
        ["shape(from 30px 90px, arc to 70px 90px of 20px 30px cw large, close)", True, False],
    ]


def test_an_animated_shape_that_a_child_inherits(program: Path) -> None:
    """It keeps the center at 100% 100% that no text has, but not at another zoom, as Chrome 157 goes by the text there.

    The point is in the parent's circle, which clips the child too, and in the child's own if that is at 50% 50%.
    """
    got = _evaluate(
        program,
        """
        const parent = add('position: fixed; left: 0; top: 0; width: 100px; height: 100px; clip-path: circle(20px)');
        still(parent, { clipPath: ['circle(20px)', 'circle(20px)'], composite: 'add' }, 0.5);
        return ['left: 100px; top: 100px; width: 100px; height: 100px',
                'left: 50px; top: 50px; width: 50px; height: 50px; zoom: 2'].map((style) => {
          const child = add(`position: absolute; clip-path: inherit; ${style}`, parent);
          const { left, right } = child.getBoundingClientRect();
          const hit = document.elementFromPoint(125, 125) === child;
          const text = read(child, 'clip-path');
          child.remove();
          return [text, left, right, hit];
        });
        """,
        *_WITH_VIEWPORT,
    )
    assert got == [["circle(40px)", 100, 200, False], ["circle(40px)", 100, 200, True]]


def test_a_rotation_that_adds_to_an_animated_one(program: Path) -> None:
    """Chrome 157 adds to the start of the one below, then goes back towards none as far as that one was on its way.

    One whose keyframes are the same is not on its way at any time, whatever its easing.
    """
    got = _evaluate(
        program,
        """
        return [
          { rotate: ['0deg', '100deg'] },
          { rotate: ['100deg', '100deg'] },
          { rotate: ['100deg', '100deg'], easing: 'steps(2, start)' },
        ].map((below) => {
          const element = add();
          still(element, below, 0.5);
          still(element, { rotate: ['10deg', '10deg'], composite: 'add' }, 0.5);
          return read(element, 'rotate');
        });
        """,
    )
    assert got == ["5deg", "110deg", "110deg"]


def test_sizes_that_wait_for_layout(program: Path) -> None:
    """Percentages go over, and keywords where interpolate-size or a calc-size() lets them."""
    got = _evaluate(
        program,
        """
        const container = add('width: 200px');
        const width = (from, to, progress, style = '') => {
          const element = add(style, container);
          add('width: 100px; height: 10px', element);
          still(element, { width: [from, to] }, progress);
          return getComputedStyle(element).width;
        };
        return {
          percentage: width('50px', '50%', 0.5),
          numericOnly: [0.4, 0.6].map((progress) => width('auto', '100px', progress)),
          allowKeywords: [0, 0.25, 1].map(
            (progress) => width('auto', '100px', progress, 'interpolate-size: allow-keywords')),
          calcSize: [0, 0.25, 1].map((progress) => width('auto', 'calc-size(auto, size * 2)', progress)),
          minContent: width('calc-size(min-content, 0px)', 'calc-size(min-content, size)', 0.75),
          any: width('max-content', 'calc-size(any, 50px)', 0.75),
          twoBases: [0.4, 0.6].map((progress) => width('auto', 'calc-size(fit-content, size)', progress)),
        };
        """,
    )
    assert got == {
        "percentage": "75px",
        "numericOnly": ["200px", "100px"],
        "allowKeywords": ["200px", "175px", "100px"],
        "calcSize": ["200px", "250px", "400px"],
        "minContent": "75px",
        "any": "62.5px",
        "twoBases": ["200px", "100px"],
    }


def test_colors_of_two_color_spaces(program: Path) -> None:
    """They go over in Oklab, and a color function goes by the element's currentcolor."""
    got = _evaluate(
        program,
        """
        const color = (from, to, style = '') => {
          const element = add(style);
          still(element, { backgroundColor: [from, to] }, 0.6);
          return read(element, 'background-color');
        };
        return [
          color('rgb(0 0 0)', 'color(srgb 1 1 1)'),
          color('color-mix(in srgb, currentcolor, currentcolor)', 'white', 'color: black'),
        ];
        """,
    )
    for text in got:
        assert text.startswith("oklab(")
        lightness, a, b = (float(number) for number in text.removeprefix("oklab(").removesuffix(")").split())
        assert (lightness, a, b) == pytest.approx((0.6, 0, 0), abs=1e-4)


def test_others_go_by_an_animated_value(program: Path) -> None:
    """Children inherit it, units and references count it, and layout gives boxes their size by it."""
    got = _evaluate(
        program,
        """
        const element = add('font-size: 10px; width: 3em; --x: 1; order: var(--x)');
        const child = add('', element);
        const before = [read(element, 'width'), element.offsetWidth, read(child, 'font-size'), read(element, 'order')];
        const animation = still(element, { fontSize: ['40px', '40px'], '--x': ['7', '7'] }, 0.5);
        const during = [read(element, 'width'), element.offsetWidth, read(child, 'font-size'), read(element, 'order')];
        animation.cancel();
        const after = [read(element, 'width'), element.offsetWidth, read(child, 'font-size'), read(element, 'order')];
        return { before, during, after };
        """,
    )
    assert got == {
        "before": ["30px", 30, "10px", "1"],
        "during": ["120px", 120, "40px", "7"],
        "after": ["30px", 30, "10px", "1"],
    }


def test_an_animation_leaves_the_place_of_a_box_alone(program: Path) -> None:
    """A box out of the flow without a place of its own stays where the flow has it, on the line if it is inline."""
    got = _evaluate(
        program,
        """
        const line = add('position: relative; width: 300px');
        line.innerHTML = '<i style="display: inline-block; width: 50px; height: 20px"></i>'
            + '<b style="position: absolute">text</b>';
        const box = line.lastElementChild;
        const before = [box.offsetLeft, box.offsetTop];
        still(box, { opacity: ['0', '1'] }, 0.5);
        return [before[0], box.offsetLeft - before[0], box.offsetTop - before[1], read(box, 'opacity')];
        """,
    )
    assert got == [50, 0, 0, "0.5"]


def test_an_animated_transform_moves_a_box(program: Path) -> None:
    """What a script reads of a box's place counts the transform of that moment, by the size of the box."""
    got = _evaluate(
        program,
        """
        const element = add('position: absolute; left: 10px; top: 20px; width: 100px; height: 40px');
        const animation = still(element, { transform: ['none', 'translateX(100%)'] }, 0);
        const rect = () => { const { x, y, width } = element.getBoundingClientRect(); return [x, y, width]; };
        const rects = [0, 0.5, 1].map((progress) => { animation.currentTime = progress * 1000; return rect(); });
        element.style.width = '50px';
        rects.push(rect());
        animation.cancel();
        return [...rects, rect()];
        """,
    )
    assert got == [[10, 20, 100], [60, 20, 100], [110, 20, 100], [60, 20, 50], [10, 20, 50]]


def test_rules_of_more_gaps_than_a_list_repeats_for(program: Path) -> None:
    """A list of widths repeats up to 1000 of them. One with an automatic repeat() has all of its own, and goes over only
    into one that has as many before and after it."""
    got = _evaluate(
        program,
        """
        const element = add('column-rule-style: solid');
        const between = (start, end, progress) => {
          const animation = still(element, { columnRuleWidth: [start, end] }, progress);
          const widths = read(element, 'column-rule-width').split(/, (?![^(]*[)])/);
          animation.cancel();
          return [widths.length, widths[0], widths.at(-1)];
        };
        const long = 'repeat(1200, 10px), repeat(auto, 20px)';
        return {
          repeats: between('repeat(1500, 10px)', '30px', 0.5),
          equal: between(long, 'repeat(1200, 20px), repeat(auto, 40px)', 0.5),
          shorter: [0.4, 0.6].map((progress) => between(long, 'repeat(1100, 20px), repeat(auto, 40px)', progress)),
          without: [0.4, 0.6].map(
              (progress) => between('repeat(1000, 10px), repeat(auto, 20px)', 'repeat(1000, 30px)', progress)),
          alone: between('repeat(1500, 10px)', 'repeat(auto, 20px)', 0.4),
        };
        """,
    )
    assert got == {
        "repeats": [1000, "20px", "20px"],
        "equal": [1201, "15px", "repeat(auto, 30px)"],
        "shorter": [[1201, "10px", "repeat(auto, 20px)"], [1101, "20px", "repeat(auto, 40px)"]],
        "without": [[1001, "10px", "repeat(auto, 20px)"], [1000, "30px", "30px"]],
        "alone": [1500, "10px", "10px"],
    }


def test_an_animated_row_opens_and_closes(program: Path) -> None:
    """A grid whose row's factor of `fr` is on its way from 0 to 1 has that part of its content's height. As in Blink,
    the row then has the same part of the grid's height."""
    got = _evaluate(
        program,
        """
        const element = add('display: grid; grid-template-rows: 0fr');
        const inner = add('overflow: hidden', element);
        add('height: 100px', inner);
        const animation = still(element, { gridTemplateRows: '1fr' }, 0);
        const heights = [0, 0.25, 0.5, 1].map((progress) => {
          animation.currentTime = progress * 1000;
          return [element.offsetHeight, read(element, 'grid-template-rows')];
        });
        animation.cancel();
        return [...heights, [element.offsetHeight, read(element, 'grid-template-rows')]];
        """,
    )
    assert got == [[0, "0px"], [25, "6.25px"], [50, "25px"], [100, "100px"], [0, "0px"]]


def test_an_animated_image_sizes_its_marker(program: Path) -> None:
    """An image on its way to a wider one has a width in between, which moves the text after the marker. The width is
    rounded once the shares of both images are floats."""
    got = _evaluate(
        program,
        """
        const image = (width) =>
            `url("data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='${width}' height='10'/>")`;
        const textAfter = (style = '') => {
          const item = add(`display: list-item; list-style-position: inside; white-space: nowrap; ${style}`);
          item.textContent = 'x';
          return item;
        };
        const left = (item) => {
          const range = document.createRange();
          range.selectNodeContents(item);
          return range.getBoundingClientRect().left;
        };
        const widths = [1, 10, 30, 2544];
        const plain = widths.map((width) => textAfter(`list-style-image: ${image(width)}`));
        const animated = [[10, 30, 0], [10, 30, 0.25], [10, 30, 0.75], [1, 2544, 0.002]].map(([from, to, progress]) => {
          const item = textAfter();
          still(item, { listStyleImage: [image(from), image(to)] }, progress);
          return item;
        });
        const start = () => left(plain[0]) - 1;
        for (let i = 0; i < 100 && plain.some((item, i) => left(item) - start() !== widths[i]); ++i) {
          await new Promise((resolve) => setTimeout(resolve, 20));
        }
        return [...plain, ...animated].map((item) => left(item) - start());
        """,
        *_WITH_VIEWPORT,
    )
    assert got == [1, 10, 30, 2544, 10, 15, 25, 6.0625]


def test_an_inset_goes_by_the_line_of_a_loaded_font(program: Path) -> None:
    """An inset of `auto` is half as long as the line under the text is thick, but at least 1px and at most 2px. The
    font's own line is 3px thick here."""
    data = base64.b64encode(font({"x": 600})).decode()
    got = _evaluate(
        program,
        f"""
        const font = new FontFace('ruled', 'url(data:font/ttf;base64,{data})');
        document.fonts.add(font);
        await font.load();
        """
        """
        const element = add('font: 60px ruled; text-decoration-thickness: from-font');
        return [0, 0.5].map((progress) => {
          const animation = still(element, { textDecorationInset: ['auto', '11.5px'] }, progress);
          const inset = read(element, 'text-decoration-inset');
          animation.cancel();
          return inset;
        });
        """,
    )
    assert got == ["1.5px", "6.5px"]


def test_an_animated_row_beyond_its_keyframes(program: Path) -> None:
    """An easing can take a factor of `fr` below 0, which no declaration can have. As in Blink it stays so, and the row
    has no height."""
    got = _evaluate(
        program,
        """
        const rows = (style, from, to, progress) => {
          const element = add(style);
          still(element, { gridTemplateRows: [from, to] }, progress, { easing: 'cubic-bezier(0.3, -1, 0.7, 2)' });
          return read(element, 'grid-template-rows');
        };
        return {
          factor: rows('display: none', '0fr 1fr', '1fr 1fr', 0.2),
          minmax: rows('display: none', 'minmax(10px, 0fr) 1fr', 'minmax(10px, 1fr) 1fr', 0.2),
          grid: [0.2, 0.5, 0.8].map((progress) =>
              rows('display: grid; height: 100px', '0fr 1fr', '1fr 1fr', progress)),
        };
        """,
    )
    assert got == {
        "factor": "-0.175258fr 1fr",
        "minmax": "minmax(10px, -0.175258fr) 1fr",
        "grid": ["0px 85.0781px", "33.3281px 66.6719px", "54.0156px 45.9688px"],
    }


def test_an_animation_changes_the_style_only_while_it_is_in_effect(program: Path) -> None:
    """Its fill mode says whether that goes on before it begins and after it ends."""
    got = _evaluate(
        program,
        """
        const values = {};
        for (const fill of ['none', 'forwards', 'backwards', 'both']) {
          const element = add('opacity: 0.5');
          const animation = still(element, { opacity: ['0', '1'] }, 0, { delay: 1000, fill });
          values[fill] = [500, 1000, 1500, 2000].map((time) => {
            animation.currentTime = time;
            return read(element, 'opacity');
          });
        }
        return values;
        """,
    )
    assert got == {
        "none": ["0.5", "0", "0.5", "0.5"],
        "forwards": ["0.5", "0", "0.5", "1"],
        "backwards": ["0", "0", "0.5", "0.5"],
        "both": ["0", "0", "0.5", "1"],
    }


def test_rules_against_animations(program: Path) -> None:
    """An important declaration wins over an animation, which wins over any other, inline or not."""
    got = _evaluate(
        program,
        """
        const element = add('opacity: 0.9');
        still(element, { opacity: ['0.2', '0.2'], order: ['3', '3'] }, 0);
        element.style.setProperty('order', '5', 'important');
        const first = [read(element, 'opacity'), read(element, 'order')];
        element.style.opacity = '0.8';
        element.style.setProperty('order', '6');
        return [first, [read(element, 'opacity'), read(element, 'order')]];
        """,
    )
    assert got == [["0.2", "5"], ["0.2", "3"]]


def test_revert_goes_back_to_the_user_agents_rules(program: Path) -> None:
    """The margin of a heading, which has a unit of the user agent's own, as has that of a paragraph."""
    got = _evaluate(
        program,
        """
        return ['h1', 'p'].map((name) => {
          const element = document.createElement(name);
          element.style = 'font-size: 100px; margin-top: 0';
          document.body.append(element);
          still(element, { marginTop: ['0px', 'revert'] }, 0.5);
          return read(element, 'margin-top');
        });
        """,
    )
    assert got == ["33.5px", "50px"]


# Several animations of one element


def test_effect_stack(program: Path) -> None:
    """A later animation counts over an earlier one, or adds to it if it says so."""
    got = _evaluate(
        program,
        """
        const element = add('order: 100');
        const values = [];
        const log = () => values.push(read(element, 'order'));
        const first = still(element, { order: ['10', '20'] }, 0.5); log();
        const second = still(element, { order: ['1', '3'] }, 0.5, { composite: 'add' }); log();
        const third = still(element, { order: ['0', '8'], composite: ['replace', 'add'] }, 0.5); log();
        second.effect.composite = 'replace'; log();
        third.cancel(); log();
        // The order is the one that they were made in, not the one that they last played in.
        first.currentTime = 1000; log();
        second.cancel(); log();
        first.effect = null; log();
        return values;
        """,
    )
    # The third one keeps half of what is below it, 17 and then 2, and adds 4.
    assert got == ["15", "17", "13", "5", "2", "2", "20", "100"]


def test_a_script_that_changes_an_effect_changes_the_style(program: Path) -> None:
    """New keyframes, another target and another timing show at the next read."""
    got = _evaluate(
        program,
        """
        const [one, two] = [add('order: 1'), add('order: 2')];
        const values = [];
        const log = () => values.push([read(one, 'order'), read(two, 'order'), read(one, 'opacity')]);
        const animation = still(one, { order: ['10', '20'] }, 0.5); log();
        animation.effect.target = two; log();
        animation.effect.setKeyframes({ opacity: ['0', '1'] }); log();
        animation.effect.target = one; log();
        animation.effect.updateTiming({ easing: 'steps(1, start)' }); log();
        animation.effect.setKeyframes([]); log();
        return values;
        """,
    )
    assert got == [
        ["15", "2", "1"],
        ["1", "15", "1"],
        ["1", "2", "1"],
        ["1", "2", "0.5"],
        ["1", "2", "1"],
        ["1", "2", "1"],
    ]


def test_a_removed_animation_changes_the_style_no_more(program: Path) -> None:
    """One that another covers is removed as both have ended, and persist() brings what it does back."""
    got = _evaluate(
        program,
        """
        const element = add('order: 1');
        const options = { duration: 1, fill: 'forwards' };
        const below = element.animate({ order: '10' }, options);
        const above = element.animate({ order: '20' }, { ...options, composite: 'add' });
        const removed = new Promise((resolve) => { below.onremove = resolve; });
        await removed;
        const values = [[below.replaceState, read(element, 'order')]];
        below.persist();
        values.push([below.replaceState, read(element, 'order')]);
        return values;
        """,
    )
    assert got == [["removed", "21"], ["persisted", "30"]]


# Time


def test_a_running_animation_moves_the_style_on(program: Path) -> None:
    """Each frame sees a later value than the one before, and one in a task the one of its time."""
    got = _evaluate(
        program,
        """
        const element = add();
        const animation = element.animate({ opacity: ['0', '1'] }, { duration: 100000 });
        await animation.ready;
        const values = [];
        for (let i = 0; i < 4; ++i) {
          await nextFrame();
          values.push([Number(read(element, 'opacity')), animation.effect.getComputedTiming().progress]);
        }
        return values;
        """,
    )
    values = [value for value, _ in got]
    assert values == sorted(set(values))
    for value, progress in got:
        assert value == pytest.approx(progress, abs=0.000001)


# Pseudo-elements


def test_animations_of_a_pseudo_element(program: Path) -> None:
    """They change its style alone, and neither one that is not there nor one that comes in its place."""
    got = _evaluate(
        program,
        """
        const sheet = document.head.appendChild(document.createElement('style'));
        sheet.textContent = '.with::before { content: "a"; order: 1 }';
        const element = add('order: 5');
        element.className = 'with';
        const values = [];
        const log = () => values.push(
            [read(element, 'order'), read(element, 'order', '::before'), read(element, 'order', '::after')]);
        const animation = still(element, { order: ['10', '20'] }, 0.5, { pseudoElement: '::before' }); log();
        element.className = ''; log();
        element.className = 'with'; log();
        animation.effect.pseudoElement = null; log();
        animation.cancel(); log();
        return values;
        """,
    )
    assert got == [["5", "15", "0"], ["5", "0", "0"], ["5", "1", "0"], ["15", "1", "0"], ["5", "1", "0"]]


def test_animations_of_a_marker(program: Path) -> None:
    """They change only the properties that apply to one."""
    got = _evaluate(
        program,
        """
        const element = add('display: list-item; opacity: 0.5');
        const keyframes = { color: ['rgb(0, 100, 200)', 'rgb(200, 0, 100)'], opacity: ['0.2', '0.8'] };
        const animation = still(element, keyframes, 0.5, { pseudoElement: '::marker' });
        const values = () => ['::marker', null].map(
            (pseudo) => [read(element, 'color', pseudo), read(element, 'opacity', pseudo)]);
        const animated = values();
        animation.cancel();
        return [animated, values()];
        """,
    )
    own = ["rgb(0, 0, 0)", "0.5"]
    assert got == [[["rgb(100, 50, 150)", "1"], own], [["rgb(0, 0, 0)", "1"], own]]


@pytest.mark.parametrize("hidden", ["display: none", "content: none"])
def test_an_animated_pseudo_element_goes_with_its_box(program: Path, hidden: str) -> None:
    """Where a rule takes its box away, the animation is not of the one that comes in its place."""
    got = _evaluate(
        program,
        f"""
        const sheet = document.head.appendChild(document.createElement('style'));
        sheet.textContent = `
          div {{ width: max-content }} div::before {{ content: "text"; order: 1 }} .hidden::before {{ {hidden} }}`;
        const element = add();
        const values = [];
        const log = () => values.push([read(element, 'order', '::before'), element.offsetWidth > 0]);
        const animation = still(element, {{ order: ['10', '20'] }}, 0.5, {{ pseudoElement: '::before' }}); log();
        element.className = 'hidden'; log();
        animation.currentTime = 700; log();
        element.className = ''; log();
        animation.cancel(); log();
        element.className = 'hidden'; log();
        element.className = ''; log();
        return values;
        """,
    )
    assert got == [["15", True], ["1", False], ["1", False], ["1", True], ["1", True], ["1", False], ["1", True]]


def test_an_animation_that_hides_its_pseudo_element(program: Path) -> None:
    """The pseudo-element stays without its box, so the animation goes on, also once the box is back."""
    got = _evaluate(
        program,
        """
        const sheet = document.head.appendChild(document.createElement('style'));
        sheet.textContent = 'div { width: max-content } div::before { content: "text"; order: 1 }';
        const element = add();
        const values = [];
        const log = () => values.push([read(element, 'order', '::before'), element.offsetWidth > 0]);
        const animation = still(
            element, { display: ['none', 'none'], order: ['10', '20'] }, 0.5, { pseudoElement: '::before' });
        log();
        animation.currentTime = 700; log();
        animation.effect.setKeyframes({ order: ['10', '20'] }); log();
        animation.cancel(); log();
        return values;
        """,
    )
    assert got == [["15", False], ["17", False], ["17", True], ["1", True]]


def test_logical_properties_go_by_the_writing_direction_of_the_style(program: Path) -> None:
    """Also where that comes only after the keyframes, and in a pseudo-element, and once the animation was removed."""
    got = _evaluate(
        program,
        """
        const sheet = document.head.appendChild(document.createElement('style'));
        sheet.textContent = 'div::before { content: "a" }';
        const element = add('direction: rtl');
        const margins = (pseudo) => ['top', 'right', 'left'].map((side) => read(element, `margin-${side}`, pseudo));
        still(element, { marginInlineStart: ['1px', '2px'] }, 1);
        still(element, { marginInlineStart: ['3px', '4px'] }, 1, { pseudoElement: '::before' });
        const values = [];
        const log = () => values.push([margins(), margins('::before')]);
        log();
        element.style.direction = 'ltr'; log();
        element.style.writingMode = 'vertical-rl'; log();

        const other = add();
        const options = { duration: 1, fill: 'forwards' };
        const below = other.animate({ marginInlineStart: '5px' }, options);
        other.animate({ marginInlineStart: '6px' }, options);
        await new Promise((resolve) => { below.onremove = resolve; });
        other.style.direction = 'rtl';
        below.commitStyles();
        values.push([other.style.marginLeft, other.style.marginRight]);
        return values;
        """,
    )
    assert got == [
        [["0px", "2px", "0px"], ["0px", "4px", "0px"]],
        [["0px", "0px", "2px"], ["0px", "0px", "4px"]],
        [["2px", "0px", "0px"], ["4px", "0px", "0px"]],
        ["", "5px"],
    ]


# commitStyles()


def test_commit_styles(program: Path) -> None:
    """The inline style gets what the animation and those below it come to, in one change."""
    got = _evaluate(
        program,
        """
        const element = add('order: 1; opacity: 0.5');
        const observer = new MutationObserver(() => {});
        observer.observe(element, { attributes: true });
        still(element, { order: ['10', '20'] }, 0.5);
        const middle = still(element, { order: ['2', '2'], opacity: ['0', '1'], '--x': ['a', 'a'] }, 0.25,
                             { composite: 'add' });
        still(element, { order: ['100', '100'] }, 0.5);
        middle.commitStyles();
        const committed = Object.fromEntries(
            ['order', 'opacity', '--x'].map((name) => [name, element.style.getPropertyValue(name)]));
        const records = observer.takeRecords().map((record) => record.attributeName);
        element.getAnimations().forEach((animation) => animation.cancel());
        return { committed, records, order: read(element, 'order') };
        """,
    )
    assert got == {
        # The middle one adds 0.25 to the element's own 0.5.
        "committed": {"order": "17", "opacity": "0.75", "--x": "a"},
        "records": ["style"],
        "order": "17",
    }


def test_commit_styles_with_a_new_writing_direction(program: Path) -> None:
    """commitStyles() takes in the end of an animation. But the first style of an element, and one with another direction,
    updates the animations with logical properties once more in Blink, and their end is outside then. Chrome 157 fails two
    subtests of commitStyles.html by it."""
    got = _evaluate(
        program,
        """
        const commit = (element, keyframes) => {
          const animation = element.animate(keyframes, { duration: 1 });
          animation.finish();
          animation.commitStyles();
          return [element.style.marginLeft, element.style.marginRight];
        };
        const logical = { marginInlineStart: '20px' };
        const shown = add('margin-left: 10px');
        await new Promise((resolve) => requestAnimationFrame(() => requestAnimationFrame(resolve)));
        const values = [commit(shown, logical)];
        values.push(commit(add('margin-left: 10px'), logical));
        values.push(commit(add('margin-left: 10px'), { marginLeft: '20px' }));
        const read_before = add('margin-left: 10px');
        read(read_before, 'margin-left');
        values.push(commit(read_before, logical));
        read_before.style.direction = 'rtl';
        values.push(commit(read_before, logical), commit(read_before, logical));
        return values;
        """,
    )
    assert got == [["20px", ""], ["10px", ""], ["20px", ""], ["20px", ""], ["20px", "0px"], ["20px", "20px"]]


def test_commit_styles_of_transforms(program: Path) -> None:
    """The style attribute gets the functions, as css/css-transforms/animation/transform-interpolation-inline-value.html
    of the web-platform-tests has them.
    """
    cases = [
        ("translateY(0%)", "translateX(50%)", "translate(25%)"),
        ("translateX(50px)", "translateZ(50px)", "translate3d(25px, 0px, 25px)"),
        ("rotate(0deg)", "rotateX(90deg)", "rotate3d(1, 0, 0, 45deg)"),
        ("scaleX(2)", "scaleY(3)", "scale(1.5, 2)"),
        ("skew(45deg, 0deg)", "skew(0deg, 45deg)", "skew(22.5deg, 22.5deg)"),
        ("perspective(10px)", "perspective(none)", "perspective(20px)"),
        ("matrix(2, 0, 0, 2, 10, 30)", "matrix(4, 0, 0, 6, 14, 10)", "matrix(3, 0, 0, 4, 12, 20)"),
    ]
    got = _evaluate(
        program,
        f"""
        return {json.dumps([[start, end] for start, end, _ in cases])}.map((transform) => {{
          const element = add();
          still(element, {{ transform }}, 0.5).commitStyles();
          return element.style.transform;
        }});
        """,
    )
    assert got == [halfway for _, _, halfway in cases]


def test_commit_styles_of_a_transform_that_goes_by_the_box(program: Path) -> None:
    """Functions that do not match have only a matrix between them, which web-animations/interfaces/Animation/
    commitStyles.html of the web-platform-tests holds to the size of the box."""
    got = _evaluate(
        program,
        """
        const element = add('width: 200px; height: 200px');
        const animation = still(element, { transform: ['translate(100%, 0%)', 'scale(3)'] }, 0.5);
        animation.commitStyles();
        animation.cancel();
        return getComputedStyle(element).transform;
        """,
    )
    assert got == "matrix(2, 0, 0, 2, 100, 0)"


def test_commit_styles_of_turns_that_add_up_about_a_negative_axis(program: Path) -> None:
    """Chrome names a turn about a single axis after it, which leaves no place for the axis' direction."""
    got = _evaluate(
        program,
        """
        return ['rotate3d(-1, 0, 0, 30deg)', 'rotate3d(0, 0, -1, 30deg)'].map((transform) => {
          const element = add(`transform: ${transform}`);
          still(element, { transform: [transform, transform] }, 0.5, { composite: 'accumulate' }).commitStyles();
          return element.style.transform;
        });
        """,
    )
    assert got == ["rotateX(60deg)", "rotateZ(60deg)"]


def test_commit_styles_of_an_animation_at_its_end(program: Path) -> None:
    """One that has just ended commits its last value without filling, and one that was removed still its own."""
    got = _evaluate(
        program,
        """
        const element = add('opacity: 0.1; order: 1');
        const animation = element.animate({ opacity: ['0', '0.9'] }, 1000);
        animation.finish();
        const values = [read(element, 'opacity')];
        animation.commitStyles();
        values.push(element.style.opacity, read(element, 'opacity'));

        const options = { duration: 1, fill: 'forwards' };
        const below = element.animate({ order: '10' }, options);
        element.animate({ order: '20' }, options);
        await new Promise((resolve) => { below.onremove = resolve; });
        below.commitStyles();
        values.push(below.replaceState, element.style.order, read(element, 'order'));
        return values;
        """,
    )
    assert got == ["0.1", "0.9", "0.9", "removed", "10", "20"]


def test_commit_styles_that_throw(program: Path) -> None:
    """It needs an element that has a style attribute and a box."""
    got = _evaluate(
        program,
        """
        const element = add();
        const hidden = add('display: none');
        const commit = (animation) => error(() => animation.commitStyles());
        const plain = document.body.appendChild(document.createElementNS('urn:x', 'x'));
        return [
          commit(new Animation()),
          commit(still(plain, { order: '1' }, 0)),
          commit(still(element, { order: '1' }, 0, { pseudoElement: '::before' })),
          commit(still(hidden, { order: '1' }, 0)),
          hidden.getAttribute('style'),
        ];
        """,
    )
    unstyled = (
        "NoModificationAllowedError: Failed to execute 'commitStyles' on 'Animation': "
        "Animation not associated with a styled element"
    )
    assert got == [
        unstyled,
        unstyled,
        unstyled,
        "InvalidStateError: Failed to execute 'commitStyles' on 'Animation': Target element is not rendered.",
        "display: none;",
    ]
