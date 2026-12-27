"""What points and rects hit in SVG in a page, against Chrome 157.

tests/svg_hit_cases.js runs in a Page that a Session opened, and what it gives is compared with what Chrome gave for the
same script, which tests/data/svg_hit_cases.json holds. Its texts have a font that the script loads, so nothing hangs on
the fonts of a machine.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "SVG", says what a point can hit and what it cannot hit yet.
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
_SCRIPT = (_TESTS / "svg_hit_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "svg_hit_cases.json").read_text(encoding="utf-8"))["cases"]

# What the script says of its font: the widths of its letters, in thousandths of the size.
FONT = font({"A": 1000, "B": 500})


def script() -> str:
    """Return the script whose value is the record as JSON, with its font."""
    function = _SCRIPT.strip().removesuffix(";")
    return f"({function}\n)({json.dumps(base64.b64encode(FONT).decode())})"


@contextmanager
def _open_page() -> Generator[Page]:
    # An empty Page that a Session opened, or a skip without a Page program.
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with (
        RecordingServer() as server,
        mitto.Session(machine=machine) as session,
        session._open_page(server.page("/", "<!DOCTYPE html><body>")) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        yield page


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases give in a Page."""
    with _open_page() as page:
        found: dict[str, Any] = json.loads(page.evaluate(script(), timeout=TIMEOUT_SECONDS))
    return found


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_a_list_reports_an_element_without_a_box_only_where_it_looks() -> None:
    markup = "<svg><g id=group><rect width=10 height=10 /></g><image width=10 height=10 /></svg>"
    lists = "[svg.getIntersectionList(all, reference), svg.getEnclosureList(all, reference)].map((list) => list.length)"
    script = f"""(id) => {{
        document.body.innerHTML ||= "{markup}";
        const svg = document.querySelector("svg");
        const all = Object.assign(svg.createSVGRect(), {{ width: 100, height: 100 }});
        const reference = id && document.getElementById(id);
        return {lists};
    }}"""
    with _open_page() as page:
        assert page.evaluate(f"({script})('group')", timeout=TIMEOUT_SECONDS) == [1, 1]
        assert page.known_gaps == []

        page.evaluate(f"({script})(null)", timeout=TIMEOUT_SECONDS)
        assert page.known_gaps == [
            "SVGSVGElement.prototype.getIntersectionList",
            "SVGSVGElement.prototype.getEnclosureList",
        ]
