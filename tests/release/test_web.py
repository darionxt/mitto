"""Tests of asking a web service again when it fails for a while."""

import pytest

from tools.release.web import Fetch, WebError, patiently

URL = "https://example.test/mitto-chromium-157.0.8103.39-5.tar.xz"


def failing(times: int, asked: list[str]) -> Fetch:
    """Return a Fetch that fails this many times, and then answers."""

    def fetch(url: str) -> bytes:
        asked.append(url)
        if len(asked) <= times:
            raise WebError(f"{url} did not answer: HTTP Error 504: Gateway Timeout")
        return b"archive"

    return fetch


def test_a_request_that_fails_for_a_while_is_answered_in_the_end() -> None:
    asked: list[str] = []
    waits: list[float] = []

    fetch = patiently(failing(2, asked), attempts=5, wait_seconds=20.0, sleep=waits.append)

    assert fetch(URL) == b"archive"
    assert asked == [URL] * 3
    assert waits == [20.0, 20.0]


def test_a_request_that_fails_every_time_fails_after_the_last_attempt() -> None:
    asked: list[str] = []
    waits: list[float] = []

    fetch = patiently(failing(5, asked), attempts=5, wait_seconds=20.0, sleep=waits.append)

    with pytest.raises(WebError, match="504"):
        fetch(URL)
    assert asked == [URL] * 5
    assert waits == [20.0] * 4
