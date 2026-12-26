"""The sizes that layout gives the boxes of a page, as getComputedStyle() has them, against Chrome 157.

tests/layout_cases.js, tests/anchor_cases.js, tests/inline_cases.js, tests/list_cases.js and tests/first_letter_cases.js
run in the Page program, and what each gives is compared with what Chrome gave for the same script, which the files of
the same names in tests/data hold.

The recordings come from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "Layout", says how a Page lays a document out and what it cannot lay out yet.
"""

import functools
import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

from tests.page_server import TIMEOUT_SECONDS

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
# That of the window in which Chrome ran the script.
_VIEWPORT = "756x413"
_RECORDINGS = ("layout", "anchor", "inline", "list", "first_letter")
_CASES: dict[str, dict[str, Any]] = {
    recording: json.loads((_TESTS / "data" / f"{recording}_cases.json").read_text(encoding="utf-8"))["cases"]
    for recording in _RECORDINGS
}
# Two floats that fit beside each other in the window, but not beside its scrollbar. One is lower than the window, two
# are higher. No innerWidth comes before them, as Chrome lays a page out that has no layout yet when a script reads it.
_FLOATS = """
document.body.style.margin = 0;
document.body.innerHTML = '<div style="float: left; width: calc(50vw - 3px); height: 70vh"></div>'.repeat(2);
"""
_LAY_OUT = "getComputedStyle(document.body).width;"
# The statements, and how much of the window's width the body lacks after them.
_FIRST_LAYOUTS = {
    "first layout": (_FLOATS, 15),
    "after a layout": (_LAY_OUT + _FLOATS, 0),
    "kept by a later layout": (_FLOATS + _LAY_OUT + "document.body.style.paddingTop = '1px';", 15),
    "overflow hidden": ("document.documentElement.style.overflow = 'hidden';" + _FLOATS, 0),
}
# The rows are fixed, as the subgrid would be measured before its tracks are known with automatic ones.
_SUBGRID = """
document.body.innerHTML = `
  <div style="display: grid; align-items: baseline; grid-template-columns: 10px 20px 30px">
    <div style="height: 9px"></div>
    <div id=subgrid
         style="display: grid; grid-column: 2 / 4; grid-template-columns: subgrid; grid-template-rows: 5px">
      <div style="height: 3px"></div>
    </div>
  </div>`;
"""
# The statements, and the columns of the subgrid after them.
_LAYOUTS_OF_SUBGRID = {
    "first layout": (_SUBGRID, "subgrid [] [] []"),
    "after a layout": (_LAY_OUT + _SUBGRID, "none"),
    "page too high": (
        _SUBGRID + "document.body.append(document.createElement('div'));"
        "document.body.lastChild.style.height = '9000px';",
        "none",
    ),
    "overflow hidden": ("document.documentElement.style.overflow = 'hidden';" + _SUBGRID, "none"),
}


def _evaluate(program: str, script: str) -> Any:
    """Return what `script` gives as JSON in the Page program."""
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", f"--viewport={_VIEWPORT}", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return json.loads(result.stdout)


@functools.cache
def _run(program: str, recording: str) -> dict[str, Any]:
    """Return what the cases of one script give in the Page program."""
    record: dict[str, Any] = _evaluate(program, (_TESTS / f"{recording}_cases.js").read_text(encoding="utf-8"))
    return record


@pytest.fixture(scope="module")
def program() -> str:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return path


@pytest.mark.parametrize(
    ("recording", "name"), [(recording, name) for recording in _CASES for name in _CASES[recording]]
)
def test_a_case_gives_what_chrome_gives(program: str, recording: str, name: str) -> None:
    assert _run(program, recording)[name] == _CASES[recording][name]


@pytest.mark.parametrize("recording", _RECORDINGS)
def test_the_cases_are_those_of_the_recording(program: str, recording: str) -> None:
    assert list(_run(program, recording)) == list(_CASES[recording])


def test_the_first_style_of_a_document_that_goes_by_a_size_is_a_pseudo_elements(program: str) -> None:
    # It has the document laid out, as every later one does. Chrome gives the same.
    tops = _evaluate(
        program,
        """(() => {
          document.body.innerHTML = `<style>#c::before { top: 1px }
            @container (width > 100px) { #c::before { top: 2px } }</style>
            <div style="width: 500px"><div id=c style="container-type: inline-size"></div></div>`;
          const c = document.getElementById("c");
          const read = () => getComputedStyle(c, "::before").top;
          const tops = [read(), read()];
          c.parentNode.style.width = "90px";
          tops.push(read());
          return JSON.stringify(tops);
        })()""",
    )
    assert tops == ["2px", "2px", "1px"]


