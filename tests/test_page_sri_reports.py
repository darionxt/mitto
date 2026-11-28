"""Tests of the integrity report of a Page's resources, on a local server.

tests/sri_report_cases.js runs in a Page at an HTTP origin, on the server of tests/test_page_unencoded_digest.py.
tests/data/sri_report_cases.json holds what Chrome for Testing 157 (157.0.8103.79), headless on macOS, gave for the same
script on the same server, twice with the same result: what each element did, which scripts ran, and the console errors
of integrity.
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
_CASES = (_TESTS / "sri_report_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "sri_report_cases.json").read_text(encoding="utf-8"))


def is_integrity_error(text: str) -> bool:
    """Whether a console message is one of integrity's, but for those of the sheets that take an import's resource while
    a frame loads, whose number goes by an order of their elements that varies in Chrome: the first sheet says nothing if
    the import has already failed the resource."""
    return ("ntegrity" in text or "digest" in text) and "after-import-loading" not in text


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
def test_resources_report_their_integrity_as_chrome_s(server: DigestServer) -> None:
    with (
        mitto.Session() as session,
        session._open_page(f"http://{server.host}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcomes = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        errors = [
            message.text.replace(str(server.server_port), "PORT")
            for message in page.console_messages
            if is_integrity_error(message.text)
        ]

    assert outcomes == _AS_CHROME["outcomes"]
    assert sorted(errors) == sorted(_AS_CHROME["console"])
