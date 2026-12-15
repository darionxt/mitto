"""Tests of what clicks the pages, against a stand-in for Chrome's debugging port."""

import json
import threading
import time
from collections.abc import Callable, Iterator
from http import HTTPStatus
from pathlib import Path
from typing import Any

import pytest
from websockets.http11 import Request, Response
from websockets.sync.server import Server, ServerConnection, serve

from tools.capture.devtools import PageClicker

_TIMEOUT_SECONDS = 10.0

# A clicker that dies is a page that never finishes, for no reason anyone could see.
pytestmark = pytest.mark.filterwarnings("error::pytest.PytestUnhandledThreadExceptionWarning")


_POINT = {"x": 40.5, "y": 12.25}


class FakeChrome:
    """Answers /json/list, takes commands on its one page, and notes them. Each command also gets an event first. An
    evaluation's answer is `next_at`, where the page's next element is, or null when it has none or once a release of
    the mouse button has clicked it. The commands that `fails` names get an error as their answer, each once."""

    def __init__(
        self,
        targets: list[dict[str, str]] | None = None,
        *,
        next_at: dict[str, float] | None = _POINT,
        fails: tuple[str, ...] = (),
    ) -> None:
        self.commands: list[dict[str, Any]] = []
        self.next_at = next_at
        self.clicked = False
        self._fails = list(fails)
        self.server: Server = serve(self._serve_page, "127.0.0.1", 0, process_request=self._serve_list)
        self.port: int = self.server.socket.getsockname()[1]
        self.targets = targets
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def close(self) -> None:
        self.server.shutdown()
        self.thread.join(_TIMEOUT_SECONDS)

    def _serve_list(self, connection: ServerConnection, request: Request) -> Response | None:
        if request.path != "/json/list":
            return None
        page = {"type": "page", "url": "https://capture.test/", "webSocketDebuggerUrl": f"ws://127.0.0.1:{self.port}/p"}
        return connection.respond(HTTPStatus.OK, json.dumps([page] if self.targets is None else self.targets))

    def _serve_page(self, connection: ServerConnection) -> None:
        for message in connection:
            command = json.loads(message)
            self.commands.append(command)
            connection.send(json.dumps({"method": "Some.event"}))
            step = command["params"].get("type", command["method"])
            if step in self._fails:
                self._fails.remove(step)
                connection.send(json.dumps({"id": command["id"], "error": {"code": -32000, "message": "No."}}))
                continue
            if command["method"] != "Runtime.evaluate":
                self.clicked = self.clicked or step == "mouseReleased"
                connection.send(json.dumps({"id": command["id"], "result": {}}))
                continue
            next_at = None if self.clicked else self.next_at
            value = {"type": "object", "value": next_at}
            if next_at is None:
                value["subtype"] = "null"
            connection.send(json.dumps({"id": command["id"], "result": {"result": value}}))


@pytest.fixture
def fake_chrome() -> Iterator[FakeChrome]:
    chrome = FakeChrome()
    yield chrome
    chrome.close()


def wait_for(condition: Callable[[], object], what: str) -> None:
    deadline = time.monotonic() + _TIMEOUT_SECONDS
    while not condition():
        assert time.monotonic() < deadline, what
        time.sleep(0.01)


def test_clicks_the_next_element_with_the_mouse_through_the_input_domain(
    tmp_path: Path, fake_chrome: FakeChrome
) -> None:
    (tmp_path / "DevToolsActivePort").write_text(f"{fake_chrome.port}\n/devtools/browser/x\n", encoding="utf-8")

    with PageClicker(tmp_path):
        wait_for(lambda: len(fake_chrome.commands) >= 4, "no click")

    claim, move, press, release = fake_chrome.commands[:4]
    assert claim["method"] == "Runtime.evaluate"
    assert 'getElementById("next")' in claim["params"]["expression"]
    assert "userGesture" not in claim["params"]
    assert {move["method"], press["method"], release["method"]} == {"Input.dispatchMouseEvent"}
    assert [command["params"] for command in (move, press, release)] == [
        {"type": "mouseMoved", "button": "none", "buttons": 0, **_POINT},
        {"type": "mousePressed", "button": "left", "buttons": 1, "clickCount": 1, **_POINT},
        {"type": "mouseReleased", "button": "left", "buttons": 0, "clickCount": 1, **_POINT},
    ]


