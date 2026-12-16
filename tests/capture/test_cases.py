"""Tests of the Recording Cases with no Chrome: what stands for each, how the server answers, and what the pages ask for."""

import contextlib
import json
import logging
import os
import re
import socket
import ssl
import subprocess
import sys
import time
from collections.abc import Iterable, Sequence
from html.parser import HTMLParser
from pathlib import Path
from typing import Protocol
from urllib.parse import urlsplit

import pytest

from tests.capture.clients import Answer, Http2Client, client_context, connect, http1_exchange
from tests.capture.http3_client import Http3Client
from tests.local_server import unused_ports
from tools.capture import (
    CASE_HOST,
    CASES,
    CLICK_CASES,
    CLICK_RUNS,
    CLICKS_START_PATH,
    CROSS_SITE_HOST,
    DOCUMENT_CASES,
    DOCUMENT_RUNS,
    HTTP1,
    HTTP2,
    HTTP3,
    MAIN_CASES,
    PLAIN_HTTP,
    PROXIED_HTTP1,
    PROXIED_HTTP2,
    PROXY,
    RECORDING_RUNS,
    RESUMPTION_RUNS,
    RUNS,
    SAME_SITE_HOST,
    STYLE_CASES,
    STYLE_CSS_MODULES_DONE_PATH,
    STYLE_IMAGES_AND_FONTS_DONE_PATH,
    STYLE_PAINT_WORKLETS_DONE_PATH,
    STYLE_PRIORITY_PATH,
    STYLE_RUNS,
    STYLE_START_PATH,
    CaptureServer,
    RecordingError,
    Run,
    normal_form,
    raw_form,
)
from tools.capture.cases import HINTS_ASKED, HOST_NAMES, PROXY_CONNECT, START_PATH, respond_on
from tools.capture.page import KIND_PATHS, RequestKind
from tools.capture.recording import ConnectionRecord, Json
from tools.capture.script_page import SCRIPT_RUNS

_REPOSITORY = Path(__file__).parents[2]
_TIMEOUT_SECONDS = 10.0
_BOUNDARY = "----WebKitFormBoundaryAbCdEfGh01234567"
_RUNS_BY_NAME = {run.name: run for run in RUNS}
_RECORDING_RUNS_BY_NAME = {run.name: run for run in RECORDING_RUNS}
_DOCUMENT_ROUTES = {"documents/http1": HTTP1, "documents/http2": HTTP2, "documents/http3": HTTP3}
_STYLE_AND_CLICK_ROUTES = {run.name: run.route for run in (*STYLE_RUNS, *CLICK_RUNS)}
_PAGE_ORIGIN = f"https://{CASE_HOST}:8443"
_DOCUMENT_PATH = "/case/document"
_TLS_ROUTES = {"cases/http1": HTTP1, "cases/http2": HTTP2, "cases/http3": HTTP3}
_CLIENT_HINTS_ROUTES = {
    "cases/client_hints_http1": HTTP1,
    "cases/client_hints_http2": HTTP2,
    "cases/client_hints_http3": HTTP3,
}
_REQUEST_OF: dict[str, tuple[str, tuple[tuple[str, str], ...], bytes]] = {
    "navigation_form_urlencoded": ("POST", (("Content-Type", "application/x-www-form-urlencoded"),), b"a=b"),
    "navigation_form_multipart": (
        "POST",
        (("Content-Type", f"multipart/form-data; boundary={_BOUNDARY}"),),
        f'--{_BOUNDARY}\r\nContent-Disposition: form-data; name="a"\r\n\r\nb\r\n--{_BOUNDARY}--\r\n'.encode(),
    ),
    "fetch_post_text_same_origin": ("POST", (("Content-Type", "text/plain;charset=UTF-8"),), b"text body"),
    "fetch_post_text_cross_site": ("POST", (("Content-Type", "text/plain;charset=UTF-8"),), b"text body"),
    "fetch_post_json_same_origin": ("POST", (("Content-Type", "application/json"),), b'{"json":"body"}'),
    "fetch_post_stream": ("POST", (), b"stream body"),
    "cookie": ("GET", (("Cookie", "mitto=1"),), b""),
    "revalidation": ("GET", (("If-None-Match", '"mitto"'),), b""),
    "stale_revalidation_script": ("GET", (("If-None-Match", '"mitto"'),), b""),
    "stale_revalidation_image": ("GET", (("If-None-Match", '"mitto"'),), b""),
    "client_hints_critical": ("GET", (("sec-ch-ua-arch", '"x86"'),), b""),
    "preflight": (
        "OPTIONS",
        (("Access-Control-Request-Method", "POST"), ("Access-Control-Request-Headers", "content-type")),
        b"",
    ),
    "fetch_post_json_cross_site": ("POST", (("Content-Type", "application/json"),), b'{"json":"body"}'),
    "navigation_history_back": ("GET", (("Cookie", "mitto=1"),), b""),
    "event_source_reconnect": ("GET", (("Last-Event-ID", "mitto"),), b""),
    "ping": ("POST", (("Content-Type", "text/ping"),), b"PING"),
    "ping_cross_site": ("POST", (("Content-Type", "text/ping"),), b"PING"),
}


class _Exchanger(Protocol):
    def exchange(
        self,
        method: str,
        target: str,
        *,
        authority: str,
        headers: Sequence[tuple[str, str]] = (),
        body: bytes = b"",
    ) -> Answer: ...


class _Http1Client:
    def __init__(self, sock: socket.socket) -> None:
        self.sock = sock

    def exchange(
        self,
        method: str,
        target: str,
        *,
        authority: str,
        headers: Sequence[tuple[str, str]] = (),
        body: bytes = b"",
    ) -> Answer:
        return http1_exchange(self.sock, method, target, authority=authority, headers=headers, body=body)


def get(client: _Exchanger, authority: str, target: str, *headers: tuple[str, str]) -> Answer:
    return client.exchange("GET", target, authority=authority, headers=headers)


def open_tunnel(server: CaptureServer, target: str, *, head: bytes | None = None) -> tuple[socket.socket, bytes]:
    """Ask the proxy for a tunnel and return the socket with its answer."""
    sock = socket.create_connection(("127.0.0.1", server.port(PROXY)), timeout=_TIMEOUT_SECONDS)
    request = f"CONNECT {target} HTTP/1.1\r\nHost: {target}\r\nProxy-Connection: keep-alive\r\n\r\n".encode()
    answer = bytearray()
    # A server that gives up with data unread resets the connection, which can overtake what it said before.
    with contextlib.suppress(OSError):
        sock.sendall(request if head is None else head)
        while b"\r\n\r\n" not in answer:
            more = sock.recv(1 << 16)
            if not more:
                break
            answer += more
    return sock, bytes(answer)


def through_tunnel(server: CaptureServer, protocol: str, offered: tuple[str, ...]) -> ssl.SSLSocket:
    sock, answer = open_tunnel(server, server.authority(protocol, host=CASE_HOST))
    assert answer.startswith(b"HTTP/1.1 200 ")
    return client_context(offered).wrap_socket(sock, server_hostname=CASE_HOST)


