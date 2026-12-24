"""The geometry that CSSOM View gives scripts in a page, against Chrome 157.

tests/geometry_cases.js runs in the Page program, and what it gives is compared with what Chrome gave for the same
script, which tests/data/geometry_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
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
# It reads a frame's document, which the Page program alone does not let its page do.
_FRAME_CASE = "a frame whose element has no box"


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", f"--viewport={_VIEWPORT}", "-"],
        input=_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    record: dict[str, Any] = json.loads(result.stdout)
    return record


def _approximately(value: Any) -> Any:
    """Return what equals `value`, but for numbers to 1/1000, as the platforms' sines may end in another last bit."""
    if isinstance(value, dict):
        return {key: _approximately(item) for key, item in cast(dict[str, Any], value).items()}
    if isinstance(value, list):
        return [_approximately(item) for item in cast(list[Any], value)]
    if isinstance(value, int | float) and not isinstance(value, bool):
        return pytest.approx(value, abs=1e-3)
    return value


@pytest.mark.parametrize("name", [name for name in _CASES if name != _FRAME_CASE])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _approximately(_CASES[name])


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def _evaluate(script: str) -> tuple[Any, tuple[str, ...]]:
    """Return what `script` gives as JSON in a Page of a Session, and the known gaps that the Page reports."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"]) as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(script, timeout=TIMEOUT_SECONDS))
            return result, tuple(page.known_gaps)


def test_a_frame_without_a_box_gives_what_chrome_gives() -> None:
    cases, _ = _evaluate(_SCRIPT)
    assert cases[_FRAME_CASE] == _CASES[_FRAME_CASE]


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
        # Layout only stands in for that of a grid, and does not place a box positioned out of flow yet.
        ("<div style='display: grid'><p id=target></p></div>", _READS),
        ("<div style='position: absolute'><p id=target></p></div>", _READS),
        # Inline boxes have no rects yet, so neither has an offset from one.
        ("<span id=target></span>", _READS),
        (
            "<p style='position: relative'><span style='position: relative'><img id=target></span></p>",
            ("HTMLElement.prototype.offsetTop",),
        ),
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
