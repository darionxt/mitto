"""What the keys do by themselves in a Page that a Session opened, as Chrome 157 on Windows does it.

tests/key_action_cases.js holds the cases, each a body, where the focus or the selection is, and the keys that a person
presses. A Page at an empty page plays them through its private Page API, one case after the other, and each gives a line
of the events that the page saw and of what is left, which tests/key_case_harness.js writes. Chrome 157 gave the lines of
tests/data/key_action_cases.json for the same script on the same page, its keys sent through the DevTools protocol.
docs/runtime.md, "Input", says what a Page does.
"""

import http.server
import json
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_SCRIPTS = [(_TESTS / name).read_text(encoding="utf-8") for name in ("key_case_harness.js", "key_action_cases.js")]
_PAGE = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "key_action_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


class _EmptyPageHandler(http.server.BaseHTTPRequestHandler):
    """Gives the empty page at every path."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_PAGE)))
        self.end_headers()
        self.wfile.write(_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    """Open a Page at the empty page through each API in turn, or skip without a Page program."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    machine = mitto.Machine.draw(seed=1, scale=1.0)
    with QuietServer(("127.0.0.1", 0), _EmptyPageHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        with (
            mitto.Session(machine=machine) as session,
            session._open_page(url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
        ):
            for script in _SCRIPTS:
                page.evaluate(script, timeout=_TIMEOUT_SECONDS)
            yield page
        server.shutdown()


def _play(page: Any, keys: str) -> None:
    """Press a chord, or let a key go down or come up alone, such as "down:Space"."""
    way, _, key = keys.partition(":")
    if key:
        {"down": page.keyboard.down, "up": page.keyboard.up}[way](key)
    else:
        page.press(keys, hold=0, timeout=_TIMEOUT_SECONDS)


def _run(page: Any, name: str) -> str:
    keys: list[str] = json.loads(page.evaluate(f"keyCases.start({json.dumps(name)})", timeout=_TIMEOUT_SECONDS))
    held: list[str] = []
    for pressed in keys:
        _play(page, pressed)
        page.evaluate("keyCases.settled()", timeout=_TIMEOUT_SECONDS)
        way, _, key = pressed.partition(":")
        if way == "down" and key not in held:
            held.append(key)
        elif way == "up":
            held.remove(key)
    result: str = page.evaluate("keyCases.result()", timeout=_TIMEOUT_SECONDS)
    # The keyboard keeps its keys from case to case.
    for key in reversed(held):
        page.keyboard.up(key)
    return result


def test_the_keys_do_what_they_do_in_chrome(page: Any) -> None:
    names: list[str] = json.loads(page.evaluate("keyCases.names()", timeout=_TIMEOUT_SECONDS))
    assert names == list(_CHROME_CASES)

    results = {name: _run(page, name) for name in names}

    assert {name: result for name, result in results.items() if result != _CHROME_CASES[name]} == {}
