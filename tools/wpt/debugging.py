"""A Chrome's debugging port: its commands, one at a time, and the events that come between them."""

import itertools
import json
import time
from typing import Any, cast

from websockets.exceptions import WebSocketException
from websockets.sync.client import ClientConnection

__all__ = ["ANSWER_SECONDS", "ChromeError", "Connection", "DetachedError", "NoAnswerError", "RefusedError"]

ANSWER_SECONDS = 30.0
"""How long a command has for its answer."""

_NO_SESSION = -32001
"""The code of the error of a command to a session whose page is gone."""


class ChromeError(Exception):
    """Chrome did not start, did not get its variations seed, or did not answer."""


class RefusedError(ChromeError):
    """Chrome answered a command with an error, as for a page that is gone."""


class DetachedError(RefusedError):
    """The page of a command's session went away before the answer, as when the command closed its window."""


class NoAnswerError(ChromeError):
    """Chrome, or a page in it, did not answer a command in time."""


class Connection:
    """A connection to a browser's debugging port."""

    def __init__(self, socket: ClientConnection) -> None:
        self._socket = socket
        self._calls = itertools.count(1)
        self._events: list[dict[str, Any]] = []

    def call(
        self, method: str, *, session: str | None = None, seconds: float = ANSWER_SECONDS, **params: object
    ) -> dict[str, Any]:
        """Send a command, to a session's page if it names one, and return its answer.

        Raises:
            ChromeError: Chrome answered with an error, or not in time, or it or the session's page ended.
        """
        call = self.post(method, session=session, **params)
        deadline = time.monotonic() + seconds
        while (answer := self._receive(deadline)) is not None:
            if answer.get("id") == call:
                if "error" in answer:
                    kind = DetachedError if answer["error"].get("code") == _NO_SESSION else RefusedError
                    raise kind(f"{method}: {answer['error']}")
                return cast(dict[str, Any], answer.get("result", {}))
            if answer.get("method") == "Target.detachedFromTarget" and answer["params"]["sessionId"] == session:
                raise DetachedError(f"{method}: the page is gone")
        raise NoAnswerError(f"{method}: no answer in {seconds:g} seconds")

    def post(self, method: str, *, session: str | None = None, **params: object) -> int:
        """Send a command without waiting for its answer, which nothing reads, and return its number.

        Raises:
            ChromeError: Chrome ended.
        """
        call = next(self._calls)
        command: dict[str, object] = {"id": call, "method": method, "params": params}
        if session is not None:
            command["sessionId"] = session
        try:
            self._socket.send(json.dumps(command))
        except WebSocketException as error:
            raise ChromeError(f"{method}: {error}") from error
        return call

    def wait_for_event(self, method: str, deadline: float) -> dict[str, Any] | None:
        """The parameters of the first event of a kind that no call of this has returned yet, or None if none comes by the
        deadline, in time.monotonic()'s seconds."""
        while True:
            for index, event in enumerate(self._events):
                if event["method"] == method:
                    return cast(dict[str, Any], self._events.pop(index)["params"])
            if self._receive(deadline) is None:
                return None

    def take_events(self, method: str, session: str) -> list[dict[str, Any]]:
        """The parameters of each event of a kind that a session has sent so far, and that nothing has returned yet."""
        while self._receive(time.monotonic()) is not None:
            pass
        taken = [event for event in self._events if (event["method"], event.get("sessionId")) == (method, session)]
        self._events = [event for event in self._events if event not in taken]
        return [cast(dict[str, Any], event["params"]) for event in taken]

    def _receive(self, deadline: float) -> dict[str, Any] | None:
        """The next message, which it keeps if it is an event, or None if none comes by the deadline."""
        try:
            message = cast(dict[str, Any], json.loads(self._socket.recv(max(deadline - time.monotonic(), 0))))
        except TimeoutError:
            return None
        except WebSocketException as error:
            raise ChromeError(f"Chrome's debugging port: {error}") from error
        if "method" in message:
            self._events.append(message)
        return message
