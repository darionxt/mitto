"""A document's Selection in the Page program, as Chrome 157 has it.

tests/selection_cases.js runs on tests/data/selection_page.html, which a local server serves at 127.0.0.1 to a Page
that a Session opened, and each case's value is compared with what Chrome 157 on Windows gave for the same script on
the same page, in tests/data/selection_cases.json: getSelection(), the members that read and set the selection with
their errors, the Range that the selection keeps and how the selection follows that Range and the DOM's changes,
modify() and Range.expand() by the units that work, and the selectionchange events with their timing. The events of a
task and an animation frame need a frame of a Page, which a Session's page has. It has the focus too, which the
recorded page had by the DevTools protocol's emulation: a selection gives the focus to its editing host only in such a
page.

The recording comes from the installed Chrome 157.0.8103.39 on Windows, the Persona's platform, since a selection that
a script makes is directional there, and on macOS only that of setBaseAndExtent() and extend() is (Blink's
EditingBehavior::ShouldConsiderSelectionAsDirectional()), and since a step to the next word goes past the space after
it there. Chrome reads containsNode() and toString() from the selection that layout normalizes, which the cases named
"layout: ..." and "toString: ..." are of, as modify() does; the others keep each point of the selection in a Text node,
where that changes nothing. docs/runtime.md, "Selection", says what a Page does.
"""

import http.server
import json
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "selection_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "selection_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "selection_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the page at any path, as the recording's server did."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_PAGE)))
        self.end_headers()
        self.wfile.write(_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


def _evaluate(script: str) -> tuple[str, tuple[str, ...]]:
    """Return what `script` gives in a Session's Page, and the known gaps that the Page reports.

    Skip the test if no Page program lies beside the native library.
    """
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    server = QuietServer(("127.0.0.1", 0), _PageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(script, timeout=_TIMEOUT_SECONDS)
            known_gaps = tuple(page.known_gaps)
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    return result, known_gaps


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in a Session's Page."""
    result, _ = _evaluate(_CASES)
    page_cases: dict[str, str] = json.loads(result)
    assert list(page_cases) == list(_CHROME_CASES)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_selection_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


@pytest.mark.parametrize(
    ("call", "known_gaps"),
    [
        ("getSelection().modify('move', 'forward', 'line')", ("Selection.prototype.modify",)),
        ("getSelection().modify('extend', 'left', 'ParagraphBoundary')", ("Selection.prototype.modify",)),
        ("document.createRange().expand('block')", ("Range.prototype.expand",)),
        ("getSelection().modify('move', 'forward', 'word')", ()),
        ("getSelection().modify('move', 'forward', 'page')", ()),
        ("getSelection().modify('jump', 'forward', 'line')", ()),
        ("document.createRange().expand('line')", ()),
    ],
)
def test_a_unit_that_does_nothing_yet_is_a_known_gap(call: str, known_gaps: tuple[str, ...]) -> None:
    script = f"getSelection().collapse(document.body, 0); {call}; `${{getSelection().rangeCount}}`"
    assert _evaluate(script) == ("1", known_gaps)
