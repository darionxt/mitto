"""Element.computedStyleMap(), as Chrome 157 has it.

tests/computed_style_map_cases.js runs in the Page program. What it gives is compared with what Chrome gave for the
same script, which tests/data/computed_style_map_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "The Typed OM", says where a Page's map differs, which is what _KNOWN_GAPS holds: each part of the
recording there must differ, and the rest must not.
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
_SCRIPT = (_TESTS / "computed_style_map_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads(
    (_TESTS / "data" / "computed_style_map_cases.json").read_text(encoding="utf-8"),
)["cases"]
# The value of getComputedStyle() in a row of the box's case, its last.
_COMPUTED = "getComputedStyle()"
_NO_BOX = "getComputedStyle() reads the box, which a Page does not lay out yet"
_NO_MATRIX = "a matrix needs DOMMatrix"
_NO_REGISTRATION = "the cascade does not compute registered custom properties yet"
# What a Page does not give as Chrome does, with why: a whole case, a row of a case's list by its first value, or the
# value of getComputedStyle() in one.
_KNOWN_GAPS: dict[tuple[str, ...], str] = {
    **{
        ("what depends on a box", name, _COMPUTED): _NO_BOX
        for name in (
            "width",
            "margin-top",
            "margin",
            "padding-left",
            "padding",
            "top",
            "bottom",
            "transform",
            "transform-origin",
            "inline-size",
        )
    },
    **{("transforms", text): _NO_MATRIX for text in ("matrix(1, 2, 3, 4, 5, 6)", "scale(2) matrix(1, 0, 0, 1, 0, 0)")},
    ("registered properties",): _NO_REGISTRATION,
}
# What stands for a known gap where a case is compared.
_GAP = "<a known gap>"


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


def _without_known_gaps(name: str, value: Any) -> Any:
    """Return what a case gave, with _GAP for each of its known gaps."""
    if (name,) in _KNOWN_GAPS:
        return _GAP
    if not any(path[0] == name for path in _KNOWN_GAPS):
        return value
    rows: list[Any] = []
    for row in value:
        if (name, row[0]) in _KNOWN_GAPS:
            rows.append(_GAP)
        elif (name, row[0], _COMPUTED) in _KNOWN_GAPS:
            rows.append([*row[:-1], _GAP])
        else:
            rows.append(row)
    return rows


def _known_gap(value: Any, path: tuple[str, ...]) -> Any:
    """Return the part of what a case gave that a known gap's path names."""
    if len(path) == 1:
        return value
    row = next(row for row in value if row[0] == path[1])
    return row if len(path) == 2 else row[-1]


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert _without_known_gaps(name, cases[name]) == _without_known_gaps(name, _CASES[name])


