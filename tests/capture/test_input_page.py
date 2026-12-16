"""Tests of the page of the Recording Cases of input, as the capture server serves it."""

import json
import re

import pytest

from tests.capture.clients import connect, http1_exchange
from tools.capture import CaptureServer
from tools.capture.cases import CASE_HOST
from tools.capture.input_page import (
    CALIBRATION,
    INPUT_CASES,
    INPUT_DONE_PATHS,
    LISTENER_PATH,
    is_input_target,
    posted_body,
    read_posted,
)
from tools.capture.recording import SCRIPT

_TIMEOUT_SECONDS = 10.0
_ELEMENTS = ("target", "inner", "button", "text", "drag", "drop", "field", "edit")


def test_every_case_has_its_own_page_on_the_script_route() -> None:
    names = [case.name for case in (*INPUT_CASES, CALIBRATION)]
    assert len(set(names)) == len(names)
    assert {case.route for case in INPUT_CASES} == {SCRIPT}
    assert {case.host for case in INPUT_CASES} == {CASE_HOST}
    assert all(is_input_target(case.start_path) for case in INPUT_CASES)
    assert not is_input_target("/script/page")
    assert len(INPUT_DONE_PATHS) == 2 * len(names)


def test_the_page_runs_the_listener_and_takes_what_it_posts() -> None:
    case = INPUT_CASES[1]
    ready = json.dumps({"devicePixelRatio": 2}).encode()
    record = json.dumps({"format": 1, "path": case.start_path, "before": [], "events": [], "end": {}}).encode()
    with CaptureServer() as server:
        authority = server.authority(SCRIPT, host=CASE_HOST)
        with connect(server.port(SCRIPT), host=CASE_HOST) as sock:
            assert sock.selected_alpn_protocol() == "http/1.1"
            page = http1_exchange(sock, "GET", case.start_path, authority=authority)
            posted = [
                http1_exchange(sock, "POST", path, authority=authority, body=body)
                for path, body in ((case.ready_path, ready), (case.record_path, record))
            ]
            missing = http1_exchange(sock, "GET", "/input/nothing", authority=authority)
        assert server.wait_for_page(SCRIPT, _TIMEOUT_SECONDS, done_path=case.ready_path)
        assert server.wait_for_page(SCRIPT, _TIMEOUT_SECONDS, done_path=case.record_path)
        recording = server.recording(SCRIPT, host=CASE_HOST)

    text = page.body.decode()
    assert (page.status, page.headers["content-type"], page.headers["cache-control"]) == (
        200,
        "text/html; charset=utf-8",
        "no-store",
    )
    assert text.count("</script>") == 1
    assert LISTENER_PATH.read_text(encoding="utf-8").replace("</", "<\\/") in text
    assert re.findall(r'id="(\w+)"', text) == list(_ELEMENTS)
    assert [answer.status for answer in posted] == [200, 200]
    assert missing.status == 404
    assert posted_body(recording, case.ready_path) == ready
    assert read_posted(posted_body(recording, case.record_path) or b"") == json.loads(record)
    assert posted_body(recording, CALIBRATION.ready_path) is None


def test_a_post_that_is_no_object_is_refused() -> None:
    with pytest.raises(ValueError, match="no JSON object"):
        read_posted(b"[1]")