def send_cases(client: _Exchanger, run: Run, authority: str) -> None:
    """Send the request of each of a run's cases, with what each has to carry, and then the path that ends it."""
    for case in run.cases:
        if case is PROXY_CONNECT:
            continue
        method, headers, body = _REQUEST_OF.get(case.name, ("GET", (), b""))
        answer = client.exchange(method, case.path, authority=authority, headers=headers, body=body)
        assert answer.status in {200, 302, 304}, case.name
    client.exchange("GET", run.done_path, authority=authority)


def requests_of(form: dict[str, Json]) -> dict[str, Json]:
    requests = form["requests"]
    assert isinstance(requests, dict)
    return requests


def request_of(form: dict[str, Json], name: str) -> dict[str, Json]:
    request = requests_of(form)[name]
    assert isinstance(request, dict)
    return request


def header_lines_of(form: dict[str, Json], name: str) -> list[str]:
    lines = request_of(form, name)["headers"]
    assert isinstance(lines, list)
    return [line for line in lines if isinstance(line, str)]


def test_every_case_has_one_name_and_one_path_and_one_run() -> None:
    names = [case.name for case in CASES]
    paths = [case.path for case in CASES]

    assert len(set(names)) == len(names)
    assert len(set(paths)) == len(paths)
    assert {case.name for run in RUNS for case in run.cases} == set(names)
    assert {run.name for run in RUNS} == set(_RUNS_BY_NAME)
    assert len(_RUNS_BY_NAME) == len(RUNS)


def test_the_main_runs_hold_the_main_request_kinds_in_their_order() -> None:
    assert [case.name for case in MAIN_CASES] == ["navigation", "fetch", "script", "image"]
    assert [case.path for case in MAIN_CASES] == [KIND_PATHS[kind] for kind in RequestKind]
    for name in ("http1", "http2", "http3"):
        assert _RUNS_BY_NAME[name].cases == MAIN_CASES


@pytest.mark.parametrize(("name", "protocol"), _TLS_ROUTES.items())
def test_a_client_can_produce_every_case_of_a_run_directly(name: str, protocol: str) -> None:
    run = _RUNS_BY_NAME[name]
    with CaptureServer() as server:
        authority = server.authority(protocol, host=CASE_HOST)
        if protocol == HTTP3:
            with Http3Client(server.port(HTTP3), host=CASE_HOST) as client:
                send_cases(client, run, authority)
        else:
            offered = ("h2",) if protocol == HTTP2 else ("http/1.1",)
            with connect(server.port(protocol), offered=offered, host=CASE_HOST) as sock:
                client = Http2Client(sock) if protocol == HTTP2 else _Http1Client(sock)
                send_cases(client, run, authority)
        assert server.wait_for_page(protocol, _TIMEOUT_SECONDS, done_path=run.done_path)
        form = normal_form(server.recording(protocol, host=CASE_HOST), run.cases)

    assert form["protocol"] == protocol
    assert list(requests_of(form)) == [case.name for case in run.cases]
    for case_name, (_, _, body) in _REQUEST_OF.items():
        if body and b"--" not in body and case_name in requests_of(form):
            assert request_of(form, case_name)["body"] == body.decode()
    assert header_lines_of(form, "cookie")[-1].lower() == "cookie: mitto=1"
    assert header_lines_of(form, "revalidation")[-1].lower() == 'if-none-match: "mitto"'


@pytest.mark.parametrize(("name", "protocol"), _CLIENT_HINTS_ROUTES.items())
def test_a_client_can_produce_every_client_hints_case_of_a_run_directly(name: str, protocol: str) -> None:
    run = _RUNS_BY_NAME[name]
    with CaptureServer() as server:
        authority = server.authority(protocol, host=CASE_HOST)
        if protocol == HTTP3:
            with Http3Client(server.port(HTTP3), host=CASE_HOST) as client:
                send_cases(client, run, authority)
        else:
            offered = ("h2",) if protocol == HTTP2 else ("http/1.1",)
            with connect(server.port(protocol), offered=offered, host=CASE_HOST) as sock:
                send_cases(Http2Client(sock) if protocol == HTTP2 else _Http1Client(sock), run, authority)
        assert server.wait_for_page(protocol, _TIMEOUT_SECONDS, done_path=run.done_path)
        form = normal_form(server.recording(protocol, host=CASE_HOST), run.cases)

    assert list(requests_of(form)) == [case.name for case in run.cases]


def _answer_to(path: str, scheme: str = "https", port: int = 8443) -> dict[str, str]:
    class Head:
        target = path
        headers: tuple[tuple[str, str], ...] = ()

    return dict(respond_on(scheme, port, Head()).headers)


def test_the_first_page_of_the_client_hints_runs_asks_for_every_hint() -> None:
    asked = _answer_to("/case/client-hints-first")["Accept-CH"].split(", ")

    assert len(asked) == len(set(asked)) == 27
    assert {"sec-ch-ua-full-version-list", "device-memory", "save-data", "sec-ch-width"} <= set(asked)


@pytest.mark.parametrize("kind", ["script", "image", "fetch"])
@pytest.mark.parametrize("where", ["same-site", "cross-site"])
def test_a_subresource_of_another_origin_asks_too_which_shows_that_it_counts_for_nothing(kind: str, where: str) -> None:
    assert "Accept-CH" in _answer_to(f"/case/client-hints-{kind}-{where}")


def test_each_set_of_hints_is_asked_for_by_its_own_page_and_only_there() -> None:
    assert [_answer_to(asked.path)["Accept-CH"] for asked in HINTS_ASKED] == [asked.accept_ch for asked in HINTS_ASKED]
    for asked in HINTS_ASKED:
        assert "Accept-CH" not in _answer_to(asked.fetch.path)
        assert "Accept-CH" not in _answer_to(asked.navigation.path)


def test_the_page_that_takes_back_what_was_asked_for_sends_an_empty_header() -> None:
    assert _answer_to(HINTS_ASKED[-1].path)["Accept-CH"] == ""


def test_the_last_page_of_the_client_hints_runs_asks_for_a_critical_hint() -> None:
    answer = _answer_to("/case/client-hints-critical")

    assert answer["Accept-CH"] == answer["Critical-CH"] == "sec-ch-ua-arch"


def test_a_redirect_asks_for_every_hint_at_the_other_origin_of_the_site() -> None:
    assert "Accept-CH" in _answer_to("/case/client-hints-redirect-navigation-2")
    assert "Accept-CH" not in _answer_to("/case/client-hints-redirect-navigation-1")


def test_a_client_can_produce_every_case_over_plain_http() -> None:
    run = _RUNS_BY_NAME["cases/plain_http"]
    with CaptureServer() as server:
        authority = server.authority(PLAIN_HTTP, host=CASE_HOST)
        with socket.create_connection(("127.0.0.1", server.port(PLAIN_HTTP)), timeout=_TIMEOUT_SECONDS) as sock:
            send_cases(_Http1Client(sock), run, authority)
        assert server.wait_for_page(PLAIN_HTTP, _TIMEOUT_SECONDS, done_path=run.done_path)
        recording = server.recording(PLAIN_HTTP, host=CASE_HOST)

    form = normal_form(recording, run.cases)
    assert list(form) == ["format", "protocol", "requests"]
    assert form["protocol"] == "http/1.1"
    assert list(requests_of(form)) == [case.name for case in run.cases]
    assert recording.scheme == "http"
    connection = recording.connections[0]
    assert isinstance(connection, ConnectionRecord)
    assert connection.client_hello is None
    assert connection.tls_version is None
    raw = raw_form(recording)
    assert isinstance(raw, dict)
    assert json.dumps(raw)


