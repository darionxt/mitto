"""The geometry that CSSOM View gives scripts in a page, against Chrome 157.

tests/geometry_cases.js runs in the Page program, and what it gives is compared with what Chrome gave for the same
script, which tests/data/geometry_cases.json holds. The rects of ruby are in tests/ruby_rect_cases.js and
tests/data/ruby_rect_cases.json, as they go by the font of their text.

The recordings come from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "Geometry", says what the members read and what they cannot read yet.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
# That of the window in which Chrome ran the script.
_VIEWPORT = "756x413"
_SCRIPT = (_TESTS / "geometry_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "geometry_cases.json").read_text(encoding="utf-8"))["cases"]
_RUBY_SCRIPT = (_TESTS / "ruby_rect_cases.js").read_text(encoding="utf-8")
_RUBY_RECORDING = _TESTS / "data" / "ruby_rect_cases.json"
_RUBY_CASES: dict[str, Any] = json.loads(_RUBY_RECORDING.read_text(encoding="utf-8"))["cases"]
# They read a frame's document, which the Page program alone does not let its page do.
_FRAME_CASES = ("a frame whose element has no box", "hit tests in and over a frame")


def _run(script: str) -> dict[str, Any]:
    """Return what the cases of `script` give in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", f"--viewport={_VIEWPORT}", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    return _run(_SCRIPT)


def _approximately(value: Any) -> Any:
    """Return what equals `value`, but for numbers to 1/1000, as the platforms' sines may end in another last bit."""
    if isinstance(value, dict):
        return {key: _approximately(item) for key, item in cast(dict[str, Any], value).items()}
    if isinstance(value, list):
        return [_approximately(item) for item in cast(list[Any], value)]
    if isinstance(value, int | float) and not isinstance(value, bool):
        return pytest.approx(value, abs=1e-3)
    return value


@pytest.mark.parametrize("name", [name for name in _CASES if name not in _FRAME_CASES])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _approximately(_CASES[name])


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_ruby_gives_the_rects_that_chrome_gives() -> None:
    assert _run(_RUBY_SCRIPT) == _RUBY_CASES


