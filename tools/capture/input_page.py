"""The Recording Cases of input: the page that records what input makes, and where it posts.

Each case loads the same page at /input/CASE on the Script Fingerprint's route, an HTTPS page at the case pages' name, so
that it is a secure context, which pointerrawupdate and getCoalescedEvents() need. The page's listener,
`input_listener.js`, records every event of input, focus and editing, and the gesture of each case comes from
`input_gestures.py`. docs/capture.md, "Recording Cases of input", says what each case does and why.
"""

import functools
import json
from dataclasses import dataclass
from pathlib import Path
from typing import Final, cast

from tools.capture.cases import CASE_HOST
from tools.capture.http1 import Http1Request
from tools.capture.page import RequestHead, Response
from tools.capture.probe import RecordValue
from tools.capture.recording import SCRIPT, Recording

__all__ = [
    "CALIBRATION",
    "INPUT_CASES",
    "INPUT_DIRECTORY",
    "INPUT_DONE_PATHS",
    "LISTENER_PATH",
    "InputCase",
    "is_input_target",
    "posted_body",
    "read_posted",
    "respond",
]

INPUT_DIRECTORY: Final = "input"
"""Where a recording writes the cases' files, and where their Baselines go under tests/baselines/RELEASE/."""

LISTENER_PATH: Final = Path(__file__).with_name("input_listener.js")
"""The script of the page."""

_PREFIX = "/input/"
_HTML = "text/html; charset=utf-8"
_TEXT = "text/plain; charset=utf-8"


@dataclass(frozen=True, slots=True)
class InputCase:
    """One Recording Case of input: one start of a Chrome at the page, and one gesture.

    Attributes:
        name: The case, the name of its files, such as "click".
        label: What to call it to a person.
        typing: Whether it types, which takes a US keyboard layout on the box.
    """

    name: str
    label: str
    typing: bool = False

    @property
    def route(self) -> str:
        """The route into the capture server that serves the page."""
        return SCRIPT

    @property
    def host(self) -> str:
        """The name the page is at."""
        return CASE_HOST

    @property
    def start_path(self) -> str:
        """The path of the page."""
        return _PREFIX + self.name

    @property
    def ready_path(self) -> str:
        """Where the page posts its window and its elements once it has loaded."""
        return f"{self.start_path}/ready"

    @property
    def record_path(self) -> str:
        """Where the page posts its record, once input has ended."""
        return f"{self.start_path}/record"


INPUT_CASES: Final = (
    InputCase("move_path", "a mouse moved along a path"),
    InputCase("click", "a click on a button"),
    InputCase("click_text", "a click on text"),
    InputCase("dblclick", "a double click on a word"),
    InputCase("right_click", "a right click"),
    InputCase("drag", "a drag and drop"),
    InputCase("drag_select", "a selection of text by dragging"),
    InputCase("wheel", "the wheel"),
    InputCase("type_field", "typing into a text field", typing=True),
    InputCase("type_editing_host", "typing into an editing host", typing=True),
)
"""Every Recording Case of input, in the order a recording takes them."""

CALIBRATION: Final = InputCase("calibrate", "where the page lies on the screen")
"""Not a Recording Case: the start in which the box's driver finds where the viewport lies on the screen."""

_ALL = {case.name: case for case in (*INPUT_CASES, CALIBRATION)}

INPUT_DONE_PATHS: Final = frozenset(path for case in _ALL.values() for path in (case.ready_path, case.record_path))
"""The paths a page posts to, whose requests say that it has got that far."""


def is_input_target(target: str) -> bool:
    """Whether a request on the Script Fingerprint's route is one of the input pages'."""
    return target.startswith(_PREFIX)


def posted_body(recording: Recording, path: str) -> bytes | None:
    """Return what a page last posted to a path, or None if it posted nothing there."""
    found: bytes | None = None
    for connection in recording.connections:
        for request in connection.requests:
            if request.target == path and isinstance(request, Http1Request) and request.method == "POST":
                found = request.body
    return found


def _listener() -> str:
    # "<" goes escaped, so that nothing in the script ends the page's script element.
    return LISTENER_PATH.read_text(encoding="utf-8").replace("</", "<\\/")


@functools.cache
def _page(case: InputCase) -> bytes:
    # The boxes are placed absolutely, so that where they lie depends on no font, and nothing lies in the lanes along
    # which the gestures come in from the right. The page has no scroll bar, which would lie in the way of a mouse that
    # comes in from the right and which a Page does not draw, and its body is tall enough to scroll.
    return f"""<!doctype html>
<html lang="en">
<meta charset="utf-8">
<title>mitto input {case.name}</title>
<link rel="icon" href="data:,">
<style>
  html {{ font: 20px/1.4 Arial, sans-serif; scrollbar-width: none; }}
  body {{ margin: 0; height: 3000px; }}
  .box {{ position: absolute; box-sizing: border-box; margin: 0; }}
  #target {{ left: 60px; top: 30px; width: 240px; height: 120px; background: #cde; }}
  #inner {{ left: 60px; top: 30px; width: 120px; height: 60px; background: #79b; }}
  #button {{ left: 60px; top: 175px; width: 160px; height: 40px; font: inherit; }}
  #text {{ left: 60px; top: 240px; white-space: nowrap; }}
  #drag {{ left: 60px; top: 300px; width: 140px; height: 60px; background: #eda; }}
  #drop {{ left: 400px; top: 290px; width: 260px; height: 90px; background: #ade; }}
  #field {{ left: 60px; top: 410px; width: 300px; height: 30px; font: inherit; }}
  #edit {{ left: 400px; top: 470px; width: 300px; height: 80px; border: 1px solid #888; }}
</style>
<div id="target" class="box"><div id="inner" class="box"></div></div>
<button id="button" class="box" type="button">Button</button>
<p id="text" class="box">The quick brown fox jumps over the lazy dog.</p>
<div id="drag" class="box" draggable="true">Drag</div>
<div id="drop" class="box">Drop</div>
<input id="field" class="box" type="text" aria-label="Field">
<div id="edit" class="box" contenteditable="true"></div>
<script>
{_listener()}
</script>
</html>
""".encode()


_POSTED = Response(200, _TEXT, b"posted\n")
_NOT_FOUND = Response(404, _TEXT, b"not found\n")


def respond(request: RequestHead) -> Response:
    """Answer a request for one of the input pages or what they post."""
    target = request.target
    if target in INPUT_DONE_PATHS:
        return _POSTED
    case = _ALL.get(target.removeprefix(_PREFIX))
    if case is None:
        return _NOT_FOUND
    return Response(200, _HTML, _page(case))


def read_posted(body: bytes) -> dict[str, RecordValue]:
    """Read what a page posted: its window at ready, or its record.

    Raises:
        ValueError: The body is no JSON object.
    """
    value = cast("RecordValue", json.loads(body.decode("utf-8")))
    if not isinstance(value, dict):
        raise ValueError("the page posted no JSON object")
    return value
