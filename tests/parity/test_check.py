"""Tests of loading Baselines and finding gaps. They need no native library: a stand-in makes the requests."""

from pathlib import Path
from typing import Any, cast

import pytest

from mitto._native import RequestError
from tests.parity.conftest import SAMPLE_RELEASE, ChangeBaseline, sample_form
from tools.capture import RecordingError
from tools.capture.recording import Json
from tools.parity import Baseline, BaselineError, Gap, find_gaps, fingerprint, load_baselines, mismatches

ALL_KINDS = ["navigation", "fetch", "script", "image"]


def identical_to_the_sample(baseline: Baseline) -> dict[str, Json]:
    """Record what the unchanged sample Baseline holds, so that there is no gap until a Baseline changes."""
    return fingerprint(sample_form("http2" if baseline.protocol == "h2" else "http1"), baseline.case)


def test_a_baseline_holds_its_connection_and_its_own_request(sample_baselines: Path) -> None:
    form = sample_form("http2")
    baseline = load_baselines(sample_baselines)[4]

    assert baseline.case == "navigation"
    assert baseline.fingerprint == {
        "format": form["format"],
        "protocol": "h2",
        "tls": form["tls"],
        "http2": form["http2"],
        "request": form["requests"]["navigation"],
    }


def test_a_recording_case_missing_from_a_recording_has_no_request() -> None:
    assert fingerprint({"protocol": "h2", "requests": {}}, "image") == {"protocol": "h2", "request": None}


def test_a_directory_without_baselines_has_none(tmp_path: Path) -> None:
    (tmp_path / "known_gaps.json").write_text("[]\n")

    assert load_baselines(tmp_path) == []


@pytest.mark.parametrize(
    ("text", "complaint"),
    [
        ("not json", "not JSON"),
        ("[]", "not a normal form"),
        ('{"requests": {"image": {}}}', "protocol"),
        ('{"protocol": "h2"}', "requests"),
        ('{"protocol": "h2", "requests": {}}', "requests"),
        ('{"protocol": "h2", "requests": {"no_such_case": {}}}', "unknown Recording Case"),
        ('{"protocol": "h2", "requests": {"plain_http_fetch": {}}}', "unknown Recording Case"),
    ],
)
def test_a_file_that_is_no_normal_form_is_refused(tmp_path: Path, text: str, complaint: str) -> None:
    release = tmp_path / "157"
    release.mkdir()
    (release / "http2.json").write_text(text)

    with pytest.raises(BaselineError, match=complaint):
        load_baselines(tmp_path)


def test_a_connection_gap_is_one_gap_per_recording_case(
    sample_baselines: Path, change_baseline: ChangeBaseline
) -> None:
    def change_version(form: dict[str, Any]) -> None:
        form["tls"]["legacy_version"] = "TLS 1.3"

    change_baseline("http1", change_version)

    assert find_gaps(load_baselines(sample_baselines), identical_to_the_sample) == [
        Gap(SAMPLE_RELEASE, kind, "http/1.1", "tls.legacy_version", "TLS 1.3", "TLS 1.2") for kind in ALL_KINDS
    ]


def test_each_baseline_is_recorded_with_its_own_chrome_release(sample_baselines: Path) -> None:
    older = sample_baselines / "155"
    older.mkdir()
    (older / "http2.json").write_text((sample_baselines / SAMPLE_RELEASE / "http2.json").read_text())
    recorded: list[str] = []

    def recorder(baseline: Baseline) -> dict[str, Json]:
        recorded.append(baseline.release)
        return baseline.fingerprint

    find_gaps(load_baselines(sample_baselines), recorder)

    assert recorded == ["155"] * 4 + [SAMPLE_RELEASE] * 8


def test_a_request_without_a_response_is_one_gap() -> None:
    def refused(baseline: Baseline) -> dict[str, Json]:
        raise RequestError(
            f"https://capture.localhost/{baseline.protocol}/{baseline.case}", -102, "GET", "ERR_CONNECTION_REFUSED"
        )

    baseline = Baseline("157", "fetch", "h3", {"protocol": "h3", "tls": {}})

    assert find_gaps([baseline], refused) == [Gap("157", "fetch", "h3", "response", "a response", "net error -102")]


