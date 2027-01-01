"""Tests of the web-platform-tests harness: how it compares a Page's results with Chrome's, and the repository's files
of tests, Chrome's results and the list of differences. They need no native library."""

import argparse
import contextlib
import dataclasses
import io
import json
import shutil
import signal
import socket
import sys
import threading
import time
from collections.abc import Sequence
from fractions import Fraction
from pathlib import Path
from typing import Any, ClassVar

import pytest

from mitto._window import screen_size
from tools.wpt import __main__ as wpt_main
from tools.wpt import chrome as wpt_chrome
from tools.wpt import pages as wpt_pages
from tools.wpt import server as wpt_server
from tools.wpt.check import (
    SHORT_SECONDS,
    Update,
    check,
    expected_timeouts,
    list_differences,
    run_tests,
    update_list,
)
from tools.wpt.chrome import ChromeError, Tile, WindowRun, cascade, record
from tools.wpt.copying import copy_tests
from tools.wpt.counts import change_report, count_by, count_by_owner, owner_table, table
from tools.wpt.debugging import RefusedError
from tools.wpt.differences import (
    Difference,
    DifferencesError,
    differences_of,
    differing_subtests,
    dumps_differences,
    flaky,
    flaky_tests,
    loads_differences,
    mismatches,
)
from tools.wpt.display import Display, DisplayError, dumps_display, loads_display, machine_with
from tools.wpt.files import CHROME_FILE, DIFFERENCES_FILE, DISPLAY_FILE, KHRONOS_ROOT, TESTS_FILE, WPT_ROOT
from tools.wpt.khronos import SUITE_IN_CHECKOUT, copy_suite
from tools.wpt.needs import TESTDRIVER, needs_of
from tools.wpt.owners import NO_OWNER, keep_owners, move, owner_of
from tools.wpt.pages import run_in_pages
from tools.wpt.parts import DIRECTORIES, KHRONOS, PARTS, directory_of, milestone_of, part_of
from tools.wpt.recording import Recording, RecordingFile
from tools.wpt.reporter.collect import result_key
from tools.wpt.results import (
    ChromeResult,
    ResultsError,
    RunResult,
    Subtest,
    dumps_chrome_results,
    dumps_results,
    loads_chrome_results,
    loads_results,
    result_from_record,
)
from tools.wpt.server import ServerError, WptServer, ports_in_use
from tools.wpt.shortening import MOST_LISTED, shortened
from tools.wpt.tests import ListedTest, ListedTestsError, dumps_tests, loads_tests

TEST = "dom/nodes/Node-textContent.html"


def passing(*names: str) -> tuple[Subtest, ...]:
    return tuple(Subtest(name, "PASS") for name in names)


def chrome(*subtests: Subtest, harness: str = "OK", message: str | None = None) -> ChromeResult:
    return ChromeResult.of(RunResult(TEST, harness, message, subtests))


# What a test belongs to


def test_each_test_belongs_to_one_part_at_most() -> None:
    assert part_of("dom/nodes/MutationObserver-attributes.html") == next(p for p in PARTS if p.ticket == "#273")
    assert part_of("dom/nodes/Node-textContent.html") == next(p for p in PARTS if p.ticket == "#274")
    assert part_of("html/semantics/scripting-1/the-script-element/module/a.html") == next(
        p for p in PARTS if p.ticket == "#272"
    )
    # encoding/ is #268's but for its streams, which are #379's with streams/ and compression/.
    assert part_of("encoding/streams/decode-utf8.any.html") == next(p for p in PARTS if p.ticket == "#379")
    assert part_of("streams/piping/general.any.html") == next(p for p in PARTS if p.ticket == "#379")
    assert part_of("fetch/http-cache/basic-auth-cache-test.html") is None
    for part in PARTS:
        for prefix in part.include:
            assert [p.ticket for p in PARTS if p.holds(prefix + "x.html")] == [part.ticket]


def test_a_test_is_counted_under_the_longest_place_that_names_it() -> None:
    assert directory_of("dom/nodes/MutationObserver-attributes.html") == "dom/nodes/MutationObserver-"
    assert directory_of("dom/nodes/Node-textContent.html") == "dom/nodes/"
    assert directory_of("fetch/http-cache/basic-auth-cache-test.html") == "fetch/"
    with pytest.raises(ValueError, match="none of the directories"):
        directory_of("css/x.html")


def test_the_copy_takes_each_directory_once() -> None:
    assert "dom/" in DIRECTORIES
    assert "dom/nodes/" not in DIRECTORIES
    assert "service-workers/cache-storage/" in DIRECTORIES
    assert all(not a.startswith(b) for a in DIRECTORIES for b in DIRECTORIES if a != b)


def ticket_of(test: str) -> str | None:
    part = part_of(test)
    return None if part is None else part.ticket


def test_m9s_parts_take_what_m8_left_by_the_plan_of_720() -> None:
    assert ticket_of("css/css-grid/grid-items/grid-item-001.html") == "#729"
    # Selectors that input matches are #739's, but for focus-visible, which is focus's.
    assert ticket_of("css/selectors/hover-001.html") == "#739"
    assert ticket_of("css/selectors/focus-visible-001.html") == "#737"
    assert ticket_of("css/selectors/is-where-basic.html") == "#722"
    # Scrolling of the CSSOM View is #734's with the rest of scrolling.
    assert ticket_of("css/cssom-view/scrollIntoView-smooth.html") == "#734"
    assert ticket_of("css/cssom-view/elementFromPoint.html") == "#733"
    assert ticket_of("html/editing/the-hidden-attribute/beforematch-scroll.html") == "#740"
    # Scroll-driven animations stay a Known Gap, whose tests run all the same.
    assert ticket_of("web-animations/interfaces/Animation/play.html") == "#736"
    assert ticket_of("web-animations/interfaces/Animation/scroll-timeline-overallProgress.tentative.html") == "out"
    assert ticket_of("web-animations/interfaces/TimelineTrigger/constructor.html") == "out"
    assert ticket_of("scroll-animations/css/a.html") == "out"
    assert milestone_of("scroll-animations/css/a.html") == "M9"
    # CSS modules are M8's directory's, but #723's to fix.
    assert ticket_of("html/semantics/scripting-1/the-script-element/css-module/a.html") == "#723"
    for left_out in (
        "editing/run/bold.html",
        "svg/animations/a.html",
        "mathml/a.html",
        "css/x.html",
        "worklets/animation-worklet-import.https.html",
        "worklets/layout-worklet-import.https.html",
        "pointerevents/pointerlock/pointerevent_movementxy_with_pointerlock.html",
        "html/semantics/popovers/popover-hint-loseinterest-show-child.html",
        "editing/other/paste_text_with_text_transform.html",
    ):
        assert ticket_of(left_out) is None


def test_m10s_parts_take_what_968_chose() -> None:
    assert ticket_of("WebCryptoAPI/digest/digest.https.any.worker.html") == "#970"
    assert ticket_of("html/canvas/element/fill-and-stroke-styles/a.html") == "#972"
    assert ticket_of("css/compositing/canvas-composite-modes.html") == "#972"
    assert ticket_of("css/css-color/canvas-srgb-gamut-mapping.html") == "#972"
    # Text and bitmaps have tickets of their own, on an element's canvas and off it.
    assert ticket_of("html/canvas/element/manual/text/a.html") == "#974"
    assert ticket_of("html/canvas/offscreen/text/a.worker.html") == "#974"
    assert ticket_of("html/canvas/element/manual/imagebitmap/a.html") == "#975"
    assert ticket_of("html/canvas/offscreen/the-canvas-state/a.html") == "#975"
    # A sound graph that needs no device is #979's, a running one #980's, and one of a stream or a chosen sink no ticket's.
    assert ticket_of("webaudio/the-audio-api/the-gainnode-interface/a.html") == "#979"
    assert ticket_of("webaudio/the-audio-api/the-audiocontext-interface/a.html") == "#980"
    assert ticket_of("webaudio/the-audio-api/the-audiocontext-interface/audiocontext-sinkid-a.html") == "out"
    assert ticket_of("webaudio/the-audio-api/the-mediastreamaudiosourcenode-interface/a.html") == "out"
    assert ticket_of("webgl/a.html") == "#978"
    assert ticket_of(f"{KHRONOS}conformance2/context/a.html?webglVersion=2") == "#978"
    assert directory_of(f"{KHRONOS}conformance2/context/a.html?webglVersion=2") == f"{KHRONOS}conformance2/"
    for left_out in (
        "html/canvas/element/manual/draw-element-image/a.html",
        "html/canvas/offscreen/manual/draw-element-image/a.html",
        "webaudio/the-audio-api/media-playback-while-not-visible-permission-policy/a.html",
        "html/canvas/tools/a.html",
    ):
        assert ticket_of(left_out) is None


def test_a_test_is_m8s_in_its_directories_m9s_or_m10s_in_their_parts_and_neither_elsewhere() -> None:
    assert milestone_of("dom/nodes/Node-textContent.html") == "M8"
    assert milestone_of("html/semantics/scripting-1/the-script-element/css-module/a.html") == "M8"
    assert milestone_of("css/css-grid/grid-items/grid-item-001.html") == "M9"
    assert milestone_of("editing/other/delete.html") == "M9"
    assert milestone_of("css/css-color/canvas-srgb-gamut-mapping.html") == "M10"
    assert milestone_of(f"{KHRONOS}conformance/context/a.html?webglVersion=1") == "M10"
    assert milestone_of("editing/run/bold.html") is None
    assert milestone_of("images/green.png") is None


def test_needs_come_from_the_test_and_the_scripts_it_includes(tmp_path: Path) -> None:
    (tmp_path / "a").mkdir()
    (tmp_path / "a" / "test.html").write_text('<script src="helper.js"></script><script>x.offsetWidth</script>')
    (tmp_path / "a" / "helper.js").write_text("window.open('x')")
    (tmp_path / "a" / "plain.html").write_text("<script>1</script>")

    assert needs_of(tmp_path, "a/test.html", [], testdriver=True) == [TESTDRIVER, "layout", "second window"]
    assert needs_of(tmp_path, "a/plain.html", ["/a/helper.js"], testdriver=False) == ["second window"]
    assert needs_of(tmp_path, "a/plain.html", ["../../outside.js"], testdriver=False) == []


def test_a_script_that_includes_testdriver_js_drives_the_browser(tmp_path: Path) -> None:
    (tmp_path / "a.window.js").write_text(
        "// META: script=/resources/testdriver.js\ntest_driver.set_permission({}, 'granted')"
    )
    (tmp_path / "b.window.js").write_text("// META: script=/resources/testdriver-vendor.js\n1")

    # The manifest looks for testdriver.js in markup alone.
    assert needs_of(tmp_path, "a.window.js", ["/resources/testdriver.js"], testdriver=False) == [
        TESTDRIVER,
        "permission",
    ]
    assert needs_of(tmp_path, "b.window.js", ["/resources/testdriver-vendor.js"], testdriver=False) == []


def test_a_test_that_opens_a_page_which_drives_the_browser_drives_it_too() -> None:
    directory = "html/browsers/browsing-the-web/navigating-across-documents"
    source = f"{directory}/same-origin-top-navigation-without-user-activation.window.js"
    assert needs_of(WPT_ROOT, source, [], testdriver=False)[0] == TESTDRIVER


def test_a_test_whose_answer_needs_a_window_does_not_run() -> None:
    source = "css/css-conditional/container-queries/scroll-state/scroll-state-scrolled-scrollbar-track-clicks.html"
    needs = needs_of(WPT_ROOT, source, [], testdriver=True)
    assert needs[-1] == "window"
    assert not ListedTest(source, False, needs).runs


def test_what_a_test_asks_of_the_browser_is_in_its_own_text(tmp_path: Path) -> None:
    files = {
        "helper.html": '<script src="helper.js"></script><script>test_driver.click(a)</script>',
        "helper.js": "test_driver.minimize_window(); sendPasteShortcutKey(); test_driver.set_permission({}, 'granted')",
        "pastes.html": "<script>await utils.sendPasteShortcutKey();</script>",
        "chord.html": "<script>test_driver.send_keys(target, control + 'v');</script>",
        "touches.html": "<script>new test_driver.Actions().addPointer('one', 'touch')</script>",
        "points.html": "<script>const kind = location.search.slice(1); actions.addPointer(kind, 'pen')</script>",
        "hides.html": "<script>await test_driver.minimize_window();</script>",
    }
    for name, text in files.items():
        (tmp_path / name).write_text(text)

    def asked(name: str, query: str = "", *, testdriver: bool = True) -> list[str]:
        return needs_of(tmp_path, name, [], testdriver, query)

    assert asked("helper.html") == [TESTDRIVER]
    assert asked("pastes.html") == asked("chord.html") == [TESTDRIVER, "clipboard"]
    assert asked("pastes.html", testdriver=False) == []
    assert asked("touches.html") == [TESTDRIVER, "touch"]
    # A variant that names its pointer uses that one alone.
    assert [asked("points.html", query) for query in ("mouse", "touch", "pen", "")] == [
        [TESTDRIVER],
        [TESTDRIVER, "touch"],
        [TESTDRIVER, "pen"],
        [TESTDRIVER, "pen"],
    ]
    assert asked("hides.html") == [TESTDRIVER, "window state"]


def test_media_is_needed_by_an_element_of_the_pages_markup_or_a_script_that_makes_media(tmp_path: Path) -> None:
    files = {
        "element.html": "<video src=a.webm></video>",
        "created.html": "<script>document.createElement('audio')</script>",
        "stream.html": "<script>canvas.captureStream()</script>",
        "sources.html": "<script>forEachCanvasSource(crossOrigin, sameOrigin, draw)</script>",
        "sound.html": "<script>new OfflineAudioContext(1, 1, 44100).createGain()</script>",
        "written.html": "<script>editor.innerHTML = '<video></video>'</script>",
        "animation.html": "<script>animation.play()</script>",
        "worker.js": "const markup = '<audio>';",
    }
    for name, text in files.items():
        (tmp_path / name).write_text(text)

    assert [name for name in files if "media" in needs_of(tmp_path, name, [], testdriver=False)] == [
        "element.html",
        "created.html",
        "stream.html",
        "sources.html",
    ]


