"""Tests of asking a web service, and of asking again when it fails for a while."""

import socket
import threading
from collections.abc import Iterator

import pytest

from tools.release.web import Fetch, WebError, fetch_from_the_network, patiently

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


@pytest.fixture
def cut_short(monkeypatch: pytest.MonkeyPatch) -> Iterator[str]:
    """Yield the URL of a server on the loopback address that answers with fewer bytes than it says, then closes."""
    # So that no proxy of the environment or of the system gets the request instead.
    monkeypatch.setenv("no_proxy", "*")
    with socket.create_server(("127.0.0.1", 0)) as server:
        # So that the thread ends even when the request never comes.
        server.settimeout(10)

        def answer() -> None:
            connection, _ = server.accept()
            with connection:
                connection.recv(65536)
                connection.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 1000\r\n\r\npart of an archive")

        thread = threading.Thread(target=answer)
        thread.start()
        yield f"http://127.0.0.1:{server.getsockname()[1]}/mitto-chromium-157.0.8103.39-5.tar.xz"
        thread.join()


def test_an_answer_that_stops_before_its_end_is_an_error(cut_short: str) -> None:
    with pytest.raises(WebError, match="did not answer: IncompleteRead"):
        fetch_from_the_network(cut_short)
