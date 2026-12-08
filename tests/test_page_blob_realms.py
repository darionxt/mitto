"""Tests of the realm of a Blob's reads in a Page, on a local server.

tests/blob_realm_cases.js runs in a Page at an HTTP origin, on the server of tests/test_page_unencoded_digest.py.
tests/data/blob_realm_cases.json holds what Chrome for Testing 157 (157.0.8103.79), headless on macOS, gave for the same
script on the same server, twice with the same result.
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
_CASES = (_TESTS / "blob_realm_cases.js").read_text(encoding="utf-8")
_AS_CHROME = json.loads((_TESTS / "data" / "blob_realm_cases.json").read_text(encoding="utf-8"))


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
def test_a_blobs_reads_are_of_its_realm_as_chrome_s(server: DigestServer) -> None:
    with (
        mitto.Session() as session,
        session._open_page(f"http://{server.host}/", timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        outcomes = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)

    assert outcomes == _AS_CHROME["outcomes"]
