"""The capture kit against a real Chrome. It only runs where MITTO_CHROME names a Chrome executable.

Chrome runs headless, so this needs no display and takes no one's screen. It starts from a new user data directory
every time, and it reaches nothing but the capture server's pages.
"""

import functools
import json
import os
import subprocess
import tempfile
from pathlib import Path
from typing import cast

import pytest

from tests.capture.test_script_normal_form import getters_of
from tools.capture import (
    CLICK_CASES,
    CLICK_RUNS,
    DOCUMENT_RUNS,
    HTTP1,
    HTTP2,
    HTTP3,
    RECORDING_RUNS,
    RESUMPTION_RUNS,
    STYLE_RUNS,
    CaptureServer,
    Recording,
    Run,
    normal_form,
)
from tools.capture.devtools import PageClicker
from tools.capture.http1 import Http1Request
from tools.capture.probe import RecordValue, dumps_record, read_record
from tools.capture.recording import Json
from tools.capture.script_normal_form import machine_values, script_normal_form
from tools.capture.script_page import DEDICATED_WORKER, SCRIPT_RUNS, ScriptRun

_CHROME_ENV_VAR = "MITTO_CHROME"
_PAGE_TIMEOUT_SECONDS = 60.0
_EXIT_TIMEOUT_SECONDS = 10.0
_RUNS_BY_NAME = {run.name: run for run in RECORDING_RUNS}
_TLS_RUNS = ("cases/http1", "cases/http2", "cases/http3")
_CLIENT_HINTS_RUNS = ("cases/client_hints_http1", "cases/client_hints_http2", "cases/client_hints_http3")
_PROXY_RUNS = ("cases/proxy_http1", "cases/proxy_http2")
_DOCUMENT_RUNS = tuple(run.name for run in DOCUMENT_RUNS)
_STYLE_RUNS = tuple(run.name for run in STYLE_RUNS)
_CLICK_RUNS = tuple(run.name for run in CLICK_RUNS)
_PROTOCOLS = {
    "http1": "http/1.1",
    "http2": "h2",
    "http3": "h3",
    "cases/http1": "http/1.1",
    "cases/http2": "h2",
    "cases/http3": "h3",
    "cases/plain_http": "http/1.1",
    "cases/proxy_http1": "http/1.1",
    "cases/proxy_http2": "h2",
    "cases/client_hints_http1": "http/1.1",
    "cases/client_hints_http2": "h2",
    "cases/client_hints_http3": "h3",
    "cases/client_hints_plain_http": "http/1.1",
    "documents/http1": "http/1.1",
    "documents/http2": "h2",
    "documents/http3": "h3",
    "style/http1": "http/1.1",
    "style/http2": "h2",
    "style/http3": "h3",
    "clicks/http1": "http/1.1",
    "clicks/http2": "h2",
    "clicks/http3": "h3",
}
_NAVIGATE = ("navigate", "document")
_CORS = ("cors", "empty")
_SITE_MODE_AND_DESTINATION = {
    "navigation_link_same_origin": ("same-origin", *_NAVIGATE),
    "navigation_link_same_site": ("same-site", *_NAVIGATE),
    "navigation_link_cross_site": ("cross-site", *_NAVIGATE),
    "navigation_form_urlencoded": ("same-origin", *_NAVIGATE),
    "navigation_form_multipart": ("same-origin", *_NAVIGATE),
    "fetch_get_same_site": ("same-site", *_CORS),
    "fetch_get_cross_site": ("cross-site", *_CORS),
    "fetch_post_text_same_origin": ("same-origin", *_CORS),
    "fetch_post_text_cross_site": ("cross-site", *_CORS),
    "fetch_post_json_same_origin": ("same-origin", *_CORS),
    "script_same_site": ("same-site", "no-cors", "script"),
    "script_cross_site": ("cross-site", "no-cors", "script"),
    "image_same_site": ("same-site", "no-cors", "image"),
    "image_cross_site": ("cross-site", "no-cors", "image"),
    "cookie": ("same-origin", *_CORS),
    "revalidation": ("same-origin", *_CORS),
    "redirect_navigation_1": ("same-origin", *_NAVIGATE),
    "redirect_navigation_2": ("same-site", *_NAVIGATE),
    "redirect_navigation_3": ("cross-site", *_NAVIGATE),
    # Once a chain has been cross-site, it stays that, also on its way back.
    "redirect_navigation_4": ("cross-site", *_NAVIGATE),
    "redirect_fetch_1": ("same-origin", *_CORS),
    "redirect_fetch_2": ("same-site", *_CORS),
    "redirect_fetch_3": ("cross-site", *_CORS),
    "redirect_fetch_4": ("cross-site", *_CORS),
}
_NO_CORS_SCRIPT = ("no-cors", "script")
_NO_CORS_STYLE = ("no-cors", "style")
_NO_CORS_IMAGE = ("no-cors", "image")
_CORS_FONT = ("cors", "font")
_MODULE_SCRIPT = ("cors", "script")
_WORKER = ("same-origin", "worker")
_BEACON = ("no-cors", "empty")
_FRAME = ("navigate", "iframe")
_FRAMESET = ("navigate", "frame")
_XSLT = ("same-origin", "xslt")
_DOCUMENT_SITE_MODE_AND_DESTINATION = {
    "style": ("same-origin", *_NO_CORS_STYLE),
    "style_import": ("same-origin", *_NO_CORS_STYLE),
    "style_cross_site": ("cross-site", *_NO_CORS_STYLE),
    "font": ("same-origin", *_CORS_FONT),
    "font_cross_site": ("cross-site", *_CORS_FONT),
    "module": ("same-origin", *_MODULE_SCRIPT),
    "module_static_import": ("same-origin", *_MODULE_SCRIPT),
    "module_dynamic_import": ("same-origin", *_MODULE_SCRIPT),
    "module_cross_site": ("cross-site", *_MODULE_SCRIPT),
    "module_json": ("same-origin", "cors", "json"),
    "module_text": ("same-origin", "cors", "text"),
    "svg_fe_image": ("same-origin", "no-cors", "image"),
    "svg_use": ("same-origin", "same-origin", "image"),
    "xhr_get": ("same-origin", *_CORS),
    "xhr_get_cross_site": ("cross-site", *_CORS),
    "xhr_post_text": ("same-origin", *_CORS),
    "xhr_get_sync": ("same-origin", *_CORS),
    "xhr_post_text_sync": ("same-origin", *_CORS),
    "xslt_import": ("same-origin", *_XSLT),
    "xslt_include": ("same-origin", *_XSLT),
    "xslt_document": ("same-origin", "same-origin", "empty"),
    "worker": ("same-origin", *_WORKER),
    "worker_import_scripts": ("same-origin", *_NO_CORS_SCRIPT),
    "worker_fetch": ("same-origin", *_CORS),
    "worker_module": ("same-origin", *_WORKER),
    "worker_blob_fetch": ("same-origin", *_CORS),
    "worker_event_source": ("same-origin", *_CORS),
    "beacon_text": ("same-origin", *_BEACON),
    "beacon_blob": ("same-origin", *_BEACON),
    "beacon_form_data": ("same-origin", *_BEACON),
    "beacon_text_cross_site": ("cross-site", *_BEACON),
    "fetch_later": ("same-origin", *_CORS),
    "preflight": ("cross-site", *_CORS),
    "fetch_post_json_cross_site": ("cross-site", *_CORS),
    "fetch_credentials_omit": ("same-site", *_CORS),
    "fetch_credentials_same_origin": ("same-site", *_CORS),
    "fetch_credentials_include": ("same-site", *_CORS),
    "fetch_no_cors": ("cross-site", "no-cors", "empty"),
    "event_source": ("same-origin", *_CORS),
    "event_source_cross_site": ("cross-site", *_CORS),
    "event_source_reconnect": ("cross-site", *_CORS),
    "event_source_credentials": ("same-site", *_CORS),
    "navigation_location": ("same-origin", *_NAVIGATE),
    "navigation_click": ("same-origin", *_NAVIGATE),
    "ping": ("same-origin", *_BEACON),
    "ping_cross_site": ("cross-site", *_BEACON),
    "navigation_meta_refresh": ("same-origin", *_NAVIGATE),
    "redirect_location_1": ("same-origin", *_NAVIGATE),
    "redirect_location_2": ("cross-site", *_NAVIGATE),
    "frame_same_origin": ("same-origin", *_FRAME),
    "frame_same_site": ("same-site", *_FRAME),
    "frame_cross_site": ("cross-site", *_FRAME),
    "frame_frameset": ("same-origin", *_FRAMESET),
    "frame_frameset_cross_site": ("cross-site", *_FRAMESET),
    "frame_frameset_form": ("same-origin", *_FRAMESET),
    # From the frame of the other site, to that site.
    "frame_script": ("same-origin", *_NO_CORS_SCRIPT),
    "frame_image": ("same-origin", *_NO_CORS_IMAGE),
    "frame_fetch": ("same-origin", *_CORS),
    # The page's origin again, which the frame of the other site asks for.
    "frame_nested": ("cross-site", *_FRAME),
    "frame_nested_fetch": ("same-origin", *_CORS),
    "xslt_processing_instruction": ("same-origin", *_XSLT),
    "document_style": ("same-origin", *_NO_CORS_STYLE),
    "document_preload_style": ("same-origin", *_NO_CORS_STYLE),
    "document_preload_script": ("same-origin", *_NO_CORS_SCRIPT),
    "document_preload_image": ("same-origin", *_NO_CORS_IMAGE),
    "document_preload_font": ("same-origin", *_CORS_FONT),
    "document_script": ("same-origin", *_NO_CORS_SCRIPT),
    "document_image_small": ("same-origin", *_NO_CORS_IMAGE),
    "document_image": ("same-origin", *_NO_CORS_IMAGE),
    "document_style_body": ("same-origin", *_NO_CORS_STYLE),
    "document_script_deferred": ("same-origin", *_NO_CORS_SCRIPT),
    "prefetch": ("same-origin", "no-cors", "empty"),
    "prefetch_cross_site": ("cross-site", "no-cors", "empty"),
    "preload_track": ("same-origin", "no-cors", "track"),
    "preload_track_cross_site": ("cross-site", "cors", "track"),
    "stale_revalidation_script": ("same-origin", "no-cors", "script"),
    "stale_revalidation_image": ("same-origin", "no-cors", "image"),
    "navigation_form_get": ("same-origin", *_NAVIGATE),
    "navigation_form_text": ("same-origin", *_NAVIGATE),
    "navigation_form_cross_site": ("cross-site", *_NAVIGATE),
    # The page it goes back to was reached from a page of the other site, and the traversal keeps that Initiator.
    "navigation_history_back": ("cross-site", *_NAVIGATE),
}
_CLICKED = {"navigation_form_get", "navigation_form_text", "navigation_form_cross_site"}
"""The navigations of the document runs that a user starts. The page starts the others, with no user activation."""
_PAINT_WORKLET = ("cors", "paintworklet")
_CSS_MODULE = ("cors", "style")
_STYLE_SITE_MODE_AND_DESTINATION = {
    "style_background_image": ("same-origin", *_NO_CORS_IMAGE),
    "style_list_style_image": ("same-origin", *_NO_CORS_IMAGE),
    "style_border_image": ("same-origin", *_NO_CORS_IMAGE),
    "style_mask_image": ("same-origin", "cors", "image"),
    "style_cursor_image": ("same-origin", *_NO_CORS_IMAGE),
    "style_content_image": ("same-origin", *_NO_CORS_IMAGE),
    "style_image_cross_site": ("cross-site", *_NO_CORS_IMAGE),
    "style_image_inline": ("same-origin", *_NO_CORS_IMAGE),
    "style_font": ("same-origin", *_CORS_FONT),
    "paint_worklet": ("same-origin", *_PAINT_WORKLET),
    "paint_worklet_import": ("same-origin", *_PAINT_WORKLET),
    "paint_worklet_cross_site": ("cross-site", *_PAINT_WORKLET),
    "css_module": ("same-origin", *_CSS_MODULE),
    "css_module_cross_site": ("cross-site", *_CSS_MODULE),
    "priority_image_in_viewport": ("same-origin", *_NO_CORS_IMAGE),
    "priority_image_below": ("same-origin", *_NO_CORS_IMAGE),
}

