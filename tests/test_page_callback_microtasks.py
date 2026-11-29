"""Tests of when a callback's call runs microtasks in a Page, on a local server.

tests/callback_microtask_cases.js runs in a Page at an HTTP origin, on the server of tests/test_page_unencoded_digest.py.
tests/data/callback_microtask_cases.json holds what Chrome for Testing 157 (157.0.8103.79), headless on macOS, gave for
the same script on the same server, twice with the same result. Chromium's own expectations of
fetch/api/response/response-body-read-task-handling.html record the same: microtasks run in a `then` getter that a body
stream's read calls.
"""

import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.test_page_unencoded_digest import DigestServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "callback_microtask_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "callback_microtask_cases.json").read_text(encoding="utf-8"))


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server() -> Iterator[DigestServer]:
    """The server of the cases."""
    server = DigestServer()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    yield server
    server.shutdown()
    server.server_close()


@pytest.mark.usefixtures("page_program")
def test_a_filters_call_runs_microtasks_as_chrome_s(server: DigestServer) -> None:
    with (
        mitto.Session() as session,
        session._open_page(f"http://{server.host}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcomes = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)

    assert outcomes == _AS_CHROME["outcomes"]