def test_a_test_does_not_need_what_only_the_helpers_of_all_canvas_tests_hold(tmp_path: Path) -> None:
    helpers = "html/canvas/resources/canvas-tests.js"
    (tmp_path / helpers).parent.mkdir(parents=True)
    (tmp_path / helpers).write_text("function forEachCanvasSource() { document.createElement('video'); }")
    (tmp_path / "fill.html").write_text(f"<script src=/{helpers}></script><script>context.fill()</script>")

    assert needs_of(tmp_path, "fill.html", [], testdriver=False) == []


# A run's results


def test_a_record_reads_as_testharness_js_gives_it() -> None:
    record = {
        "url": "http://web-platform.test:8001/x.html",
        "harness": {"status": 1, "message": "Uncaught Error: no"},
        "tests": [
            {"name": "a", "status": 0, "message": None},
            {"name": "b", "status": 1, "message": "assert_true: expected true got false"},
            {"name": "a", "status": 4, "message": ""},
            {"name": "c", "status": 2, "message": "Test timed out"},
        ],
    }

    assert result_from_record(TEST, record) == RunResult(
        TEST,
        "ERROR",
        "Uncaught Error: no",
        (
            Subtest("a", "PASS"),
            Subtest("b", "FAIL", "assert_true: expected true got false"),
            Subtest("a#2", "PRECONDITION_FAILED"),
            Subtest("c", "TIMEOUT", "Test timed out"),
        ),
    )


@pytest.mark.parametrize(
    "record",
    [{}, {"harness": {"status": 0}}, {"harness": {"status": 9}, "tests": []}, {"harness": {}, "tests": []}],
)
def test_a_record_the_reporter_does_not_write_is_refused(record: dict[str, object]) -> None:
    with pytest.raises(ResultsError):
        result_from_record(TEST, record)


def test_chrome_keeps_what_does_not_pass_and_how_many_ran() -> None:
    result = RunResult(TEST, "OK", None, (Subtest("a", "PASS"), Subtest("b", "FAIL", "no")))

    assert ChromeResult.of(result) == ChromeResult(TEST, "OK", None, 2, [["b", "FAIL", "no"]])
    assert ChromeResult.of(RunResult(TEST, "TIMEOUT")) == ChromeResult(TEST, "TIMEOUT")


def test_chrome_results_read_back_by_test_with_both_recordings_of_a_flaky_one() -> None:
    first = chrome(*passing("a"))
    second = chrome(Subtest("a", "FAIL", "no"))
    other = ChromeResult("a/b.html", "OK", None, 1)

    text = dumps_chrome_results([first, other, second, first])

    assert loads_chrome_results(text) == {"a/b.html": [other], TEST: [second, first]}
    assert len(text.splitlines()) == 5


def test_a_run_reads_back_as_it_was_written() -> None:
    results = [RunResult(TEST, "OK", None, passing("a")), RunResult("a/b.html", "TIMEOUT")]

    assert loads_results(dumps_results(results)) == results


@pytest.mark.parametrize("text", ["", "{}", '[{"test": "x"}]', '[{"test": "x", "harness": "OK", "nope": 1}]'])
def test_bad_results_are_refused(text: str) -> None:
    with pytest.raises(ResultsError):
        loads_results(text)
    with pytest.raises(ResultsError):
        loads_chrome_results(text)


# Blink's rule


def test_the_same_results_have_no_difference() -> None:
    subtests = (*passing("a"), Subtest("b", "FAIL", "no"))

    assert differences_of([chrome(*subtests)], RunResult(TEST, "OK", None, subtests)) == []


def test_a_subtest_that_fails_only_in_the_page_differs() -> None:
    page = RunResult(TEST, "OK", None, (Subtest("a", "FAIL", "assert_equals: expected 1 but got 0"),))

    assert differences_of([chrome(*passing("a"))], page) == [
        Difference(TEST, "a", "PASS", "FAIL: assert_equals: expected 1 but got 0")
    ]


def test_a_subtest_that_passes_only_in_the_page_differs() -> None:
    page = RunResult(TEST, "OK", None, passing("a"))

    assert differences_of([chrome(Subtest("a", "FAIL", "no"))], page) == [Difference(TEST, "a", "FAIL: no", "PASS")]


def test_a_failure_compares_its_message_only_where_chrome_has_one() -> None:
    page = RunResult(TEST, "OK", None, (Subtest("a", "FAIL", "other"),))

    assert differences_of([chrome(Subtest("a", "FAIL", "no"))], page) == [
        Difference(TEST, "a", "FAIL: no", "FAIL: other")
    ]
    assert differences_of([chrome(Subtest("a", "FAIL"))], page) == []


@pytest.mark.parametrize("now", ["<number>", "4", "4.5"])
def test_any_number_that_misses_a_bound_matches_one_that_varies_in_chrome(now: str) -> None:
    recorded = [chrome(Subtest("a", "FAIL", "assert_less_than: late expected a number less than 4 but got <number>"))]

    def found(message: str) -> list[Difference]:
        return differences_of(recorded, RunResult(TEST, "OK", None, (Subtest("a", "FAIL", message),)))

    assert found(f"assert_less_than: late expected a number less than 4 but got {now}") == []
    assert found(f"assert_less_than: late expected a number less than 5 but got {now}")
    assert found("assert_less_than: late expected a number less than 4 but got undefined")


@pytest.mark.parametrize(
    "message",
    [
        "assert_equals: expected <number> but got <number>",
        "assert_equals: expected hsl(none none <number>%)",
        'assert_equals: expected "" but got "type(<number>)"',
        "assert_less_than: expected a number less than <number> but got <number>",
    ],
)
def test_a_number_that_misses_no_bound_matches_no_other(message: str) -> None:
    page = Subtest("a", "FAIL", message.replace("<number>", "1"))

    assert differences_of([chrome(Subtest("a", "FAIL", message))], RunResult(TEST, "OK", None, (page,)))


@pytest.mark.parametrize("status", ["PASS", "TIMEOUT"])
def test_a_number_matches_nothing_where_chrome_does_not_fail(status: str) -> None:
    failed = Subtest("a", "FAIL", "assert_less_than: expected a number less than 4 but got <number>")

    [difference] = differences_of(
        [chrome(Subtest("a", status, failed.message))], RunResult(TEST, "OK", None, (failed,))
    )

    assert difference.mitto == failed.outcome


def test_the_message_of_a_timeout_or_notrun_does_not_count() -> None:
    page = RunResult(TEST, "OK", None, (Subtest("a", "TIMEOUT", "late"), Subtest("b", "NOTRUN", "x")))

    assert differences_of([chrome(Subtest("a", "TIMEOUT", "Test timed out"), Subtest("b", "NOTRUN"))], page) == []


def test_a_listed_subtest_that_did_not_run_differs_and_so_does_the_count() -> None:
    page = RunResult(TEST, "OK", None, passing("a"))

    assert differences_of([chrome(*passing("a"), Subtest("b", "FAIL", "no"))], page) == [
        Difference(TEST, None, "2 subtests", "1 subtests"),
        Difference(TEST, "b", "FAIL: no", None),
    ]


def test_a_harness_error_differs_with_its_message() -> None:
    page = RunResult(TEST, "ERROR", "Uncaught TypeError: x is not a function", passing("a"))

    assert differences_of([chrome(*passing("a"))], page) == [
        Difference(TEST, None, "OK", "ERROR: Uncaught TypeError: x is not a function")
    ]


def test_a_timed_out_test_compares_only_that() -> None:
    assert differences_of([chrome(*passing("a", "b"))], RunResult(TEST, "TIMEOUT")) == [
        Difference(TEST, None, "OK", "TIMEOUT")
    ]
    assert differences_of([chrome(harness="TIMEOUT")], RunResult(TEST, "TIMEOUT")) == []
    assert differences_of([chrome(harness="TIMEOUT")], RunResult(TEST, "OK", None, passing("a"))) == [
        Difference(TEST, None, "TIMEOUT", "OK")
    ]


def test_a_flaky_test_matches_either_recording_subtest_by_subtest() -> None:
    first = chrome(*passing("a"), Subtest("b", "FAIL", "no"), *passing("c"))
    second = chrome(Subtest("a", "FAIL", "no"), *passing("b", "c"))
    page = RunResult(TEST, "OK", None, (Subtest("a", "FAIL", "no"), Subtest("b", "FAIL", "no"), Subtest("c", "FAIL")))

    assert differences_of([first, second], page) == [Difference(TEST, "c", "PASS", "FAIL")]
    assert differences_of([first, second], RunResult(TEST, "OK", None, passing("a", "b", "c"))) == []


def test_no_result_of_chrome_cannot_be_compared() -> None:
    with pytest.raises(ValueError, match="no result of Chrome"):
        differences_of([], RunResult(TEST, "TIMEOUT"))


def test_differing_subtests_count_all_of_chromes_for_a_timeout() -> None:
    recorded = [chrome(*passing("a", "b", "c"))]

    assert differing_subtests(recorded, [Difference(TEST, None, "OK", "TIMEOUT")]) == 3
    assert differing_subtests(recorded, [Difference(TEST, None, "OK", "ERROR: x")]) == 0
    assert (
        differing_subtests(
            recorded, [Difference(TEST, None, "3 subtests", "1 subtests"), Difference(TEST, "a", "PASS", "FAIL")]
        )
        == 3
    )


def test_a_subtest_of_chromes_that_the_page_did_not_run_counts_once() -> None:
    recorded = [chrome(*passing("a", "b", "c"), Subtest("d", "FAIL", "no"))]
    missing = [Difference(TEST, None, "4 subtests", "1 subtests"), Difference(TEST, "d", "FAIL: no", None)]

    assert differing_subtests(recorded, missing) == 3
    assert differing_subtests(recorded, [Difference(TEST, None, "4 subtests", "0 subtests"), *missing[1:]]) == 4
    assert differing_subtests(recorded, [Difference(TEST, None, "4 subtests", "6 subtests")]) == 2


def test_a_subtest_that_only_the_page_ran_counts_once() -> None:
    errored = [chrome(harness="ERROR", message="x")]
    extra = [Difference(TEST, None, "0 subtests", "2 subtests"), Difference(TEST, "x", "PASS", "NOTRUN")]
    # One of Chrome's two failed, and one more that only the Page ran passed: which is which, the list cannot say.
    one_each = [Difference(TEST, None, "2 subtests", "3 subtests"), Difference(TEST, "a", "PASS", "FAIL: no")]

    assert differing_subtests(errored, [*extra, Difference(TEST, "y", "PASS", "FAIL: no")]) == 2
    assert differing_subtests(errored, extra) == 2
    assert differing_subtests([chrome(*passing("a", "b"))], one_each) == 2


# The list of differences

DIFFERENCE = Difference(TEST, "a", "PASS", "FAIL: no")
OTHER = Difference("a/b.html", None, "OK", "TIMEOUT")


def test_the_list_reads_back_in_the_order_of_the_tests() -> None:
    text = dumps_differences([DIFFERENCE, OTHER])

    assert loads_differences(text) == [OTHER, DIFFERENCE]
    assert json.loads(text.splitlines()[1].rstrip(",")) == {
        "test": "a/b.html",
        "subtest": None,
        "chrome": "OK",
        "mitto": "TIMEOUT",
    }
    assert dumps_differences([]) == "[]\n"


@pytest.mark.parametrize(
    "text",
    [
        "",
        "{}",
        '["a"]',
        '[{"test": "a"}]',
        '[{"test": "a", "subtest": null, "chrome": "OK", "mitto": "TIMEOUT", "owner": "283"}]',
        '[{"test": "a", "subtest": null, "chrome": "OK", "mitto": "TIMEOUT", "owner": "M0"}]',
        '[{"test": "a", "subtest": null, "chrome": "OK", "mitto": "TIMEOUT", "owner": "left out"}]',
        '[{"test": "a", "subtest": null, "chrome": "OK", "mitto": "TIMEOUT", "reason": "XHR"}]',
    ],
)
def test_a_bad_list_is_refused(text: str) -> None:
    with pytest.raises(DifferencesError):
        loads_differences(text)


def test_a_run_holds_only_the_tests_it_ran_to_the_list() -> None:
    ran = {TEST: None}

    assert not mismatches([DIFFERENCE], [DIFFERENCE, OTHER], ran)
    changed = Difference(TEST, "a", "PASS", "FAIL: other")
    found = mismatches([changed], [DIFFERENCE, OTHER], ran)
    assert found.unlisted == [changed]
    assert found.gone == [DIFFERENCE]
    report = str(found)
    assert "Not in the list of differences (1):" in report
    assert f"{TEST}, a\n  Chrome: PASS\n  mitto:  FAIL: other" in report
    assert "In the list of differences, but no longer there (1):" in report


def test_counts_go_by_directory_and_by_part() -> None:
    tests = [
        ListedTest(TEST, False, []),
        ListedTest("dom/nodes/Other.html", False, []),
        ListedTest("dom/nodes/Driven.html", False, [TESTDRIVER, "touch"]),
    ]
    recorded = {TEST: [chrome(*passing("a", "b"))], "dom/nodes/Other.html": [chrome(*passing("a"))]}
    found = [Difference(TEST, None, "OK", "TIMEOUT")]

    by_directory = count_by(tests, recorded, found)
    assert list(by_directory) == ["dom/nodes/"]
    count = by_directory["dom/nodes/"]
    assert (count.tests, count.not_run, count.differing_tests, count.subtests, count.differing_subtests) == (
        2,
        1,
        1,
        3,
        2,
    )
    assert list(count_by(tests, recorded, found, by_part=True)) == ["#274 Element interfaces"]
    assert list(table(by_directory, "Directory"))[-1] == "| All | 2 | 1 | 1 | 3 | 2 |"


# The server


def test_a_test_opens_on_the_scheme_port_and_name_its_flags_ask_for() -> None:
    server = WptServer(Path("results"))

    assert server.url_for(TEST) == f"http://web-platform.test:8001/{TEST}"
    assert server.url_for("a/b.https.any.html") == "https://web-platform.test:8444/a/b.https.any.html"
    assert server.url_for("a/b.h2.html") == "https://web-platform.test:9000/a/b.h2.html"
    assert server.url_for("a/b.www.html?x") == "http://www.web-platform.test:8001/a/b.www.html?x"
    assert server.url_for("a/b.html?wpt_flags=https") == "https://web-platform.test:8444/a/b.html?wpt_flags=https"
    khronos = f"{KHRONOS}conformance/context/a.html?webglVersion=1"
    assert server.url_for(khronos) == f"http://web-platform.test:8001/{khronos}"


