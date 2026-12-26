"""The commands of document.execCommand() in a Page that a Session opened, by Blink's own tests of them and a few more.

tests/data/edit_command_cases.json holds those of Chromium 157.0.8103.39's third_party/blink/web_tests/editing whose
commands a Page has, by the file that each comes from: a body's markup with its selection, the commands to run, and what
Chrome 157.0.8103.39 on Windows leaves. That is not always what Blink's test expects, as Blink runs its tests with
features that Chrome has off. The files under mitto/ are none of Blink's, and hold what Chrome 157.0.8103.79 on macOS
leaves: no case there touches what Blink's EditingBehavior has otherwise on Windows. tests/edit_command_harness.js runs
a case as Blink's assert_selection() does. docs/runtime.md, "Editing", says what a Page does.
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
_HARNESS = (_TESTS / "edit_command_harness.js").read_text(encoding="utf-8")
_CASES: dict[str, list[dict[str, Any]]] = json.loads(
    (_TESTS / "data" / "edit_command_cases.json").read_text(encoding="utf-8")
)
# The cases in which Chrome keeps the style that a text had in the block or the element that it left, by their place in
# the file. A Page does not: docs/runtime.md, "Known Gaps".
_WITHOUT_KEPT_STYLES: dict[str, set[int]] = {
    "deleting/5369009.html": {0},
    "deleting/delete-first-list-item.html": {0},
    "deleting/delete-preserves-inline-structure.html": {2},
    "deleting/merge-different-styles.html": {0},
    "deleting/merge_paragraph_from_h6.html": {1, 2},
    "deleting/merge_paragraph_from_p_with_style.html": {0, 3},
    "deleting/merge_span_with_style_after_backspace_having_contenteditable.html": {0},
    "deleting/merge_span_with_style_after_forwarddelete_having_contenteditable.html": {0},
    "deleting/pruning_after_merge.html": {0, 1},
    "execCommand/insert-text-not-change-sibling.html": {0, 1, 2, 3},
    "execCommand/insert_text_hyperlink_replace.html": {6},
    "inserting/insert-div-022.html": {0},
    "style/typing-style-preserves-html-equivalent-tags.html": set(range(16)),
    "style/typing_style.html": {1},
}
# The cases in which Chrome moves a paragraph into the one before it. A Page leaves both where they are.
_WITHOUT_MOVED_PARAGRAPHS: dict[str, set[int]] = {
    "deleting/4922367.html": {0},
    "deleting/5032066.html": {0},
    "deleting/backspace-merge-into-block.html": {0, 1, 2, 3},
    "deleting/delete-across-blocks-with-uneditable-elements.html": {0, 1, 2},
    "deleting/delete-block-merge-contents-010.html": {0, 1},
    "deleting/delete-block-table.html": {0},
    "deleting/delete-line-002.html": {0},
    "deleting/delete-line-004.html": {0},
    "deleting/delete-line-006.html": {0},
    "deleting/delete-line-007.html": {0},
    "deleting/delete-line-008.html": {0},
    "deleting/delete-line-011.html": {0},
    "deleting/delete-line-012.html": {0},
    "deleting/delete-preserves-inline-structure.html": {0, 1, 3, 4, 5},
    "deleting/delete_after_block_image.html": {3},
    "deleting/delete_at_paragraph_boundaries.html": {2, 6, 8},
    "deleting/delete_block_merge_contents_1.html": {0, 1, 2, 3, 4, 5, 6, 7, 8},
    "deleting/delete_block_merge_empty_line.html": {0},
    "deleting/delete_block_merge_end_of_line.html": {0, 1, 2, 3},
    "deleting/delete_block_merge_whitespace.html": {0, 1, 2, 3, 4, 5},
    "deleting/delete_br.html": {2},
    "deleting/delete_keep_style.html": {0},
    "deleting/delete_list_item.html": {0},
    "deleting/merge-no-br.html": {0},
    "deleting/merge-paragraph-containing-noneditable.html": {0},
    "deleting/merge-paragraph-into-blockquote.html": {0},
    "deleting/merge-paragraph-into-pre.html": {0},
    "deleting/merge-whitespace-pre.html": {0},
    "deleting/merge_paragraph_from_h6.html": {0},
    "deleting/merge_paragraph_from_p_with_style.html": {1, 2},
    "deleting/merge_paragraph_into_h1.html": {0, 1, 2, 3},
    "deleting/merge_paragraph_with_presentation_elements.html": {0, 1, 2, 3},
    "deleting/type-delete-after-quote.html": {0, 1},
    "inserting/insert_line_break_with_tab_span.html": {0},
    "inserting/multiple-lines-selected.html": {0},
    "inserting/return_key_with_selection.html": {0, 1, 2},
    "selection/move_between_blocks.html": {0},
}
_PAGE = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"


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


@pytest.fixture(scope="module")
def session_and_url() -> Iterator[tuple[mitto.Session, str]]:
    """Yield a Session and the empty page's URL, or skip without the library and a Page program."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    server = QuietServer(("127.0.0.1", 0), _EmptyPageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        with mitto.Session() as session:
            yield session, f"http://127.0.0.1:{server.server_port}/"
    finally:
        server.shutdown()
        server.server_close()


@pytest.mark.parametrize("source", list(_CASES))
def test_a_command_leaves_what_chrome_leaves(session_and_url: tuple[mitto.Session, str], source: str) -> None:
    session, url = session_and_url
    cases = _CASES[source]
    script = f"(() => {{ {_HARNESS}\nreturn JSON.stringify({json.dumps(cases)}.map(runEditCommandCase)); }})()"
    with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        results = json.loads(page.evaluate(script, timeout=_TIMEOUT_SECONDS))

    unlike_chrome = {
        index: {"page": result, "chrome": case["expected"]}
        for index, (case, result) in enumerate(zip(cases, results, strict=True))
        if result != case["expected"]
    }
    gaps = _WITHOUT_KEPT_STYLES.get(source, set()) | _WITHOUT_MOVED_PARAGRAPHS.get(source, set())
    assert unlike_chrome.keys() == gaps, json.dumps(unlike_chrome, indent=1)


@pytest.mark.parametrize("control", ["<input value=abc>", "<textarea>abc</textarea>"])
def test_a_command_leaves_a_text_control_alone(session_and_url: tuple[mitto.Session, str], control: str) -> None:
    session, url = session_and_url
    script = f"""(() => {{
        document.body.innerHTML = {json.dumps(control)};
        const control = document.body.firstChild;
        control.focus();
        control.setSelectionRange(1, 2);
        return [document.execCommand("delete"), document.execCommand("forwardDelete"), control.value].join();
    }})()"""
    with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == "false,false,abc"
