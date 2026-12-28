"""The values that a page reads through getComputedStyle(), as Chrome 157 gives them.

tests/computed_style_cases.js runs in the Page program, and on a Session for its case with a frame, which the program
has none of. What it gives is compared with what Chrome gave for the same script, which
tests/data/computed_style_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "Computed style", says where a Page's values come from and which it has not.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT = (_TESTS / "computed_style_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "computed_style_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
_FRAME_CASE = "a frame's elements"


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.mark.parametrize("name", [name for name in _CASES if name != _FRAME_CASE])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def _evaluate(script: str, release: str = "157") -> tuple[Any, tuple[str, ...]]:
    """Return what `script` gives as JSON in a Page of that Chrome Release, and the known gaps that the Page reports."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS[release]) as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(script, timeout=TIMEOUT_SECONDS))
            return result, tuple(page.known_gaps)


def test_the_case_with_a_frame_gives_what_chrome_gives() -> None:
    record, _ = _evaluate(_SCRIPT)
    assert record[_FRAME_CASE] == _CASES[_FRAME_CASE]


@pytest.mark.parametrize(
    ("style", "pseudo_element", "name", "value", "is_gap"),
    [
        # A shorthand that cannot say what its longhands are has no value in Chrome either.
        ("border: 1px solid red; border-left-color: blue", "", "border", "", False),
        ("", "", "all", "", False),
        # Chrome reads these off the element's box, if it has one.
        ("width: 50%", "", "width", "100px", False),
        ("width: 50%; display: none", "", "width", "50%", False),
        ("", "::before", "width", "auto", False),
        ("grid-template-columns: 1fr 2fr", "", "grid-template-columns", "1fr 2fr", False),
        # A grid gives its tracks the sizes that layout did.
        ("display: grid; grid-template-columns: 1fr 3fr", "", "grid-template-columns", "50px 150px", False),
        ("display: grid", "", "width", "200px", False),
        ("display: inline-grid", "", "width", "0px", False),
        # A flexible box, `-webkit-box` included, has the layout of Chrome's.
        ("display: flex", "", "width", "200px", False),
        ("display: -webkit-box", "", "width", "200px", False),
        ("display: inline-flex", "", "width", "0px", False),
        ("padding-left: 10%", "", "padding-left", "20px", False),
        # It lays nothing out for this one, whose containing block has no size yet.
        ("padding-inline: 10%", "", "padding-inline", "0px", False),
    ],
)
def test_a_value_that_is_not_chromes_is_a_known_gap(
    style: str, pseudo_element: str, name: str, value: str, is_gap: bool
) -> None:
    arguments = ", ".join(json.dumps(argument) for argument in (style, pseudo_element, name))
    result, known_gaps = _evaluate(
        f"""((style, pseudoElement, name) => {{
          document.body.innerHTML = "<div style='width: 200px'><p></p></div>";
          const p = document.querySelector('p');
          p.style.cssText = style;
          return JSON.stringify(getComputedStyle(p, pseudoElement).getPropertyValue(name));
        }})({arguments})"""
    )
    assert result == value
    assert ("Window.prototype.getComputedStyle" in known_gaps) == is_gap


def test_an_item_of_a_flexible_box_has_the_size_that_its_line_gives_it() -> None:
    result, known_gaps = _evaluate(
        """(() => {
          document.body.innerHTML =
              "<div style='display: flex; width: 200px'><p style='flex: 1'></p><p style='width: 50px'></p></div>";
          return JSON.stringify(getComputedStyle(document.querySelector('p')).width);
        })()"""
    )
    assert result == "150px"
    assert "Window.prototype.getComputedStyle" not in known_gaps


@pytest.mark.parametrize(
    ("style", "name"),
    [
        ("padding-left: 10%", "padding-left"),
        ("padding-left: 10%", "width"),
        ("padding-left: 1px; position: relative; left: 10%", "left"),
        ("position: relative; left: 10%", "left"),
    ],
)
def test_a_percentage_of_a_grid_item_is_no_known_gap(style: str, name: str) -> None:
    # tests/grid_cases.js has the values.
    _, known_gaps = _evaluate(
        f"""((style, name) => {{
          document.body.innerHTML =
              "<div style='display: grid; width: 200px; grid-template-columns: 50px 150px'><div></div></div>";
          const item = document.querySelector('div > div');
          item.style.cssText = style;
          return JSON.stringify(getComputedStyle(item).getPropertyValue(name));
        }})({json.dumps(style)}, {json.dumps(name)})"""
    )
    assert "Window.prototype.getComputedStyle" not in known_gaps


def test_an_offset_by_a_grid_items_former_area_is_a_known_gap() -> None:
    # Chrome goes by the new area, as it puts the zero on top of the old style.
    _, known_gaps = _evaluate(
        """(() => {
          document.body.innerHTML =
              "<div style='display: grid; width: 200px; grid-template-columns: 50px 150px'><div></div></div>";
          const item = document.querySelector('div > div');
          item.style.cssText = 'position: relative; left: 10%; padding-left: 1px';
          getComputedStyle(item).left;
          item.style.paddingLeft = '0';
          item.parentElement.style.gridTemplateColumns = '80px 120px';
          return JSON.stringify(getComputedStyle(item).left);
        })()"""
    )
    assert "Window.prototype.getComputedStyle" in known_gaps


