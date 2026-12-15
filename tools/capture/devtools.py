"""Clicks what the case pages ask to have clicked, in a Chrome that has a debugging port.

A navigation counts as the user's only if the user activated the page first, and then Chrome sends Sec-Fetch-User. A
script on the page cannot activate it, so the click comes from outside, as input: through the debugging port's Input
domain, a move of the mouse onto the page's own element, then a press and a release of its left button. Chrome takes
those as it takes a mouse's, so the page sees the events of a click, the press begins its user activation, and the
click's default action follows the link or submits the form. Nothing here evaluates with a user gesture, which would
activate the page with no input at all, and for seconds, so that a navigation that a script of the page starts would
count as the user's.

It never attaches to a page of a Script Fingerprint, which needs no click, and which a debugger could change.
"""

import contextlib
import http.client
import itertools
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from types import TracebackType
from typing import Self, cast
from urllib.parse import urlsplit

from websockets.exceptions import WebSocketException
from websockets.sync.client import ClientConnection, connect

from tools.capture.script_page import SCRIPT_DIRECTORY

_ACTIVE_PORT_FILE = "DevToolsActivePort"
_LOOPBACK = "127.0.0.1"
_POLL_SECONDS = 0.1
_ANSWER_TIMEOUT_SECONDS = 5.0
_STOP_TIMEOUT_SECONDS = 10.0
_WEB_SCHEMES = ("http://", "https://")
_SCRIPT_PAGES = f"/{SCRIPT_DIRECTORY}/"

# Says where in the viewport the middle of the page's next element is, once it shows and until a click of the mouse has
# reached it, after scrolling it into view if it is not. Only that click marks the element, so one whose click never
# came, because the connection broke on the way, is clicked again.
_FIND_NEXT = """
(() => {
  const next = document.getElementById("next");
  if (!next || next.hidden || next.dataset.clicked) return null;
  if (!next.dataset.watched) {
    next.dataset.watched = "true";
    next.addEventListener("click", (event) => {
      if (event.isTrusted) next.dataset.clicked = "true";
    }, {capture: true});
  }
  const box = next.getBoundingClientRect();
  if (box.top < 0 || box.left < 0 || box.bottom > innerHeight || box.right > innerWidth) {
    next.scrollIntoView({block: "center", inline: "center"});
  }
  const shown = next.getBoundingClientRect();
  return {x: shown.left + shown.width / 2, y: shown.top + shown.height / 2};
})()
"""
_LEFT = "left"
# What the mouse does for one click: move onto the point, then press and release the left button, as a click of one.
_CLICK_EVENTS = (
    {"type": "mouseMoved", "button": "none", "buttons": 0},
    {"type": "mousePressed", "button": _LEFT, "buttons": 1, "clickCount": 1},
    {"type": "mouseReleased", "button": _LEFT, "buttons": 0, "clickCount": 1},
)


class _CommandError(Exception):
    """Chrome answered a command with an error, so it did not do what the command asked."""


class PageClicker:
    """While its context lasts, clicks each page's next element, when there is one, in the Chrome of a user data directory.

    It keeps trying, because Chrome starts, navigates and goes away in its own time. A page that never gets its click
    shows as a page that never finishes.
    """

    def __init__(self, user_data_directory: Path) -> None:
        self._port_file = user_data_directory / _ACTIVE_PORT_FILE
        self._stopping = threading.Event()
        self._thread = threading.Thread(target=self._loop, daemon=True)

    def __enter__(self) -> Self:
        self._thread.start()
        return self

    def __exit__(
        self, exc_type: type[BaseException] | None, exc: BaseException | None, traceback: TracebackType | None
    ) -> None:
        self._stopping.set()
        self._thread.join(_STOP_TIMEOUT_SECONDS)

    def _loop(self) -> None:
        while not self._stopping.wait(_POLL_SECONDS):
            with contextlib.suppress(
                OSError,
                ValueError,
                LookupError,
                StopIteration,
                http.client.HTTPException,
                WebSocketException,
                _CommandError,
            ):
                self._drive_page()

    def _drive_page(self) -> None:
        with connect(self._page_socket(), proxy=None, open_timeout=_ANSWER_TIMEOUT_SECONDS) as page:
            calls = itertools.count(1)
            while not self._stopping.is_set():
                point = _evaluate(page, next(calls), _FIND_NEXT)
                if isinstance(point, dict):
                    _click(page, calls, cast(dict[str, float], point))
                self._stopping.wait(_POLL_SECONDS)

    def _page_socket(self) -> str:
        """Return the debugging address of the page that shows a web address, other than a Script Fingerprint's."""
        port = int(self._port_file.read_text(encoding="utf-8").split()[0])
        connection = http.client.HTTPConnection(_LOOPBACK, port, timeout=_ANSWER_TIMEOUT_SECONDS)
        try:
            connection.request("GET", "/json/list")
            targets = cast(list[dict[str, str]], json.loads(connection.getresponse().read()))
        finally:
            connection.close()
        return next(
            target["webSocketDebuggerUrl"]
            for target in targets
            if target["type"] == "page"
            and target["url"].startswith(_WEB_SCHEMES)
            and not urlsplit(target["url"]).path.startswith(_SCRIPT_PAGES)
        )


def _click(page: ClientConnection, calls: Iterator[int], point: dict[str, float]) -> None:
    """Click a point of the viewport with the mouse, as a person does."""
    for event in _CLICK_EVENTS:
        _call(page, next(calls), "Input.dispatchMouseEvent", {**event, "x": point["x"], "y": point["y"]})


def _evaluate(page: ClientConnection, call: int, expression: str) -> object:
    """Evaluate an expression in a page, with no user gesture, and return its value, or None if it has none that JSON
    can hold."""
    answer = _call(page, call, "Runtime.evaluate", {"expression": expression, "returnByValue": True})
    result = answer.get("result", {})
    assert isinstance(result, dict)
    return cast(dict[str, object], result).get("value")


def _call(page: ClientConnection, call: int, method: str, params: dict[str, object]) -> dict[str, object]:
    """Send a command to a page, and return its answer's result, or nothing if it has none.

    Raises:
        _CommandError: Chrome answered with an error.
    """
    page.send(json.dumps({"id": call, "method": method, "params": params}))
    while True:
        answer = json.loads(page.recv(_ANSWER_TIMEOUT_SECONDS))
        if answer.get("id") != call:
            continue
        if "error" in answer:
            raise _CommandError(f"{method}: {answer['error']}")
        return cast(dict[str, object], answer.get("result", {}))
