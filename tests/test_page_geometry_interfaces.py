"""The geometry interfaces in a Page, as Chrome 157 gives them.

tests/geometry_interface_cases.js runs on an empty document in a Page of a Session, whose worker cases need one, and each case's value is compared with what Chrome for
Testing 157.0.8103.79 gave for the same script on the same markup, in tests/data/geometry_interface_cases.json: points,
quads and matrices, their constructors, transforms, strings and JSON, their structured clones, and what a worker has of
them. docs/runtime.md, "What the DOM has", says what a Page does.
"""

import json
from pathlib import Path

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "geometry_interface_cases.js"
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
_CHROME_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "geometry_interface_cases.json").read_text(encoding="utf-8")
)["cases"]


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in a Page of a Session, which starts the workers of its worker cases, or skip if
    there is no Page program beside the library."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"]) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: str = page.evaluate(_CASES.read_text(encoding="utf-8"), timeout=TIMEOUT_SECONDS)
    page_cases: dict[str, str] = json.loads(record)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_geometry_interface_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