@pytest.mark.parametrize(
    ("name", "protocol", "route", "offered"),
    [
        ("cases/proxy_http1", HTTP1, PROXIED_HTTP1, ("http/1.1",)),
        ("cases/proxy_http2", HTTP2, PROXIED_HTTP2, ("h2",)),
    ],
)
def test_a_client_can_produce_every_case_through_the_proxy(
    name: str, protocol: str, route: str, offered: tuple[str, ...]
) -> None:
    run = _RUNS_BY_NAME[name]
    with CaptureServer() as server:
        authority = server.authority(route, host=CASE_HOST)
        with through_tunnel(server, protocol, offered) as sock:
            client = Http2Client(sock) if protocol == HTTP2 else _Http1Client(sock)
            send_cases(client, run, authority)
        assert server.wait_for_page(route, _TIMEOUT_SECONDS, done_path=run.done_path)
        assert not server.wait_for_page(protocol, 0, done_path=run.done_path)
        assert server.recording(protocol).connections == ()
        form = normal_form(server.recording(route, host=CASE_HOST), run.cases)
        raw = raw_form(server.recording(route, host=CASE_HOST))

    assert form["protocol"] == protocol
    assert list(requests_of(form)) == ["proxy_connect", "proxy_navigation"]
    assert request_of(form, "proxy_connect") == {
        "request_line": "CONNECT <authority> HTTP/1.1",
        "headers": ["Host: <authority>", "Proxy-Connection: keep-alive"],
    }
    assert isinstance(raw, dict)
    connections = raw["connections"]
    assert isinstance(connections, list)
    first = connections[0]
    assert isinstance(first, dict)
    connect_form = first["connect"]
    assert isinstance(connect_form, dict)
    assert str(connect_form["request_line"]).startswith(f"CONNECT {authority} ")


@pytest.mark.parametrize("target", ["example.com:443", f"{CASE_HOST}:1", CASE_HOST])
def test_the_proxy_refuses_a_tunnel_to_anywhere_else(target: str) -> None:
    with CaptureServer() as server:
        sock, answer = open_tunnel(server, target)
        with sock:
            assert answer.startswith(b"HTTP/1.1 403 ")
            assert sock.recv(1) == b""
        assert server.recording(PROXIED_HTTP1).connections == ()


def test_the_proxy_refuses_a_tunnel_to_a_plain_port_and_anything_but_connect() -> None:
    with CaptureServer() as server:
        plain_sock, plain_answer = open_tunnel(server, server.authority(PLAIN_HTTP, host=CASE_HOST))
        get_sock, get_answer = open_tunnel(
            server, "", head=f"GET http://{CASE_HOST}/ HTTP/1.1\r\nHost: {CASE_HOST}\r\n\r\n".encode()
        )
        with plain_sock, get_sock:
            assert plain_answer.startswith(b"HTTP/1.1 403 ")
            assert get_answer.startswith(b"HTTP/1.1 403 ")


def test_the_proxy_ends_a_connection_that_does_not_wait_for_its_answer(caplog: pytest.LogCaptureFixture) -> None:
    with caplog.at_level(logging.WARNING), CaptureServer() as server:
        target = server.authority(HTTP1, host=CASE_HOST)
        sock, answer = open_tunnel(server, "", head=f"CONNECT {target} HTTP/1.1\r\n\r\nearly".encode())
        with sock:
            assert answer == b""

    assert "did not wait" in caplog.text


@pytest.mark.parametrize("name", HOST_NAMES)
def test_the_proxy_opens_a_tunnel_to_each_name(name: str) -> None:
    with CaptureServer() as server:
        sock, answer = open_tunnel(server, f"{name}:{server.port(HTTP1)}")
        with sock:
            assert answer == b"HTTP/1.1 200 Connection established\r\n\r\n"


def test_the_proxy_survives_a_client_that_goes_away_or_makes_no_sense(caplog: pytest.LogCaptureFixture) -> None:
    with caplog.at_level(logging.WARNING), CaptureServer() as server:
        with socket.create_connection(("127.0.0.1", server.port(PROXY)), timeout=_TIMEOUT_SECONDS):
            pass
        sock, answer = open_tunnel(server, "", head=b"no request line\r\n\r\n")
        with sock:
            assert answer == b""
        sock, answer = open_tunnel(server, "", head=b"a" * (1 << 17))
        with sock:
            assert answer == b""
        with through_tunnel(server, HTTP1, ("http/1.1",)) as tunnel:
            assert get(_Http1Client(tunnel), "x", "/fetch").status == 200


def test_a_case_counts_only_with_what_it_has_to_carry() -> None:
    run = _RUNS_BY_NAME["cases/http1"]
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
        client = _Http1Client(sock)
        authority = server.authority(HTTP1, host=CASE_HOST)
        first = get(client, authority, "/case/revalidation")
        get(client, authority, "/case/cookie")
        get(client, authority, "/case/fetch-get-same-site")
        form = normal_form(server.recording(HTTP1, host=CASE_HOST), run.cases)
        assert "revalidation" not in requests_of(form)
        assert "cookie" not in requests_of(form)

        second = get(client, authority, "/case/revalidation", ("If-None-Match", first.headers["etag"]))
        form = normal_form(server.recording(HTTP1, host=CASE_HOST), run.cases)

    assert "revalidation" in requests_of(form)
    assert first.status == 200
    assert first.headers["cache-control"] == "no-cache"
    assert second.status == 304
    assert second.headers["etag"] == first.headers["etag"]
    assert second.body == b""


@pytest.mark.parametrize(
    ("target", "content_type"),
    [
        ("/case/stale-revalidation-script", "text/javascript; charset=utf-8"),
        ("/case/stale-revalidation-image", "image/png"),
    ],
)
def test_a_stale_revalidation_case_is_stale_at_once_and_still_holds(target: str, content_type: str) -> None:
    run = _RECORDING_RUNS_BY_NAME["documents/http1"]
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
        client = _Http1Client(sock)
        authority = server.authority(HTTP1, host=CASE_HOST)
        first = get(client, authority, target)
        # The first request, without If-None-Match, counts for no case.
        with pytest.raises(RecordingError):
            normal_form(server.recording(HTTP1, host=CASE_HOST), run.cases)

        second = get(client, authority, target, ("If-None-Match", first.headers["etag"]))
        form = normal_form(server.recording(HTTP1, host=CASE_HOST), run.cases)

    assert len(set(requests_of(form)) & {"stale_revalidation_script", "stale_revalidation_image"}) == 1
    assert (first.status, first.headers["content-type"]) == (200, content_type)
    assert first.headers["cache-control"] == "max-age=0, stale-while-revalidate=60"
    assert first.body
    assert second.status == 304
    assert second.headers["etag"] == first.headers["etag"]
    assert second.headers["cache-control"] == first.headers["cache-control"]
    assert second.body == b""


