"""Tests of replaying the Recording Cases. Tests that take the native_library fixture need a native library."""

from dataclasses import replace
from pathlib import Path
from types import TracebackType
from typing import Any, Self

import pytest

from mitto import RequestError, RequestKind, Session
from tools.capture import (
    CASES,
    CLICK_CASES,
    CLICK_RUNS,
    CROSS_SITE_HOST,
    DOCUMENT_CASES,
    DOCUMENT_RUNS,
    HTTP1,
    HTTP2,
    RUNS,
    STYLE_CASES,
    STYLE_CSS_MODULES_DONE_PATH,
    STYLE_IMAGES_AND_FONTS_DONE_PATH,
    STYLE_PAINT_WORKLETS_DONE_PATH,
    STYLE_RUNS,
    STYLE_START_PATH,
    CaptureServer,
    Case,
    Run,
    normal_form,
)
from tools.capture.http1 import Http1Request
from tools.capture.recording import ConnectionRecord, Json, Recording
from tools.parity import (
    BASELINES_DIRECTORY,
    KNOWN_GAPS_FILE_NAME,
    Baseline,
    Gap,
    find_gaps,
    load_baselines,
    loads_known_gaps,
    mismatches,
)
from tools.parity.check import as_recorded, record
from tools.parity.replay import REPLAYS, protocol_of, proxy_of, replay, run_of, session_settings, through_page

_RELEASE = "157"
_REFUSED: dict[str, Json] = {"refused": True}
_REFUSAL = "ERR_ALPN_NEGOTIATION_FAILED"
_RUNS_BY_NAME = {run.name: run for run in RUNS}
_CANCEL: Json = {"type": "RST_STREAM", "flags": [], "payload": "00000008"}
_WHERE_A_REQUEST_WENT = {":method", ":authority", ":scheme", ":path", "host"}
# The issue that makes a Page make each case of the style and clicks runs, or None for one that a Page makes: what a
# page's style asks for, a CSS module, an image whose priority layout decides, and a navigation that a person's click
# starts.
_NAMES_OF_STYLE = frozenset(case.name for case in STYLE_CASES)
_MADE_BY_A_PAGE_OF_M9: dict[str, int | None] = {
    **dict.fromkeys(
        (
            "style_background_image",
            "style_list_style_image",
            "style_border_image",
            "style_mask_image",
            "style_cursor_image",
            "style_content_image",
            "style_image_cross_site",
            "style_image_inline",
            "style_image_not_rendered",
            "style_font",
            "style_font_unused",
            "paint_worklet",
            "paint_worklet_import",
            "paint_worklet_cross_site",
        ),
        724,
    ),
    "css_module": None,
    "css_module_cross_site": None,
    "priority_image_in_viewport": 735,
    "priority_image_below": 735,
    "user_link": 739,
    "user_form": 739,
    "user_window_open": 739,
}


def _listed_gaps() -> list[Gap]:
    return loads_known_gaps((BASELINES_DIRECTORY / KNOWN_GAPS_FILE_NAME).read_text(encoding="utf-8"))


def _recording_of(*requests: Http1Request) -> Recording:
    connection = ConnectionRecord(1, None, None, None, None, (), requests, None)
    return Recording("capture.test", "capture.test:1", (connection,))


def _request(target: str, *headers: tuple[str, str]) -> Http1Request:
    return Http1Request("GET", target, "HTTP/1.1", headers)


class _FailingSession:
    """Stands in for a Session whose every request fails with one net error, and reaches no server."""

    error_name = _REFUSAL

    def __init__(self, **_settings: Any) -> None:
        pass

    def __enter__(self) -> Self:
        return self

    def __exit__(
        self, exc_type: type[BaseException] | None, exc: BaseException | None, traceback: TracebackType | None
    ) -> None:
        pass

    def request(self, method: str, url: str, **_options: Any) -> None:
        raise RequestError(url, -1, method, self.error_name)


def test_every_recording_case_has_a_replay() -> None:
    assert set(REPLAYS) == {case.name for case in (*CASES, *DOCUMENT_CASES, *STYLE_CASES, *CLICK_CASES)}


@pytest.mark.parametrize("run", [*RUNS, *DOCUMENT_RUNS, *STYLE_RUNS, *CLICK_RUNS], ids=lambda run: run.name)
def test_each_case_of_a_run_finds_the_run_by_its_name_and_protocol(run: Run) -> None:
    for case in run.cases:
        assert run_of(case.name, protocol_of(run.route)) is run


def test_a_case_that_no_page_makes_yet_waits_for_its_issue() -> None:
    waiting = {name: replay.made_by_a_page for name, replay in REPLAYS.items() if replay.made_by_a_page is not None}

    assert {case.name for case in (*STYLE_CASES, *CLICK_CASES)} == set(_MADE_BY_A_PAGE_OF_M9)
    of_m9 = {name: issue for name, issue in _MADE_BY_A_PAGE_OF_M9.items() if issue is not None}
    assert waiting == {"module_text": 291, **of_m9}