def test_a_result_is_found_whether_or_not_its_url_is_percent_encoded() -> None:
    assert result_key("/a/b.html?timeout hit") == result_key("http://web-platform.test:8001/a/b.html?timeout%20hit#x")
    assert result_key("/a/b.html?x") != result_key("/a/b.html?y")


# The repository's files


def test_the_list_of_tests_reads_back() -> None:
    tests = [ListedTest(TEST, True, ["layout"]), ListedTest("a/b.html", False, [TESTDRIVER, "touch"])]

    assert loads_tests(dumps_tests(tests)) == tests
    assert [test.timeout for test in tests] == [60.0, 10.0]
    assert [test.runs for test in tests] == [True, False]
    assert ListedTest("a/c.html", False, [TESTDRIVER, "layout", "clipboard"]).runs
    with pytest.raises(ListedTestsError):
        loads_tests('[{"test": "x"}]')


def test_the_copy_holds_each_listed_test() -> None:
    tests = loads_tests(TESTS_FILE.read_text(encoding="utf-8"))

    assert len(tests) > 8000
    assert all(milestone_of(test.test) is not None for test in tests)
    suite = {test.test.removeprefix(KHRONOS).split("?")[0] for test in tests if test.test.startswith(KHRONOS)}
    sources = {_source(test.test.split("?")[0]) for test in tests if not test.test.startswith(KHRONOS)}
    assert sorted(sources - _files()) == []
    assert [path for path in sorted(suite) if not (KHRONOS_ROOT / path).is_file()] == []


_SCRIPT_PAGES = {
    ".any.worker-module.html": ".any.js",
    ".any.worker.html": ".any.js",
    ".any.html": ".any.js",
    ".window.html": ".window.js",
    ".worker.html": ".worker.js",
}
"""The pages that wptserve makes from a test's script, and the script's suffix."""


def _source(test: str) -> str:
    for page, script in _SCRIPT_PAGES.items():
        if test.endswith(page):
            return test.removesuffix(page) + script
    return test


def _files() -> set[str]:
    return {path.relative_to(WPT_ROOT).as_posix() for path in WPT_ROOT.rglob("*") if path.is_file()}


def test_chrome_has_a_result_for_each_test_that_runs() -> None:
    tests = loads_tests(TESTS_FILE.read_text(encoding="utf-8"))
    recorded = loads_chrome_results(CHROME_FILE.read_text(encoding="utf-8"))

    assert sorted(test.test for test in tests if test.runs) == sorted(recorded)


def test_each_listed_difference_is_of_a_test_that_runs() -> None:
    tests = {test.test for test in loads_tests(TESTS_FILE.read_text(encoding="utf-8")) if test.runs}
    listed = loads_differences(DIFFERENCES_FILE.read_text(encoding="utf-8"))

    assert [difference.test for difference in listed if difference.test not in tests] == []
    assert DIFFERENCES_FILE.read_text(encoding="utf-8") == dumps_differences(listed)


# The copy


HARNESS = '<script src="/resources/testharness.js"></script>'
DRIVER = {
    "resources/testdriver.js",
    "resources/testdriver.js.headers",
    "resources/testdriver-actions.js",
    "resources/testdriver-actions.js.headers",
}
"""What the copy takes from beside the tools rather than from among the tests."""


def make_checkout(tmp_path: Path, files: dict[str, str]) -> Path:
    """A checkout's `src` with web-platform-tests of these files and the tools of the repository's copy."""
    checkout = tmp_path / "src"
    wpt = checkout / "third_party" / "blink" / "web_tests" / "external" / "wpt"
    beside_the_tools = checkout / "third_party" / "wpt_tools" / "wpt"
    shutil.copytree(WPT_ROOT / "tools", beside_the_tools / "tools")
    (beside_the_tools / "resources").mkdir()
    for name in DRIVER:
        shutil.copy(WPT_ROOT / name, beside_the_tools / name)
    for name, text in files.items():
        (wpt / name).parent.mkdir(parents=True, exist_ok=True)
        (wpt / name).write_text(text)
    return checkout


def copied_tests(destination: Path) -> set[str]:
    return {
        path.relative_to(destination).as_posix()
        for path in destination.rglob("*")
        if path.is_file() and not path.relative_to(destination).as_posix().startswith("tools/")
    }


def test_the_copy_takes_the_directories_what_they_name_and_the_tools(tmp_path: Path) -> None:
    files = {
        "LICENSE.md": "licence",
        "resources/testharness.js": "",
        "dom/a.html": f'{HARNESS}<script src="/images/helper.js"></script><script src="../css/b.js"></script>',
        "dom/a-expected.txt": "Chromium's baseline",
        "dom/OWNERS": "someone",
        "dom/b.any.js": "// META: script=/resources/x.js\ntest(() => {});",
        "dom/c.html": f"{HARNESS}<script src='/resources/testdriver.js'></script>",
        "images/helper.js": "",
        "images/helper.js.headers": "Content-Type: text/javascript",
        "images/unused.js": "",
        "css/b.js": "window.open('x'); fetch(`/images/` +\n  `joined.py?key=${key}`)",
        "css/other.html": "",
        "images/joined.py": "",
        # A reftest, whose large file the copy leaves out, though the test names it.
        "xml/xslt/large-cdata.html": '<iframe src="resources/large_CDATA.xml"></iframe>',
        "xml/xslt/resources/large_CDATA.xml": "<large/>",
    }
    checkout = make_checkout(tmp_path, files)
    destination = tmp_path / "copy"
    (destination / "old").mkdir(parents=True)

    tests = copy_tests(checkout, destination)

    copied = {path.relative_to(destination).as_posix() for path in destination.rglob("*") if path.is_file()}
    assert copied_tests(destination) == {
        *DRIVER,
        "LICENSE.md",
        "resources/testharness.js",
        "dom/a.html",
        "dom/b.any.js",
        "dom/c.html",
        "images/helper.js",
        "images/helper.js.headers",
        "images/joined.py",
        "css/b.js",
        "xml/xslt/large-cdata.html",
    }
    assert "tools/serve/serve.py" in copied
    assert "tools/wptrunner/wptrunner/testdriver-extra.js" in copied
    assert not any("/tests/" in name for name in copied)
    assert tests == [
        ListedTest("dom/a.html", False, ["second window"]),
        ListedTest("dom/b.any.html", False, []),
        ListedTest("dom/b.any.worker.html", False, []),
        ListedTest("dom/c.html", False, [TESTDRIVER]),
    ]


def test_the_copy_takes_only_the_testharness_tests_of_m9s_parts_with_their_support_and_what_they_name(
    tmp_path: Path,
) -> None:
    # Base64 after a data: URL's comma can read as a path from the root, here with a name longer than any file's.
    jpeg = "data:image/jpeg;base64,/" + "A" * 400
    # A name that a file system takes, but not with ".headers" after it.
    long_name = "b" * 250 + ".png"
    files = {
        "LICENSE.md": "licence",
        "resources/testharness.js": "",
        "css/css-grid/a.html": (
            f'{HARNESS}<link rel=stylesheet href="grid.css"><img src={jpeg}><img src="x/y.png"><img src="{long_name}">'
            "<script>link.setAttribute('href', 'scripts/linked.js'); frame.src = `framed.html?${query}`;"
            " open('helper-popup.html', '_blank')</script>"
        ),
        "css/css-grid/helper-popup.html": "",
        "css/css-grid/framed.html": "",
        "css/css-grid/a.html.headers": "Cache-Control: no-store",
        "css/css-grid/__dir__.sub.headers": "X-Host: {{host}}",
        "css/css-grid/scripts/linked.js": "",
        "css/css-grid/grid.css": "@import 'more.css'; div { background: url(green.png) }",
        "css/css-grid/more.css": "",
        "css/css-grid/green.png": "",
        "css/css-grid/x/y.png": "",
        "css/css-grid/support/helper.js": "",
        f"css/css-grid/support/{long_name}": "",
        "css/css-grid/unnamed.png": "",
        "css/css-grid/a-expected.txt": "Chromium's baseline",
        # A reftest and its reference, which the copy leaves out with the parts that M9 does not hold.
        "css/css-grid/reftest.html": '<link rel="match" href="reftest-ref.html">',
        "css/css-grid/reftest-ref.html": "",
        "css/cssom/b.any.js": "// META: script=helper.js\ntest(() => {});",
        "css/cssom/helper.js": "",
        "editing/run/bold.html": HARNESS,
        "mathml/c.html": HARNESS,
    }
    checkout = make_checkout(tmp_path, files)
    destination = tmp_path / "copy"

    tests = copy_tests(checkout, destination)

    assert copied_tests(destination) == {
        *DRIVER,
        "LICENSE.md",
        "resources/testharness.js",
        "css/css-grid/a.html",
        "css/css-grid/a.html.headers",
        "css/css-grid/__dir__.sub.headers",
        "css/css-grid/scripts/linked.js",
        "css/css-grid/framed.html",
        "css/css-grid/helper-popup.html",
        "css/css-grid/grid.css",
        "css/css-grid/more.css",
        "css/css-grid/green.png",
        "css/css-grid/x/y.png",
        "css/css-grid/support/helper.js",
        f"css/css-grid/support/{long_name}",
        "css/cssom/b.any.js",
        "css/cssom/helper.js",
    }
    assert tests == [
        ListedTest("css/css-grid/a.html", False, []),
        ListedTest("css/cssom/b.any.html", False, []),
        ListedTest("css/cssom/b.any.worker.html", False, []),
    ]


def test_the_copy_takes_m10s_tests_one_by_one_too(tmp_path: Path) -> None:
    files = {
        "LICENSE.md": "licence",
        "resources/testharness.js": "",
        "html/canvas/element/a.html": f'{HARNESS}<img src="/images/green.png">',
        "html/canvas/element/reftest.html": '<link rel="match" href="reftest-ref.html">',
        "html/canvas/element/manual/draw-element-image/b.html": HARNESS,
        "images/green.png": "",
        "webaudio/resources/audit.js": "",
        "webaudio/resources/c-expected.wav": "",
        "webaudio/processors/port-new.js": "",
        "webaudio/c.html": HARNESS + "<script>load(`processors/port-${name}.js`)</script>",
        "webaudio/c-expected.txt": "",
    }
    destination = tmp_path / "copy"

    tests = copy_tests(make_checkout(tmp_path, files), destination)

    assert [test.test for test in tests] == ["html/canvas/element/a.html", "webaudio/c.html"]
    assert copied_tests(destination) == {
        *DRIVER,
        "LICENSE.md",
        "resources/testharness.js",
        "html/canvas/element/a.html",
        "images/green.png",
        "webaudio/c.html",
        "webaudio/processors/port-new.js",
        "webaudio/resources/audit.js",
        "webaudio/resources/c-expected.wav",
    }


def test_the_copy_of_khronos_suite_takes_the_chosen_tests_with_the_version_that_its_lists_say(tmp_path: Path) -> None:
    files = {
        "00_test_list.txt": (
            "// a comment\n\nconformance/00_test_list.txt\ndeqp/a.html\n--min-version 2.0.0 conformance2/00_test_list.txt\n"
        ),
        "conformance/00_test_list.txt": "context/00_test_list.txt\nglsl/00_test_list.txt\n",
        "conformance/context/00_test_list.txt": "a.html\n--min-version 1.0.3 --max-version 1.9.9 --slow b.html\n",
        "conformance/context/a.html": '<script src="../../js/helper.js"></script>',
        "conformance/context/b.html": "",
        "conformance/context/not-listed.html": "",
        "conformance/glsl/00_test_list.txt": "c.html\n",
        "conformance/glsl/c.html": "",
        "conformance2/00_test_list.txt": "--min-version 2.0.1 query/d.html\nquery/e.html\n",
        "conformance2/query/d.html": "",
        "conformance2/query/e.html": "<video></video>",
        "deqp/a.html": "",
        "js/helper.js": 'load(getResourcePath() + "shader.vert"); document.createElement("video");',
        "resources/shader.vert": "",
        "resources/unused.png": "",
    }
    suite = tmp_path / "src" / SUITE_IN_CHECKOUT
    for name, text in files.items():
        (suite / name).parent.mkdir(parents=True, exist_ok=True)
        (suite / name).write_text(text, encoding="utf-8")
    (suite.parents[1] / "LICENSE.txt").write_text("licence", encoding="utf-8")
    destination = tmp_path / "khronos"
    (destination / "old").mkdir(parents=True)

    tests = copy_suite(tmp_path / "src", destination)

    assert tests == [
        ListedTest(f"{KHRONOS}conformance/context/a.html?webglVersion=1", True, []),
        ListedTest(f"{KHRONOS}conformance/context/b.html?webglVersion=1", True, []),
        ListedTest(f"{KHRONOS}conformance2/query/d.html?webglVersion=2", True, []),
        ListedTest(f"{KHRONOS}conformance2/query/e.html?webglVersion=2", True, ["media"]),
    ]
    assert {path.relative_to(destination).as_posix() for path in destination.rglob("*") if path.is_file()} == {
        "LICENSE.txt",
        "conformance/context/a.html",
        "conformance/context/b.html",
        "conformance2/query/d.html",
        "conformance2/query/e.html",
        "js/helper.js",
        "resources/shader.vert",
    }


# Recording Chrome