@pytest.mark.parametrize("protocol", [HTTP1, HTTP2, HTTP3])
def test_a_cookie_is_set_only_for_the_path_that_shows_it(protocol: str) -> None:
    with CaptureServer() as server:
        authority = server.authority(protocol, host=CASE_HOST)
        if protocol == HTTP3:
            with Http3Client(server.port(HTTP3), host=CASE_HOST) as client:
                answer = get(client, authority, "/case/cookie-set")
        else:
            with connect(server.port(protocol), offered=(protocol,), host=CASE_HOST) as sock:
                client = Http2Client(sock) if protocol == HTTP2 else _Http1Client(sock)
                answer = get(client, authority, "/case/cookie-set")

    assert answer.headers["set-cookie"] == "mitto=1; Path=/case/cookie"


@pytest.mark.parametrize("protocol", [HTTP2, HTTP3])
def test_a_response_without_a_body_ends_with_its_headers(protocol: str) -> None:
    """Chrome resets a stream that goes on after a 304, which would put a frame in the normal form."""
    with CaptureServer() as server:
        authority = server.authority(protocol, host=CASE_HOST)
        if protocol == HTTP3:
            with Http3Client(server.port(HTTP3), host=CASE_HOST) as client:
                answer = get(client, authority, "/case/revalidation", ("If-None-Match", '"mitto"'))
        else:
            with connect(server.port(protocol), offered=(protocol,), host=CASE_HOST) as sock:
                answer = get(Http2Client(sock), authority, "/case/revalidation", ("If-None-Match", '"mitto"'))

    assert answer.status == 304
    assert answer.body == b""


@pytest.mark.parametrize(
    ("start", "hosts"),
    [
        ("/case/redirect-navigation-1", (SAME_SITE_HOST, CROSS_SITE_HOST, CASE_HOST)),
        ("/case/redirect-fetch-1", (SAME_SITE_HOST, CROSS_SITE_HOST, CASE_HOST)),
    ],
)
def test_redirect_chains_cross_origins_and_sites_and_allow_every_origin(start: str, hosts: tuple[str, ...]) -> None:
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
        client = _Http1Client(sock)
        port = server.port(HTTP1)
        answer = get(client, f"{CASE_HOST}:{port}", start)
        assert answer.headers["access-control-allow-origin"] == "*"
        for number, host in enumerate(hosts, start=2):
            assert answer.status == 302
            expected = f"https://{host}:{port}{start[:-1]}{number}"
            assert answer.headers["location"] == expected
            answer = get(client, f"{host}:{port}", expected.removeprefix(f"https://{host}:{port}"))
            assert answer.headers["access-control-allow-origin"] == "*"
        assert answer.status == 200


@pytest.mark.parametrize("kind", list(RequestKind))
def test_the_main_paths_send_nothing_new(kind: RequestKind) -> None:
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",)) as sock:
        answer = get(_Http1Client(sock), server.authority(HTTP1), KIND_PATHS[kind])

    assert set(answer.headers) == {"content-type", "content-length", "cache-control", "connection"}
    assert answer.headers["cache-control"] == "no-store"


def _crawl(client: _Exchanger, port: int, start: str) -> set[str]:
    """Return every case path that a page or redirect names, reached by following them from start."""
    seen: set[str] = set()
    queue = [start]
    while queue:
        path = queue.pop()
        if path in seen:
            continue
        seen.add(path)
        answer = get(client, f"{CASE_HOST}:{port}", path)
        text = answer.body.decode("latin-1") + answer.headers.get("location", "")
        queue += re.findall(r"/case/[a-z0-9-]+", text)
    return seen


@pytest.mark.parametrize("name", [run.name for run in RUNS if run.host is not None])
def test_the_pages_of_a_run_ask_for_every_case_of_it(name: str) -> None:
    run = _RUNS_BY_NAME[name]
    with CaptureServer() as server:
        # What a page asks for does not depend on the protocol that brings it, so one is enough here.
        if run.route == PLAIN_HTTP:
            with socket.create_connection(("127.0.0.1", server.port(PLAIN_HTTP)), timeout=_TIMEOUT_SECONDS) as sock:
                reached = _crawl(_Http1Client(sock), server.port(PLAIN_HTTP), run.start_path)
        else:
            with connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
                reached = _crawl(_Http1Client(sock), server.port(HTTP1), run.start_path)

    wanted = {case.path for case in run.cases if case is not PROXY_CONNECT}
    assert wanted <= reached
    assert run.done_path in reached


def test_the_start_page_names_each_origin_with_the_port_it_is_served_on() -> None:
    with CaptureServer() as server, connect(server.port(HTTP2), offered=("http/1.1",), host=CASE_HOST) as sock:
        port = server.port(HTTP2)
        page = get(_Http1Client(sock), f"{CASE_HOST}:{port}", START_PATH).body.decode()

    assert f'<script src="https://{SAME_SITE_HOST}:{port}/case/script-same-site">' in page
    assert f'<script src="https://{CROSS_SITE_HOST}:{port}/case/script-cross-site">' in page
    assert f'<img src="https://{SAME_SITE_HOST}:{port}/case/image-same-site"' in page
    assert f'<img src="https://{CROSS_SITE_HOST}:{port}/case/image-cross-site"' in page


@pytest.mark.parametrize(
    ("path", "enctype"),
    [("/case/forms", 'action="/case/navigation-form-urlencoded"'), ("/case/navigation-form-urlencoded", "multipart")],
)
def test_the_forms_post_navigations(path: str, enctype: str) -> None:
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
        client = _Http1Client(sock)
        page = client.exchange("GET", path, authority=f"{CASE_HOST}:{server.port(HTTP1)}").body.decode()

    assert 'method="post"' in page
    assert enctype in page
    assert 'id="next"' in page


def test_what_went_wrong_in_a_page_reaches_the_log(caplog: pytest.LogCaptureFixture) -> None:
    with (
        caplog.at_level(logging.WARNING),
        CaptureServer() as server,
        connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock,
    ):
        get(_Http1Client(sock), f"{CASE_HOST}:{server.port(HTTP1)}", "/case/failed?TypeError%3A%20no")

    assert "the page failed: TypeError: no" in caplog.text


