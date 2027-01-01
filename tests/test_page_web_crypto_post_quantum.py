"""Tests of crypto.subtle with the post-quantum algorithms, and of getPublicKey() and supports(), in Pages that a Session
opened, on a local server.

tests/web_crypto_post_quantum_cases.js runs in a Page at an HTTP origin and in a worker of it, and gives what the
members did, which tests/data/web_crypto_post_quantum_cases.json holds as Chrome 157 gave it for the same script on the
same kind of page, headless on macOS (157.0.8103.79). native/test/webcrypto has the algorithms themselves.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).parent
_CASES = (_TESTS / "web_crypto_post_quantum_cases.js").read_text()
_AS_CHROME = json.loads((_TESTS / "data" / "web_crypto_post_quantum_cases.json").read_text())


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


@pytest.fixture
def url() -> Iterator[str]:
    """Return the URL of a blank page on 127.0.0.1, which is a secure context."""
    with RecordingServer() as server:
        yield server.page("/", "<title>c</title>")


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def test_post_quantum_keys_their_order_of_checks_and_their_errors_are_chrome_s(
    session: mitto.Session, url: str
) -> None:
    with _open_page(session, url) as page:
        record = page.evaluate(_CASES, timeout=TIMEOUT_SECONDS)
    as_chrome = _AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for place in ("page", "worker"):
        assert set(record[place]) == set(as_chrome[place])
        for section, expected in as_chrome[place].items():
            assert record[place][section] == expected, f"{section} in a {place}"
    assert record["realms"] == as_chrome["realms"]
