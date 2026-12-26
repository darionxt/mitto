"""The text of SVG in a page, against Chrome 157.

tests/svg_text_cases.js runs in a Page that a Session opened, once on a display with a scale of 1 and once with one of
1.25, as SVG text is shaped at the size that it has on the screen. What it gives is compared with what Chrome gave for
the same script, which tests/data/svg_text_cases.json holds by the scale. The text has a font that the script loads, so
nothing hangs on the fonts of a machine.

The recording comes from Chrome 157.0.8103.39 on Windows, twice at each scale with the same result.
docs/runtime.md, "SVG", says what the members read and what they cannot read yet.
"""

import base64
import json
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_fonts import font
from tests.page_server import TIMEOUT_SECONDS

_TESTS = Path(__file__).resolve().parent
_SCRIPT = (_TESTS / "svg_text_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, dict[str, Any]] = json.loads((_TESTS / "data" / "svg_text_cases.json").read_text(encoding="utf-8"))[
    "cases"
]

# What the script says of its font: the widths of its letters, in thousandths of the size, and its one kerned pair.
FONT = font(
    {"A": 1000, "B": 500, " ": 500, "i": 300, "\u05d0": 1000, "\u05d1": 500, "\u6c34": 1000},
    kerning={"AA": -100},
)


def script() -> str:
    """Return the script whose value is the record as JSON, with its font."""
    function = _SCRIPT.strip().removesuffix(";")
    return f"({function}\n)({json.dumps(base64.b64encode(FONT).decode())})"


@pytest.fixture(scope="module", params=_CASES)
def recorded_and_found(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what the cases gave in Chrome at a scale and what they give in a Page, or skip without a Page program."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    scale: str = request.param
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=float(scale))
    with mitto.Session(machine=machine) as session, session._open_page("about:blank") as page:  # pyright: ignore[reportPrivateUsage]
        found: dict[str, Any] = json.loads(page.evaluate(script(), timeout=TIMEOUT_SECONDS))
    return _CASES[scale], found


@pytest.mark.parametrize("name", list(next(iter(_CASES.values()))))
def test_a_case_gives_what_chrome_gives(recorded_and_found: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    recorded, found = recorded_and_found
    assert found[name] == recorded[name]


def test_the_cases_are_those_of_the_recording(recorded_and_found: tuple[dict[str, Any], dict[str, Any]]) -> None:
    recorded, found = recorded_and_found
    assert list(found) == list(recorded)
