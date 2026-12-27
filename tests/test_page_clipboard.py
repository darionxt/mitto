"""Copying, cutting and pasting by key in a Page that a Session opened, through both APIs.

The events, their order and what each carries are what Web Platform Tests that Chrome 157 passes have:
input-events/input-events-cut-paste.html, input-events/contenteditable-insertfrompaste-type-inputevent-data.html and
input-events/textarea-insertfrompaste-type-inputevent-data.html. The rest is what Blink's clipboard_commands.cc does.
docs/runtime.md, "Editing", says what a Page does.
"""

import http.server
import threading
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_TIMEOUT = 60
_HTML = b"""<!DOCTYPE html>
<html><head><title>t</title></head>
<body>
<textarea id="area">plain</textarea><input id="field"><input id="secret" type="password" value="secret">
<div id="rich" contenteditable>rich</div>
<div id="plain" contenteditable="plaintext-only" style="white-space: pre-wrap"></div>
<p id="text">one<br>two&nbsp;three</p>
<p id="buttons">a<input type="image">b<input type="image" value="c">d<input type="image" alt="" value="e">f</p>
<script>
  const events = [];
  for (const type of ["beforecopy", "beforecut", "copy", "cut", "paste", "beforeinput", "textInput", "input"]) {
    addEventListener(type, (event) => {
      const transfer = event.clipboardData ?? event.dataTransfer;
      events.push([
        event.inputType ? `${type} ${event.inputType}` : type, event.data ?? null,
        transfer ? transfer.getData("text/plain") : null,
      ]);
    });
  }
  const byId = (id) => document.getElementById(id);
</script>
</body></html>"""


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Gives the page at every path."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_HTML)))
        self.end_headers()
        self.wfile.write(_HTML)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def page(native_library: Any, both_apis: str) -> Iterator[Any]:
    """Open the page through each API in turn, or skip the test if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with QuietServer(("127.0.0.1", 0), _PageHandler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{server.server_port}/"
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT) as page:  # pyright: ignore[reportPrivateUsage]
            yield page
        server.shutdown()


def _press(page: Any, *chords: str) -> None:
    for chord in chords:
        page.press(chord, timeout=_TIMEOUT)


def _events(page: Any) -> list[list[str | None]]:
    """What the page saw since the last call: the event with its kind, its data, and the text of its data transfer."""
    return page.evaluate("events.splice(0)", timeout=_TIMEOUT)


def _run(page: Any, script: str) -> Any:
    return page.evaluate(script, timeout=_TIMEOUT)


def test_cut_and_paste_in_a_textarea(page: Any) -> None:
    _run(page, "byId('area').select(); byId('area').focus(); events.length = 0")

    _press(page, "Control+X")
    assert _events(page) == [
        ["beforecut", None, ""],
        ["cut", None, ""],
        ["beforeinput deleteByCut", None, None],
        ["input deleteByCut", None, None],
    ]
    assert _run(page, "byId('area').value") == ""

    _press(page, "Control+V")
    assert _events(page) == [
        ["paste", None, "plain"],
        ["beforeinput insertFromPaste", "plain", None],
        ["textInput", "plain", None],
        ["input insertFromPaste", "plain", None],
    ]
    assert _run(page, "[byId('area').value, byId('area').selectionStart]") == ["plain", 5]


def test_cut_and_paste_in_an_editing_host(page: Any) -> None:
    _run(page, "byId('rich').focus(); getSelection().selectAllChildren(byId('rich')); events.length = 0")

    _press(page, "Shift+Delete", "Shift+Insert")

    assert [event for event in _events(page) if event[0] != "textInput"] == [
        ["beforecut", None, ""],
        ["cut", None, ""],
        ["beforeinput deleteByCut", None, None],
        ["input deleteByCut", None, None],
        ["paste", None, "rich"],
        ["beforeinput insertFromPaste", None, "rich"],
        ["input insertFromPaste", None, "rich"],
    ]
    assert _run(page, "byId('rich').textContent") == "rich"


def test_a_canceled_beforeinput_leaves_the_text_and_fills_the_clipboard(page: Any) -> None:
    _run(
        page,
        """byId('area').addEventListener('beforeinput', (event) => event.preventDefault());
        byId('area').select(); byId('area').focus()""",
    )
    _press(page, "Control+X")
    assert _run(page, "byId('area').value") == "plain"

    _run(page, "byId('field').focus()")
    _press(page, "Control+V")
    assert _run(page, "byId('field').value") == "plain"


def test_a_listener_chooses_what_is_copied_and_pasted(page: Any) -> None:
    _run(
        page,
        """addEventListener('copy', (event) => {
          event.clipboardData.setData('text/plain', 'chosen');
          event.preventDefault();
        });
        byId('area').select(); byId('area').focus()""",
    )
    _press(page, "Control+C")
    _run(page, "byId('field').focus()")
    _press(page, "Control+Insert", "Control+V")
    assert _run(page, "byId('field').value") == "chosen"

    _run(page, "addEventListener('paste', (event) => event.preventDefault()); events.length = 0")
    _press(page, "Control+V")
    assert _events(page) == [["paste", None, "chosen"]]
    assert _run(page, "byId('field').value") == "chosen"


def test_a_listener_reads_the_clipboard_only_while_its_event_runs(page: Any) -> None:
    _run(page, "addEventListener('paste', (event) => { window.late = event.clipboardData; }); byId('field').focus()")
    page.paste("text", timeout=_TIMEOUT)
    assert _run(page, "[late.getData('text/plain'), late.types.length, byId('field').value]") == ["", 0, "text"]


def test_copied_text_has_the_lines_of_windows(page: Any) -> None:
    _run(page, "getSelection().selectAllChildren(byId('text'))")
    _press(page, "Control+C")
    _run(page, "byId('area').select(); byId('area').focus(); events.length = 0")
    _press(page, "Control+V")
    assert _events(page)[0] == ["paste", None, "one\r\ntwo three"]
    assert _run(page, "byId('area').value") == "one\ntwo three"


def test_an_image_button_is_copied_as_its_alternative_text(page: Any) -> None:
    _run(page, "getSelection().selectAllChildren(byId('buttons'))")
    _press(page, "Control+C")
    _run(page, "byId('field').focus()")
    _press(page, "Control+V")
    # Chrome 157 copies the text of a button without its image twice.
    assert _run(page, "byId('field').value") == "aSubmitSubmitbccdf"


def test_a_password_is_not_copied(page: Any) -> None:
    _run(page, "byId('secret').select(); byId('secret').focus()")
    _press(page, "Control+C", "Control+X")
    assert _run(page, "byId('secret').value") == "secret"
    _run(page, "byId('field').focus()")
    _press(page, "Control+V")
    assert _run(page, "byId('field').value") == ""


def test_paste_replaces_the_selection_with_any_text(page: Any) -> None:
    _run(page, "byId('field').value = 'abc'; byId('field').focus(); byId('field').setSelectionRange(1, 2)")
    page.paste("né 語\n🙂", timeout=_TIMEOUT)
    # A text field has one line, so a line feed becomes a space.
    assert _run(page, "byId('field').value") == "ané 語 🙂c"


def test_a_pasted_line_feed_submits_no_form(page: Any) -> None:
    _run(
        page,
        """const form = document.body.appendChild(document.createElement('form'));
        form.append(byId('field'));
        form.addEventListener('submit', (event) => { event.preventDefault(); events.push(['submit', null, null]); });
        byId('field').focus(); events.length = 0""",
    )
    page.paste("\n", timeout=_TIMEOUT)
    assert "submit" not in [event[0] for event in _events(page)]
    assert _run(page, "byId('field').value") == ""

    _press(page, "Enter")
    assert "submit" in [event[0] for event in _events(page)]


def test_a_plain_host_and_a_plain_paste_take_lines_as_text(page: Any) -> None:
    _run(page, "byId('plain').focus()")
    page.paste("a\nb", timeout=_TIMEOUT)
    assert _run(page, "[byId('plain').textContent, byId('plain').childElementCount]") == ["a\nb", 0]

    _run(page, "byId('rich').focus(); getSelection().selectAllChildren(byId('rich'))")
    _press(page, "Control+Shift+V")
    assert _run(page, "byId('rich').innerText") == "a\nb"


def test_a_paste_is_one_step_to_undo(page: Any) -> None:
    _run(page, "byId('area').select(); byId('area').focus()")
    page.paste("other", timeout=_TIMEOUT)
    assert _run(page, "byId('area').value") == "other"
    _press(page, "Control+Z")
    assert _run(page, "byId('area').value") == "plain"
    _press(page, "Control+Y")
    assert _run(page, "byId('area').value") == "other"


def test_a_script_copies_only_with_an_activation_and_never_pastes(page: Any) -> None:
    _run(page, "byId('area').select(); byId('area').focus()")
    assert _run(page, "document.execCommand('copy')") is False
    # A key activates the page.
    _press(page, "Control+A")
    assert _run(page, "[document.execCommand('copy'), document.execCommand('paste')]") == [True, False]
    _run(page, "byId('field').focus()")
    _press(page, "Control+V")
    assert _run(page, "byId('field').value") == "plain"


@pytest.mark.parametrize("command", ["copy", "cut"])
def test_a_listener_may_take_the_frame_away_before_the_clipboard_changes(page: Any, command: str) -> None:
    open_frame = f"""(() => {{
      const frame = document.body.appendChild(document.createElement('iframe'));
      const inner = window.inner = frame.contentDocument;
      const area = inner.body.appendChild(inner.createElement('textarea'));
      area.value = 'inner';
      area.select();
      area.focus();
      inner.addEventListener('before{command}', () => frame.remove());
    }})()"""

    _run(page, open_frame)
    # The key activates the frame, whose script may write the clipboard then.
    _press(page, "Control+A")
    assert _run(page, f"[inner.execCommand('{command}'), document.querySelector('iframe')]") == [False, None]

    _run(page, open_frame)
    _press(page, {"copy": "Control+C", "cut": "Control+X"}[command])
    assert _run(page, "document.querySelector('iframe')") is None


def test_html_in_the_clipboard_is_a_known_gap(page: Any) -> None:
    gap = "ClipboardEvent.prototype.clipboardData"
    _run(page, "byId('field').focus()")
    page.paste("text", timeout=_TIMEOUT)
    assert gap not in page.known_gaps

    _run(page, "getSelection().selectAllChildren(byId('text'))")
    _press(page, "Control+C")
    _run(page, "byId('field').focus()")
    # Chrome gives a listener of this paste the plain text alone.
    _press(page, "Control+Shift+V")
    assert gap not in page.known_gaps

    _press(page, "Control+V")
    assert gap in page.known_gaps
