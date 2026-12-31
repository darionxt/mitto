"""Plays the cases of keys that Chrome 157 on Windows played, in a Page that a Session opened.

A set of cases is a script, tests/key_<part>_cases.js, each a body, where the focus or the selection is, and the keys that a
person presses. A Page at an empty page plays them through its private Page API, one case after the other, and each gives a
line of the events that the page saw and of what is left, which tests/key_case_harness.js writes. Chrome gave the lines of
tests/data/key_<part>_cases.json for the same script on the same page, its keys sent through the DevTools protocol.
"""

import contextlib
import http.server
import json
import threading
from collections.abc import Generator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_PAGE = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
# How often a case is played at most whose keys or frames come too late for what it is to show.
_TRIES = 10
# Settles in a task after the next animation frame and after what the frame's layout has posted, such as the blur of an
# element that can no longer have the focus: the first timer comes before that, and the second after it.
_NEXT_FRAME = "new Promise((resolve) => requestAnimationFrame(() => setTimeout(() => setTimeout(resolve, 0), 0)))"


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


@contextlib.contextmanager
def empty_page() -> Generator[Any]:
    """Open a Page at the empty page, at a scale of 1 as Chrome's was, or skip the test without a Page program."""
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
            yield page
        server.shutdown()


def _play(page: Any, keys: str) -> None:
    """Press a key or a chord, or let a key go down or come up alone, such as "down:Space".

    What an event has posted, such as a toggle event, and what waits for the next frame, such as a dialog's close event,
    run before the next key moves, as Chrome's keys came one by one.
    """
    way, _, key = keys.partition(":")
    chord = keys.split("+")
    moves = [(way, key)] if key else [("down", name) for name in chord] + [("up", name) for name in reversed(chord)]
    for way, name in moves:
        {"down": page.keyboard.down, "up": page.keyboard.up}[way](name, timeout=_TIMEOUT_SECONDS)
        page.evaluate(_NEXT_FRAME, timeout=_TIMEOUT_SECONDS)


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
        page.keyboard.up(key, timeout=_TIMEOUT_SECONDS)
    return result


def _run_in_time(page: Any, name: str) -> str:
    """Play a case again while it says that a key or a frame came too late, as on a busy machine."""
    for _ in range(_TRIES):
        if result := _run(page, name):
            return result
    return f"too late, {_TRIES} times"


def unlike_chrome(page: Any, part: str) -> dict[str, tuple[str, str]]:
    """Play the cases of `part`, and return what the Page and Chrome gave for each that is not as in Chrome."""
    for script in ("key_case_harness.js", f"key_{part}_cases.js"):
        page.evaluate((_TESTS / script).read_text(encoding="utf-8"), timeout=_TIMEOUT_SECONDS)
    recorded = (_TESTS / "data" / f"key_{part}_cases.json").read_text(encoding="utf-8")
    chrome: dict[str, str] = json.loads(recorded)["cases"]
    names: list[str] = json.loads(page.evaluate("keyCases.names()", timeout=_TIMEOUT_SECONDS))
    assert names == list(chrome)
    results = {name: _run_in_time(page, name) for name in names}
    return {name: (result, chrome[name]) for name, result in results.items() if result != chrome[name]}
