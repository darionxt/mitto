"""Tests of crypto.subtle with key pairs, in Pages that a Session opened, on a local server.

tests/web_crypto_pair_cases.js runs in a Page at an HTTP origin and in a worker of it, and gives what the members did,
which tests/data/web_crypto_pair_cases.json holds as Chrome 157 gave it for the same script on the same kind of page,
headless on macOS (157.0.8103.79). native/test/webcrypto has the algorithms themselves, with their vectors.
"""

import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._errors import PageTimeoutError
from mitto._page import Page
from tests.page_processes import process_is_gone
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_SHORT_TIMEOUT = 0.3
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "web_crypto_pair_cases.js").read_text()
_AS_CHROME = json.loads((_TESTS / "data" / "web_crypto_pair_cases.json").read_text())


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


def test_key_pairs_their_order_of_checks_and_their_errors_are_chrome_s(session: mitto.Session, url: str) -> None:
    with _open_page(session, url) as page:
        record = page.evaluate(_CASES, timeout=TIMEOUT_SECONDS)
    as_chrome = _AS_CHROME["record"]

    assert set(record) == set(as_chrome)
    for place in ("page", "worker"):
        assert set(record[place]) == set(as_chrome[place])
        for section, expected in as_chrome[place].items():
            assert record[place][section] == expected, f"{section} in a {place}"
    assert record["realms"] == as_chrome["realms"]
    assert record["gone"] == as_chrome["gone"]


def test_a_page_runs_and_ends_while_its_rsa_pairs_are_drawn(session: mitto.Session, url: str) -> None:
    # Each pair of this length takes seconds on a thread of their own, which the Page's end does not wait for.
    script = """
      Promise.all(Array.from({length: 50}, () => crypto.subtle.generateKey({name: 'RSA-PSS', hash: 'SHA-256',
        modulusLength: 8192, publicExponent: Uint8Array.of(1, 0, 1)}, false, ['sign'])))
    """
    page = _open_page(session, url)
    with pytest.raises(PageTimeoutError):
        page.evaluate(script, timeout=_SHORT_TIMEOUT)
    assert page.evaluate("1 + 1", timeout=TIMEOUT_SECONDS) == 2

    page.close()

    assert process_is_gone(page.process_id)
