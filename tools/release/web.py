"""Asking a web service, with what can stand in for the network in tests."""

import http.client
import json
import sys
import time
import urllib.request
from collections.abc import Callable
from typing import Any, cast

__all__ = ["Fetch", "WebError", "fetch_from_the_network", "json_answer", "patiently", "version_parts"]

_TIMEOUT_SECONDS = 30.0
_ATTEMPTS = 5
_WAIT_SECONDS = 20.0

type Fetch = Callable[[str], bytes]
"""What returns the body of the answer to a URL, so that tests can give saved answers."""


class WebError(Exception):
    """A web service did not answer, or its answer is not what the release routine reads."""


def fetch_from_the_network(url: str) -> bytes:
    """Return the body of the answer to a URL.

    Raises:
        WebError: The request failed, or its answer stopped before its end.
    """
    try:
        with urllib.request.urlopen(url, timeout=_TIMEOUT_SECONDS) as answer:
            return cast(bytes, answer.read())
    except (OSError, http.client.HTTPException) as error:
        raise WebError(f"{url} did not answer: {error}") from error


def patiently(
    fetch: Fetch,
    attempts: int = _ATTEMPTS,
    wait_seconds: float = _WAIT_SECONDS,
    sleep: Callable[[float], None] = time.sleep,
) -> Fetch:
    """Return a Fetch that asks again when a request fails, up to a number of attempts in all.

    A server can fail for a while and then answer, as GitHub answered 504 to the download of a release's asset during
    an incident on its side.
    """

    def fetch_patiently(url: str) -> bytes:
        for _ in range(attempts - 1):
            try:
                return fetch(url)
            except WebError as error:
                print(f"{error}; asking again in {wait_seconds:g} s", file=sys.stderr)
                sleep(wait_seconds)
        return fetch(url)

    return fetch_patiently


def json_answer(body: bytes, url: str) -> Any:
    """Return the JSON in the body of an answer.

    Raises:
        WebError: The body is not JSON.
    """
    try:
        return json.loads(body)
    except ValueError as error:
        raise WebError(f"{url} did not give JSON: {error}") from error


def version_parts(version: str, url: str) -> tuple[int, ...]:
    """Return the four numbers of a Chrome version, such as (157, 0, 8103, 39), so that versions compare as numbers.

    Raises:
        WebError: The version is not four numbers.
    """
    parts = version.split(".")
    if len(parts) != 4 or not all(part.isdigit() for part in parts):
        raise WebError(f"{url} gave a version that is not four numbers: {version}")
    return tuple(int(part) for part in parts)