# The images of the first style page: those that its sheet names for elements of its own origin, and the others.
_STYLE_SHEET_IMAGES = (
    "style_background_image",
    "style_list_style_image",
    "style_border_image",
    "style_mask_image",
    "style_cursor_image",
    "style_content_image",
)
_STYLE_IMAGES = (*_STYLE_SHEET_IMAGES, "style_image_cross_site", "style_image_inline")


@pytest.fixture(scope="module")
def chrome() -> str:
    path = os.environ.get(_CHROME_ENV_VAR)
    if not path:
        pytest.skip(f"set {_CHROME_ENV_VAR} to a Chrome executable to run this test")
    return path


def go_through(chrome: str, run: Run, *, tickets: bool = False) -> Recording:
    """Take a Chrome with a fresh user data directory through a run, and return what it sent."""
    with (
        CaptureServer(tickets=tickets) as server,
        tempfile.TemporaryDirectory(prefix="mitto-capture-", ignore_cleanup_errors=True) as user_data,
    ):
        process = subprocess.Popen(
            [
                chrome,
                "--headless=new",
                f"--user-data-dir={user_data}",
                "--remote-debugging-port=0",
                *server.chrome_flags(run),
                "--no-first-run",
                "--no-default-browser-check",
                server.start_url(run),
            ],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            with PageClicker(Path(user_data)):
                assert server.wait_for_page(run.route, _PAGE_TIMEOUT_SECONDS, done_path=run.done_path), (
                    f"{run.name} did not finish"
                )
        finally:
            process.terminate()
            try:
                process.wait(_EXIT_TIMEOUT_SECONDS)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        return server.recording(run.route, host=run.host)


def record(chrome: str, run: Run) -> dict[str, Json]:
    """Take a Chrome with a fresh user data directory through a run, and return the normal form of what it sent."""
    return normal_form(go_through(chrome, run), run.cases, run.ordered)


@functools.cache
def recorded(chrome: str, name: str) -> dict[str, Json]:
    """Return one recording of a run, so that the tests that only read it share it."""
    return record(chrome, _RUNS_BY_NAME[name])


def request_of(form: dict[str, Json], case: str) -> dict[str, Json]:
    requests = form["requests"]
    assert isinstance(requests, dict)
    request = requests[case]
    assert isinstance(request, dict)
    return request


def headers_of(form: dict[str, Json], case: str) -> dict[str, str]:
    """Return a request's headers with their names in lower case, the same over every protocol."""
    lines = request_of(form, case)["headers"]
    assert isinstance(lines, list)
    pairs = (str(line).lstrip(":").partition(": ") for line in lines)
    return {name.lower(): value for name, _, value in pairs}


@pytest.mark.parametrize("name", [run.name for run in RECORDING_RUNS])
def test_two_recordings_have_the_same_normal_form(chrome: str, name: str) -> None:
    run = _RUNS_BY_NAME[name]

    first = recorded(chrome, name)
    second = record(chrome, run)

    assert json.dumps(first, indent=2) == json.dumps(second, indent=2)
    assert first["protocol"] == _PROTOCOLS[name]
    requests = first["requests"]
    assert isinstance(requests, dict)
    assert list(requests) == [case.name for case in run.cases]


@pytest.mark.parametrize("name", _TLS_RUNS)
@pytest.mark.parametrize(("case", "expected"), _SITE_MODE_AND_DESTINATION.items())
def test_each_case_is_what_it_says_it_is(chrome: str, name: str, case: str, expected: tuple[str, str, str]) -> None:
    headers = headers_of(recorded(chrome, name), case)

    assert (headers["sec-fetch-site"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == expected
    # The clicks have to count as the user's, as a person's do.
    assert ("sec-fetch-user" in headers) == (expected[1] == "navigate")


@pytest.mark.parametrize("name", _TLS_RUNS)
def test_real_chrome_sends_what_the_cases_carry(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    assert request_of(form, "navigation_form_urlencoded")["body"] == "name=mitto&a+b%26c=d+e%26f%2Bg"
    assert headers_of(form, "navigation_form_urlencoded")["content-type"] == "application/x-www-form-urlencoded"
    assert headers_of(form, "navigation_form_multipart")["content-type"] == (
        "multipart/form-data; boundary=----WebKitFormBoundary<random>"
    )
    multipart = request_of(form, "navigation_form_multipart")["body"]
    assert isinstance(multipart, str)
    assert multipart.startswith("------WebKitFormBoundary<random>\r\n")
    assert 'name="a %22b%22"' in multipart
    assert 'filename="file %22name%22.txt"' in multipart
    assert request_of(form, "fetch_post_text_same_origin")["body"] == "text body"
    assert request_of(form, "fetch_post_text_cross_site")["body"] == "text body"
    assert headers_of(form, "fetch_post_text_cross_site")["origin"] == "<origin>"
    assert headers_of(form, "fetch_post_text_cross_site")["authority" if name != "cases/http1" else "host"] == (
        "<cross-site-authority>"
    )
    assert request_of(form, "fetch_post_json_same_origin")["body"] == '{"json":"body"}'
    assert headers_of(form, "cookie")["cookie"] == "mitto=1"
    assert headers_of(form, "revalidation")["if-none-match"] == '"mitto"'
    assert headers_of(form, "navigation_link_cross_site")["referer"] == "<same-site-origin>/"
    assert "origin" not in headers_of(form, "redirect_fetch_1")
    assert headers_of(form, "redirect_fetch_2")["origin"] == "<origin>"
    assert headers_of(form, "redirect_fetch_3")["origin"] == "null"


@pytest.mark.parametrize(("name", "protocol"), [("cases/http1", HTTP1), ("cases/http2", HTTP2), ("cases/http3", HTTP3)])
def test_chrome_sends_a_stream_body_only_above_http1(chrome: str, name: str, protocol: str) -> None:
    request = request_of(recorded(chrome, name), "fetch_post_stream")

    if protocol == HTTP1:
        assert request == {"refused": True}
    else:
        assert request["body"] == "stream body"


def test_plain_http_to_a_host_that_is_not_local_is_not_potentially_trustworthy(chrome: str) -> None:
    form = recorded(chrome, "cases/plain_http")

    assert "tls" not in form
    for case in ("plain_http_navigation", "plain_http_fetch", "plain_http_script", "plain_http_image"):
        headers = headers_of(form, case)
        assert headers["accept-encoding"] == "gzip, deflate"
        assert not [name for name in headers if name.startswith(("sec-ch-", "sec-fetch-"))]


@pytest.mark.parametrize("name", _PROXY_RUNS)
def test_https_through_a_proxy_starts_with_connect(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    connect = request_of(form, "proxy_connect")
    assert connect["request_line"] == "CONNECT <authority> HTTP/1.1"
    headers = headers_of(form, "proxy_connect")
    assert list(headers) == ["host", "proxy-connection", "user-agent"]
    assert headers["host"] == "<authority>"
    assert headers_of(form, "proxy_navigation")["sec-fetch-site"] == "none"
    assert "tls" in form


def method_and_target(form: dict[str, Json], case: str) -> tuple[str, str]:
    """Return a request's method and target, the same over every protocol."""
    request_line = request_of(form, case).get("request_line")
    if isinstance(request_line, str):
        method, target, _ = request_line.split(" ")
        return method, target
    headers = headers_of(form, case)
    return headers["method"], headers["path"]


@pytest.mark.parametrize("name", _DOCUMENT_RUNS)
@pytest.mark.parametrize(("case", "expected"), _DOCUMENT_SITE_MODE_AND_DESTINATION.items())
def test_each_document_case_is_what_it_says_it_is(
    chrome: str, name: str, case: str, expected: tuple[str, str, str]
) -> None:
    form = recorded(chrome, name)
    if case == "module_text" and request_of(form, case) == {"refused": True}:
        # Chrome 155 has no text modules, and its import() rejects before any request.
        pytest.skip("this Chrome has no text modules")
    headers = headers_of(form, case)

    assert (headers["sec-fetch-site"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == expected
    # Only a person's click counts as the user's, and what a page starts by itself does not.
    assert ("sec-fetch-user" in headers) == (case in _CLICKED)


@pytest.mark.parametrize("name", _DOCUMENT_RUNS)
def test_real_chrome_sends_what_the_document_cases_carry(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    for case in ("xhr_post_text", "xhr_post_text_sync", "beacon_text", "beacon_text_cross_site"):
        assert method_and_target(form, case)[0] == "POST", case
        assert request_of(form, case)["body"] == "text body", case
        assert headers_of(form, case)["content-type"] == "text/plain;charset=UTF-8", case
    assert request_of(form, "beacon_blob")["body"] == "blob body"
    assert "content-type" not in headers_of(form, "beacon_blob")
    assert headers_of(form, "beacon_form_data")["content-type"] == (
        "multipart/form-data; boundary=----WebKitFormBoundary<random>"
    )
    assert 'name="name"\r\n\r\nmitto\r\n' in str(request_of(form, "beacon_form_data")["body"])
    assert method_and_target(form, "preflight")[0] == "OPTIONS"
    assert "body" not in request_of(form, "preflight")
    assert headers_of(form, "preflight")["access-control-request-method"] == "POST"
    assert headers_of(form, "preflight")["access-control-request-headers"] == "content-type"
    assert method_and_target(form, "fetch_post_json_cross_site")[0] == "POST"
    assert request_of(form, "fetch_post_json_cross_site")["body"] == '{"json":"body"}'
    for case in ("font_cross_site", "module_cross_site", "xhr_get_cross_site", "fetch_post_json_cross_site"):
        assert headers_of(form, case)["origin"] == "<origin>", case
    assert "origin" not in headers_of(form, "fetch_no_cors")
    assert headers_of(form, "fetch_credentials_include")["cookie"] == "mitto=1"
    assert "cookie" not in headers_of(form, "fetch_credentials_omit")
    assert "cookie" not in headers_of(form, "fetch_credentials_same_origin")
    assert method_and_target(form, "navigation_form_get") == (
        "GET",
        "/case/navigation-form-get?name=mitto&a+b%26c=d+e%26f%2Bg",
    )
    assert request_of(form, "navigation_form_text")["body"] == "name=mitto\r\na b&c=d e&f+g\r\n"
    assert headers_of(form, "navigation_form_text")["content-type"] == "text/plain"
    assert request_of(form, "navigation_form_cross_site")["body"] == "name=mitto&a+b%26c=d+e%26f%2Bg"
    assert headers_of(form, "navigation_form_cross_site")["origin"] == "<origin>"
    assert method_and_target(form, "frame_frameset_form")[0] == "POST"
    assert request_of(form, "frame_frameset_form")["body"] == "name=mitto&a+b%26c=d+e%26f%2Bg"
    assert headers_of(form, "frame_frameset_form")["content-type"] == "application/x-www-form-urlencoded"
    assert headers_of(form, "navigation_history_back")["cookie"] == "mitto=1"
    # The link's pings, which say where it goes, and where it was followed from only to the page's origin.
    clicked_from = method_and_target(form, "navigation_location")[1]
    for case in ("ping", "ping_cross_site"):
        assert method_and_target(form, case)[0] == "POST", case
        assert request_of(form, case)["body"] == "PING", case
        headers = headers_of(form, case)
        assert headers["content-type"] == "text/ping", case
        assert headers["cache-control"] == "max-age=0", case
        assert headers["ping-to"].endswith(method_and_target(form, "navigation_click")[1]), case
        assert "referer" not in headers, case
    assert headers_of(form, "ping")["ping-from"].endswith(clicked_from)
    assert "ping-from" not in headers_of(form, "ping_cross_site")
    # An EventSource asks for an event stream, and says the last event's ID when it reconnects.
    for case in ("event_source", "event_source_cross_site", "event_source_credentials", "worker_event_source"):
        assert method_and_target(form, case)[0] == "GET", case
        assert headers_of(form, case)["accept"] == "text/event-stream", case
        assert "last-event-id" not in headers_of(form, case), case
    assert headers_of(form, "event_source_reconnect")["last-event-id"] == "mitto"
    assert headers_of(form, "event_source_reconnect")["origin"] == "<origin>"
    assert headers_of(form, "event_source_credentials")["cookie"] == "mitto=1"
    # A stale response's revalidation asks whether the response that the cache holds still holds.
    for case in ("stale_revalidation_script", "stale_revalidation_image"):
        assert headers_of(form, case)["if-none-match"] == '"mitto"', case
    # An feImage's image goes as an img element's, and a use element's other document asks for an image too.
    for case in ("svg_fe_image", "svg_use"):
        assert headers_of(form, case)["accept"].startswith("image/"), case
        assert "origin" not in headers_of(form, case), case


def header_names(form: dict[str, Json], case: str) -> list[str]:
    """Return the names of a request's headers in the order sent, in lower case and without pseudo-headers."""
    lines = request_of(form, case)["headers"]
    assert isinstance(lines, list)
    return [str(line).partition(": ")[0].lower() for line in lines if not str(line).startswith(":")]


@pytest.mark.parametrize("name", _DOCUMENT_RUNS)
def test_a_worker_s_requests_carry_no_client_hints_and_the_browser_asks_for_its_script(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    # A window's request has those sent by default, and a worker's none.
    assert "sec-ch-ua" in header_names(form, "xhr_get")
    for case in ("worker", "worker_module", "worker_import_scripts", "worker_fetch", "worker_blob_fetch"):
        assert not [header for header in header_names(form, case) if header.startswith("sec-ch-")], case
    # The browser makes the request for a worker's script, and puts User-Agent where its own requests have it.
    for case in ("worker", "worker_module"):
        names = header_names(form, case)
        assert names.index("referer") < names.index("user-agent"), case
    names = header_names(form, "worker_fetch")
    assert names.index("user-agent") < names.index("referer")
    # A blob: URL is no referrer.
    assert "referer" not in header_names(form, "worker_blob_fetch")
    assert headers_of(form, "worker_fetch")["referer"] == "<origin>/case/worker"


@pytest.mark.parametrize("name", _DOCUMENT_RUNS)
def test_a_frame_of_the_page_s_site_under_another_site_gets_only_third_party_cookies(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    for case in ("frame_nested", "frame_nested_fetch"):
        headers = headers_of(form, case)
        assert headers["cookie"] == "none=1", case
        assert headers["sec-fetch-storage-access"] == "active", case
    assert headers_of(form, "frame_nested")["referer"] == "<cross-site-origin>/"


@pytest.mark.parametrize("name", _DOCUMENT_RUNS)
def test_the_order_of_what_the_document_asks_for_is_chrome_s_over_one_connection(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    if form["protocol"] == "http/1.1":
        assert "order" not in form
    else:
        order = form["order"]
        assert isinstance(order, list)
        assert sorted(map(str, order)) == sorted(case.name for case in _RUNS_BY_NAME[name].ordered)


@pytest.mark.parametrize("name", _DOCUMENT_RUNS)
def test_chrome_asks_for_an_icon_as_an_image_of_the_page_if_it_asks(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    if request_of(form, "favicon") != {"refused": True}:
        assert method_and_target(form, "favicon") == ("GET", "/favicon.ico")
        headers = headers_of(form, "favicon")
        assert (headers["sec-fetch-site"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == (
            "same-origin",
            *_NO_CORS_IMAGE,
        )


@pytest.mark.parametrize("name", _STYLE_RUNS)
@pytest.mark.parametrize(("case", "expected"), _STYLE_SITE_MODE_AND_DESTINATION.items())
def test_each_style_case_is_what_it_says_it_is(
    chrome: str, name: str, case: str, expected: tuple[str, str, str]
) -> None:
    headers = headers_of(recorded(chrome, name), case)

    assert (headers["sec-fetch-site"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == expected
    assert "sec-fetch-user" not in headers


@pytest.mark.parametrize("name", _STYLE_RUNS)
def test_chrome_asks_for_what_style_names_and_shows_but_nothing_hidden_or_unused(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    # What the style sheet names comes from the sheet, and what the page's own style names from the page.
    for case in _STYLE_SHEET_IMAGES:
        assert headers_of(form, case)["referer"] == "<origin>/case/style-sheet", case
    assert headers_of(form, "style_image_cross_site")["referer"] == "<origin>/"
    for case in ("style_image_inline", "style_font", "paint_worklet", "css_module"):
        assert headers_of(form, case)["referer"] == "<origin>/case/style-start", case
    for case in ("paint_worklet_cross_site", "css_module_cross_site"):
        assert "origin" in headers_of(form, case), case
    assert request_of(form, "style_image_not_rendered") == {"refused": True}
    assert request_of(form, "style_font_unused") == {"refused": True}


@pytest.mark.parametrize("name", _STYLE_RUNS)
def test_layout_raises_the_priority_of_no_image_that_style_names(chrome: str, name: str) -> None:
    """They are all far below the viewport. In it, a raise would come before or after their requests start.

    A raise between a request's headers and its HEADERS frame would show in the frame's weight alone.
    """
    form = recorded(chrome, name)
    keys = ("priority", "later_frames", "priority_updates")

    for case in _STYLE_IMAGES:
        request = request_of(form, case)
        told = (headers_of(form, case).get("priority"), {key: request[key] for key in keys if key in request})
        # The lowest of Chrome's priorities that a page's requests have, as each protocol tells it.
        assert (
            told
            == {
                "http/1.1": (None, {}),
                "h2": ("i", {"priority": {"exclusive": True, "weight": 147}}),
                "h3": ("i", {"priority_updates": ["i"]}),
            }[_PROTOCOLS[name]]
        ), case


@pytest.mark.parametrize("name", _STYLE_RUNS)
def test_layout_raises_the_priority_of_the_image_it_finds_in_the_viewport_and_of_no_other(
    chrome: str, name: str
) -> None:
    """Blink only ever raises an image's priority. Over HTTP/2 Chrome tells a raise when the stream's parent changes,
    and over HTTP/3, by QuicHttpStream::SetPriority() of Chrome 157, not at all, which a later Chrome may change."""
    form = recorded(chrome, name)
    raised = request_of(form, "priority_image_in_viewport")
    kept = request_of(form, "priority_image_below")

    assert "later_frames" not in kept
    if _PROTOCOLS[name] == "h2":
        start = raised["priority"]
        assert isinstance(start, dict)
        (later,) = cast(list[dict[str, Json]], raised["later_frames"])
        assert later["type"] == "PRIORITY"
        assert cast(int, later["weight"]) > cast(int, start["weight"])
        assert raised["priority"] == kept["priority"]
    elif _PROTOCOLS[name] == "h3":
        assert "later_frames" not in raised
        assert raised.get("priority_updates") == kept.get("priority_updates")


@pytest.mark.parametrize("name", _CLICK_RUNS)
@pytest.mark.parametrize("case", ["user_link", "user_form", "user_window_open"])
def test_the_navigation_that_a_click_starts_is_the_user_s(chrome: str, name: str, case: str) -> None:
    headers = headers_of(recorded(chrome, name), case)

    assert (headers["sec-fetch-site"], headers["sec-fetch-mode"], headers["sec-fetch-dest"]) == (
        "same-origin",
        *_NAVIGATE,
    )
    assert headers["sec-fetch-user"] == "?1"


@pytest.mark.parametrize("name", _CLICK_RUNS)
def test_the_clicks_follow_a_link_post_a_form_and_open_a_window(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    assert method_and_target(form, "user_link") == ("GET", "/case/user-link")
    assert method_and_target(form, "user_form") == ("POST", "/case/user-form")
    assert request_of(form, "user_form")["body"] == "name=mitto&a+b%26c=d+e%26f%2Bg"
    assert headers_of(form, "user_form")["content-type"] == "application/x-www-form-urlencoded"
    assert method_and_target(form, "user_window_open") == ("GET", "/case/user-window-open")
    assert headers_of(form, "user_window_open")["referer"] == "<origin>/case/user-form"


@pytest.mark.parametrize("name", _CLICK_RUNS)
def test_the_clicker_gives_each_click_once(chrome: str, name: str) -> None:
    """Only a click that reaches the element marks it, and Chrome has handled the click when it answers the release."""
    recording = go_through(chrome, _RUNS_BY_NAME[name])
    targets = [request.target for connection in recording.connections for request in connection.requests]

    for case in CLICK_CASES:
        assert targets.count(case.path) == 1, case.name


_SENT_BY_DEFAULT = {"sec-ch-ua", "sec-ch-ua-mobile", "sec-ch-ua-platform"}
_ASKED_FOR = "sec-ch-ua-arch"


def _hints_of(headers: dict[str, str]) -> set[str]:
    return {name for name in headers if name.startswith("sec-ch-")}


@pytest.mark.parametrize("name", _CLIENT_HINTS_RUNS)
def test_chrome_sends_what_a_server_asked_for_only_to_that_origin(chrome: str, name: str) -> None:
    form = recorded(chrome, name)

    assert _hints_of(headers_of(form, "client_hints_first")) == _SENT_BY_DEFAULT
    for case in (
        "client_hints_script",
        "client_hints_image",
        "client_hints_fetch",
        "client_hints_fetch_post",
        "client_hints_navigation",
        "client_hints_navigation_back",
        "client_hints_form",
        "client_hints_redirect_fetch_1",
        "client_hints_redirect_navigation_1",
        "client_hints_redirect_navigation_3",
        "client_hints_redirect_navigation_5",
        "client_hints_critical",
    ):
        assert _ASKED_FOR in headers_of(form, case), case
    for case in (
        "client_hints_script_same_site",
        "client_hints_script_cross_site",
        "client_hints_image_same_site",
        "client_hints_image_cross_site",
        "client_hints_fetch_same_site",
        "client_hints_fetch_cross_site",
        "client_hints_redirect_fetch_2",
        "client_hints_redirect_fetch_3",
        "client_hints_redirect_fetch_4",
        "client_hints_navigation_same_site",
        "client_hints_navigation_cross_site",
        "client_hints_redirect_navigation_2",
        "client_hints_redirect_navigation_4",
        "client_hints_none_fetch",
        "client_hints_none_navigation",
    ):
        assert _hints_of(headers_of(form, case)) == _SENT_BY_DEFAULT, case
    image = headers_of(form, "client_hints_image")
    assert "width" not in image
    assert "sec-ch-width" not in image


def test_plain_http_cannot_ask_for_hints(chrome: str) -> None:
    form = recorded(chrome, "cases/client_hints_plain_http")

    for case in ("client_hints_plain_http_fetch", "client_hints_plain_http_navigation"):
        assert not _hints_of(headers_of(form, case))


@pytest.mark.parametrize("run", RESUMPTION_RUNS, ids=lambda run: run.name)
def test_real_chrome_adds_only_what_a_ticket_takes_to_a_client_hello(chrome: str, run: Run) -> None:
    recording = go_through(chrome, run, tickets=True)
    fresh = normal_form(recording, run.fresh_cases)
    resumed = normal_form(recording, run.cases)

    added = {"pre_shared_key", "early_data"} if run.route == HTTP3 else {"pre_shared_key"}
    fresh_tls = fresh["tls"]
    resumed_tls = resumed["tls"]
    assert isinstance(fresh_tls, dict)
    assert isinstance(resumed_tls, dict)
    fresh_extensions = fresh_tls["extensions"]
    resumed_extensions = resumed_tls["extensions"]
    assert isinstance(fresh_extensions, list)
    assert isinstance(resumed_extensions, list)
    assert [
        extension
        for extension in resumed_extensions
        if not (isinstance(extension, dict) and extension["type"] in added)
    ] == fresh_extensions
    assert len(resumed_extensions) == len(fresh_extensions) + len(added)
    for part in ("protocol", "quic", "http2", "http3"):
        assert resumed.get(part) == fresh.get(part)


def test_real_chrome_sends_only_what_is_safe_to_repeat_as_early_data(chrome: str) -> None:
    run = next(run for run in RESUMPTION_RUNS if run.route == HTTP3)
    resumed = normal_form(go_through(chrome, run, tickets=True), run.cases)

    assert request_of(resumed, "resumption_fetch")["early_data"] == ["request", "control", "qpack_encoder"]
    assert request_of(resumed, "resumption_navigation")["early_data"] == ["request", "control", "qpack_encoder"]
    assert request_of(resumed, "resumption_post")["early_data"] == ["control"]


def record_script_fingerprint(chrome: str, run: ScriptRun) -> dict[str, RecordValue]:
    """Take a Chrome with a fresh user data directory through a run of a Script Fingerprint, with no debugging port, and
    return the Normal Form of what its page posted."""
    with (
        CaptureServer() as server,
        tempfile.TemporaryDirectory(prefix="mitto-capture-", ignore_cleanup_errors=True) as user_data,
    ):
        process = subprocess.Popen(
            [
                chrome,
                "--headless=new",
                f"--user-data-dir={user_data}",
                *server.chrome_flags(run),
                "--no-first-run",
                "--no-default-browser-check",
                server.start_url(run),
            ],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            assert server.wait_for_page(run.route, _PAGE_TIMEOUT_SECONDS, done_path=run.done_path), (
                f"{run.name} did not finish"
            )
        finally:
            process.terminate()
            try:
                process.wait(_EXIT_TIMEOUT_SECONDS)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        recording = server.recording(run.route, host=run.host)
    (body,) = [
        request.body
        for connection in recording.connections
        for request in connection.requests
        if isinstance(request, Http1Request) and request.target == run.done_path
    ]
    return script_normal_form(read_record(body.decode()), server.start_url(run), run.machine_places)


@pytest.mark.parametrize("run", SCRIPT_RUNS, ids=lambda run: run.name)
def test_two_records_of_a_script_fingerprint_have_the_same_normal_form(chrome: str, run: ScriptRun) -> None:
    first = record_script_fingerprint(chrome, run)
    second = record_script_fingerprint(chrome, run)

    assert dumps_record(first) == dumps_record(second)
    # Each place of the machine is hidden, once or, as a snapped width is in each style, more than once.
    hidden = list(machine_values(first, run.machine_places))
    assert {place for place, _ in hidden} == set(run.machine_places)
    assert all(value == "<machine>" for _, value in hidden)
    # A start with no debugging port, and with none of those that make a browser under automation. A worker's navigator
    # has no webdriver.
    if run != DEDICATED_WORKER:
        assert getters_of(first, "navigator")["webdriver"] is False