def test_names_show_as_placeholders_and_what_a_client_randomizes_does_not_show() -> None:
    run = _RUNS_BY_NAME["cases/http2"]
    with CaptureServer() as server, connect(server.port(HTTP2), offered=("h2",), host=CASE_HOST) as sock:
        port = server.port(HTTP2)
        client = Http2Client(sock)
        client.exchange(
            "POST",
            "/case/fetch-post-text-cross-site",
            authority=f"{CROSS_SITE_HOST}:{port}",
            headers=(
                ("Origin", f"https://{CASE_HOST}:{port}"),
                ("Referer", f"https://{SAME_SITE_HOST}:{port}/page"),
                ("X-Other", f"https://{CROSS_SITE_HOST}:{port} {SAME_SITE_HOST}:{port} {CASE_HOST}:{port}"),
            ),
            body=b"a",
        )
        _, headers, body = _REQUEST_OF["navigation_form_multipart"]
        client.exchange(
            "POST", "/case/navigation-form-multipart", authority=f"{CASE_HOST}:{port}", headers=headers, body=body
        )
        form = normal_form(server.recording(HTTP2, host=CASE_HOST), run.cases)

    lines = header_lines_of(form, "fetch_post_text_cross_site")
    assert ":authority: <cross-site-authority>" in lines
    assert "origin: <origin>" in lines
    assert "referer: <same-site-origin>/page" in lines
    assert "x-other: <cross-site-origin> <same-site-authority> <authority>" in lines
    multipart = request_of(form, "navigation_form_multipart")
    assert "content-type: multipart/form-data; boundary=----WebKitFormBoundary<random>" in header_lines_of(
        form, "navigation_form_multipart"
    )
    assert multipart["body"] == (
        '------WebKitFormBoundary<random>\r\nContent-Disposition: form-data; name="a"\r\n\r\nb\r\n'
        "------WebKitFormBoundary<random>--\r\n"
    )


def test_a_boundary_a_client_did_not_randomize_the_way_chrome_does_stays_as_sent() -> None:
    run = _RUNS_BY_NAME["cases/http1"]
    boundary = "----WebKitFormBoundaryTooShort"
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
        _Http1Client(sock).exchange(
            "POST",
            "/case/navigation-form-multipart",
            authority=f"{CASE_HOST}:{server.port(HTTP1)}",
            headers=(("Content-Type", f"multipart/form-data; boundary={boundary}"),),
            body=boundary.encode(),
        )
        form = normal_form(server.recording(HTTP1, host=CASE_HOST), run.cases)

    assert request_of(form, "navigation_form_multipart")["body"] == boundary


def test_a_body_keeps_every_byte() -> None:
    run = _RUNS_BY_NAME["cases/http1"]
    body = bytes(range(256))
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
        _Http1Client(sock).exchange(
            "POST", "/case/fetch-post-stream", authority=f"{CASE_HOST}:{server.port(HTTP1)}", body=body
        )
        form = normal_form(server.recording(HTTP1, host=CASE_HOST), run.cases)
        raw = raw_form(server.recording(HTTP1, host=CASE_HOST))

    written = request_of(form, "fetch_post_stream")["body"]
    assert isinstance(written, str)
    assert written.encode("latin-1") == body
    assert json.loads(json.dumps(written)) == written
    assert body.hex() in json.dumps(raw)


def test_the_page_saying_a_request_was_refused_shows_in_its_place() -> None:
    run = _RUNS_BY_NAME["cases/http1"]
    with CaptureServer() as server, connect(server.port(HTTP1), offered=("http/1.1",), host=CASE_HOST) as sock:
        authority = f"{CASE_HOST}:{server.port(HTTP1)}"
        get(_Http1Client(sock), authority, "/case/fetch-post-stream-refused")
        get(_Http1Client(sock), authority, "/case/fetch-get-same-site")
        form = normal_form(server.recording(HTTP1, host=CASE_HOST), run.cases)

    assert request_of(form, "fetch_post_stream") == {"refused": True}


def _flags_of(flags: Iterable[str]) -> dict[str, str]:
    return {name: value for name, _, value in (flag.partition("=") for flag in flags)}


def test_each_run_starts_where_it_should_with_the_flags_it_needs() -> None:
    with CaptureServer() as server:
        spki = f"{server.spki_hash}"
        rules = f"MAP {CASE_HOST} 127.0.0.1,MAP {SAME_SITE_HOST} 127.0.0.1,MAP {CROSS_SITE_HOST} 127.0.0.1"
        flags = {run.name: _flags_of(server.chrome_flags(run)) for run in RUNS}
        urls = {run.name: server.start_url(run) for run in RUNS}
        http1, http2, http3 = server.port(HTTP1), server.port(HTTP2), server.port(HTTP3)
        plain = server.port(PLAIN_HTTP)
        proxy_url = server.proxy_url
        main_http3_authority = server.authority(HTTP3)

    assert all(value["--ignore-certificate-errors-spki-list"] == spki for value in flags.values())
    assert flags["http1"].keys() == {"--ignore-certificate-errors-spki-list"}
    assert flags["http3"]["--origin-to-force-quic-on"] == main_http3_authority
    assert urls["http1"] == f"https://capture.localhost:{http1}/"
    assert urls["cases/http2"] == f"https://{CASE_HOST}:{http2}/case/start"
    assert urls["cases/plain_http"] == f"http://{CASE_HOST}:{plain}/case/plain-http-navigation"
    assert urls["cases/proxy_http1"] == f"https://{CASE_HOST}:{http1}/case/proxy-navigation"
    assert urls["cases/proxy_http2"] == f"https://{CASE_HOST}:{http2}/case/proxy-navigation"
    for name in ("cases/http1", "cases/http2", "cases/http3", "cases/plain_http"):
        assert flags[name]["--host-resolver-rules"] == rules
        assert "--no-proxy-server" in flags[name]
        assert "--proxy-server" not in flags[name]
    assert flags["cases/http3"]["--origin-to-force-quic-on"] == ",".join(f"{name}:{http3}" for name in HOST_NAMES)
    for name in ("cases/proxy_http1", "cases/proxy_http2"):
        assert flags[name]["--proxy-server"] == proxy_url
        assert "--host-resolver-rules" not in flags[name]
        assert "--no-proxy-server" not in flags[name]


def test_the_server_can_be_at_a_test_name() -> None:
    with CaptureServer(CASE_HOST) as server:
        assert server.url(HTTP1) == f"https://{CASE_HOST}:{server.port(HTTP1)}/"
        assert server.recording(HTTP1).host == CASE_HOST


def test_a_named_plain_http_and_proxy_port_serve_there() -> None:
    plain, proxy = unused_ports(2)
    with CaptureServer(plain_http_port=plain, proxy_port=proxy) as server:
        assert server.port(PLAIN_HTTP) == plain
        assert server.port(PROXY) == proxy
        assert server.proxy_url == f"http://127.0.0.1:{proxy}"


def free_tcp_ports(count: int) -> list[int]:
    return unused_ports(count)


