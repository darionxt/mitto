"""What a script can learn of the user agent's shadow trees of text controls in the Page program, as in Chrome 157.

A text field and a textarea hold their text in a shadow tree of the user agent, which no script may see.
tests/inner_editor_cases.js runs on tests/data/inner_editor_page.html, which a local server serves at 127.0.0.1 to a
Page that a Session opened, and each case's value is compared with what Chrome for Testing 157.0.8103.79 on macOS gave
for the same script on the same page, in tests/data/inner_editor_cases.json. Chrome 157.0.8103.39 on Windows gave the
same. The cases are the document's trees, text, markup and clones, mutation observers, hits, the focus and its events,
the selection while a control has it, and ranges. The controls' boxes have sizes of the page's, and hits are at their
edges, so that no value depends on a font. native/test/dom/text_control_element_test.cc looks at the trees themselves.
docs/runtime.md, "Forms", says what a Page does.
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
_CASES = (_TESTS / "inner_editor_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "inner_editor_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "inner_editor_cases.json").read_text(encoding="utf-8"))[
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


def _evaluate(script: str) -> str:
    """Return what a script gives in a Session's Page, or skip if no Page program lies beside the native library."""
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
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    return result


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in the Page."""
    page_cases: dict[str, str] = json.loads(_evaluate(_CASES))
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_an_inner_editor_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_a_caret_over_a_placeholder_is_at_the_start_of_the_value() -> None:
    """Hits of two controls, and one below a third in the block around it, whose nearest box is the placeholder's."""
    script = """(() => {
      document.getElementById("work").innerHTML = `<input id=a placeholder=hint>
        <textarea id=b placeholder=hint></textarea>
        <div style="position: absolute; left: 300px; top: 100px; width: 200px; height: 200px">
          <input id=c placeholder=hint style="display: block; position: static">
        </div>`;
      return [[22, 130], [215, 130], [22, 210], [215, 250], [310, 110], [310, 290], [490, 290]].map(([x, y]) => {
        const { offsetNode, offset } = document.caretPositionFromPoint(x, y);
        return `${offsetNode.id}@${offset}`;
      }).join(" ");
    })()"""
    assert _evaluate(script) == "a@0 a@0 b@0 b@0 c@0 c@0 c@0"