def test_clicks_once_and_then_leaves_a_clicked_element_alone(tmp_path: Path, fake_chrome: FakeChrome) -> None:
    (tmp_path / "DevToolsActivePort").write_text(f"{fake_chrome.port}\n", encoding="utf-8")

    with PageClicker(tmp_path):
        wait_for(lambda: len(fake_chrome.commands) >= 7, "no evaluations after the click")

    steps = [command["params"].get("type", command["method"]) for command in fake_chrome.commands]
    assert steps[:4] == ["Runtime.evaluate", "mouseMoved", "mousePressed", "mouseReleased"]
    assert set(steps[4:]) == {"Runtime.evaluate"}


def test_a_click_that_chrome_refuses_on_the_way_is_given_again_whole(tmp_path: Path) -> None:
    """A press that failed clicked nothing, and the page's element waits for its click still."""
    chrome = FakeChrome(fails=("mousePressed",))
    try:
        (tmp_path / "DevToolsActivePort").write_text(f"{chrome.port}\n", encoding="utf-8")
        with PageClicker(tmp_path):
            wait_for(lambda: chrome.clicked, "no click")
    finally:
        chrome.close()

    steps = [command["params"].get("type", command["method"]) for command in chrome.commands]
    assert steps[:7] == [
        "Runtime.evaluate",
        "mouseMoved",
        "mousePressed",
        "Runtime.evaluate",
        "mouseMoved",
        "mousePressed",
        "mouseReleased",
    ]


def test_gives_no_input_and_no_user_gesture_to_a_page_with_nothing_to_click(tmp_path: Path) -> None:
    """A user gesture lasts, and would count for a navigation that the page's own script starts."""
    chrome = FakeChrome(next_at=None)
    try:
        (tmp_path / "DevToolsActivePort").write_text(f"{chrome.port}\n/devtools/browser/x\n", encoding="utf-8")
        with PageClicker(tmp_path):
            wait_for(lambda: len(chrome.commands) >= 3, "no third command")
    finally:
        chrome.close()

    assert {command["method"] for command in chrome.commands} == {"Runtime.evaluate"}
    assert not any("userGesture" in command["params"] for command in chrome.commands)


def test_waits_for_chrome_to_say_where_its_port_is(tmp_path: Path, fake_chrome: FakeChrome) -> None:
    with PageClicker(tmp_path):
        time.sleep(0.3)
        assert fake_chrome.commands == []
        (tmp_path / "DevToolsActivePort").write_text(f"{fake_chrome.port}\n", encoding="utf-8")
        wait_for(lambda: fake_chrome.commands, "no command")


@pytest.mark.parametrize("text", ["", "not a number\n", "1\n"])
def test_survives_a_port_file_that_leads_nowhere(tmp_path: Path, text: str) -> None:
    (tmp_path / "DevToolsActivePort").write_text(text, encoding="utf-8")

    with PageClicker(tmp_path):
        time.sleep(0.3)


def test_leaves_alone_a_page_that_shows_no_web_address(tmp_path: Path) -> None:
    other = {"type": "page", "url": "chrome://version/", "webSocketDebuggerUrl": "ws://127.0.0.1:1/x"}
    worker = {"type": "service_worker", "url": "https://capture.test/", "webSocketDebuggerUrl": "ws://127.0.0.1:1/y"}
    chrome = FakeChrome([other, worker])
    (tmp_path / "DevToolsActivePort").write_text(f"{chrome.port}\n", encoding="utf-8")
    try:
        with PageClicker(tmp_path):
            time.sleep(0.3)
    finally:
        chrome.close()

    assert chrome.commands == []


def test_never_attaches_to_a_page_of_a_script_fingerprint(tmp_path: Path) -> None:
    chrome = FakeChrome()
    port = chrome.port
    chrome.targets = [
        {
            "type": "page",
            "url": "https://capture.test:8448/script/page",
            "webSocketDebuggerUrl": f"ws://127.0.0.1:{port}/p",
        }
    ]
    (tmp_path / "DevToolsActivePort").write_text(f"{port}\n", encoding="utf-8")
    try:
        with PageClicker(tmp_path):
            time.sleep(0.3)
    finally:
        chrome.close()

    assert chrome.commands == []