def test_cascaded_windows_fit_the_area_and_each_keeps_a_corner_that_no_other_covers() -> None:
    area = Tile(10, 20, 1900, 1000)

    tiles = cascade(area, 816, 700, 8)

    assert tiles[0] == Tile(10, 20, 816, 700)
    assert tiles[-1] == Tile(10 + 1084 // 7 * 7, 20 + 300 // 7 * 7, 816, 700)
    assert tiles[-1].left + tiles[-1].width <= area.left + area.width
    assert tiles[-1].top + tiles[-1].height <= area.top + area.height
    across, down = tiles[1].left - tiles[0].left, tiles[1].top - tiles[0].top
    for tile in tiles:
        corner = (tile.left, tile.top + tile.height - down, tile.left + across, tile.top + tile.height)
        for other in tiles:
            if other != tile:
                covers = (
                    other.left < corner[2]
                    and corner[0] < other.left + other.width
                    and other.top < corner[3]
                    and corner[1] < other.top + other.height
                )
                assert not covers, (tile, other)
    assert cascade(area, 816, 700, 1) == [Tile(10, 20, 816, 700)]
    with pytest.raises(ChromeError, match="no corner"):
        cascade(area, 816, 700, 20)


DISPLAY = Display((800, 600), 2.0, "dark", (1920, 1080), (0, 0, 1920, 1032), "10.0.26300")


class ScriptedChrome:
    """A stand-in for a recording's Chrome: what each run of a test does comes from `script`, and any other passes."""

    script: ClassVar[dict[str, list[WindowRun | ChromeError]]]
    runs: ClassVar[list[tuple[str, str]]]
    headless: ClassVar[dict[str, Display | None]]
    software: ClassVar[set[str]]
    tiles: ClassVar[dict[str, Tile]]
    closes_badly = False
    version = "Chrome/157.0.8103.39"

    def __init__(
        self,
        executable: Path,
        user_data_directory: Path,
        *,
        port: int,
        headless_on: Display | None = None,
        software: bool = False,
    ) -> None:
        self._directory = user_data_directory
        self.headless[user_data_directory.name] = headless_on
        if software:
            self.software.add(user_data_directory.name)

    def __enter__(self) -> "ScriptedChrome":
        assert (self._directory / "Local State").exists()
        return self

    def __exit__(self, *exc: object) -> None:
        if self.closes_badly:
            raise ChromeError("Chrome did not close")

    def probe(self) -> tuple[Display, tuple[int, int]]:
        return DISPLAY, (816, 700)

    def minimize_first_window(self, tile: Tile) -> None:
        pass

    def run_in_window(self, server: object, test: str, seconds: float, tile: Tile, **options: object) -> WindowRun:
        self.runs.append((self._directory.name, test))
        self.tiles[self._directory.name] = tile
        step = self.script[test].pop(0) if self.script.get(test) else passes(test)
        if isinstance(step, ChromeError):
            raise step
        return step


def passes(test: str) -> WindowRun:
    return WindowRun(RunResult(test, "OK", None, (Subtest("a", "PASS", None),)), "visible", reported=True, hangs=False)


@pytest.fixture
def scripted_chrome(monkeypatch: pytest.MonkeyPatch) -> type[ScriptedChrome]:
    """Let `record` drive a scripted Chrome of this test's own, with no server."""

    class Scripted(ScriptedChrome):
        script: ClassVar[dict[str, list[WindowRun | ChromeError]]] = {}
        runs: ClassVar[list[tuple[str, str]]] = []
        headless: ClassVar[dict[str, Display | None]] = {}
        software: ClassVar[set[str]] = set()
        tiles: ClassVar[dict[str, Tile]] = {}

    def seeded(executable: Path, directory: Path, headless_on: Display | None = None) -> str:
        Scripted.headless[directory.name] = headless_on
        directory.mkdir(parents=True)
        (directory / "Local State").write_text('{"variations_seed_serial_number": "seed"}', encoding="utf-8")
        return "seed"

    monkeypatch.setattr(wpt_chrome, "Chrome", Scripted)
    monkeypatch.setattr(wpt_chrome, "WptServer", contextlib.nullcontext)
    monkeypatch.setattr(wpt_chrome, "wait_for_seed", seeded)
    return Scripted


class ScriptedBrowser:
    """A stand-in for a Chrome's debugging port, whose windows are pages."""

    def __init__(self, *pages: str) -> None:
        self.pages = list(pages)
        self.calls: list[str] = []
        self.clears = True

    def call(self, method: str, **params: Any) -> dict[str, Any]:
        match method:
            case "Target.getTargets":
                return {"targetInfos": [{"type": "page", "targetId": page} for page in self.pages]}
            case "Target.closeTarget":
                # Chrome may list a page that is gone by the time it is to close.
                page = params["targetId"]
                if page == "gone":
                    self.pages.remove(page)
                    raise RefusedError("No target with given id found")
                if page != "stays":
                    self.pages.remove(page)
                self.calls.append(f"close {page}")
                return {}
            case "Target.attachToTarget":
                return {"sessionId": params["targetId"]}
            case _:
                assert "'clearBrowsingData', ['browser.clear_data.cookies']" in params["expression"]
                self.calls.append(f"clear {params['session']}")
                return {"result": {"value": True} if self.clears else {}}


def test_a_test_starts_with_nothing_that_an_earlier_one_left(tmp_path: Path) -> None:
    chrome = wpt_chrome.Chrome(Path("chrome"), tmp_path)
    chrome._first_page = "first"  # pyright: ignore[reportPrivateUsage]
    browser = ScriptedBrowser("gone", "first", "popup")

    chrome._forget_tests(browser)  # pyright: ignore[reportPrivateUsage, reportArgumentType]

    assert browser.pages == ["first"]
    assert browser.calls == ["close popup", "clear first"]


def test_chrome_not_clearing_site_data_fails_the_next_test(tmp_path: Path) -> None:
    chrome = wpt_chrome.Chrome(Path("chrome"), tmp_path)
    chrome._first_page = "first"  # pyright: ignore[reportPrivateUsage]
    browser = ScriptedBrowser("first")
    browser.clears = False

    with pytest.raises(wpt_chrome.ChromeError, match="settings page did not run"):
        chrome._forget_tests(browser)  # pyright: ignore[reportPrivateUsage, reportArgumentType]


def test_a_window_that_stays_open_fails_the_next_test(monkeypatch: pytest.MonkeyPatch, tmp_path: Path) -> None:
    class Clock:
        now = 0.0
        sleeps = 0

        def monotonic(self) -> float:
            return self.now

        def sleep(self, seconds: float) -> None:
            self.now += seconds
            self.sleeps += 1

    clock = Clock()
    monkeypatch.setattr(wpt_chrome, "time", clock)
    chrome = wpt_chrome.Chrome(Path("chrome"), tmp_path)
    chrome._first_page = "first"  # pyright: ignore[reportPrivateUsage]
    browser = ScriptedBrowser("first", "stays")

    with pytest.raises(wpt_chrome.ChromeError, match="windows of earlier tests did not close: 1"):
        chrome._forget_tests(browser)  # pyright: ignore[reportPrivateUsage, reportArgumentType]

    assert clock.sleeps > 1
    assert browser.calls == ["close stays"]


def test_a_page_left_hanging_gives_the_next_test_a_new_chrome(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    reported = dataclasses.replace(passes("loops.html"), hangs=True)
    scripted_chrome.script = {"loops.html": [reported]}

    recording = record(Path("chrome"), tmp_path, [("loops.html", 1), ("b.html", 1), ("c.html", 1)], 1)

    assert scripted_chrome.runs == [("1", "loops.html"), ("1-2", "b.html"), ("1-2", "c.html")]
    assert [result.harness for result in recording.results] == ["OK", "OK", "OK"]


def test_the_tests_that_drive_the_browser_run_in_chromes_without_windows(
    monkeypatch: pytest.MonkeyPatch, scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    monkeypatch.setattr(wpt_chrome, "driving_tests", lambda: frozenset({"clicks.html", "not chosen.html"}))

    recording = record(Path("chrome"), tmp_path, [("clicks.html", 1), ("b.html", 1)], 1)

    assert scripted_chrome.runs == [("1", "b.html"), ("1-2", "clicks.html")]
    assert scripted_chrome.headless == {"seed": None, "1": None, "1-2": DISPLAY}
    assert [result.test for result in recording.results] == ["b.html", "clicks.html"]


def test_a_recording_of_driving_tests_alone_opens_one_window_for_the_display(
    monkeypatch: pytest.MonkeyPatch, scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    monkeypatch.setattr(wpt_chrome, "driving_tests", lambda: frozenset({"a.html", "b.html"}))

    record(Path("chrome"), tmp_path, [("a.html", 1), ("b.html", 1)], 2)

    assert scripted_chrome.headless == {"seed": None, "1": None, "1-2": DISPLAY, "2": DISPLAY}


def test_driving_tests_alone_need_no_window_on_a_known_display(
    monkeypatch: pytest.MonkeyPatch, scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    monkeypatch.setattr(wpt_chrome, "driving_tests", lambda: frozenset({"a.html", "b.html"}))
    tests = [("a.html", 1), ("b.html", 1)]

    recording = record(Path("chrome"), tmp_path / "1", tests, 2, display=DISPLAY)

    assert scripted_chrome.headless == {"seed": DISPLAY, "1": DISPLAY, "1-2": DISPLAY, "2": DISPLAY}
    assert recording.display == DISPLAY

    scripted_chrome.runs.clear()
    with pytest.raises(ChromeError, match=r"the pages see .*dark.*, not .*light"):
        record(Path("chrome"), tmp_path / "2", tests, 2, display=dataclasses.replace(DISPLAY, color_scheme="light"))
    assert scripted_chrome.runs == []


def test_a_window_tells_the_display_where_a_test_needs_one(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    record(Path("chrome"), tmp_path, [("a.html", 1)], 1, display=DISPLAY)

    assert scripted_chrome.headless == {"seed": None, "1": None}


def test_chromes_without_windows_need_no_room_beside_one_another(
    monkeypatch: pytest.MonkeyPatch, scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    monkeypatch.setattr(wpt_chrome, "driving_tests", lambda: frozenset({"a.html", "b.html", "c.html"}))
    tests = [("a.html", 1), ("b.html", 1), ("c.html", 1)]
    # Too many for a cascade on this display, and more than there are tests.
    with pytest.raises(ChromeError, match="uncovered"):
        cascade(Tile(*DISPLAY.work_area), 816, 700, 30)

    record(Path("chrome"), tmp_path, tests, 30, display=DISPLAY)

    assert set(scripted_chrome.headless) == {"seed", "1", "1-2", "2", "3"}
    assert set(scripted_chrome.tiles.values()) == {Tile(0, 0, 816, 700)}


def test_khronos_tests_run_in_chromes_of_their_own_that_draw_with_warp(
    monkeypatch: pytest.MonkeyPatch, scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    monkeypatch.setattr(wpt_chrome, "driving_tests", lambda: frozenset({"clicks.html"}))
    loops, other = f"{KHRONOS}conformance/context/loops.html", f"{KHRONOS}conformance/context/other.html"
    scripted_chrome.script = {loops: [dataclasses.replace(passes(loops), hangs=True)]}

    recording = record(Path("chrome"), tmp_path, [(loops, 1), ("clicks.html", 1), ("b.html", 1), (other, 1)], 1)

    assert scripted_chrome.runs == [("1", "b.html"), ("1-2", loops), ("1-3", other), ("1-4", "clicks.html")]
    # So does the one that starts after a test left its page hanging.
    assert scripted_chrome.software == {"1-2", "1-3"}
    assert scripted_chrome.headless == {"seed": None, "1": None, "1-2": None, "1-3": None, "1-4": DISPLAY}
    assert len(recording.results) == 4


def test_khronos_tests_alone_still_take_the_display_from_a_window(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    test = f"{KHRONOS}conformance/context/a.html?webglVersion=1"

    record(Path("chrome"), tmp_path, [(test, 1)], 1, display=DISPLAY)

    assert scripted_chrome.headless == {"seed": None, "1": None, "1-2": None}
    assert scripted_chrome.software == {"1-2"}


def started_chrome(monkeypatch: pytest.MonkeyPatch, directory: Path, renderer: str | None) -> wpt_chrome.Chrome:
    """A Chrome of Khronos' tests whose WebGL names a renderer, or has none, with no program behind it."""

    class Process:
        def kill(self) -> None:
            pass

        def wait(self, timeout: float | None = None) -> None:
            pass

    class Browser(ScriptedBrowser):
        def call(self, method: str, **params: Any) -> dict[str, Any]:
            if method == "Browser.getVersion":
                return {"product": "Chrome/157.0.8103.39"}
            if "UNMASKED_RENDERER_WEBGL" in params.get("expression", ""):
                return {"result": {"value": renderer}}
            if method in ("Page.navigate", "Browser.close"):
                return {}
            if "initializeClearBrowsingData" in params.get("expression", ""):
                return {"result": {"value": True}}
            return super().call(method, **params)

    def start(*_: object, **__: object) -> Process:
        return Process()

    def no_ports(_: list[int]) -> list[int]:
        return []

    def socket_of(_: wpt_chrome.Chrome) -> str:
        return ""

    def connection_of(_: wpt_chrome.Chrome) -> contextlib.AbstractContextManager[Browser]:
        return contextlib.nullcontext(Browser("first"))

    monkeypatch.setattr(wpt_chrome.subprocess, "Popen", start)
    monkeypatch.setattr(wpt_chrome, "ports_in_use", no_ports)
    monkeypatch.setattr(wpt_chrome.Chrome, "_wait_for_socket", socket_of)
    monkeypatch.setattr(wpt_chrome.Chrome, "_connection", connection_of)
    return wpt_chrome.Chrome(Path("chrome"), directory, software=True)


def test_a_chrome_of_khronos_tests_draws_with_warp(monkeypatch: pytest.MonkeyPatch, tmp_path: Path) -> None:
    warp = "ANGLE (Microsoft, Microsoft Basic Render Driver (0x0000008C) Direct3D11 vs_5_0 ps_5_0, D3D11)"

    with started_chrome(monkeypatch, tmp_path, warp) as chrome:
        assert chrome.version == "Chrome/157.0.8103.39"

    assert "--use-angle=d3d11-warp" in chrome._flags  # pyright: ignore[reportPrivateUsage]
    other = wpt_chrome.Chrome(Path("chrome"), tmp_path)
    assert "--use-angle=d3d11-warp" not in other._flags  # pyright: ignore[reportPrivateUsage]


@pytest.mark.parametrize("renderer", ["ANGLE (A Maker, A Maker's GPU Direct3D11 vs_5_0 ps_5_0, D3D11)", None])
def test_a_chrome_of_khronos_tests_does_not_start_with_another_renderer_and_names_none(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path, renderer: str | None
) -> None:
    with (
        pytest.raises(ChromeError, match="does not draw with WARP") as caught,
        started_chrome(monkeypatch, tmp_path, renderer),
    ):
        pass

    assert "Maker" not in str(caught.value)


def test_only_a_chrome_of_tests_takes_input_before_its_page_shows(tmp_path: Path) -> None:
    for_tests, for_the_seed = (
        wpt_chrome.Chrome(Path("chrome"), tmp_path, recording=recording) for recording in (True, False)
    )

    assert "--allow-pre-commit-input" in for_tests._flags  # pyright: ignore[reportPrivateUsage]
    assert "--allow-pre-commit-input" not in for_the_seed._flags  # pyright: ignore[reportPrivateUsage]


@pytest.mark.parametrize("options", [{}, {"software": True}, {"headless_on": DISPLAY}])
def test_no_test_of_a_recording_can_be_heard(tmp_path: Path, options: dict[str, Any]) -> None:
    chrome = wpt_chrome.Chrome(Path("chrome"), tmp_path, **options)

    assert "--mute-audio" in chrome._flags  # pyright: ignore[reportPrivateUsage]


def test_a_chrome_without_windows_has_the_recording_s_screen(tmp_path: Path) -> None:
    chrome = wpt_chrome.Chrome(Path("chrome"), tmp_path, headless_on=DISPLAY)

    flags = chrome._flags  # pyright: ignore[reportPrivateUsage]
    assert "--headless" in flags
    assert (
        "--screen-info={3840x2160 devicePixelRatio=2 workAreaLeft=0 workAreaTop=0 workAreaRight=0 workAreaBottom=96}"
        in flags
    )


def test_a_changed_clipboard_ends_the_recording(
    monkeypatch: pytest.MonkeyPatch, scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    monkeypatch.setattr(wpt_chrome, "clipboard_changes", lambda: int(("1", "b.html") in scripted_chrome.runs))

    with pytest.raises(ChromeError, match=r"clipboard changed by the end of b\.html"):
        record(Path("chrome"), tmp_path, [("a.html", 1), ("b.html", 1), ("c.html", 1)], 1)

    assert scripted_chrome.runs == [("1", "a.html"), ("1", "b.html")]


def test_a_recording_names_what_it_did_not_do_for_a_test(scripted_chrome: type[ScriptedChrome], tmp_path: Path) -> None:
    asks = dataclasses.replace(passes("a.html"), unsupported=("the action set_permission",))
    scripted_chrome.script = {"a.html": [asks]}
    tests = [("a.html", 1.0), ("b.html", 1.0)]

    recording = record(Path("chrome"), tmp_path, tests, 1)
    # The same command goes on from the file, which has it too.
    again = record(Path("chrome"), tmp_path, tests, 1)

    assert recording.unsupported == again.unsupported == {"a.html": ("the action set_permission",)}


def test_a_test_that_reads_reports_gets_a_new_chrome(
    monkeypatch: pytest.MonkeyPatch, scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    root = tmp_path / "wpt"
    root.mkdir()
    (root / "a.html.headers").write_bytes(b"X-Name: \xe9\n")
    (root / "reads.html.sub.headers").write_text('Expires: 0\nReporting-Endpoints: group="https://{{host}}/"\n')
    (root / "reads.https.any.js.headers").write_text("report-to: {}\n")
    monkeypatch.setattr(wpt_chrome, "WPT_ROOT", root)
    tests = ["reads.html", "a.html", "reads.html?b", "b.html", "reads.https.any.worker.html", "c.html"]

    record(Path("chrome"), tmp_path / "recording", [(test, 1) for test in tests], 1)

    # The first test of a Chrome needs no other one.
    assert scripted_chrome.runs == [
        ("1", "reads.html"),
        ("1", "a.html"),
        ("1-2", "reads.html?b"),
        ("1-2", "b.html"),
        ("1-3", "reads.https.any.worker.html"),
        ("1-3", "c.html"),
    ]


def test_a_test_s_headers_are_those_that_the_server_would_send(monkeypatch: pytest.MonkeyPatch, tmp_path: Path) -> None:
    monkeypatch.setattr(wpt_chrome, "WPT_ROOT", tmp_path)
    for directory in ("all", "own"):
        (tmp_path / directory).mkdir()
    (tmp_path / "all" / "__dir__.headers").write_text('Reporting-Endpoints: group="/report"\n')
    (tmp_path / "own" / "a.html.headers").write_text('Reporting-Endpoints: group="/report"\n')
    (tmp_path / "own" / "a.html.sub.headers").write_text("Cache-Control: no-store\n")
    reads_reports = wpt_chrome._reads_reports  # pyright: ignore[reportPrivateUsage]

    assert reads_reports("all/a.html")
    # The server reads only the file with ".sub" in its name where there are both.
    assert not reads_reports("own/a.html")


def test_a_new_chrome_opens_at_its_window_s_tile_and_keeps_the_seed_s_preferences(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    # Anywhere else, its first window might cover another window's test.
    saved = {"browser": {"window_placement": {"left": 10, "maximized": True, "work_area_right": 1920}}, "other": 1}

    def seeded(executable: Path, directory: Path, headless_on: Display | None = None) -> str:
        (directory / "Default").mkdir(parents=True)
        (directory / "Local State").write_text("{}", encoding="utf-8")
        (directory / "Default" / "Preferences").write_text(json.dumps(saved), encoding="utf-8")
        return "seed"

    monkeypatch.setattr(wpt_chrome, "wait_for_seed", seeded)
    scripted_chrome.script = {"a.html": [ChromeError("Chrome ended")]}

    record(Path("chrome"), tmp_path, [("a.html", 1)], 1)

    def preferences(name: str) -> object:
        return json.loads((tmp_path / name / "Default" / "Preferences").read_text(encoding="utf-8"))

    (tile,) = cascade(Tile(*DISPLAY.work_area), 816, 700, 1)
    place = {"left": tile.left, "top": tile.top, "right": tile.left + 816, "bottom": tile.top + 700}
    assert preferences("1") == saved
    assert preferences("1-2") == {
        "browser": {"window_placement": {**place, "maximized": False, "work_area_right": 1920}},
        "other": 1,
    }


def test_the_last_test_that_leaves_its_page_hanging_gives_no_new_chrome(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    # A new Chrome that did not start would lose the recording for nothing.
    scripted_chrome.script = {"loops.html": [dataclasses.replace(passes("loops.html"), hangs=True)]}

    recording = record(Path("chrome"), tmp_path, [("loops.html", 1)], 1)

    assert "new Chrome" not in capsys.readouterr().out
    assert sorted(path.name for path in tmp_path.iterdir()) == ["1", "results.jsonl", "seed"]
    assert [result.harness for result in recording.results] == ["OK"]


def test_a_timeout_that_the_test_reported_stays_though_its_page_hangs(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    reported = WindowRun(RunResult("loops.html", "TIMEOUT"), "visible", reported=True, hangs=True)
    scripted_chrome.script = {"loops.html": [reported]}

    recording = record(Path("chrome"), tmp_path, [("loops.html", 1), ("b.html", 1)], 1)

    assert scripted_chrome.runs == [("1", "loops.html"), ("1-2", "b.html")]
    assert [result.harness for result in recording.results] == ["TIMEOUT", "OK"]


def test_a_test_that_hangs_with_no_result_times_out_only_in_a_new_chrome_too(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    def hangs(test: str) -> WindowRun:
        return WindowRun(RunResult(test, "TIMEOUT"), None, reported=False, hangs=True)

    scripted_chrome.script = {"loops.html": [hangs("loops.html"), hangs("loops.html")], "b.html": [hangs("b.html")]}

    recording = record(Path("chrome"), tmp_path, [("loops.html", 1), ("b.html", 1)], 1)

    assert scripted_chrome.runs == [("1", "loops.html"), ("1-2", "loops.html"), ("1-3", "b.html"), ("1-4", "b.html")]
    assert [result.harness for result in recording.results] == ["TIMEOUT", "OK"]


def test_a_test_that_chrome_fails_runs_once_more_in_a_new_chrome(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    scripted_chrome.script = {"a.html": [ChromeError("Chrome ended")]}

    recording = record(Path("chrome"), tmp_path, [("a.html", 1), ("b.html", 1)], 1)

    assert scripted_chrome.runs == [("1", "a.html"), ("1-2", "a.html"), ("1-2", "b.html")]
    assert [result.test for result in recording.results] == ["a.html", "b.html"]


def test_a_test_that_fails_in_a_new_chrome_too_ends_the_recording(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    scripted_chrome.script = {"a.html": [ChromeError("another display"), ChromeError("another display")]}

    with pytest.raises(ChromeError, match="another display"):
        record(Path("chrome"), tmp_path, [("a.html", 1), ("b.html", 1)], 1)

    assert scripted_chrome.runs == [("1", "a.html"), ("1-2", "a.html")]


def test_a_recording_that_ended_early_goes_on_with_the_tests_that_are_left(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    scripted_chrome.script = {"b.html": [ChromeError("ended"), ChromeError("ended")]}
    tests = [("a.html", 1), ("b.html", 1), ("c.html", 1)]
    with pytest.raises(ChromeError, match="ended"):
        record(Path("chrome"), tmp_path, tests, 1)
    scripted_chrome.runs.clear()

    recording = record(Path("chrome"), tmp_path, tests, 1)

    # Its seed stays, and each Chrome gets a new copy of it.
    assert scripted_chrome.runs == [("1-3", "b.html"), ("1-3", "c.html")]
    assert [result.test for result in recording.results] == ["a.html", "b.html", "c.html"]
    assert (recording.version, recording.seed, recording.display) == (ScriptedChrome.version, "seed", DISPLAY)


def test_a_recording_that_has_every_result_starts_no_chrome(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path, capsys: pytest.CaptureFixture[str]
) -> None:
    recording = record(Path("chrome"), tmp_path, [("a.html", 1)], 1)
    scripted_chrome.runs.clear()
    capsys.readouterr()

    assert record(Path("chrome"), tmp_path, [("a.html", 1)], 1) == recording
    assert scripted_chrome.runs == []
    assert capsys.readouterr().out == f"Goes on from an earlier start of {tmp_path}: 1 results kept, 0 tests left.\n"


def test_a_recording_goes_on_only_with_the_same_tests_seed_build_and_display(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    scripted_chrome.script = {"b.html": [ChromeError("ended"), ChromeError("ended")]}
    tests = [("a.html", 1), ("b.html", 1)]
    with pytest.raises(ChromeError, match="ended"):
        record(Path("chrome"), tmp_path, tests, 1)

    for others in ([("b.html", 1)], [("a.html", 1), ("b.html", 60)]):
        with pytest.raises(ChromeError, match="other tests or timeouts"):
            record(Path("chrome"), tmp_path, others, 1)

    with monkeypatch.context() as patch:
        patch.setattr(scripted_chrome, "version", "Chrome/158.0.8127.18")
        with pytest.raises(ChromeError, match=r"results of Chrome/157\.0\.8103\.39 .* this is Chrome/158"):
            record(Path("chrome"), tmp_path, tests, 1)

    def probe(chrome: ScriptedChrome) -> tuple[Display, tuple[int, int]]:
        return dataclasses.replace(DISPLAY, color_scheme="light"), (816, 700)

    with monkeypatch.context() as patch:
        patch.setattr(scripted_chrome, "probe", probe)
        with pytest.raises(ChromeError, match=r"this is .*light"):
            record(Path("chrome"), tmp_path, tests, 1)

    (tmp_path / "seed" / "Local State").write_text("{}", encoding="utf-8")
    with pytest.raises(ChromeError, match="lost the seed"):
        record(Path("chrome"), tmp_path, tests, 1)

    (tmp_path / "results.jsonl").unlink()
    with pytest.raises(ChromeError, match="no results to go on from"):
        record(Path("chrome"), tmp_path, tests, 1)


def test_a_recording_like_another_must_have_its_build_before_any_test_runs(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path
) -> None:
    tests = [("a.html", 1)]
    first = record(Path("chrome"), tmp_path / "1", tests, 1)
    record(Path("chrome"), tmp_path / "2", tests, 1, like=first)
    scripted_chrome.runs.clear()
    newer = dataclasses.replace(first, version="Chrome/158.0.8127.18")

    # The second recording has all its results, and the third one has none.
    for directory in ("2", "3"):
        with pytest.raises(ChromeError, match=r"results of Chrome/158\.0\.8127\.18 .* this is Chrome/157"):
            record(Path("chrome"), tmp_path / directory, tests, 1, like=newer)
    assert scripted_chrome.runs == []


def test_a_recording_on_a_display_that_no_machine_has_ends_before_its_first_test(
    scripted_chrome: type[ScriptedChrome], tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    def probe(chrome: ScriptedChrome) -> tuple[Display, tuple[int, int]]:
        return dataclasses.replace(DISPLAY, device_pixel_ratio=1.1), (816, 700)

    monkeypatch.setattr(scripted_chrome, "probe", probe)

    with pytest.raises(DisplayError, match=r"this display: scale .* not 1\.1"):
        record(Path("chrome"), tmp_path, [("a.html", 1)], 1)

    assert scripted_chrome.runs == []
    assert not (tmp_path / "results.jsonl").exists()


def test_the_command_writes_chrome_s_results_once_every_recording_has_them(
    scripted_chrome: type[ScriptedChrome], monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    test = "dom/nodes/Node-textContent.html"
    fails = RunResult(test, "OK", None, (Subtest("a", "FAIL", "why"),))
    scripted_chrome.script = {
        test: [
            passes(test),
            ChromeError("ended"),
            ChromeError("ended"),
            WindowRun(fails, "visible", reported=True, hangs=False),
        ]
    }
    files = {name: tmp_path / name for name in ("CHROME_FILE", "DISPLAY_FILE")}
    for name, path in files.items():
        monkeypatch.setattr(wpt_main, name, path)
    arguments = argparse.Namespace(
        tests=[test], milestone=None, times=2, chrome=Path("chrome"), user_data_dirs=tmp_path / "data", windows=1
    )

    with pytest.raises(ChromeError, match="ended"):
        wpt_main._record(arguments)  # pyright: ignore[reportPrivateUsage]
    assert not files["CHROME_FILE"].exists()

    assert wpt_main._record(arguments) == 0  # pyright: ignore[reportPrivateUsage]
    # The first recording's result stayed, so the two differ.
    results = loads_chrome_results(files["CHROME_FILE"].read_text(encoding="utf-8"))[test]
    assert sorted(len(result.not_passing) for result in results) == [0, 1]
    assert loads_display(files["DISPLAY_FILE"].read_text(encoding="utf-8")) == DISPLAY


def test_a_test_that_asked_for_what_no_recording_gives_gets_no_result_of_chrome(
    scripted_chrome: type[ScriptedChrome], monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    asks, other = "dom/nodes/Node-textContent.html", "dom/nodes/Node-nodeValue.html"
    # Only once, as a test may ask for it in one run and not in another.
    scripted_chrome.script = {asks: [dataclasses.replace(passes(asks), unsupported=("the action set_permission",))]}
    for name in ("CHROME_FILE", "DISPLAY_FILE"):
        monkeypatch.setattr(wpt_main, name, tmp_path / name)
    arguments = argparse.Namespace(
        tests=[asks, other], milestone=None, times=2, chrome=Path("chrome"), user_data_dirs=tmp_path / "data", windows=1
    )

    assert wpt_main._record(arguments) == 0  # pyright: ignore[reportPrivateUsage]

    assert list(loads_chrome_results((tmp_path / "CHROME_FILE").read_text(encoding="utf-8"))) == [other]
    named = (tmp_path / "data" / "unsupported-1.txt").read_text(encoding="utf-8")
    assert named == f"{asks}: the action set_permission\n"


@pytest.mark.parametrize("extra", ["a.html", "c.html"])
def test_a_second_result_or_one_of_another_test_is_no_recording(tmp_path: Path, extra: str) -> None:
    file = RecordingFile(tmp_path / "results.jsonl")
    file.begin(Recording({"a.html": 1, "b.html": 1}, "Chrome/157.0.8103.39", "seed", DISPLAY))
    for test in ("a.html", extra):
        file.add(RunResult(test, "OK"), hidden=False)

    with pytest.raises(ResultsError):
        file.load()


def test_a_recording_on_disk_reads_back_without_a_line_that_was_cut_off(tmp_path: Path) -> None:
    file = RecordingFile(tmp_path / "results.jsonl")
    result = RunResult("b.html", "ERROR", "message", (Subtest("é", "FAIL", "why"), Subtest("b", "PASS", None)))
    recording = Recording({"b.html": 10.0, "c.html": 60.0}, "Chrome/157.0.8103.39", "seed", DISPLAY)
    assert file.load() is None
    file.begin(recording)
    file.add(result, hidden=True)
    with (tmp_path / "results.jsonl").open("ab") as cut:
        cut.write(b'{"result": {"test": "c.h\0\0\0')

    assert file.load() == dataclasses.replace(recording, results=[result], hidden=["b.html"])
    # The next line starts where the cut one did.
    file.add(RunResult("c.html", "TIMEOUT"), hidden=False)
    loaded = file.load()
    assert loaded is not None
    assert loaded.results == [result, RunResult("c.html", "TIMEOUT")]


@pytest.mark.parametrize("text", ["[]\n", "{}\n", '{"tests": {}, "version": "1", "seed": "", "display": {}}\n', "\0\n"])
def test_a_file_that_is_no_recording_is_refused(tmp_path: Path, text: str) -> None:
    (tmp_path / "results.jsonl").write_text(text, encoding="utf-8")

    with pytest.raises(ResultsError):
        RecordingFile(tmp_path / "results.jsonl").load()


def test_a_port_whose_connections_just_closed_is_not_in_use(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(wpt_server, "_STOP_SECONDS", 0)
    with socket.create_server(("127.0.0.1", 0)) as server:
        port = server.getsockname()[1]
        with socket.create_connection(("127.0.0.1", port)) as client:
            accepted, _ = server.accept()
            assert ports_in_use([port]) == [port]
            # The side that closes first keeps the port in TIME_WAIT.
            accepted.close()
            assert client.recv(1) == b""

    assert ports_in_use([port]) == []


def test_nothing_starts_on_a_port_that_an_earlier_run_left_in_use(
    monkeypatch: pytest.MonkeyPatch, tmp_path: Path
) -> None:
    monkeypatch.setattr(wpt_server, "_STOP_SECONDS", 0.1)
    with socket.create_server(("127.0.0.1", 0)) as left:
        port = left.getsockname()[1]
        monkeypatch.setattr(wpt_server, "PORTS", {"http": [port]})

        with pytest.raises(ServerError, match=rf"ports \[{port}\] are in use"):
            WptServer(tmp_path / "results").start()
        with pytest.raises(ChromeError, match=f"port {port} is in use"):
            wpt_chrome.Chrome(Path("chrome"), tmp_path / "data", port=port).__enter__()


def test_a_chrome_that_does_not_close_loses_no_result(scripted_chrome: type[ScriptedChrome], tmp_path: Path) -> None:
    scripted_chrome.closes_badly = True

    recording = record(Path("chrome"), tmp_path, [("a.html", 1), ("b.html", 1)], 2)

    assert sorted(result.test for result in recording.results) == ["a.html", "b.html"]


def test_a_display_reads_back_as_it_was_written() -> None:
    assert loads_display(dumps_display(DISPLAY)) == DISPLAY


@pytest.mark.parametrize(
    "change",
    [
        {"viewport": [800]},
        {"work_area": [0, 0, 1920, "1032"]},
        {"screen": [True, 1080]},
        {"color_scheme": "no-preference"},
        {"device_pixel_ratio": "two"},
        {"windows": None},
    ],
)
def test_a_bad_display_is_refused(change: dict[str, object]) -> None:
    value = {**json.loads(dumps_display(DISPLAY)), **change}

    with pytest.raises(DisplayError):
        loads_display(json.dumps(value))


def test_a_display_without_a_field_is_refused() -> None:
    value = json.loads(dumps_display(DISPLAY))
    del value["windows"]

    with pytest.raises(DisplayError):
        loads_display(json.dumps(value))


@pytest.mark.parametrize(
    "display",
    [
        pytest.param(loads_display(DISPLAY_FILE.read_text(encoding="utf-8")), id="the recording's"),
        pytest.param(
            Display((1000, 500), 1.25, "light", (1536, 864), (0, 0, 1536, 816), "10.0.26300"), id="another one"
        ),
        # 2880 by 1800 at 175%, which is no whole number of CSS pixels.
        pytest.param(
            Display((800, 600), 1.75, "light", (1646, 1029), (0, 0, 1646, 981), "10.0.26300"), id="a fractional one"
        ),
    ],
)
def test_the_machine_of_a_run_shows_a_display_to_its_pages(display: Display) -> None:
    machine = machine_with(display)

    assert machine == machine_with(display)
    assert (machine.viewport_width, machine.viewport_height) == display.viewport
    assert (machine.scale, machine.color_scheme) == (display.device_pixel_ratio, display.color_scheme)
    # A Machine has its display in device pixels, and a page sees it in CSS pixels.
    assert screen_size(machine.display_width, machine.display_height, Fraction(machine.scale)) == display.screen
    work_area = (machine.work_area_x, machine.work_area_y, machine.work_area_width, machine.work_area_height)
    assert work_area == display.work_area


# A run


class FakeRunner:
    """Gives each test the results it is handed, in turn, and notes how many seconds each run gave it."""

    def __init__(self, results: dict[str, list[RunResult]]) -> None:
        self._results = results
        self.seconds: list[tuple[str, float]] = []

    def __call__(self, plan: Sequence[tuple[str, float]], jobs: int) -> list[RunResult]:
        self.seconds += plan
        return [self._results[test].pop(0) for test, _ in plan]


def test_a_test_that_runs_out_of_time_in_a_page_as_the_list_has_it_gets_a_short_deadline() -> None:
    other, both = "a/b.html", "a/c.html"
    tests = [ListedTest(TEST, True, []), ListedTest(other, False, []), ListedTest(both, True, [])]
    recorded = {TEST: [chrome(*passing("a"))], other: [chrome(*passing("a"))], both: [chrome(harness="TIMEOUT")]}
    listed = [Difference(TEST, None, "OK", "TIMEOUT")]
    runner = FakeRunner({test.test: [RunResult(test.test, "TIMEOUT")] for test in tests})

    run_tests(tests, 2, short=expected_timeouts(recorded, listed), runner=runner)

    assert sorted(runner.seconds) == [(other, 10.0), (both, SHORT_SECONDS), (TEST, SHORT_SECONDS)]
    assert expected_timeouts(recorded, [*listed, Difference(both, "a", "PASS", "FAIL")]) == {TEST}


def test_a_run_that_agrees_with_the_list_passes() -> None:
    recorded = {TEST: [chrome(*passing("a"))]}
    runner = FakeRunner({TEST: [RunResult(TEST, "OK", None, (Subtest("a", "FAIL", "no"),))]})

    outcome = check([ListedTest(TEST, False, [])], recorded, [Difference(TEST, "a", "PASS", "FAIL: no")], 1, runner)

    assert outcome
    assert outcome.agreed_again == []
    assert not outcome.first_tries


def test_a_test_that_agrees_with_the_list_when_run_again_passes() -> None:
    recorded = {TEST: [chrome(*passing("a"))]}
    runner = FakeRunner({TEST: [RunResult(TEST, "TIMEOUT"), RunResult(TEST, "OK", None, passing("a"))]})

    outcome = check([ListedTest(TEST, False, [])], recorded, [], 1, runner)

    assert outcome
    assert outcome.agreed_again == [TEST]
    assert outcome.first_tries.unlisted == [Difference(TEST, None, "OK", "TIMEOUT")]
    assert outcome.results == [RunResult(TEST, "OK", None, passing("a"))]
    assert runner.seconds == [(TEST, 10.0), (TEST, 15.0)]


def test_a_test_that_is_to_run_out_of_time_gets_no_more_time_when_it_runs_again() -> None:
    recorded = {TEST: [chrome(harness="TIMEOUT")]}
    good = RunResult(TEST, "OK", None, passing("a"))
    runner = FakeRunner({TEST: [good, good]})

    assert not check([ListedTest(TEST, False, [])], recorded, [], 1, runner)
    assert runner.seconds == [(TEST, SHORT_SECONDS), (TEST, SHORT_SECONDS)]


def test_a_run_with_full_timeouts_finds_a_test_that_no_longer_takes_its_own() -> None:
    recorded = {TEST: [chrome(*passing("a"))]}
    listed = [Difference(TEST, None, "OK", "TIMEOUT")]
    good = RunResult(TEST, "OK", None, passing("a"))
    runner = FakeRunner({TEST: [good, good]})

    outcome = check([ListedTest(TEST, False, [])], recorded, listed, 1, runner, full_timeouts=True)

    assert outcome.changes.gone == listed
    assert runner.seconds == [(TEST, 10.0), (TEST, 15.0)]


def test_a_run_says_what_to_do_with_a_timeout_that_finishes() -> None:
    passes, fails, only_here, still = "a/a.html", "a/b.html", "a/c.html", "a/d.html"
    varies, lost = "a/e.html", "a/f.html"
    in_list = (passes, fails, still, varies, lost)
    recorded = {test: [dataclasses.replace(chrome(*passing("a")), test=test)] for test in in_list}
    recorded[only_here] = [ChromeResult(only_here, "TIMEOUT")]
    listed = [Difference(test, None, "OK", "TIMEOUT") for test in in_list]
    good = RunResult(passes, "OK", None, passing("a"), seconds=5.8)
    bad = RunResult(fails, "OK", None, (Subtest("a", "FAIL", "why"),), seconds=7.2)
    results = [
        good,
        bad,
        dataclasses.replace(good, test=only_here, seconds=None),
        RunResult(still, "TIMEOUT"),
        RunResult(lost, "ERROR", "the navigation failed: why"),
    ]
    each = {result.test: [result, result] for result in results}
    each[varies] = [dataclasses.replace(good, test=varies), dataclasses.replace(bad, test=varies)]
    runner = FakeRunner(each)

    outcome = check([ListedTest(test, False, []) for test in recorded], recorded, listed, 1, runner, full_timeouts=True)

    assert outcome.finished == [
        f"{passes}: listed as a timeout, passes in 6 s: take the line away",
        f"{fails}: listed as a timeout, finishes in 7 s with other differences: write its lines again",
        f"{only_here}: runs out of time in Chrome, finishes in a Page: give it a line",
        f"{varies}: finishes in 6 s, with another result each time: give it a FLAKY line",
    ]


def test_a_test_that_disagrees_twice_fails_the_run() -> None:
    recorded = {TEST: [chrome(*passing("a"))], "a/b.html": []}
    runner = FakeRunner({TEST: [RunResult(TEST, "TIMEOUT"), RunResult(TEST, "TIMEOUT")]})

    outcome = check([ListedTest(TEST, False, [])], recorded, [], 1, runner)

    assert not outcome
    assert outcome.changes.unlisted == [Difference(TEST, None, "OK", "TIMEOUT")]


def test_a_test_with_no_result_of_chrome_fails_the_run() -> None:
    runner = FakeRunner({TEST: [RunResult(TEST, "OK")]})

    outcome = check([ListedTest(TEST, False, [])], {}, [], 1, runner)

    assert not outcome
    assert outcome.unrecorded == [TEST]


def test_what_differs_from_run_to_run_in_a_message_has_a_placeholder() -> None:
    record = {
        "harness": {"status": 0, "message": None},
        "tests": [
            {
                "name": "a",
                "status": 1,
                "message": 'expected "Token: b9959e6c-a9e7-43fb-8cfa-c9cf96379fde" but got 4.600000023841858',
            },
            {"name": "b", "status": 1, "message": "expected 4.5 but got 0.25"},
            {"name": "c", "status": 1, "message": "expected a number between 1731580000123 and 1731580000456"},
        ],
    }

    subtests = result_from_record(TEST, record).subtests

    assert [subtest.message for subtest in subtests] == [
        'expected "Token: <uuid>" but got <number>',
        "expected 4.5 but got 0.25",
        "expected a number between <number> and <number>",
    ]


# Flaky tests


def test_runs_that_disagree_on_a_test_mark_it_flaky() -> None:
    recorded = {TEST: [chrome(*passing("a"))], "a/b.html": [chrome(*passing("a"))]}
    other = RunResult("a/b.html", "OK", None, (Subtest("a", "FAIL", "no"),))
    first = [RunResult(TEST, "OK", None, passing("a")), other]
    second = [RunResult(TEST, "TIMEOUT"), other]

    written, unrecorded = list_differences([first, second], recorded, [])

    assert written == [flaky(TEST), Difference("a/b.html", "a", "PASS", "FAIL: no")]
    assert unrecorded == []


def test_a_test_marked_flaky_stays_marked_and_is_not_compared() -> None:
    recorded = {TEST: [chrome(*passing("a"))]}
    run = [RunResult(TEST, "TIMEOUT")]

    written, _ = list_differences([run], recorded, [flaky(TEST)])
    outcome = check([ListedTest(TEST, False, [])], recorded, [flaky(TEST)], 1, FakeRunner({TEST: list(run)}))

    assert written == [flaky(TEST)]
    assert outcome
    assert flaky_tests(written) == {TEST}
    assert differing_subtests(recorded[TEST], [flaky(TEST)]) == 1


# Who owns a difference

ENCODING = "encoding/legacy-mb-korean/euc-kr/euckr-decode.html"


def test_a_difference_is_its_parts_unless_its_line_names_another_ticket() -> None:
    assert owner_of(DIFFERENCE) == "#274"
    assert owner_of(Difference(ENCODING, None, "OK", "TIMEOUT", "#285")) == "#285"
    assert owner_of(Difference("fetch/stale-while-revalidate/fetch.any.html", None, "OK", "TIMEOUT")) == NO_OWNER


def test_only_a_line_that_another_ticket_owns_names_it_and_its_owner_takes_no_part_in_comparing() -> None:
    owned = Difference(ENCODING, None, "OK", "TIMEOUT", "#285")
    text = dumps_differences([owned, DIFFERENCE])

    assert [json.loads(line.rstrip(",")) for line in text.splitlines()[1:3]] == [
        {"test": TEST, "subtest": "a", "chrome": "PASS", "mitto": "FAIL: no"},
        {"test": ENCODING, "subtest": None, "chrome": "OK", "mitto": "TIMEOUT", "owner": "#285"},
    ]
    assert [d.owner for d in loads_differences(text)] == [None, "#285"]
    assert owned == Difference(ENCODING, None, "OK", "TIMEOUT")
    assert not mismatches([Difference(ENCODING, None, "OK", "TIMEOUT")], [owned], {ENCODING: None})
    assert str(owned).endswith("\n  owner:  #285")


def test_a_list_written_again_keeps_each_lines_owner() -> None:
    listed = [
        Difference(ENCODING, None, "OK", "TIMEOUT", "#285"),
        Difference(TEST, "a", "PASS", "FAIL: no", "#283"),
        Difference(TEST, "b", "PASS", "FAIL: no", "#283"),
    ]
    written = [
        Difference(ENCODING, None, "OK", "TIMEOUT"),
        Difference(TEST, "a", "PASS", "FAIL: other"),
        Difference(TEST, "c", "PASS", "FAIL: no"),
    ]

    kept = keep_owners(written, listed)

    assert kept == written
    assert [d.owner for d in kept] == ["#285", "#283", None]


def test_runs_written_into_the_list_keep_the_owner_of_a_flaky_mark() -> None:
    recorded = {TEST: [chrome(*passing("a"))]}
    run = [RunResult(TEST, "TIMEOUT")]
    marked = dataclasses.replace(flaky(TEST), owner="#283")

    written, _ = list_differences([run], recorded, [marked])

    assert [d.owner for d in written] == ["#283"]


def test_moving_differences_gives_them_a_ticket_and_moving_them_back_takes_it_away() -> None:
    listed = [
        Difference(ENCODING, None, "OK", "TIMEOUT"),
        Difference("encoding/api-basics.any.html", "a", "PASS", "FAIL: Not implemented."),
        DIFFERENCE,
    ]

    by_prefix, moved = move(listed, "#285", ["encoding/legacy-mb-"])
    assert moved == 1
    assert [d.owner for d in by_prefix] == ["#285", None, None]
    by_outcome, moved = move(by_prefix, "#283", outcome="Not implemented")
    assert moved == 1
    assert [d.owner for d in by_outcome] == ["#285", "#283", None]
    back, moved = move(by_outcome, "#268", ["encoding/"])
    assert moved == 2
    assert [d.owner for d in back] == [None, None, None]


def test_moving_what_one_owner_has_leaves_the_others_differences_of_the_same_test() -> None:
    listed = [
        Difference(TEST, "a", "PASS", "FAIL: no such interface", "M10"),
        Difference(TEST, "b", "PASS", "FAIL: no such interface", "out"),
        Difference(TEST, "c", "PASS", "FAIL: no such interface"),
        Difference(ENCODING, "a", "PASS", "FAIL: no such interface", "M10"),
        Difference("fetch/a.html", "a", "PASS", "FAIL: no such interface"),
    ]

    of_one_test, moved = move(listed, "#972", [TEST], owned_by="M10")
    assert moved == 1
    assert [d.owner for d in of_one_test] == ["#972", "out", None, "M10", None]
    of_any_test, moved = move(listed, "#972", owned_by="M10")
    assert moved == 2
    assert [d.owner for d in of_any_test] == ["#972", "out", None, "#972", None]
    # The ticket of a test's part owns a line that names no owner, and nothing owns one of a test in no part.
    of_the_part, moved = move(listed, "#972", owned_by="#274")
    assert moved == 1
    assert [d.owner for d in of_the_part] == ["M10", "out", "#972", "M10", None]
    of_nothing, moved = move(listed, "#972", outcome="interface", owned_by=NO_OWNER)
    assert moved == 1
    assert [d.owner for d in of_nothing] == ["M10", "out", None, "M10", "#972"]


def test_a_later_milestone_or_out_owns_what_the_roadmap_puts_there() -> None:
    listed = [
        Difference(ENCODING, None, "OK", "TIMEOUT"),
        Difference("encoding/api-basics.any.html", "a", "PASS", "FAIL: Not implemented."),
        DIFFERENCE,
    ]

    later, moved = move(listed, "M9", ["encoding/legacy-mb-"])
    assert moved == 1
    left_out, moved = move(later, "out", outcome="Not implemented")
    assert moved == 1
    text = dumps_differences(left_out)

    assert {(d.test, d.owner) for d in loads_differences(text)} == {
        (ENCODING, "M9"),
        ("encoding/api-basics.any.html", "out"),
        (TEST, None),
    }
    assert [owner_of(d) for d in left_out] == ["M9", "out", "#274"]


@pytest.mark.parametrize(
    ("ticket", "prefixes", "error"),
    [
        ("285", ["encoding/"], "not an owner"),
        ("m9", ["encoding/"], "not an owner"),
        ("#285", [], "say which differences to move"),
    ],
)
def test_a_move_needs_a_ticket_and_what_to_move(ticket: str, prefixes: list[str], error: str) -> None:
    with pytest.raises(ValueError, match=error):
        move([DIFFERENCE], ticket, prefixes)


def test_a_move_from_an_owner_needs_one_that_the_list_can_name() -> None:
    with pytest.raises(ValueError, match="'m10' is not an owner"):
        move([DIFFERENCE], "#285", ["dom/"], owned_by="m10")


def test_counts_by_owner_go_by_the_ticket_that_owns_each_difference() -> None:
    recorded = {TEST: [chrome(*passing("a", "b"))], ENCODING: [chrome(*passing(*"abc"))]}
    listed = [
        Difference(TEST, "a", "PASS", "FAIL: no"),
        Difference(TEST, "b", "PASS", "FAIL: no", "#283"),
        Difference(ENCODING, None, "OK", "TIMEOUT", "#285"),
        Difference("fetch/a.html", "a", "PASS", "FAIL: no"),
    ]

    counts = count_by_owner(recorded, listed)

    assert list(counts) == ["#274", "#283", "#285", NO_OWNER]
    assert (counts["#285"].differences, counts["#285"].tests, counts["#285"].differing_subtests) == (1, 1, 3)
    lines = list(owner_table(counts))
    assert lines[2] == "| #274 Element interfaces | 1 | 1 | 1 |"
    assert lines[-1] == "| All | 4 | 4 | 6 |"
    assert list(count_by_owner(recorded, [Difference(TEST, "a", "PASS", "x", "#1000"), DIFFERENCE])) == [
        "#274",
        "#1000",
    ]


def test_counts_put_later_milestones_and_what_is_left_out_apart_from_the_tickets() -> None:
    recorded = {TEST: [chrome(*passing("a", "b", "c", "d"))], ENCODING: [chrome(*passing(*"abc"))]}
    listed = [
        Difference(TEST, "a", "PASS", "FAIL: no", "out"),
        Difference(TEST, "b", "PASS", "FAIL: no", "M10"),
        Difference(TEST, "c", "PASS", "FAIL: no", "M9"),
        Difference(TEST, "d", "PASS", "FAIL: no"),
        Difference(ENCODING, None, "OK", "TIMEOUT", "#285"),
        Difference("fetch/a.html", "a", "PASS", "FAIL: no"),
    ]

    counts = count_by_owner(recorded, listed)

    assert list(counts) == ["#274", "#285", NO_OWNER, "M9", "M10", "out"]
    assert list(owner_table(counts))[2:] == [
        "| #274 Element interfaces | 1 | 1 | 1 |",
        "| #285 Frames | 1 | 1 | 3 |",
        "| Tickets | 2 | 2 | 4 |",
        "| none | 1 | 1 | 1 |",
        "| M9 | 1 | 1 | 1 |",
        "| M10 | 1 | 1 | 1 |",
        "| out | 1 | 1 | 1 |",
        "| All | 6 | 6 | 8 |",
    ]


# One line for a test that fails in bulk

GRID = "css/css-grid/parsing/grid-area-valid.html"


def of_grid(passes: int, fails: int, message: str = "no", test: str = GRID) -> RunResult:
    """A result of a test that passes the first subtests and fails the rest."""
    failing = (Subtest(f"fails {number}", "FAIL", message) for number in range(fails))
    return RunResult(test, "OK", None, (*passing(*(f"passes {number}" for number in range(passes))), *failing))


def grid_in_chrome(passes: int, fails: int) -> dict[str, list[ChromeResult]]:
    """Chrome's result for that test, which passes all of it."""
    names = [subtest.name for subtest in of_grid(passes, fails).subtests]
    return {GRID: [ChromeResult.of(RunResult(GRID, "OK", None, passing(*names)))]}


def written_list(
    passes: int, fails: int, listed: Sequence[Difference] = (), message: str = "no", *, line_by_line: bool = False
) -> list[Difference]:
    run = [of_grid(passes, fails, message)]
    written, _ = list_differences([run], grid_in_chrome(passes, fails), listed, line_by_line=line_by_line)
    return written


def test_a_test_that_passes_nothing_or_differs_in_many_subtests_has_one_line_with_its_counts() -> None:
    (nothing,) = written_list(0, 2)
    (many,) = written_list(3, MOST_LISTED + 1)

    assert (nothing.chrome, nothing.mitto) == ("OK, 2 of 2 subtests pass", "OK, 0 of 2 subtests pass")
    assert (nothing.subtest, nothing.differing) == (None, 2)
    assert (many.chrome, many.mitto) == ("OK, 24 of 24 subtests pass", "OK, 3 of 24 subtests pass")
    assert many.differing == 21
    text = dumps_differences([many])
    assert json.loads(text.splitlines()[1]) == {
        "test": GRID,
        "subtest": None,
        "chrome": "OK, 24 of 24 subtests pass",
        "mitto": "OK, 3 of 24 subtests pass",
        "differing": 21,
        "digest": many.digest,
    }
    assert loads_differences(text) == [many]
    assert differing_subtests(grid_in_chrome(3, 21)[GRID], [many]) == 21


def test_a_test_with_few_differences_or_one_has_a_line_for_each() -> None:
    assert {d.subtest for d in written_list(1, 2)} == {"fails 0", "fails 1"}
    assert len(written_list(1, MOST_LISTED)) == MOST_LISTED
    assert written_list(0, 1) == [Difference(GRID, "fails 0", "PASS", "FAIL: no")]
    timeout, _ = list_differences([[RunResult(GRID, "TIMEOUT")]], grid_in_chrome(0, 30), [])
    assert timeout == [Difference(GRID, None, "OK", "TIMEOUT")]


def test_a_test_of_khronos_suite_shows_one_check_fewer_and_has_one_line_if_many_fail() -> None:
    test = f"{KHRONOS}conformance/attribs/a.html?webglVersion=1"
    recorded = [ChromeResult.of(RunResult(test, "OK", None, passing(*(f"check {n}" for n in range(1, 2905)))))]

    fewer = RunResult(test, "OK", None, passing(*(f"check {n}" for n in range(1, 2904))))
    assert list_differences([[fewer]], {test: recorded}, [])[0] == [
        Difference(test, None, "2904 subtests", "2903 subtests")
    ]
    failing = tuple(Subtest(f"check {n}", "FAIL" if n % 2 else "PASS", "no") for n in range(1, 2905))
    (line,) = list_differences([[RunResult(test, "OK", None, failing)]], {test: recorded}, [])[0]
    assert (line.mitto, line.differing) == ("OK, 1452 of 2904 subtests pass", 1452)


def test_a_test_of_m8_has_a_line_for_each_difference_however_many() -> None:
    result = of_grid(0, 30, test=TEST)
    recorded = [ChromeResult.of(RunResult(TEST, "OK", None, passing(*(s.name for s in result.subtests))))]

    assert shortened(recorded, result, differences_of(recorded, result)) is None
    assert len(list_differences([[result]], {TEST: recorded}, [])[0]) == 30


def test_the_digest_goes_by_the_subtests_and_their_statuses_and_not_by_messages() -> None:
    (line,) = written_list(0, 3)
    recorded = grid_in_chrome(0, 3)

    def digest(*subtests: Subtest) -> str | None:
        result = RunResult(GRID, "OK", None, subtests)
        found = shortened(recorded[GRID], result, differences_of(recorded[GRID], result))
        assert found is not None
        return found.digest

    a, b, c = of_grid(0, 3).subtests
    assert written_list(0, 3, message="got 127.0.0.1:8001") == [line]
    assert digest(c, b, a) == line.digest
    assert digest(a, b, dataclasses.replace(c, status="TIMEOUT")) != line.digest
    assert digest(a, b, dataclasses.replace(c, name="other")) != line.digest


def test_a_test_whose_differences_have_several_owners_keeps_a_line_for_each() -> None:
    each = written_list(0, 30, line_by_line=True)
    assert len(each) == 30

    some, moved = move(each, "M10", [GRID])
    shared = [*some[:10], *each[10:]]
    assert moved == 30
    assert {d.subtest: d.owner for d in written_list(0, 30, shared)} == {d.subtest: d.owner for d in shared}
    (line,) = written_list(0, 30, some)
    assert line.owner == "M10"


def test_a_test_down_to_few_differences_is_written_out_with_its_owner() -> None:
    (line,) = written_list(3, 30, written_list(3, 30, line_by_line=True))
    owned, moved = move([line], "out", [GRID])
    assert moved == 1

    written = written_list(13, 20, owned)

    assert [d.owner for d in written] == ["out"] * 20
    assert all(d.digest is None for d in written)
    assert [d.owner for d in written_list(0, 30, owned)] == ["out"]


def test_moving_by_an_outcome_leaves_a_test_with_one_line() -> None:
    (line,) = written_list(0, 30)

    assert move([line], "M10", outcome="subtests pass") == ([line], 0)
    assert move([line], "M10", [GRID])[1] == 1


def test_runs_whose_messages_alone_differ_do_not_make_a_test_with_one_line_flaky() -> None:
    runs = [[of_grid(0, 30, message)] for message in ("one", "other")]
    recorded = grid_in_chrome(0, 30)

    assert list_differences(runs, recorded, [])[0] == written_list(0, 30)
    assert list_differences([*runs, [of_grid(0, 29)]], recorded, [])[0] == [flaky(GRID)]
    each, _ = list_differences(runs, recorded, [], line_by_line=True)
    assert {(d.subtest, d.mitto) for d in each} == {(f"fails {number}", "FAIL: one") for number in range(30)}


def test_a_subtest_that_varies_in_chrome_changes_nothing_in_the_one_line_of_its_test() -> None:
    names = [subtest.name for subtest in of_grid(1, 30).subtests]
    passed = ChromeResult.of(RunResult(GRID, "OK", None, passing(*names)))
    failed = ChromeResult.of(RunResult(GRID, "OK", None, (Subtest(names[0], "FAIL", "no"), *passing(*names[1:]))))
    runs = [
        [of_grid(1, 30)],
        [RunResult(GRID, "OK", None, (Subtest(names[0], "FAIL", "no"), *of_grid(0, 30).subtests))],
    ]

    (line,), _ = list_differences(runs, {GRID: [passed, failed]}, [])

    assert (line.mitto, line.differing) == ("OK, 0 of 31 subtests pass", 30)


def test_a_test_whose_number_of_subtests_varies_in_chrome_keeps_a_line_for_each_difference() -> None:
    names = [subtest.name for subtest in of_grid(1, 30).subtests]
    recorded = [ChromeResult.of(RunResult(GRID, "OK", None, passing(*names, *more))) for more in ((), ("one more",))]
    runs = [[of_grid(1, 30)], [RunResult(GRID, "OK", None, (*passing("one more"), *of_grid(1, 30).subtests))]]

    written, _ = list_differences(runs, {GRID: recorded}, [])

    assert {(d.subtest, d.mitto) for d in written} == {(f"fails {number}", "FAIL: no") for number in range(30)}


def test_subtests_that_a_page_did_not_run_count_toward_the_one_line() -> None:
    result, recorded = of_grid(1, 1), grid_in_chrome(1, 40)[GRID]

    line = shortened(recorded, result, differences_of(recorded, result))

    assert line is not None
    assert (line.mitto, line.differing) == ("OK, 1 of 2 subtests pass", 40)


def test_a_run_agrees_with_the_one_line_of_a_test_whatever_its_messages() -> None:
    runner = FakeRunner({GRID: [of_grid(0, 30, "other")]})

    outcome = check([ListedTest(GRID, False, [])], grid_in_chrome(0, 30), written_list(0, 30), 1, runner)

    assert outcome
    assert outcome.found == written_list(0, 30)


def test_a_run_says_what_differs_now_in_a_test_with_one_line() -> None:
    listed = written_list(0, 30)
    now = RunResult(GRID, "OK", None, (*passing("fails 0", "fails 1"), *of_grid(0, 30).subtests[2:]))
    runner = FakeRunner({GRID: [now, now]})

    outcome = check([ListedTest(GRID, False, [])], grid_in_chrome(0, 30), listed, 1, runner)

    assert not outcome
    lines = str(outcome.changes).splitlines()
    assert lines[1] == GRID
    assert lines[2].startswith(
        "  In the list: Chrome OK, 30 of 30 subtests pass; mitto OK, 0 of 30 subtests pass; 30 subtests differ"
    )
    assert lines[3].startswith(
        "  Now:         Chrome OK, 30 of 30 subtests pass; mitto OK, 2 of 30 subtests pass; 28 subtests differ"
    )
    assert lines[4:7] == ["    fails 10", "      Chrome: PASS", "      mitto:  FAIL: no"]
    assert lines[-1] == "    and 18 more"


def test_a_run_says_what_is_left_of_a_test_with_one_line_that_few_differences_are_of() -> None:
    listed, recorded = written_list(1, 30), grid_in_chrome(1, 30)
    names = [subtest.name for subtest in of_grid(1, 30).subtests]
    fixed = RunResult(GRID, "OK", None, passing(*names))
    two_left = RunResult(GRID, "OK", None, (*passing(*names[:-2]), *of_grid(1, 30).subtests[-2:]))

    few = check([ListedTest(GRID, False, [])], recorded, listed, 1, FakeRunner({GRID: [two_left, two_left]}))
    none = check([ListedTest(GRID, False, [])], recorded, listed, 1, FakeRunner({GRID: [fixed, fixed]}))

    assert [d.subtest for d in few.changes.unlisted] == ["fails 28", "fails 29"]
    assert few.changes.gone == none.changes.gone == listed
    assert "  Now:         2 differences, few enough for a line each\n    fails 28" in str(few.changes)
    assert str(none.changes).endswith("\n  Now:         none")


def test_a_list_whose_line_has_a_digest_without_a_count_cannot_be_read() -> None:
    entry = {"test": GRID, "subtest": None, "chrome": "OK", "mitto": "OK", "digest": "0123456789abcdef"}

    with pytest.raises(DifferencesError, match="both `differing` and `digest`"):
        loads_differences(json.dumps([entry]))


# What a change of mitto does to the list


def test_an_update_changes_only_the_lines_of_tests_whose_result_changed_and_keeps_their_owner() -> None:
    other = "a/b.html"
    (line,) = written_list(3, 30)
    owned, _ = move([line], "out", [GRID])
    listed = [*owned, Difference(other, "a", "PASS", "FAIL: no")]
    recorded = {**grid_in_chrome(3, 30), other: [chrome(*passing("a"))]}
    now = RunResult(GRID, "OK", None, (*passing(*(f"passes {n}" for n in range(3))), *of_grid(0, 30).subtests[:25]))
    runner = FakeRunner({GRID: [now, now], other: [RunResult(other, "OK", None, (Subtest("a", "FAIL", "no"),))]})

    update = update_list([ListedTest(GRID, False, []), ListedTest(other, False, [])], recorded, listed, 1, runner)

    assert update
    assert list(update.changed) == [GRID]
    (grid,) = update.changed[GRID]
    assert (grid.mitto, grid.owner) == ("OK, 3 of 28 subtests pass", "out")
    assert sorted(update.written, key=lambda d: d.test) == [listed[1], grid]
    assert [test for test, _ in runner.seconds] == [GRID, other, GRID]


def test_an_update_drops_the_lines_of_a_test_that_matches_chrome_now_and_adds_those_of_one_that_no_longer_does() -> (
    None
):
    fixed, broken = "dom/a.html", "dom/b.html"
    recorded = {fixed: [chrome(*passing("a"))], broken: [chrome(*passing("a"))]}
    good, bad = (
        RunResult(test, "OK", None, result)
        for test, result in ((fixed, passing("a")), (broken, (Subtest("a", "FAIL", "no"),)))
    )
    tests = [ListedTest(fixed, False, []), ListedTest(broken, False, [])]

    update = update_list(
        tests,
        recorded,
        [Difference(fixed, "a", "PASS", "FAIL: no")],
        1,
        FakeRunner({fixed: [good] * 2, broken: [bad] * 2}),
    )

    assert update.changed == {fixed: [], broken: [Difference(broken, "a", "PASS", "FAIL: no")]}
    assert update.written == update.changed[broken]


def test_an_update_goes_by_the_result_that_two_runs_gave() -> None:
    recorded = {TEST: [chrome(*passing("a"))]}
    late, failed, other = (
        RunResult(TEST, "TIMEOUT"),
        RunResult(TEST, "OK", None, (Subtest("a", "FAIL", "no"),)),
        RunResult(TEST, "OK", None, (Subtest("a", "FAIL", "other"),)),
    )
    good = RunResult(TEST, "OK", None, passing("a"))

    def update(*results: RunResult) -> Update:
        return update_list([ListedTest(TEST, False, [])], recorded, [], 1, FakeRunner({TEST: list(results)}))

    assert update(late, failed, failed).written == [Difference(TEST, "a", "PASS", "FAIL: no")]
    agreed = update(late, good)
    assert (agreed.written, agreed.changed, agreed.varying) == ([], {}, [])
    varying = update(late, failed, other)
    assert (varying.written, varying.changed, varying.varying) == ([], {}, [TEST])
    assert not varying


def test_an_update_gives_a_test_its_full_timeout_once_it_no_longer_runs_out_of_time_as_listed() -> None:
    recorded = {TEST: [chrome(*passing("a"))]}
    listed = [Difference(TEST, None, "OK", "TIMEOUT")]
    good = RunResult(TEST, "OK", None, passing("a"))
    runner = FakeRunner({TEST: [good, good]})

    update = update_list([ListedTest(TEST, False, [])], recorded, listed, 1, runner)

    assert runner.seconds == [(TEST, SHORT_SECONDS), (TEST, 15.0)]
    assert update.written == []


def test_an_update_leaves_a_test_marked_flaky_and_those_it_did_not_run() -> None:
    listed = [Difference("dom/other.html", "a", "PASS", "FAIL: no"), flaky(TEST)]
    runner = FakeRunner({TEST: [RunResult(TEST, "TIMEOUT")]})

    update = update_list([ListedTest(TEST, False, [])], {TEST: [chrome(*passing("a"))]}, listed, 1, runner)

    assert (update.written, update.changed) == (listed, {})


def test_an_update_leaves_the_lines_of_a_test_that_chrome_has_no_result_for() -> None:
    listed = [Difference(TEST, "a", "PASS", "FAIL: no")]

    update = update_list([ListedTest(TEST, False, [])], {}, listed, 1, FakeRunner({TEST: [RunResult(TEST, "OK")]}))

    assert (update.written, update.changed, update.unrecorded) == (listed, {}, [TEST])
    assert not update


def test_an_update_says_which_tests_moved_away_from_chrome_and_how_each_owner_stands() -> None:
    away, closer = "encoding/a.html", GRID
    recorded = {away: [chrome(*passing("a", "b"))], **grid_in_chrome(3, 30)}
    before = written_list(3, 30)
    after = [Difference(away, "a", "PASS", "FAIL: no")]

    lines = change_report(recorded, before, after, {away: after, closer: []})

    assert lines == [
        "Tests that differ in more subtests than the list had (1):",
        "  encoding/a.html: 1, was 0",
        "",
        "Tests that changed: 2. Fewer subtests differ in 1 of them, as many in 0 and more in 1.",
        "",
        "| Owner | Differences | Tests | Subtests that differ |",
        "| --- | ---: | ---: | ---: |",
        "| #268 Encodings | 0 → 1 | 0 → 1 | 0 → 1 |",
        "| #729 Flexbox and grid | 1 → 0 | 1 → 0 | 30 → 0 |",
    ]


def test_the_pages_that_run_at_once_each_keep_an_http_cache_that_their_tests_share_in_turn() -> None:
    # Each Chrome of the recording keeps its profile's cache across its tests: the runner gives each test one of `jobs`
    # cache directories, which no other test has while it runs.
    lock = threading.Lock()
    in_use: set[Path] = set()
    seen: list[Path] = []

    def runner(server: WptServer, test: str, seconds: float, cache: Path | None) -> RunResult:
        assert cache is not None
        assert cache.is_dir()
        with lock:
            assert cache not in in_use
            in_use.add(cache)
            seen.append(cache)
        time.sleep(0.01)
        with lock:
            in_use.remove(cache)
        return RunResult(test, "OK")

    tests = [(f"a/{number}.html", 10.0) for number in range(12)]
    results = list(run_in_pages(WptServer(Path("results")), tests, 3, runner=runner))

    assert sorted(result.test for result in results) == sorted(test for test, _ in tests)
    assert len(set(seen)) == 3
    assert not any(cache.exists() for cache in seen)


def test_a_run_without_the_recordings_display_has_no_results(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(wpt_pages, "DISPLAY_FILE", tmp_path / "display.json")

    # A crash for each test would look like results, which `tools.wpt differences` writes into the list.
    with pytest.raises(FileNotFoundError):
        list(run_in_pages(WptServer(tmp_path), [("a/b.html", 10.0)], 1))


def test_a_character_that_the_console_lacks_is_printed_by_its_code(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    chrome, listed = tmp_path / "chrome.json", tmp_path / "differences.json"
    chrome.write_text(dumps_chrome_results([ChromeResult(TEST, "OK", None, 1)]), encoding="utf-8")
    difference = Difference(TEST, "caf\u00e9 \u05d0", "PASS", "FAIL: got \ud800", owner="#285")
    listed.write_text(dumps_differences([difference]), encoding="utf-8")
    monkeypatch.setattr(wpt_main, "CHROME_FILE", chrome)
    monkeypatch.setattr(wpt_main, "DIFFERENCES_FILE", listed)
    monkeypatch.setattr(sys, "argv", ["tools.wpt", "owner", "#285", "--list"])
    # The console of a Windows runner.
    written = io.BytesIO()
    console = io.TextIOWrapper(written, encoding="cp1252")
    monkeypatch.setattr(sys, "stdout", console)

    handler = signal.getsignal(signal.SIGTERM)
    try:
        assert wpt_main.main() == 0
    finally:
        signal.signal(signal.SIGTERM, handler)
    console.flush()
    first, last = written.getvalue().decode("cp1252").splitlines()
    assert first == f"{TEST}, caf\u00e9 \\u05d0: FAIL: got \\ud800"
    assert last == "#285 owns 1 difference in 1 test, 1 subtest."
