"""What a point beside the text of a line hits in a page, and the caret there, against Chrome 157.

tests/line_hit_cases.js runs in a Page that a Session opened, at three scales of the Machine's display, as where a text
ends within a pixel depends on the scale. What it gives is compared with what Chrome gave for the same script, which
tests/data/line_hit_cases.json holds. Its texts have a font that the script loads, so nothing hangs on the fonts of a
machine.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice at each scale with the same result.
docs/runtime.md, "Layout", says how a Page hit tests.
"""

import base64
import json
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_fonts import font
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_SCRIPT = (_TESTS / "line_hit_cases.js").read_text(encoding="utf-8")
# What the cases gave in Chrome, by the scale of the display.
_CASES: dict[str, dict[str, Any]] = json.loads((_TESTS / "data" / "line_hit_cases.json").read_text(encoding="utf-8"))[
    "cases"
]

# What the script says of its font: the widths of its letters, in thousandths of the size.
FONT = font({"A": 1000, "B": 500, "C": 515, "D": 530, "E": 545, "F": 560, "G": 575})


def script() -> str:
    """Return the script whose value is the record as JSON, with its font."""
    function = _SCRIPT.strip().removesuffix(";")
    return f"({function}\n)({json.dumps(base64.b64encode(FONT).decode())})"


@pytest.fixture(scope="module", params=list(_CASES))
def cases(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what the cases give in a Page at a scale, and what they gave in Chrome."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    scale: str = request.param
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=float(scale))
    with (
        RecordingServer() as server,
        mitto.Session(machine=machine) as session,
        session._open_page(server.page("/", "<!DOCTYPE html><body>")) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        assert page.evaluate("devicePixelRatio", timeout=TIMEOUT_SECONDS) == float(scale)
        found: dict[str, Any] = json.loads(page.evaluate(script(), timeout=TIMEOUT_SECONDS))
    return found, _CASES[scale]


@pytest.mark.parametrize("name", list(_CASES["1"]))
def test_a_case_gives_what_chrome_gives(cases: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    found, expected = cases
    assert found[name] == expected[name]


def test_the_cases_are_those_of_the_recording(cases: tuple[dict[str, Any], dict[str, Any]]) -> None:
    found, expected = cases
    assert list(found) == list(expected)