@pytest.mark.parametrize(
    ("case", "field", "raised_in", "loads", "gaps"),
    [
        pytest.param("document_style", "later_frames", 0, 1, 0, id="never"),
        pytest.param("document_style", "priority.weight", 2, 3, 0, id="before-the-request-in-two-loads"),
        pytest.param("document_style", "later_frames", 2, 3, 0, id="in-two-loads"),
        pytest.param("document_style", "later_frames", 9, 5, 1, id="in-each-load"),
        # What no frame of the page decides is a gap at once, and so is any of a case that no Page makes.
        pytest.param("document_style", "flags", 9, 1, 1, id="another-field"),
        pytest.param("fetch", "later_frames", 9, 1, 1, id="not-through-a-page"),
    ],
)
def test_a_page_whose_frame_raised_an_image_is_loaded_again(
    case: str, field: str, raised_in: int, loads: int, gaps: int
) -> None:
    def fingerprint_with(value: Json) -> dict[str, Json]:
        for name in reversed(["request", *field.split(".")]):
            value = {name: value}
        return cast(dict[str, Json], value)

    baseline = Baseline("157", case, "h2", fingerprint_with(None))
    seen: list[str] = []

    def recorder(asked: Baseline) -> dict[str, Json]:
        seen.append(asked.case)
        return fingerprint_with("raised" if len(seen) <= raised_in else None)

    found = find_gaps([baseline], recorder)

    assert (len(seen), len(found)) == (loads, gaps)


def test_a_recording_with_no_single_normal_form_names_its_baseline() -> None:
    def unlike(_baseline: Baseline) -> dict[str, Json]:
        raise RecordingError("connections 1 and 2 carried requests but look different: http3.streams [] and []")

    baseline = Baseline("157", "document_style", "h3", {"protocol": "h3"})

    with pytest.raises(RecordingError, match="Chrome 157, document_style, h3: connections 1 and 2"):
        find_gaps([baseline], unlike)


def test_a_changed_baseline_is_a_mismatch_with_the_list_made_before_the_change(
    sample_baselines: Path, change_baseline: ChangeBaseline
) -> None:
    def change_flags(form: dict[str, Any]) -> None:
        form["requests"]["fetch"]["flags"] = ["END_HEADERS"]

    listed = find_gaps(load_baselines(sample_baselines), identical_to_the_sample)
    change_baseline("http2", change_flags)

    found = mismatches(find_gaps(load_baselines(sample_baselines), identical_to_the_sample), listed)

    assert [(gap.field, gap.baseline) for gap in found.unlisted] == [("request.flags", ["END_HEADERS"])]


def test_the_recording_cases_of_a_release_are_baselines_of_that_release(sample_baselines: Path) -> None:
    before = load_baselines(sample_baselines)
    cases = sample_baselines / SAMPLE_RELEASE / "cases"
    cases.mkdir()
    (cases / "http1.json").write_text('{"protocol": "http/1.1", "requests": {"cookie": {}}}')
    (cases / "http1.raw.json").write_text("{}")

    assert load_baselines(sample_baselines) == [
        Baseline(SAMPLE_RELEASE, "cookie", "http/1.1", {"protocol": "http/1.1", "request": {}}),
        *before,
    ]


def test_a_file_in_cases_cannot_hold_a_baseline_of_a_main_file(sample_baselines: Path) -> None:
    release = sample_baselines / SAMPLE_RELEASE
    (release / "cases").mkdir()
    (release / "cases" / "http2.json").write_text((release / "http2.json").read_text())

    with pytest.raises(BaselineError, match=r"cases.http2\.json"):
        load_baselines(sample_baselines)


def test_a_baseline_of_a_case_that_no_run_records_cannot_be_recorded() -> None:
    with pytest.raises(BaselineError, match="plain_http_fetch over h2"):
        find_gaps([Baseline("157", "plain_http_fetch", "h2", {})])
