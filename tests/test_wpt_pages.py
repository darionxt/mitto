"""web-platform-tests in real Pages, through the harness and its server.

They need the native library with the Page program beside it, as CI's native job installs it on every Host, and are
skipped elsewhere. CI's wpt job runs every test; these check the harness itself.
"""

from pathlib import Path
from typing import Any

import pytest

from mitto import _native
from tools.wpt.differences import differences_of, loads_differences
from tools.wpt.files import CHROME_FILE, DIFFERENCES_FILE
from tools.wpt.pages import run_in_page
from tools.wpt.parts import KHRONOS
from tools.wpt.results import TIMEOUT, Subtest, loads_chrome_results
from tools.wpt.server import WptServer

_TESTS = ("encoding/textdecoder-labels.any.html", "encoding/textdecoder-labels.any.worker.html")

_DRIVING_TESTS = (
    "html/semantics/interactive-elements/the-dialog-element/dialog-closedby-show-stacked.html",
    "html/semantics/links/links-created-by-a-and-area-elements/target_blank_useractivation_multi_globals.html",
    "html/user-activation/navigate-to-sameorigin.html",
)
"""Tests that pass only if the runner clicks, types and points: in the test's own window, in frames of it, and
in a window that it opened."""

_SUITE = {
    "checks.html": """<!DOCTYPE html><script>
        const harness = window.parent.webglTestHarness;
        harness.reportResults(location.pathname, location.search === "?webglVersion=2", "the version");
        harness.reportResults(location.pathname, false, "<b>was</b> 1");
        harness.reportResults(location.pathname, true, "no such extension", true);
        addEventListener("load", () => harness.notifyFinished(location.pathname));
        </script>""",
    "endless.html": """<!DOCTYPE html><script>
        const harness = window.parent.webglTestHarness;
        for (let n = 0; n < 10002; n++) harness.reportResults(location.pathname, true, "");
        </script>""",
}
"""Two tests that report as those of Khronos' suite do."""


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip unless the native library has the Page program beside it."""
    library = _native.find_library()
    assert library is not None
    if not library.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the native library")


@pytest.mark.usefixtures("page_program")
def test_pages_give_what_the_list_says_and_run_out_of_time(tmp_path: Path) -> None:
    # One test with one server: the server takes Chromium's fixed ports, so no two of its tests may run at once, as
    # pytest-xdist's workers run separate tests.
    chrome = loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8"))
    listed = loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8"))

    with WptServer(tmp_path / "results") as server:
        # wptrunner's timeout for these tests.
        results = {test: run_in_page(server, test, 10.0) for test in _TESTS}
        driven = [run_in_page(server, test, 10.0) for test in _DRIVING_TESTS]
        # A page with no test in it: it loads, and testharness.js never runs to report.
        blank = run_in_page(server, "common/blank.html", 1.0)
    suite = tmp_path / "khronos"
    suite.mkdir()
    for name, text in _SUITE.items():
        (suite / name).write_text(text, encoding="utf-8")
    # The next run may start at once, as in CI: closed connections linger on the ports, but nothing listens there.
    with WptServer(tmp_path / "again", khronos=suite) as server:
        again = run_in_page(server, _TESTS[0], 10.0)
        checks, endless = (run_in_page(server, f"{KHRONOS}{name}?webglVersion=2", 60.0) for name in _SUITE)

    for test, result in results.items():
        expected = sorted((d for d in listed if d.test == test), key=str)
        assert sorted(differences_of(chrome[test], result), key=str) == expected, test
    for result in driven:
        assert (result.harness, {subtest.status for subtest in result.subtests}) == ("OK", {"PASS"}), result
        assert result.seconds is not None
        assert 0 < result.seconds < 15
    assert blank.harness == TIMEOUT
    assert blank.subtests == ()
    assert again == results[_TESTS[0]]
    assert (checks.harness, checks.subtests) == (
        "OK",
        (
            Subtest("check 1", "PASS"),
            Subtest("check 2", "FAIL", "<b>was</b> 1"),
            Subtest("check 3", "PRECONDITION_FAILED", "no such extension"),
        ),
    )
    assert endless.harness == "ERROR"
    assert endless.message is not None
    assert endless.message.endswith("/khronos/endless.html makes more than 10000 checks")