def _go_through_run(entry: dict[str, str], proxy_port: int) -> None:
    """Do with no Chrome what a run asks of one, through the address and route that the command line gave for it."""
    run = _RECORDING_RUNS_BY_NAME[entry["name"]]
    address = urlsplit(entry["url"])
    host, port = str(address.hostname), int(address.port or 0)
    authority = f"{host}:{port}"
    if run.route == HTTP3:
        with Http3Client(port, host=host) as client:
            send_cases(client, run, authority)
    elif run.route == PLAIN_HTTP:
        with socket.create_connection(("127.0.0.1", port), timeout=_TIMEOUT_SECONDS) as sock:
            send_cases(_Http1Client(sock), run, authority)
    elif run.route in {PROXIED_HTTP1, PROXIED_HTTP2}:
        offered = ("h2",) if run.route == PROXIED_HTTP2 else ("http/1.1",)
        raw = socket.create_connection(("127.0.0.1", proxy_port), timeout=_TIMEOUT_SECONDS)
        raw.sendall(f"CONNECT {authority} HTTP/1.1\r\nHost: {authority}\r\n\r\n".encode())
        assert raw.recv(1 << 16).startswith(b"HTTP/1.1 200 ")
        with client_context(offered).wrap_socket(raw, server_hostname=host) as sock:
            send_cases(Http2Client(sock) if run.route == PROXIED_HTTP2 else _Http1Client(sock), run, authority)
    else:
        offered = ("h2",) if run.route == HTTP2 else ("http/1.1",)
        with connect(port, offered=offered, host=host) as sock:
            send_cases(Http2Client(sock) if run.route == HTTP2 else _Http1Client(sock), run, authority)


def _post_a_record(entry: dict[str, str]) -> None:
    """Do what the page or worker of a Script Fingerprint does once the probe has finished: post a record."""
    (run,) = [run for run in SCRIPT_RUNS if run.name == entry["name"]]
    address = urlsplit(entry["url"])
    assert address.hostname is not None
    assert address.port is not None
    record = b'{"format": 2, "objects": [], "values": {}, "reports": []}'
    with connect(address.port, offered=("http/1.1",), host=address.hostname) as sock:
        http1_exchange(sock, "POST", run.done_path, authority=address.netloc, body=record)


def test_command_line_goes_through_every_run_and_says_how(tmp_path: Path) -> None:
    http1_port, http2_port, plain_http_port, proxy_port, script_port = free_tcp_ports(5)
    http3_port = unused_ports(1, socket.SOCK_DGRAM)[0]
    command = [
        sys.executable,
        "-m",
        "tools.capture",
        "--out",
        str(tmp_path),
        "--http1-port",
        str(http1_port),
        "--http2-port",
        str(http2_port),
        "--http3-port",
        str(http3_port),
        "--plain-http-port",
        str(plain_http_port),
        "--proxy-port",
        str(proxy_port),
        "--script-port",
        str(script_port),
        "--click-in",
        str(tmp_path / "no chrome here"),
    ]
    # Into a file: a pipe holds only so much, and a command that nobody reads yet stops there before it lists its runs.
    output_file = tmp_path / "output.txt"
    with (
        output_file.open("wb") as output_to,
        subprocess.Popen(
            command,
            cwd=_REPOSITORY,
            stdout=output_to,
            stderr=subprocess.STDOUT,
            # Else a file on Windows gets the system's encoding before Python 3.15.
            env=os.environ | {"PYTHONIOENCODING": "utf-8"},
        ) as process,
    ):
        try:
            runs_file = tmp_path / "runs.json"
            deadline = time.monotonic() + 30.0
            while not runs_file.exists():
                assert time.monotonic() < deadline, "no list of runs"
                assert process.poll() is None
                time.sleep(0.01)
            time.sleep(0.05)
            entries = json.loads(runs_file.read_text(encoding="utf-8"))["runs"]
            for entry in entries:
                if entry["fingerprint"] == "script":
                    _post_a_record(entry)
                else:
                    _go_through_run(entry, proxy_port)
            process.wait(timeout=30.0)
        finally:
            # It waits for every run, so a check that failed has to end it. One that has ended takes this as nothing.
            process.kill()
    output = output_file.read_text(encoding="utf-8")
    assert process.returncode == 0, output

    # The Script Fingerprint first, from a user data directory that has only had its seed.
    assert [entry["name"] for entry in entries] == [run.name for run in (*SCRIPT_RUNS, *RECORDING_RUNS)]
    assert [entry["fingerprint"] for entry in entries] == ["script"] * len(SCRIPT_RUNS) + ["wire"] * len(RECORDING_RUNS)
    assert all(entry["flags"] for entry in entries)
    assert all(entry["label"] for entry in entries)
    assert '--host-resolver-rules="MAP capture.test 127.0.0.1,' in output
    for run in RECORDING_RUNS:
        form = json.loads((tmp_path / f"{run.name}.json").read_text(encoding="utf-8"))
        assert list(form["requests"]) == [case.name for case in run.cases]
        peers = {
            connection["peer"]
            for connection in json.loads((tmp_path / f"{run.name}.raw.json").read_text(encoding="utf-8"))["connections"]
        }
        assert peers == {"127.0.0.1"}


def test_each_document_case_has_a_name_and_a_path_of_its_own_but_the_preflight_and_a_reconnection() -> None:
    names = [case.name for case in (*CASES, *DOCUMENT_CASES)]
    paths = [
        case.path for case in (*CASES, *DOCUMENT_CASES) if case.name not in {"preflight", "event_source_reconnect"}
    ]

    assert len(set(names)) == len(names)
    assert len(set(paths)) == len(paths)
    preflight, request = (case for case in DOCUMENT_CASES if case.path == "/case/fetch-post-json-cross-site")
    assert (preflight.name, preflight.carries) == ("preflight", "access-control-request-method")
    assert (request.name, request.carries) == ("fetch_post_json_cross_site", "content-type")
    # An EventSource reconnects to where it was, and says the last event's ID.
    stream, reconnection = (case for case in DOCUMENT_CASES if case.path == "/case/event-source-cross-site")
    assert (stream.name, stream.carries) == ("event_source_cross_site", None)
    assert (reconnection.name, reconnection.carries) == ("event_source_reconnect", "last-event-id")
    for run in DOCUMENT_RUNS:
        assert run.cases == DOCUMENT_CASES
        assert run.name.startswith("documents/")
        assert set(run.ordered) < set(run.cases)


def test_a_recording_session_takes_the_runs_of_their_own_directories_before_those_whose_hints_last() -> None:
    names = [run.name for run in RECORDING_RUNS]
    own = (*DOCUMENT_RUNS, *STYLE_RUNS, *CLICK_RUNS)

    assert [run for run in RECORDING_RUNS if run not in own] == list(RUNS)
    assert [run for run in RECORDING_RUNS if run in own] == list(own)
    assert max(names.index(run.name) for run in own) < names.index("cases/client_hints_http1")
    assert names.index("cases/proxy_http2") < min(names.index(run.name) for run in own)


def _form_of_cases_sent_directly(run: Run) -> dict[str, Json]:
    """Send each case of a run with no Chrome, over its run's protocol, and return the normal form of what came."""
    protocol = run.route
    with CaptureServer() as server:
        authority = server.authority(protocol, host=CASE_HOST)
        if protocol == HTTP3:
            with Http3Client(server.port(HTTP3), host=CASE_HOST) as client:
                send_cases(client, run, authority)
        else:
            offered = ("h2",) if protocol == HTTP2 else ("http/1.1",)
            with connect(server.port(protocol), offered=offered, host=CASE_HOST) as sock:
                send_cases(Http2Client(sock) if protocol == HTTP2 else _Http1Client(sock), run, authority)
        assert server.wait_for_page(protocol, _TIMEOUT_SECONDS, done_path=run.done_path)
        return normal_form(server.recording(protocol, host=CASE_HOST), run.cases, run.ordered)


