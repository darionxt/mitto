"""A test of tests/network_noise.py, the Python port of Chrome's noise on rtt and downlink, which needs no native library.

tests/test_client_hints.py compares what the native core sends with this port, on hosts of each length that the hashes
read in a way of their own, so a fault in either shows there. This pins the port to Chromium's own cases.
"""

import pytest

from tests.network_noise import blink_string_hash, rapidhash


# The hashes Blink's string_hasher_test.cc pins: of nothing, of one NUL and of five Latin-1 characters.
@pytest.mark.parametrize(
    ("data", "expected"),
    [
        (b"", 0x5A6EF77074EBC84B),
        (b"\0", 0x48DFCE108249B3F8),
        (bytes([0x41, 0x95, 0xFF, 0x50, 0x01]), 0xE9422771E0A5DDE6),
    ],
)
def test_rapidhash_gives_what_blinks_tests_pin(data: bytes, expected: int) -> None:
    assert rapidhash(data) == expected
    assert blink_string_hash(data) == expected & 0xFFFFFF