def test_a_pseudo_element_tries_its_fallback_as_an_image_loads(program: str) -> None:
    # The case "a pseudo-element" of tests/anchor_cases.js, with another image before each read, which loads first. Its
    # URL is not valid, so it changes nothing. The first image must not lay the document out, as the fallback would show.
    # The others wait for the size of a container, so the document is laid out for them.
    record = _evaluate(
        program,
        """(() => {
          getComputedStyle(document.body).width;
          document.body.innerHTML = `<style>
            #a { width: 50px; height: 40px; anchor-name: --a }
            #a::before { content: ""; position: absolute; width: 120px; height: 10px; position-anchor: --a;
              position-area: left; position-try-fallbacks: right }
            #a::after { content: ""; position: absolute; width: 10px; height: 10px; top: 0;
              left: anchor(--a right, 3px) }
            #a.c::before { width: 60px }</style>
            <div id=root style="position: relative; width: 400px; height: 300px"><div id=a></div></div>`;
          const a = document.getElementById("a");
          const root = document.getElementById("root");
          const read = () => {
            let named = a;
            if (record.length) {
              root.insertAdjacentHTML("beforeend", "<div style='container-type: inline-size'><i></i></div>");
              named = root.lastChild.firstChild;
            }
            named.style.backgroundImage = `url(http://a:b:c/${record.length})`;
            record.push([getComputedStyle(a, "::before").positionArea, getComputedStyle(a, "::after").left]);
          };
          const record = [];
          read();
          a.style.margin = "50px 0 0 70px";
          read();
          a.className = "c";
          read();
          a.className = "";
          read();
          return JSON.stringify(record);
        })()""",
    )
    assert record == _CASES["anchor"]["a pseudo-element"]


def test_a_pseudo_element_loses_its_style_as_an_image_loads(program: str) -> None:
    # The read has a new image load first, which waits for the size of a container, so the document is laid out. As the
    # layout tries the fallback, it drops the style that the pseudo-element had, and AddressSanitizer tells of a pointer
    # to that one. A text in the pseudo-element would keep it, so its content is an image, which has no box yet. The read
    # is of a color, as that of a place has everything laid out before it asks for the style.
    assert _evaluate(
        program,
        """(() => {
          document.body.innerHTML = `<style>
            #a::before { content: url(http://a:b:c/0); position: absolute; top: -5px; width: 20px; height: 8px;
              position-try-fallbacks: flip-block }</style>
            <div id=root style="position: relative; width: 400px; height: 300px"><div id=a></div></div>`;
          getComputedStyle(document.body).width;
          const root = document.getElementById("root");
          root.insertAdjacentHTML("beforeend", "<div style='container-type: inline-size'><i></i></div>");
          root.lastChild.firstChild.style.backgroundImage = "url(http://a:b:c/1)";
          getComputedStyle(document.getElementById("a"), "::before").color;
          return JSON.stringify(true);
        })()""",
    )


def test_a_remembered_fallback_counts_until_a_frame_sees_that_it_does_not(program: str) -> None:
    # The same in Chrome. Nothing reads the layout between the last two changes of the rule.
    places = _evaluate(
        program,
        """(async () => {
          const root = document.createElement("div");
          root.style.cssText = "position: relative; width: 400px; height: 400px";
          document.body.append(root);
          root.innerHTML = `<style>@position-try --r { top: 10px; left: 20px }</style>
            <div style="position: absolute; width: 30px; height: 30px; top: 390px; left: 7px;
            position-try-fallbacks: --r"></div>`;
          // A page cannot change a descriptor of @position-try here, so the rule is replaced.
          const sheet = root.querySelector("style").sheet;
          const setTop = (top) => {
            sheet.deleteRule(0);
            sheet.insertRule(`@position-try --r { top: ${top}; left: 20px }`, 0);
          };
          const box = root.querySelector("div");
          const places = [];
          const read = () => places.push(`${getComputedStyle(box).top} ${getComputedStyle(box).left}`);
          const frames = async () => {
            for (let i = 0; i < 2; ++i) {
              await new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve)));
            }
          };
          read();
          await frames();
          box.style.top = "5px";
          read();
          setTop("395px");
          read();
          await frames();
          read();
          setTop("12px");
          box.style.top = "390px";
          read();
          await frames();
          box.style.top = "6px";
          await frames();
          read();
          setTop("395px");
          await frames();
          setTop("12px");
          read();
          return JSON.stringify(places);
        })()""",
    )
    assert places == ["10px 20px", "10px 20px", "5px 7px", "5px 7px", "12px 20px", "12px 20px", "6px 7px"]