@pytest.mark.parametrize(
    "path",
    [
        pytest.param(
            path, marks=pytest.mark.xfail(reason=reason, raises=AssertionError, strict=True), id=" / ".join(path)
        )
        for path, reason in _KNOWN_GAPS.items()
    ],
)
def test_a_known_gap_differs_from_chrome(cases: dict[str, Any], path: tuple[str, ...]) -> None:
    assert _known_gap(cases[path[0]], path) == _known_gap(_CASES[path[0]], path)


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_a_map_goes_with_the_document_that_it_was_read_in() -> None:
    # Blink keeps an element's maps in the documents that they were read in, so the map of a document that the element
    # left goes with that document, though the element lives on, and the map of one that lives stays: true,true,true in
    # Chrome for Testing 157.0.8103.79 with --expose-gc, headless, twice. gc() is V8's, which --expose-gc gives the Page
    # program.
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    script = """(async () => {
        const element = document.createElement('div');
        const stays = document.implementation.createHTMLDocument('');
        let gone;
        let kept;
        let control;
        (() => {
            const left = document.implementation.createHTMLDocument('');
            left.body.append(left.adoptNode(element));
            gone = new WeakRef(element.computedStyleMap());
            stays.body.append(stays.adoptNode(element));
            kept = new WeakRef(element.computedStyleMap());
            control = new WeakRef({});
        })();
        document.documentElement.append(element);
        await new Promise((resolve) => setTimeout(resolve));
        gc();
        await new Promise((resolve) => setTimeout(resolve));
        gc();
        return [gone.deref() === undefined, kept.deref() !== undefined, control.deref() === undefined].join();
    })()"""
    result = subprocess.run(
        [program, "--js-flags=--expose-gc", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr, result.stdout) == (0, "", "true,true,true\n")


def _evaluate(script: str, release: str = "157", *, allow_popups: bool = False) -> tuple[Any, tuple[str, ...]]:
    """Return what `script` gives as JSON in a Page of that Chrome Release, and the known gaps that the Page reports."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    persona = WINDOWS_PERSONAS[release]
    with RecordingServer() as server, mitto.Session(persona=persona, _allow_popups=allow_popups) as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(script, timeout=TIMEOUT_SECONDS))
            return result, tuple(page.known_gaps)


def test_a_map_goes_with_its_element_into_a_popup() -> None:
    # Blink moves a map with its element out of a document whose page is not the new document's: a popup's page is
    # another, the page of a frame in the same tree the same, where each document keeps its own map. false,true,true in
    # Chrome for Testing 157.0.8103.79 with its pop-up blocker off, headless, twice, which a Session that allows pop-ups
    # models.
    script = """JSON.stringify((() => {
        const element = document.body.appendChild(document.createElement('div'));
        const read = element.computedStyleMap();
        const frame = document.body.appendChild(document.createElement('iframe'));
        frame.contentDocument.body.append(element);
        const inFrame = element.computedStyleMap();
        document.body.append(element);
        const back = element.computedStyleMap();
        const popup = open();
        popup.document.body.append(element);
        const inPopup = element.computedStyleMap();
        popup.close();
        return [inFrame === read, back === read, inPopup === read].join();
    })())"""
    result, _ = _evaluate(script, allow_popups=True)
    assert result == "false,true,true"


@pytest.mark.parametrize(
    ("release", "position_visibility"),
    [("155", "anchors-visible"), ("156", "anchors-visible"), ("157", "anchor-visible")],
)
def test_a_value_is_that_of_the_chrome_release(release: str, position_visibility: str) -> None:
    # Blink spells the value in the property's own conversion, which getComputedStyle() and the map share, as
    # tests/test_page_computed_style.py's test of the same name checks for the first.
    result, _ = _evaluate(
        """(() => {
          const element = document.body.appendChild(document.createElement("div"));
          element.style.positionVisibility = "anchors-visible";
          const map = element.computedStyleMap();
          const entry = [...map].find(([name]) => name === "position-visibility");
          return JSON.stringify([
            getComputedStyle(element).positionVisibility, String(map.get("position-visibility")), String(entry[1][0]),
          ]);
        })()""",
        release,
    )
    assert result == [position_visibility] * 3


@pytest.mark.parametrize(
    ("name", "value", "computed"),
    [
        ("border-image-slice", "CSS.number(3.14)", ["CSSStyleValue", "100%", "100%"]),
        ("border-image-slice", "CSS.percent(3.14)", ["CSSStyleValue", "100%", "100%"]),
        ("scrollbar-gutter", "new CSSKeywordValue('stable')", ["CSSKeywordValue", "stable", "stable"]),
    ],
)
def test_a_value_that_set_gives_is_computed_as_chrome_computes_it(name: str, value: str, computed: list[str]) -> None:
    # set() gives border-image-slice a number or a percentage, which is no value of its slices, and Blink's style
    # builder keeps the slices that the element has; and it gives scrollbar-gutter: stable as a keyword alone. Chrome
    # for Testing 157.0.8103.79 gave each, headless, twice. It runs in the Page program, as the cases do, so that the
    # builds with the sanitizers run it too.
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    script = f"""(() => {{
          const element = document.body.appendChild(document.createElement("div"));
          element.attributeStyleMap.set("{name}", {value});
          const value = element.computedStyleMap().get("{name}");
          return JSON.stringify([
            value.constructor.name, String(value), getComputedStyle(element).getPropertyValue("{name}"),
          ]);
        }})()"""
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == computed


@pytest.mark.parametrize(
    ("read", "is_gap"),
    [
        ("map.get('--registered')", True),
        ("map.has('--registered')", True),
        ("map.size", True),
        ("[...map].length", True),
        ("map.get('--other')", False),
    ],
)
def test_a_read_of_a_registered_property_is_a_known_gap(read: str, is_gap: bool) -> None:
    # The cascade does not compute a registered custom property yet (docs/runtime.md, the Known Gaps of computed
    # style), so a read that gives one, or every property, reports the map's Known Gap, and one of another does not.
    _, known_gaps = _evaluate(
        f"""(() => {{
          CSS.registerProperty({{name: "--registered", syntax: "<length>", inherits: false, initialValue: "2px"}});
          const element = document.body.appendChild(document.createElement("div"));
          element.style.setProperty("--other", "1px");
          const map = element.computedStyleMap();
          map.get("width");
          return JSON.stringify(String({read}));
        }})()"""
    )
    assert ("Element.prototype.computedStyleMap" in known_gaps) == is_gap
