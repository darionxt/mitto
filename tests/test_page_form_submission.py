"""A form's submission in a Page that a Session opened, as Chrome 157 gives it.

tests/form_submission_cases.js runs on tests/data/form_submission_page.html, which a local server gives for every path,
so each frame that a form submits into loads it too, and each case's value is compared with what Chrome for Testing
157.0.8103.79 gave for the same script on the same markup, in tests/data/form_submission_cases.json: submit buttons,
submit() and requestSubmit() with their errors, the submit event, interactive validation, the submit button's
overrides, the action's query, the entry list's encodings, dialog submissions, javascript: actions, planned
navigations and what cancels them, javascript: URLs that a submission cancels or outlasts, targets, a sandbox without
allow-forms, form-action of a javascript: action and of a GET, a script's modified clicks of a link and a submit button,
:user-valid and :user-invalid, the navigate event and a POST's events. The server notes each path that it is asked for,
so that a submission that form-action refuses is seen to send nothing, as Chrome sent nothing, and the console's line of
the refusal is Chrome's browser's. docs/runtime.md, "Forms", says what a Page does.
"""

import dataclasses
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


@dataclasses.dataclass
class Served:
    """The page's URL, and each path that the server was asked for."""

    url: str
    paths: list[str]


@dataclasses.dataclass
class Run:
    """What each case gave, and what the Page's console said meanwhile."""

    cases: dict[str, str]
    console: list[str]


@pytest.fixture(scope="module")
def served() -> Iterator[Served]:
    """Serve the page at 127.0.0.1 for every path, noting each path."""
    paths: list[str] = []

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            paths.append(self.path)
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
        yield Served(f"http://127.0.0.1:{server.server_port}/page", paths)
    finally:
        server.shutdown()
        server.server_close()


@pytest.fixture(scope="module")
def run(served: Served) -> Run:
    """Run the cases in a Page that a Session opened, or skip without a Page program."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(served.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        console = [message.text for message in page.console_messages]
    page_cases: dict[str, str] = json.loads(result)
    return Run(page_cases, console)


@pytest.fixture(scope="module")
def cases(run: Run) -> dict[str, str]:
    """What each case gave."""
    return run.cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_form_submission_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def test_a_submission_that_form_action_refuses_sends_nothing(run: Run, served: Served) -> None:
    assert run.cases
    assert not [path for path in served.paths if path.startswith("/refused")]


def test_a_submission_that_form_action_refuses_says_so_as_chrome_s_browser(run: Run, served: Served) -> None:
    origin = served.url.removesuffix("/page")
    assert (
        f"Sending form data to '{origin}/refused?a=1' violates the following Content Security Policy directive: "
        "\"form-action 'none'\". The request has been blocked.\n"
    ) in run.console