@pytest.mark.parametrize(
    ("top", "fallback_top", "change", "change_back", "expected"),
    [
        # At first the box's own style fits,
        ("5px", "10px", "box.style.top = '390px'", "box.style.top = '6px'", ["5px", "10px"]),
        # or nothing does.
        ("395px", "380px", "root.style.height = '420px'", "root.style.height = '500px'", ["395px", "380px"]),
    ],
)
def test_a_fallback_that_only_a_frame_saw_counts(
    program: str, top: str, fallback_top: str, change: str, change_back: str, expected: list[str]
) -> None:
    # As Blink has it, whose every frame lays out. Nothing reads the layout while the box needs its fallback.
    tops = _evaluate(
        program,
        f"""(async () => {{
          const root = document.createElement("div");
          root.style.cssText = "position: relative; width: 400px; height: 400px";
          document.body.append(root);
          root.innerHTML = `<style>@position-try --r {{ top: {fallback_top} }}</style>
            <div style="position: absolute; width: 30px; height: 30px; top: {top}; left: 7px;
            position-try-fallbacks: --r"></div>`;
          const box = root.querySelector("div");
          const tops = [];
          const read = () => tops.push(getComputedStyle(box).top);
          const frames = async () => {{
            for (let i = 0; i < 2; ++i) {{
              await new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve)));
            }}
          }};
          read();
          await frames();
          {change};
          await frames();
          {change_back};
          read();
          return JSON.stringify(tops);
        }})()""",
    )
    assert tops == expected


def test_a_fallback_of_the_frame_before_the_first_read_counts(program: str) -> None:
    # last-successful-basic.html of the web-platform-tests.
    tops = _evaluate(
        program,
        """(async () => {
          document.body.innerHTML = `<style>#container { position: relative; width: 400px; height: 400px }
            #anchor { position: relative; top: 100px; left: 100px; width: 100px; height: 100px; anchor-name: --a }
            #anchored { position-anchor: --a; position-try-fallbacks: flip-block; position: absolute; width: 100px;
            height: 200px; position-area: top center }</style>
            <div id=container><div id=anchor></div><div id=anchored></div></div>`;
          const frames = async () => {
            for (let i = 0; i < 2; ++i) {
              await new Promise((resolve) => requestAnimationFrame(resolve));
            }
          };
          await frames();
          const tops = [anchored.offsetTop];
          anchor.style.top = "150px";
          await frames();
          tops.push(anchored.offsetTop);
          anchor.style.top = "200px";
          await frames();
          tops.push(anchored.offsetTop);
          return JSON.stringify(tops);
        })()""",
    )
    assert tops == [200, 200, 0]


def test_a_closed_popover_has_no_implicit_anchor(program: str) -> None:
    # The same in Chrome, where the style keeps the closed popover shown.
    lefts = _evaluate(
        program,
        """(() => {
          document.body.innerHTML = `<style>#p { display: block; position: absolute; inset: auto; margin: 0;
            padding: 0; border: 0; width: 10px; height: 10px; position-anchor: auto; left: anchor(right, 7px);
            top: 0 }</style><div id=s style="position: absolute; left: 0; top: 0; width: 50px; height: 20px"></div>
            <div id=p popover=manual></div>`;
          const popover = document.getElementById("p");
          const read = () => getComputedStyle(popover).left;
          const lefts = [read()];
          popover.showPopover({ source: document.getElementById("s") });
          lefts.push(read());
          popover.hidePopover();
          lefts.push(read());
          return JSON.stringify(lefts);
        })()""",
    )
    assert lefts == ["7px", "50px", "7px"]


@pytest.mark.parametrize("name", list(_FIRST_LAYOUTS))
def test_the_first_layout_starts_with_the_scrollbar_of_the_window(program: str, name: str) -> None:
    # The values are those of Chrome for Testing 157.0.8103.79 on macOS, headless, with a page for each, twice the same.
    statements, expected = _FIRST_LAYOUTS[name]
    missing = _evaluate(program, f"{statements} innerWidth - parseFloat(getComputedStyle(document.body).width)")
    assert missing == expected


@pytest.mark.parametrize("name", list(_LAYOUTS_OF_SUBGRID))
def test_a_subgrid_has_its_tracks_after_a_second_layout(program: str, name: str) -> None:
    # Only a first layout that is done again without the scrollbar gives them, in Chrome too: as above, twice the same.
    statements, expected = _LAYOUTS_OF_SUBGRID[name]
    columns = "JSON.stringify(getComputedStyle(document.getElementById('subgrid')).gridTemplateColumns)"
    assert _evaluate(program, statements + columns) == expected
