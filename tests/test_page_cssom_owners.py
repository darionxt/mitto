"""The style sheets of SVG `style` elements and `xml-stylesheet` processing instructions, as Chrome 157 has them.

tests/cssom_owner_cases.js runs in a Page whose documents and sheets load from a local server, which serves the routes of
tests/data/cssom_owner_cases.json on two ports. What each case gives is compared with what Chrome gave for the same
script, which that file holds.

The recordings come from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "The CSSOM", says what a Page's sheets do.
"""

import json
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route

_TESTS = Path(__file__).resolve().parent
_RECORDING: dict[str, Any] = json.loads((_TESTS / "data" / "cssom_owner_cases.json").read_text(encoding="utf-8"))
_CASES: dict[str, Any] = _RECORDING["cases"]


@pytest.fixture(scope="module")
def run() -> tuple[dict[str, Any], dict[str, dict[str, str]]]:
    """Return what the cases gave in a Page, and the headers of the last request for each path.

    Skips if no Page program lies beside the native library.
    """
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, RecordingServer() as other, mitto.Session() as session:
        for each in (server, other):
            for path, (content_type, body, headers) in _RECORDING["routes"].items():
                each.route(path, body.encode(), content_type, list(headers.items()))
            for path in [path for path in each.routes if path.startswith("/release-")]:
                held = threading.Event()
                each.routes[path].written = each.routes[path.replace("release", "held") + ".css"].hold = held
            each.routes["/redirect.css"] = Route(b"", 302, [("Location", "sub/redirected.css")])
        script = (_TESTS / "cssom_owner_cases.js").read_text(encoding="utf-8")
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(
                page.evaluate(f"({script})({json.dumps(other.origin)})", timeout=TIMEOUT_SECONDS)
            )
        requests = {path: {name.lower(): value for name, value in headers} for path, headers in server.requests}
    return record, requests


@pytest.mark.parametrize("name", list(_CASES))
def test_a_case_gives_what_chrome_gives(run: tuple[dict[str, Any], dict[str, dict[str, str]]], name: str) -> None:
    assert run[0][name] == _CASES[name]


def test_a_processing_instructions_sheet_goes_as_a_style_sheet(
    run: tuple[dict[str, Any], dict[str, dict[str, str]]],
) -> None:
    headers = run[1]["/held-2.css"]
    sent = [headers[name] for name in ("accept", "sec-fetch-dest", "sec-fetch-mode")]
    assert sent == ["text/css,*/*;q=0.1", "style", "no-cors"]
    assert headers["referer"].endswith("/scripts.xhtml")
