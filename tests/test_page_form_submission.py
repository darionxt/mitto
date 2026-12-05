"""A form's submission in a Page that a Session opened, as Chrome 157 gives it.

tests/form_submission_cases.js runs on tests/data/form_submission_page.html, which a local server gives for every path,
so each frame that a form submits into loads it too, and each case's value is compared with what Chrome for Testing
157.0.8103.79 gave for the same script on the same markup, in tests/data/form_submission_cases.json: submit buttons,
submit() and requestSubmit() with their errors, the submit event, interactive validation, the submit button's
overrides, the action's query, the entry list's encodings, dialog submissions, javascript: actions, planned
navigations and what cancels them, javascript: URLs that a submission cancels or outlasts, targets, a sandbox without
allow-forms, form-action, the navigate event and a POST's events.
docs/runtime.md, "Forms", says what a Page does.
"""

import http.server
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "form_submission_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "form_submission_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "form_submission_cases.json").read_text(encoding="utf-8")
)["cases"]


@pytest.fixture(scope="module")
def page_url() -> Iterator[str]:
    """Serve the page at 127.0.0.1 for every path, and return the URL of /page."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(_PAGE)))
            self.end_headers()
            self.wfile.write(_PAGE)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}/page"
    finally:
        server.shutdown()
        server.server_close()


@pytest.fixture(scope="module")
def cases(page_url: str) -> dict[str, str]:
    """Return what each case gave in a Page that a Session opened, or skip without a Page program."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_form_submission_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)