@pytest.mark.parametrize(("name", "protocol"), _DOCUMENT_ROUTES.items())
def test_a_client_can_produce_every_document_case_of_a_run_directly(name: str, protocol: str) -> None:
    run = _RECORDING_RUNS_BY_NAME[name]
    assert run.route == protocol

    form = _form_of_cases_sent_directly(run)

    assert list(requests_of(form)) == [case.name for case in run.cases]
    assert form.get("order") == (None if protocol == HTTP1 else [case.name for case in run.ordered])
    assert request_of(form, "fetch_post_json_cross_site")["body"] == '{"json":"body"}'
    assert "body" not in request_of(form, "preflight")


class _Head:
    def __init__(self, target: str) -> None:
        self.target = target
        self.headers: tuple[tuple[str, str], ...] = ()


def _document_pages() -> dict[str, bytes]:
    """Return the body of each page and file that the pages of a document run name, from its first page on.

    A form that GETs sends its fields in the query, so its action gets them here too.
    """
    form_get = next(case.path for case in DOCUMENT_CASES if case.name == "navigation_form_get")
    submitted = {form_get.partition("?")[0]: form_get}
    bodies: dict[str, bytes] = {}
    queue = [DOCUMENT_RUNS[0].start_path]
    while queue:
        path = queue.pop()
        # The pages report there what went wrong.
        if path in bodies or path == "/case/failed":
            continue
        answer = respond_on("https", 8443, _Head(submitted.get(path, path)))
        assert answer.status in {200, 302}, path
        bodies[path] = answer.body
        text = answer.body.decode("latin-1") + dict(answer.headers).get("Location", "")
        queue += re.findall(r"/case/[a-z0-9-]+", text)
    return bodies


def test_the_pages_of_a_document_run_ask_for_every_case_of_it_or_chrome_does() -> None:
    pages = _document_pages()

    run = DOCUMENT_RUNS[0]
    reached = set(pages)
    assert run.done_path in reached
    for case in run.cases:
        if case.name == "favicon":
            # Chrome asks for it by itself, and the page says when it waited long enough.
            assert case.path not in "".join(page.decode("latin-1") for page in pages.values())
            assert case.refused_path in reached
        elif case.name == "navigation_form_get":
            path, _, query = case.path.partition("?")
            assert path in reached
            assert 'method="get"' in pages["/case/documents-forms"].decode()
            assert query == "name=mitto&a+b%26c=d+e%26f%2Bg"
        else:
            assert case.path in reached, case.name


def test_only_the_document_names_no_icon_so_chrome_asks_for_one_there_alone() -> None:
    pages = _document_pages()

    documents = {path: page.decode() for path, page in pages.items() if page.startswith(b"<!doctype html>")}
    assert _DOCUMENT_PATH in documents
    assert [path for path, page in documents.items() if 'rel="icon"' not in page] == [_DOCUMENT_PATH]


def test_the_document_asks_for_what_most_pages_do() -> None:
    page = respond_on("https", 8443, _Head(_DOCUMENT_PATH)).body.decode()

    for kind in ("style", "script", "image", "font"):
        assert f'rel="preload" href="/case/document-preload-{kind}" as="{kind}"' in page
    assert '<link rel="stylesheet" href="/case/document-style">' in page
    assert '<img src="/case/document-image-small" width="1" height="1" alt="">' in page
    assert '<img src="/case/document-image" alt="">' in page
    assert '<script src="/case/document-script-deferred" defer></script>' in page


def test_requests_with_credentials_can_read_their_answers_and_only_they_get_cookies() -> None:
    answer = respond_on("https", 8443, _Head("/case/credentials-cookie-set"))

    headers = [(name.lower(), value) for name, value in answer.headers]
    assert ("access-control-allow-origin", _PAGE_ORIGIN) in headers
    assert ("access-control-allow-credentials", "true") in headers
    assert ("access-control-allow-origin", "*") not in headers
    assert [value for name, value in headers if name == "set-cookie"] == [
        *(f"mitto=1; Path=/case/fetch-credentials-{mode}" for mode in ("omit", "same-origin", "include")),
        "mitto=1; Path=/case/event-source-credentials",
    ]
    for mode in ("omit", "same-origin", "include"):
        assert _answer_to(f"/case/fetch-credentials-{mode}")["Access-Control-Allow-Origin"] == _PAGE_ORIGIN


def test_the_preflight_is_answered_so_that_the_request_after_it_goes() -> None:
    answer = _answer_to("/case/fetch-post-json-cross-site")

    assert answer["Access-Control-Allow-Origin"] == "*"
    assert answer["Access-Control-Allow-Headers"] == "content-type"


def test_the_cookie_of_the_traversal_back_is_set_for_its_page_alone_and_cleared() -> None:
    assert _answer_to("/case/history-cookie-set")["Set-Cookie"] == "mitto=1; Path=/case/navigation-history-back"
    assert _answer_to("/case/history-cookie-clear")["Set-Cookie"] == (
        "mitto=; Max-Age=0; Path=/case/navigation-history-back"
    )


def test_the_frames_page_sets_a_cookie_of_each_same_site_for_the_nested_frame_alone() -> None:
    answer = respond_on("https", 8443, _Head("/case/documents-frames"))

    cookies = [value for name, value in answer.headers if name == "Set-Cookie"]
    assert cookies == [
        f"{same_site.lower()}=1; Path=/case/{path}; Secure; SameSite={same_site}"
        for path in ("frame-nested", "frame-nested-fetch")
        for same_site in ("Strict", "Lax", "None")
    ]
    frame = respond_on("https", 8443, _Head("/case/frame-cross-site")).body.decode()
    assert f'<iframe src="{_PAGE_ORIGIN}/case/frame-nested"></iframe>' in frame


def test_each_case_of_style_and_clicks_has_a_name_and_a_path_of_its_own_and_a_run_over_each_protocol() -> None:
    every = (*CASES, *DOCUMENT_CASES, *STYLE_CASES, *CLICK_CASES)
    names = [case.name for case in every]
    paths = [case.path for case in every if case.name not in {"preflight", "event_source_reconnect"}]

    assert len(set(names)) == len(names)
    assert len(set(paths)) == len(paths)
    for runs, cases, directory in ((STYLE_RUNS, STYLE_CASES, "style/"), (CLICK_RUNS, CLICK_CASES, "clicks/")):
        assert [run.route for run in runs] == [HTTP1, HTTP2, HTTP3]
        assert {run.start_path for run in runs} == {runs[0].start_path}
        for run in runs:
            assert run.cases == cases
            assert run.name.startswith(directory)
            assert run.ordered == ()
    # Chrome asks for neither, and the page says when it has asked for everything else.
    not_asked = {case.name: case.refused_path for case in STYLE_CASES if case.refused_path is not None}
    assert set(not_asked) == {"style_image_not_rendered", "style_font_unused"}
    assert len(set(not_asked.values())) == len(not_asked)
    assert all(case.refused_path is None for case in CLICK_CASES)


