"""What <use>, <symbol>, <image>, <foreignObject> and <textPath> show in a page, against Chrome 157.

tests/svg_use_cases.js runs in a Page that a Session opened, and what it gives is compared with what Chrome gave for the
same script, which tests/data/svg_use_cases.json holds. Its texts have a font that the script loads, so nothing hangs on
the fonts of a machine.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "SVG", says what these elements show and what they cannot show yet.
"""

import base64
import json
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_fonts import font
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_SCRIPT = (_TESTS / "svg_use_cases.js").read_text(encoding="utf-8")
_RECORDING = json.loads((_TESTS / "data" / "svg_use_cases.json").read_text(encoding="utf-8"))
_CASES: dict[str, Any] = _RECORDING["cases"]
_MOUSE: dict[str, Any] = _RECORDING["mouse"]

# What the script says of its font: the widths of its letters, in thousandths of the size. Their ink stays inside these on
# every platform.
FONT = font({"A": 1000, "B": 500}, side_bearing=100)

# What the mouse does over tests/svg_use_mouse.html, one after the other: a place that it goes to, or a script. What the
# page's taken() gives after each is in the recording too.
MOUSE_PAGE = (_TESTS / "svg_use_mouse.html").read_text(encoding="utf-8")
MOUSE_STEPS: dict[str, tuple[int, int] | str] = {
    "into the first": (25, 25),
    "a handler and no listener": 'rect.onmousemove = listener("handler"); rect.removeEventListener("mousemove", removed)',
    "a move with the handler": (26, 25),
    "another handler": 'rect.onmousemove = listener("second handler")',
    "a move with the other handler": (27, 25),
    "no handler": "rect.onmousemove = null",
    "a move without a handler": (28, 25),
    "into the second": (125, 25),
    "where hovering made it higher": (125, 55),
    "into the use of a use": (225, 25),
    "a handler by its attribute": """rect.setAttribute("onmousemove", "tell('late markup', this, evt)")""",
    "a move with the attribute": (226, 25),
    "out of all": (350, 150),
    "trees that are built again": 'group.setAttribute("id", "gone"); taken(); group.setAttribute("id", "group")',
    "a move in the new tree": (25, 25),
}


@contextmanager
def _open_page(markup: str) -> Generator[Page]:
    # A Page of a display of a scale of 1, or a skip without a Page program.
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with (
        RecordingServer() as server,
        mitto.Session(machine=machine) as session,
        session._open_page(server.page("/", markup)) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        yield page


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases give in a Page."""
    function = _SCRIPT.strip().removesuffix(";")
    script = f"({function}\n)({json.dumps(base64.b64encode(FONT).decode())})"
    with _open_page("<!DOCTYPE html><body>") as page:
        found: dict[str, Any] = json.loads(page.evaluate(script, timeout=TIMEOUT_SECONDS))
    return found


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_events_and_the_hover_in_a_use_are_chromes() -> None:
    with _open_page(MOUSE_PAGE) as page:
        for name, step in MOUSE_STEPS.items():
            if isinstance(step, str):
                page.evaluate(f"{{ {step} }} 0", timeout=TIMEOUT_SECONDS)
            else:
                page.mouse.move([(*step, 0)], timeout=TIMEOUT_SECONDS)
            assert (name, page.evaluate("taken()", timeout=TIMEOUT_SECONDS)) == (name, _MOUSE[name])


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)
