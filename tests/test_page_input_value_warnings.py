"""The console warnings of input values that do not conform to their types, in a Page, as Chrome 157 gives them.

A Page that a Session opened loads tests/data/input_value_warnings_page.html from a local server, whose parser makes
inputs of each type with a value content attribute, and runs tests/input_value_warnings_cases.js, whose cases change
types and attributes, parse, copy and adopt inputs, and set values. Its warnings are compared with those that Chrome for
Testing 157.0.8103.79 added to the console for the same page and script, in tests/data/input_value_warnings_cases.json,
which holds the warnings that the DevTools protocol's Log domain gave from the source "rendering". Each value that may
warn names its case, so a warning says which case gave it. The console needs a Page that a Session opened, as the Page
program's --html page keeps none; the Runtime's builds with sanitizers, which have only the Page program, run the cases
there for what the code does.

A copy's type reads its value content attribute when that attribute comes before the type attribute, and when it comes
later only by chance: Blink's Element::CloneAttributesFrom() adds the bits of each attribute's name, and of a class
attribute's class names, to the element's bloom filter in turn as it tells the copy of the attribute, and
FastGetAttribute() asks the filter first, so the copy's type sees a later value attribute only if the bits so far cover
the name "VALUE"'s, as those of "NAME" and "TYPE" do.

Chrome warns of a value that a script sets, or of a value content attribute that it changes, only for an input that has
a computed style that is not visibility: hidden, which a Page has none of until style comes (roadmap, M9): the cases
named "styled_" give a warning in Chrome and none in a Page. Chrome's fast fragment parser gives up on some markup, such
as a table, and the full parser then parses the fragment again, so an input before it warns twice in Chrome, and once in
a Page, whose parser parses a fragment once. docs/runtime.md, "Forms", says what a Page does.
"""

import http.server
import json
import os
import subprocess
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_PAGE = (_TESTS / "data" / "input_value_warnings_page.html").read_bytes()
_CASES = (_TESTS / "input_value_warnings_cases.js").read_text(encoding="utf-8")
_CHROME: dict[str, Any] = json.loads((_TESTS / "data" / "input_value_warnings_cases.json").read_text(encoding="utf-8"))
_CHROME_WARNINGS: list[str] = _CHROME["warnings"]
# The cases of an input with a computed style, which a Page lacks.
_STYLED = '"x:styled_'
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the page at /page, and nothing elsewhere."""

    def do_GET(self) -> None:
        if self.path != "/page":
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_PAGE)))
        self.end_headers()
        self.wfile.write(_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture(scope="module")
def page() -> Iterator[Page]:
    """Return a Page that a Session opened at the page, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    server = QuietServer(("127.0.0.1", 0), _PageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as opened:  # pyright: ignore[reportPrivateUsage]
            yield opened
    finally:
        server.shutdown()
        server.server_close()


@pytest.fixture(scope="module")
def cases_run(page: Page) -> list[str]:
    """Return the names of the cases that the script ran in the Page."""
    ran: str = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    return ran.split(",")


@pytest.fixture(scope="module")
def warnings(page: Page, cases_run: list[str]) -> list[str]:
    """Return the warnings that the page and the script added to the Page's console."""
    assert cases_run
    return [message.text for message in page.console_messages if message.level == "warning"]


def test_the_page_runs_every_case_that_chrome_ran(cases_run: list[str]) -> None:
    assert cases_run == _CHROME["cases"]


def _naming(warnings: list[str], value: str) -> list[str]:
    return [warning for warning in warnings if f'"x:{value}"' in warning]


def test_the_page_adds_chrome_s_warnings_but_a_styled_input_s_and_a_second_parse_s(warnings: list[str]) -> None:
    expected = [warning for warning in _CHROME_WARNINGS if _STYLED not in warning]
    expected.remove(_naming(expected, "fast_path_fallback")[0])
    assert warnings == expected


@pytest.mark.parametrize(
    ("value", "count"),
    [
        # The input itself, once its type is set, and its copy.
        ("clone_value_before_type", 2),
        ("clone_type_before_value", 0),
        # The fragment parser, then the deep copy of the first input only.
        ("clone_deep", 2),
        ("clone_deep_type_first", 1),
        # A template's contents add nothing, and the imported copy warns of the first input only.
        ("import_node_from_template", 1),
        ("import_node_type_first", 0),
        # A value attribute after the type attribute, whose name's bits those before it may cover.
        ("clone_after_name", 1),
        ("clone_after_id", 0),
        ("clone_after_class", 1),
        ("clone_after_other_class", 0),
        ("clone_after_upper_case_class", 0),
        ("clone_after_classes", 1),
        ("clone_after_latin1_name", 1),
        ("clone_after_other_latin1_name", 0),
        ("clone_after_wide_name", 1),
        ("clone_after_wide_class", 1),
        ("clone_class_after_type", 0),
        # A frame's about:blank is in quirks mode, which folds class names to lower case.
        ("frame_clone_after_upper_case_class", 1),
    ],
)
def test_a_copy_warns_of_a_value_attribute_that_its_bloom_filter_covers_at_its_type_attribute(
    warnings: list[str], value: str, count: int
) -> None:
    assert len(_naming(_CHROME_WARNINGS, value)) == count
    assert len(_naming(warnings, value)) == count


@pytest.mark.parametrize(("value", "count"), [("frame_type_change", 1), ("frame_removed", 0)])
def test_an_input_of_a_frame_warns_until_the_frame_is_removed(warnings: list[str], value: str, count: int) -> None:
    assert len(_naming(_CHROME_WARNINGS, value)) == count
    assert len(_naming(warnings, value)) == count


def test_an_input_that_chrome_s_fast_fragment_parser_parses_again_warns_twice_only_in_chrome(
    warnings: list[str],
) -> None:
    assert len(_naming(_CHROME_WARNINGS, "fast_path_fallback")) == 2
    assert len(_naming(warnings, "fast_path_fallback")) == 1


def test_a_value_that_a_script_sets_on_a_styled_input_warns_only_in_chrome(warnings: list[str]) -> None:
    styled = [warning for warning in _CHROME_WARNINGS if _STYLED in warning]
    assert len(styled) == 2
    assert not [warning for warning in warnings if _STYLED in warning]


def test_the_page_program_runs_every_case_but_a_frame_s_on_the_page() -> None:
    """The Page program's command line, which keeps no console and has no frames, runs the cases on the page, as the
    Runtime's builds with sanitizers do."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={_PAGE.decode()}", "-"],
        input=_CASES,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    ran = ",".join(name for name in _CHROME["cases"] if not name.startswith("frame_"))
    assert (result.returncode, result.stderr, result.stdout) == (0, "", ran + "\n")