@pytest.mark.parametrize(
    ("markup", "is_gap"),
    [
        ("<input type=date style='display: flex'>", True),
        ("<details style='display: flex'><summary>a</summary></details>", True),
        ("<input type=date style='display: grid'>", True),
        ("<details style='display: grid'><summary>a</summary></details>", True),
        # tests/control_part_cases.js has the sizes of these.
        ("<input type=range>", False),
        ("<meter style='display: flex; width: auto'></meter>", False),
        ("<progress style='appearance: none; display: flex; width: auto'></progress>", False),
        ("<input type=checkbox style='display: inline-flex'>", False),
        ("<input type=radio style='display: inline-flex'>", False),
        ("<meter style='display: grid; width: auto'></meter>", False),
        ("<input type=checkbox style='display: inline-grid'>", False),
        # And tests/select_box_cases.js those of these.
        ("<select><option>a</option></select>", False),
        ("<option style='display: flex'>a</option>", False),
        ("<optgroup label=a style='display: flex'></optgroup>", False),
        ("<option style='display: grid'>a</option>", False),
    ],
)
def test_a_flexible_box_or_grid_is_a_known_gap_if_its_parts_have_no_boxes(markup: str, is_gap: bool) -> None:
    """Chrome lays out or sizes the element's box by the parts of its own shadow tree, some of which have none here."""
    _, known_gaps = _evaluate(
        f"""((markup) => {{
          document.body.innerHTML = markup;
          return JSON.stringify(getComputedStyle(document.body.firstElementChild).width);
        }})({json.dumps(markup)})"""
    )
    assert ("Window.prototype.getComputedStyle" in known_gaps) == is_gap


# Chrome 157's order of the attributes, where a style of the element comes
# between the write of its inline style and that of its ID.
@pytest.mark.parametrize(
    ("rules", "attribute", "names"),
    [
        ("", None, "id style"),
        ("", "align", "align style id"),
        ("", "title", "title id style"),
        ("[title] { top: 0 }", None, "id style"),
        ("[style] { top: 0 }", None, "style id"),
        ("p[style] { top: 0 }", None, "style id"),
        ("p[style][title] { top: 0 }", "title", "title style id"),
        ("p[title][style] { top: 0 }", "title", "title style id"),
        (".a[style] { top: 0 }", None, "id style"),
        (":is([style], .b) { top: 0 }", None, "style id"),
    ],
)
def test_a_style_writes_the_style_attribute_where_chrome_does(rules: str, attribute: str | None, names: str) -> None:
    arguments = ", ".join(json.dumps(argument) for argument in (rules, attribute))
    result, _ = _evaluate(
        f"""((rules, attribute) => {{
          document.head.innerHTML = `<style>${{rules}}</style>`;
          const p = document.createElement('p');
          document.body.append(p);
          p.style.color = 'red';
          if (attribute) {{
            p.setAttribute(attribute, 'center');
          }}
          getComputedStyle(p).color;
          p.id = 'a';
          return JSON.stringify(p.getAttributeNames().join(' '));
        }})({arguments})"""
    )
    assert result == names


@pytest.mark.parametrize(
    ("markup", "pseudo_element", "is_gap"),
    [
        # A ::before has its box, so its used width is no gap.
        ("<style>p::before { content: 'a' }</style><p></p>", "::before", False),
        ("<p></p>", "::before", False),
        # Nothing shows what an image's rules put before or after it.
        ("<style>img::before { content: 'a' }</style><img>", "::before", False),
        # A marker has its box, but a symbol does not have Chrome's size yet.
        ("<li></li>", "::marker", True),
        ("<li style='list-style-type: decimal'></li>", "::marker", False),
        ("<li style='list-style-type: none'></li>", "::marker", False),
        ("<li style='list-style: none url(a)'></li>", "::marker", False),
        ("<style>li::marker { content: 'a' }</style><li style='list-style-type: none'></li>", "::marker", False),
        ("<style>li::marker { content: none }</style><li></li>", "::marker", False),
        # A modal dialog's backdrop has a box in the top layer, laid out as Chrome's.
        ("<style>dialog::backdrop { opacity: .5 }</style><dialog></dialog>", "::backdrop", False),
        # The parts of a control that are elements have their boxes.
        ("<input placeholder=a>", "::placeholder", False),
        ("<input placeholder=a style='display: none'>", "::placeholder", False),
        ("<input type=file>", "::file-selector-button", False),
        # There is none without a group of them.
        ("<p></p>", "::scroll-marker", False),
    ],
)
def test_what_chrome_reads_off_a_pseudo_elements_box_is_a_known_gap(
    markup: str, pseudo_element: str, is_gap: bool
) -> None:
    arguments = ", ".join(json.dumps(argument) for argument in (markup, pseudo_element))
    _, known_gaps = _evaluate(
        f"""((markup, pseudoElement) => {{
          document.body.innerHTML = markup;
          const element = document.body.lastElementChild;
          if (element.showModal) {{
            element.showModal();
          }}
          return JSON.stringify(getComputedStyle(element, pseudoElement).width);
        }})({arguments})"""
    )
    assert ("Window.prototype.getComputedStyle" in known_gaps) == is_gap


@pytest.mark.parametrize(
    ("release", "position_visibility", "radius"),
    [("155", "anchors-visible", "0px"), ("156", "anchors-visible", "50%"), ("157", "anchor-visible", "50%")],
)
def test_a_value_is_that_of_the_chrome_release(release: str, position_visibility: str, radius: str) -> None:
    result, _ = _evaluate(
        """(() => {
          document.body.innerHTML = "<input type=radio>";
          const style = getComputedStyle(document.body.firstElementChild);
          return JSON.stringify([style.positionVisibility, style.borderTopLeftRadius]);
        })()""",
        release,
    )
    assert result == [position_visibility, radius]