def test_the_replay_of_a_case_of_style_or_clicks_goes_through_a_page_of_its_run_until_its_part_ends() -> None:
    parts = {STYLE_IMAGES_AND_FONTS_DONE_PATH, STYLE_PAINT_WORKLETS_DONE_PATH, STYLE_CSS_MODULES_DONE_PATH}
    makers_of_each_part: dict[str | None, set[int | None]] = {}
    for run in (STYLE_RUNS[0], CLICK_RUNS[0]):
        for case in run.cases:
            steps = REPLAYS[case.name]
            assert steps.through_page, case.name
            assert steps.page is not None
            assert steps.page.startswith("/case/"), case.name
            # A Page of the first style page stays until the page says the case's part is done; that of the images'
            # page until the run's last request, and so does that of the window a click opens.
            if steps.page == STYLE_START_PATH:
                assert steps.until in parts, case.name
                makers_of_each_part.setdefault(steps.until, set()).add(steps.made_by_a_page)
            elif run is STYLE_RUNS[0] or case.name == "user_window_open":
                assert steps.until == run.done_path, case.name
    # So that each issue can clear its marks whether or not the others have.
    assert makers_of_each_part == {
        STYLE_IMAGES_AND_FONTS_DONE_PATH: {724},
        STYLE_PAINT_WORKLETS_DONE_PATH: {724},
        STYLE_CSS_MODULES_DONE_PATH: {None},
    }
    assert {name for name, steps in REPLAYS.items() if name in _NAMES_OF_STYLE and steps.host == CROSS_SITE_HOST} == {
        "style_image_cross_site",
        "paint_worklet_cross_site",
        "css_module_cross_site",
    }
    # Only the clicks click as a user does, each on the page it opens at, and the window it opens is a navigation that
    # leaves the Page's own document where it is.
    assert {name for name, steps in REPLAYS.items() if steps.clicks_as_user} == {case.name for case in CLICK_CASES}
    assert all(REPLAYS[case.name].kind is RequestKind.NAVIGATION for case in CLICK_CASES)
    assert REPLAYS["user_form"].method == "POST"


def test_a_page_replays_its_navigations_traversal_forms_workers_requests_and_what_its_markup_asks_for() -> None:
    through = {name for name, replay in REPLAYS.items() if replay.through_page and name not in _MADE_BY_A_PAGE_OF_M9}
    # The forms that the page's script submits into frames, with no user activation, as a Page's does.
    iframe_forms = {"iframe_form_urlencoded", "iframe_form_multipart", "iframe_form_text", "iframe_form_cross_site"}
    # The favicon is the browser's, after the document's load event, and the prefetches, the text tracks' preloads and
    # the stale revalidations come from what the document's script adds then.
    after_load = {"favicon", "prefetch", "prefetch_cross_site", "preload_track", "preload_track_cross_site"}
    after_load |= {"stale_revalidation_script", "stale_revalidation_image"}
    markup = {case.name for case in DOCUMENT_CASES if case.name.startswith("document_") or case.name in after_load}

    assert through == {
        "navigation_location",
        "navigation_click",
        "navigation_meta_refresh",
        "redirect_location_1",
        "redirect_location_2",
        "navigation_history_back",
        "worker_import_scripts",
        "worker_fetch",
        "worker_blob_fetch",
        "xhr_get_sync",
        "xhr_post_text_sync",
        "xslt_import",
        "xslt_include",
        "xslt_document",
        "xslt_processing_instruction",
        "ping",
        "ping_cross_site",
        "event_source",
        "event_source_cross_site",
        "event_source_reconnect",
        "event_source_credentials",
        "worker_event_source",
        "svg_fe_image",
        "svg_use",
        "frame_script",
        "frame_image",
        "frame_fetch",
        "frame_nested_fetch",
        *iframe_forms,
        *markup,
    }


def test_a_page_that_waits_for_its_last_request_waits_for_the_end_of_it_too() -> None:
    """The server has a request before the Page has its answer. Closing the Page then cancels it, which over HTTP/3 opens
    the QPACK decoder stream that Chrome's run never opened. An XML document loads only once its style sheet has come, so
    opening the Page has waited for that one."""
    closes_too_soon = [
        name for name, steps in REPLAYS.items() if steps.until is not None and not (steps.settles or steps.shows_next)
    ]

    assert closes_too_soon == ["xslt_processing_instruction"]


def test_a_case_that_carries_a_header_counts_any_request_to_its_path_when_none_has_it() -> None:
    case = Case("cookie", "/case/cookie", "cookie")

    found = as_recorded(case, _recording_of(_request("/case/cookie")))

    assert found.carries is None
    assert found.matches(_request("/case/cookie"))
    assert (
        as_recorded(case, _recording_of(_request("/case/cookie"), _request("/case/cookie", ("Cookie", "mitto=1"))))
        is case
    )