@pytest.mark.parametrize(("name", "protocol"), _STYLE_AND_CLICK_ROUTES.items())
def test_a_client_can_produce_every_style_and_click_case_of_a_run_directly(name: str, protocol: str) -> None:
    run = _RECORDING_RUNS_BY_NAME[name]
    assert run.route == protocol

    form = _form_of_cases_sent_directly(run)

    assert list(requests_of(form)) == [case.name for case in run.cases]


def _pages_from(start: str) -> dict[str, str]:
    """Return the body of each page and file that the pages from `start` on name, but the path of what went wrong."""
    bodies: dict[str, str] = {}
    queue = [start]
    while queue:
        path = queue.pop()
        if path in bodies or path == "/case/failed":
            continue
        answer = respond_on("https", 8443, _Head(path))
        assert answer.status == 200, path
        bodies[path] = answer.body.decode("latin-1")
        queue += re.findall(r"/case/[a-z0-9-]+", bodies[path])
    return bodies


@pytest.mark.parametrize("run", [STYLE_RUNS[0], CLICK_RUNS[0]], ids=lambda run: run.name)
def test_the_pages_of_a_style_or_clicks_run_name_every_case_of_it_and_end_it(run: Run) -> None:
    pages = _pages_from(run.start_path)

    assert run.done_path in pages
    for case in run.cases:
        assert case.path in pages, case.name
        if case.refused_path is not None:
            assert case.refused_path in pages, case.name


def _unicode_range(face: str) -> range:
    found = re.search(r"unicode-range: U\+([0-9A-F]+)-([0-9A-F]+);", face)
    assert found is not None
    return range(int(found[1], 16), int(found[2], 16) + 1)


def test_of_the_two_faces_of_the_page_s_font_only_one_has_a_character_of_its_text() -> None:
    page = _pages_from(STYLE_START_PATH)[STYLE_START_PATH]
    faces = re.findall(r"@font-face \{ font-family: mitto-style; src: url\(\"([^\"]+)\"\); ([^}]*)\}", page)
    text = re.search(r'<p class="mitto-style">([^<]*)</p>', page)

    assert text is not None
    assert [path for path, _ in faces] == ["/case/style-font", "/case/style-font-unused"]
    used, unused = (_unicode_range(face) for _, face in faces)
    assert all(ord(character) in used for character in text[1])
    assert not any(ord(character) in unused for character in page)


def test_the_image_that_chrome_does_not_ask_for_is_inside_an_element_that_shows_nothing() -> None:
    pages = _pages_from(STYLE_START_PATH)
    sheet = pages["/case/style-sheet"]

    assert '<div class="hidden"><div class="not-rendered"></div></div>' in pages[STYLE_START_PATH]
    assert ".hidden { display: none; }" in sheet
    assert '.not-rendered { background-image: url("/case/style-image-not-rendered");' in sheet


class _StyledElements(HTMLParser):
    """The elements of a page that have a class or a background image of their own, each with whether it or an element
    around it is far below the viewport."""

    _VOID = frozenset({"br", "img", "input", "link", "meta"})

    def __init__(self, page: str) -> None:
        super().__init__()
        self.below: list[tuple[str, bool]] = []
        self._open: list[tuple[str, bool]] = []
        self.feed(page)
        self.close()

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        values = dict(attrs)
        style = values.get("style") or ""
        below = any(outer for _, outer in self._open) or style == "position: absolute; top: 10000px"
        if "class" in values or "background-image" in style:
            self.below.append((values.get("class") or style.split(";")[0], below))
        if tag not in self._VOID:
            self._open.append((tag, below))

    def handle_endtag(self, tag: str) -> None:
        while self._open and self._open.pop()[0] != tag:
            pass


def test_every_image_of_the_first_style_page_is_far_below_the_viewport() -> None:
    """Layout raises the priority of an image in the viewport, before or after its request starts, whichever it is."""
    page = _pages_from(STYLE_START_PATH)[STYLE_START_PATH]

    assert _StyledElements(page).below == [
        ("mitto-style", True),
        ("background", True),
        ("list", True),
        ("border", True),
        ("mask", True),
        ("cursor", True),
        ("content", True),
        ("cross-site", True),
        ("background-image: url(/case/style-image-inline)", True),
        ("hidden", True),
        ("not-rendered", True),
    ]
    # Closed early, the element that is far below no longer holds those after it.
    early = page.replace('<div class="cross-site">', '</div><div class="cross-site">', 1)
    assert ("cross-site", False) in _StyledElements(early).below


def test_each_part_of_the_first_style_page_says_by_itself_when_it_is_done() -> None:
    """So that the replay of a case of one part waits for that part alone, whose maker may land before the others'."""
    pages = _pages_from(STYLE_START_PATH)

    for done in (STYLE_IMAGES_AND_FONTS_DONE_PATH, STYLE_PAINT_WORKLETS_DONE_PATH, STYLE_CSS_MODULES_DONE_PATH):
        assert done in pages
        assert pages[STYLE_START_PATH].count(done) == 1, done


def test_only_the_images_whose_priority_layout_decides_wait_for_their_answers() -> None:
    runs = (*RECORDING_RUNS, *RESUMPTION_RUNS)
    paths = {path for run in runs for path in (run.start_path, run.done_path)}
    paths |= {path for run in runs for case in run.cases for path in (case.path, case.refused_path) if path}
    paths |= set(_pages_from(STYLE_START_PATH))
    held = {path for path in paths if respond_on("https", 8443, _Head(path)).hold}
    page = _pages_from(STYLE_PRIORITY_PATH)[STYLE_PRIORITY_PATH]

    assert held == {"/case/priority-image-in-viewport", "/case/priority-image-below"}
    assert all(respond_on("https", 8443, _Head(path)).hold == 1.5 for path in held)
    # The first is far below and the other at the top of the page, and neither says its size, so neither is small. The
    # one in the viewport comes second, so that over HTTP/2 it depends on the other until its priority rises.
    assert '<img src="/case/priority-image-below" alt="" style="position: absolute; top: 10000px">' in page
    assert '<img src="/case/priority-image-in-viewport" alt="">' in page
    assert page.index("priority-image-below") < page.index("priority-image-in-viewport")
    # An image that failed is complete by the window's load too, and has no width, and the run must not end then.
    assert "image.naturalWidth === 0" in page


def test_each_page_of_the_clicks_waits_for_a_click_on_its_next_element() -> None:
    pages = _pages_from(CLICKS_START_PATH)
    link, form, window = (pages[case.path] for case in CLICK_CASES)

    assert '<a id="next" hidden href="/case/user-link">' in pages[CLICKS_START_PATH]
    assert '<form method="post" action="/case/user-form">' in link
    assert '<button id="next" hidden>' in link
    assert '<button id="next" hidden>' in form
    assert 'next.addEventListener("click", () => {' in form
    assert 'open("/case/user-window-open")' in form
    # The window that the click opens ends the run and closes, so that the window that Chrome started with is left.
    assert 'get("/case/clicks-done").then(() => close())' in window
    assert 'id="next"' not in window
