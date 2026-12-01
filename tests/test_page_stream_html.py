"""Tests of the stream methods of the HTML-setting methods in the Page program: streamHTML(), streamAppendHTML(),
streamPrependHTML(), streamBeforeHTML(), streamAfterHTML() and streamReplaceWithHTML() and their unsafe forms, with the
streams they give and what the pieces written to those make.

tests/stream_html_cases.js calls the methods, writes to their streams and reads what each case gives or throws. The
record of what Chrome 157 gave for the same script is tests/data/stream_html_cases.json, taken from headless Chrome for
Testing over HTTP, as tests/data/set_html_cases.json was. These run where MITTO_PAGE_PROGRAM names the Page program, as
tests/test_page_set_html.py does.

tests/stream_script_cases.js holds the cases of runScripts whose scripts come from elsewhere, which a Page loads only at
an HTTP origin: it runs in a Session's Page on the server of tests/test_page_unencoded_digest.py, and
tests/data/stream_script_cases.json holds what Chrome for Testing gave for it on the same kind of page, twice with the
same result.
"""

import json
import os
import subprocess
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.test_page_unencoded_digest import DigestServer

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "stream_html_cases.js"
_CHROME = _TESTS / "data" / "stream_html_cases.json"
_SCRIPT_CASES = _TESTS / "stream_script_cases.js"
_SCRIPT_CHROME = _TESTS / "data" / "stream_script_cases.json"
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _chrome_cases(record_file: Path) -> dict[str, str]:
    record = json.loads(record_file.read_text(encoding="utf-8"))
    cases: dict[str, str] = record["cases"]
    return cases


_CHROME_CASES = _chrome_cases(_CHROME)


@pytest.fixture(scope="module")
def page_cases(program: Path) -> dict[str, str]:
    """Return what each case gave in the Page program."""
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={_PAGE}", "-"],
        input=_CASES.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    cases: dict[str, str] = json.loads(result.stdout)
    return cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_case_gives_what_chrome_gave(page_cases: dict[str, str], name: str) -> None:
    assert page_cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(page_cases: dict[str, str]) -> None:
    assert sorted(page_cases) == sorted(_CHROME_CASES)


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server() -> Iterator[DigestServer]:
    """The server of the page that the script cases run in."""
    server = DigestServer()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield server
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_a_stream_runs_scripts_from_elsewhere_as_chrome_does(server: DigestServer) -> None:
    with (
        mitto.Session() as session,
        session._open_page(f"http://{server.host}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcome = page.evaluate(_SCRIPT_CASES.read_text(encoding="utf-8"), timeout=_TIMEOUT_SECONDS)

    assert json.loads(outcome) == _chrome_cases(_SCRIPT_CHROME)