def test_a_case_whose_path_another_case_holds_is_missing_when_its_request_never_went() -> None:
    preflight = Case("preflight", "/case/post", "access-control-request-method")
    post = Case("post", "/case/post", "content-type")
    recording = _recording_of(_request("/case/post", ("Content-Type", "application/json")))

    assert as_recorded(preflight, recording, [preflight, post]) is preflight
    assert as_recorded(post, recording, [preflight, post]) is post


@pytest.mark.parametrize("run", RUNS, ids=lambda run: run.name)
def test_a_replay_goes_through_a_proxy_and_is_told_how_to_find_names_as_the_chrome_of_its_run_was(run: Run) -> None:
    with CaptureServer() as server:
        flags = server.chrome_flags(run)
        proxy = proxy_of(server, run)
        rules = session_settings(server, run).get("host_resolver_rules")

    assert (f"--proxy-server={proxy}" in flags) == (proxy is not None)
    assert (f"--host-resolver-rules={rules}" in flags) == bool(rules)


def test_a_refusal_is_a_gap_when_the_baseline_has_a_request(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr("tools.parity.check.Session", _FailingSession)
    baseline = Baseline(_RELEASE, "fetch_post_stream", HTTP2, {"protocol": HTTP2, "request": {"headers": []}})

    assert find_gaps([baseline]) == [
        Gap(_RELEASE, "fetch_post_stream", HTTP2, "response", "a response", "net error -1")
    ]


def test_another_error_is_a_gap_when_the_baseline_has_a_refusal(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr("tools.parity.check.Session", _FailingSession)
    monkeypatch.setattr(_FailingSession, "error_name", "ERR_CONNECTION_REFUSED")
    baseline = Baseline(_RELEASE, "fetch_post_stream", HTTP1, {"protocol": HTTP1, "request": _REFUSED})

    assert find_gaps([baseline]) == [
        Gap(_RELEASE, "fetch_post_stream", HTTP1, "response", "a response", "net error -1")
    ]


@pytest.mark.usefixtures("native_library")
def test_a_stream_that_goes_over_http1_is_not_taken_for_a_refusal(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setitem(REPLAYS, "fetch_post_stream", replace(REPLAYS["fetch_post_stream"], body={"data": b"bytes"}))
    baseline = Baseline(_RELEASE, "fetch_post_stream", HTTP1, {"protocol": HTTP1, "tls": {}, "request": _REFUSED})

    assert record(baseline)["request"] != _REFUSED


def test_no_known_gap_says_that_a_replay_went_somewhere_else() -> None:
    """A gap in these lines would mean the replay is wrong, and that what it shows is not about the native core."""
    for gap in _listed_gaps():
        assert gap.field not in {"protocol", "response"}, gap
        name = gap.field.removeprefix("request.headers.")
        assert name.lower() not in _WHERE_A_REQUEST_WENT, gap
        assert gap.field != "request.request_line" or gap.baseline is None, gap


@pytest.mark.usefixtures("native_library")
def test_a_cache_in_a_directory_changes_nothing_that_any_case_sends(monkeypatch: pytest.MonkeyPatch) -> None:
    """Every Chrome behind the Baselines had one, and a Session by default has none, so both have to compare alike.

    The cases that a Page makes are left out, as they need the Page program, which their own check has.
    """

    def needs_cache(_case: str) -> bool:
        return True

    monkeypatch.setattr("tools.parity.check.needs_cache", needs_cache)
    baselines = [
        baseline
        for baseline in load_baselines(BASELINES_DIRECTORY)
        if baseline.release == _RELEASE and not through_page(baseline.case)
    ]
    listed = [gap for gap in _listed_gaps() if gap.release == _RELEASE and not through_page(gap.case)]

    assert not mismatches(find_gaps(baselines), listed)


def _frames_after_a_revalidation(cache: Path | str) -> Json:
    run = run_of("revalidation", HTTP2)
    assert run is not None
    with CaptureServer() as server, Session(cache=cache, _settings=session_settings(server, run)) as session:
        replay(session, server, run, "revalidation")
    requests = normal_form(server.recording(run.route, host=run.host), run.cases)["requests"]
    assert isinstance(requests, dict)
    request = requests["revalidation"]
    assert isinstance(request, dict)
    return request.get("later_frames")


@pytest.mark.usefixtures("native_library")
def test_a_cache_in_memory_cancels_the_stream_of_a_304() -> None:
    """docs/parity.md says so. A response can get there first, which ends the stream with nothing to cancel."""
    assert any(_frames_after_a_revalidation("memory") == [_CANCEL] for _ in range(5))