def _evaluate(script: str, machine: mitto.Machine | None = None) -> tuple[Any, tuple[str, ...]]:
    """Return what `script` gives as JSON in a Page of a Session, and the known gaps that the Page reports."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(script, timeout=TIMEOUT_SECONDS))
            return result, tuple(page.known_gaps)


def test_a_frame_without_a_box_gives_what_chrome_gives() -> None:
    cases, _ = _evaluate(_SCRIPT)
    assert {name: cases[name] for name in _FRAME_CASES} == {name: _CASES[name] for name in _FRAME_CASES}


@pytest.mark.parametrize(
    "read",
    [
        "document.caretPositionFromPoint(9, 16)?.offsetNode === text",
        "document.caretRangeFromPoint(9, 16)?.startContainer === text",
        "CSS.highlights.highlightsFromPoint(9, 16).length === 1",
    ],
)
def test_text_is_found_by_the_first_read_of_a_page(read: str) -> None:
    # Nothing has laid the page out before.
    script = f"""
        document.body.textContent = "text";
        const text = document.body.firstChild;
        const range = new Range();
        range.selectNodeContents(text);
        CSS.highlights.set("all", new Highlight(range));
        JSON.stringify({read});
    """
    assert _evaluate(script) == (True, ())


@pytest.mark.parametrize(
    ("start", "end", "hits"),
    [
        pytest.param("[body, 0]", "[body, 3]", 1, id="over all"),
        pytest.param("[first, 1]", "[last, 1]", 1, id="from the text before to the one after"),
        pytest.param("[body, 1]", "[body, 2]", 1, id="around its element"),
        pytest.param("[first, 0]", "[hit, 0]", 0, id="up to its start"),
        pytest.param("[hit, 3]", "[last, 5]", 0, id="from its end"),
        pytest.param("[body, 0]", "[body, 1]", 0, id="around the element before"),
        pytest.param("[last, 0]", "[last, 5]", 0, id="in the text after"),
    ],
)
def test_a_highlight_is_found_where_its_range_holds_the_text(start: str, end: str, hits: int) -> None:
    script = f"""
        document.body.innerHTML = "<p>one</p><p>two</p><p>three</p>";
        const body = document.body;
        const [first, hit, last] = Array.from(body.children, (p) => p.firstChild);
        const range = new Range();
        range.setStart(...{start});
        range.setEnd(...{end});
        CSS.highlights.set("name", new Highlight(range));
        const {{ x, y, height }} = body.children[1].getBoundingClientRect();
        JSON.stringify(CSS.highlights.highlightsFromPoint(x + 5, y + height / 2).length);
    """
    assert _evaluate(script) == (hits, ())


_READS = (
    "Element.prototype.getBoundingClientRect",
    "Element.prototype.scrollWidth",
    "HTMLElement.prototype.offsetWidth",
    "HTMLElement.prototype.offsetTop",
)


@pytest.mark.parametrize(
    ("markup", "known_gaps"),
    [
        ("<div><p id=target></p></div>", ()),
        ("<div style='display: flex'><p id=target></p></div>", ()),
        ("<div style='display: grid'><p id=target></p></div>", ()),
        ("<div style='display: table'><p id=target></p></div>", ()),
        ("<table><tr><td id=target></table>", ()),
        ("<div style='columns: 2'><p id=target></p></div>", ()),
        # Layout does not break a flex container over columns yet.
        (
            "<div style='columns: 2; column-fill: auto; height: 10px'>"
            "<div style='display: flex; height: 20px'><p id=target></p></div></div>",
            _READS,
        ),
        # Layout does not fit text yet. In a block with a float, Chrome does not either.
        ("<p id=target style='text-fit: grow'>text</p>", _READS),
        ("<p id=target style='text-fit: grow'>text<b style='float: left'></b></p>", ()),
        ("<div style='position: absolute'><p id=target></p></div>", ()),
        ("<div style='position: sticky; top: 0'><p id=target></p></div>", ()),
        # A transform of an anchor, or around it, does not count.
        (
            "<i style='position: absolute; anchor-name: --a'></i>"
            "<div style='position: absolute; top: anchor(--a bottom)'><p id=target></p></div>",
            (),
        ),
        (
            "<i style='position: absolute; anchor-name: --a; scale: 2'></i>"
            "<div style='position: absolute; top: anchor(--a bottom)'><p id=target></p></div>",
            _READS,
        ),
        (
            "<div style='transform: translateX(5px)'><i style='position: absolute; anchor-name: --a'></i></div>"
            "<div style='position: fixed; width: anchor-size(--a width, 5px)'><p id=target></p></div>",
            _READS,
        ),
        (
            "<div style='transform: translateX(5px)'><i style='position: absolute; anchor-name: --a'></i>"
            "<div style='position: fixed; position-anchor: --a; position-area: center'><p id=target></p></div></div>",
            (),
        ),
        (
            "<span style='position: relative'><div style='position: absolute'><p id=target></p></div></span>",
            (),
        ),
        ("<p><span style='position: sticky; top: 0'><img id=target></span></p>", ()),
        # An inline box has rects, and an offset counts from one.
        ("<span id=target></span>", ()),
        ("<p style='position: relative'><span style='position: relative'><img id=target></span></p>", ()),
        # The mappings apply transforms, and motion paths but for these, which move a box's rects and not its sizes.
        ("<div style='transform: translateX(5px)'><p id=target></p></div>", ()),
        ("<div style='offset-path: circle(5px)'><p id=target></p></div>", ()),
        (
            "<div style='offset-path: path(\"M0 0H5\")'><p id=target></p></div>",
            ("Element.prototype.getBoundingClientRect",),
        ),
        ("<div style='border-radius: 5px'><p id=target style='offset-path: border-box'></p></div>", ()),
        (
            "<div style='border-radius: 5px; corner-shape: bevel'><p id=target style='offset-path: border-box'></p></div>",
            ("Element.prototype.getBoundingClientRect",),
        ),
        # An inline box ignores one.
        ("<p><span style='offset-path: path(\"M0 0H5\")'><img id=target></span></p>", ()),
        # A text field's scroll size is its client size, which Chrome's is while its value fits.
        ("<input id=target>", ()),
        ("<input id=target value=text>", ("Element.prototype.scrollWidth",)),
    ],
)
def test_a_read_of_layout_that_is_not_chromes_is_a_known_gap(markup: str, known_gaps: tuple[str, ...]) -> None:
    _, reported = _evaluate(
        f"""((markup) => {{
          document.body.innerHTML = markup;
          const target = document.getElementById('target');
          return JSON.stringify([
            target.getBoundingClientRect().width, target.scrollWidth, target.offsetWidth, target.offsetTop,
          ]);
        }})({json.dumps(markup)})"""
    )
    assert tuple(name for name in _READS if name in reported) == known_gaps


@pytest.mark.parametrize(
    ("style", "stands_in"),
    [("display: flex", False), ("display: table", False), ("columns: 2", False), ("text-fit: grow", True)],
)
def test_a_hit_test_or_range_of_layout_that_is_not_chromes_is_a_known_gap(style: str, stands_in: bool) -> None:
    reads, reported = _evaluate(
        f"""((style) => {{
          document.body.innerHTML = `<p id=host></p><div style="${{style}}"><p>text</p></div>`;
          const root = document.getElementById('host').attachShadow({{ mode: 'open' }});
          const range = document.createRange();
          return JSON.stringify([
            document.elementFromPoint(1, 1), document.elementsFromPoint(1, 1),
            root.elementFromPoint(1, 1), root.elementsFromPoint(1, 1),
            document.caretPositionFromPoint(1, 1), document.caretRangeFromPoint(1, 1),
            CSS.highlights.highlightsFromPoint(1, 1), range.getClientRects(), range.getBoundingClientRect(),
          ].length);
        }})({json.dumps(style)})"""
    )
    assert reads == 9
    reads_of_layout = [name for name in reported if name.endswith("FromPoint") or name.startswith("Range.")]
    assert sorted(reads_of_layout) == (
        [
            "Document.prototype.caretPositionFromPoint",
            "Document.prototype.caretRangeFromPoint",
            "Document.prototype.elementFromPoint",
            "Document.prototype.elementsFromPoint",
            "HighlightRegistry.prototype.highlightsFromPoint",
            "Range.prototype.getBoundingClientRect",
            "Range.prototype.getClientRects",
            "ShadowRoot.prototype.elementFromPoint",
            "ShadowRoot.prototype.elementsFromPoint",
        ]
        if stands_in
        else []
    )


_ACROSS, _RIGHT, _LEFT = "horizontal-tb", "vertical-rl", "vertical-lr"


@pytest.mark.parametrize(
    ("root", "container", "dialog", "larger"),
    [
        (_ACROSS, "", "", "0,-10 340x170"),
        (_RIGHT, "", "", "-20,0 340x170"),
        (_LEFT, "", "", "-20,0 340x170"),
        (_RIGHT, "", _ACROSS, "-20,0 340x170"),
        (_LEFT, "", _ACROSS, "-20,0 340x170"),
        (_ACROSS, _RIGHT, "", "0,-10 340x170"),
        (_RIGHT, _ACROSS, "", "-20,0 340x170"),
        (_ACROSS, _RIGHT, _ACROSS, "0,-10 340x170"),
        (_RIGHT, _ACROSS, _RIGHT, "-20,0 340x170"),
    ],
)
def test_a_modal_dialog_is_centred_in_its_frame(root: str, container: str, dialog: str, larger: str) -> None:
    # The writing modes of web-platform-tests' the-dialog-element/centering.html, in a frame of the default size. Chrome
    # for Testing 157.0.8103.79 gave these values, twice, at a scale of 1: at another one, boxes stand at its pixels.
    rects, _ = _evaluate(
        f"""((root, container, dialog) => {{
          const frame = document.body.appendChild(document.createElement("iframe"));
          const inner = frame.contentDocument;
          const read = (size) => {{
            inner.open();
            inner.write(`<!DOCTYPE html><style>
              html {{ writing-mode: ${{root}} }}
              #container {{ writing-mode: ${{container}} }}
              dialog {{ writing-mode: ${{dialog}}; border: none; padding: 0; max-width: initial; max-height: initial; ${{size}} }}
              </style><div id=container><dialog><div style="width: 20px; height: 10px"></div></dialog></div>`);
            inner.close();
            inner.querySelector("dialog").showModal();
            const {{ x, y, width, height }} = inner.querySelector("dialog").getBoundingClientRect();
            return `${{x}},${{y}} ${{width}}x${{height}}`;
          }};
          return JSON.stringify([
            read("width: 20px; height: 10px"),
            read(""),
            read("width: 300px; height: 150px"),
            read("width: 340px; height: 170px"),
          ]);
        }})({json.dumps(root)}, {json.dumps(container)}, {json.dumps(dialog)})""",
        mitto.Machine.draw(scale=1.0),
    )
    assert rects == ["140,70 20x10", "140,70 20x10", "0,0 300x150", larger]
