"""Tests of what document.domain does in a Page, on local servers.

tests/document_domain_cases.js runs in a Page at http://dd.test, whose frames, of tests/document_domain_frame.js's
documents at a.dd.test, at b.dd.test on another port, at the page's origin and at http://127.0.0.1, set document.domain
and touch each other's documents: what the setter throws or sets, of a document of no window, of a removed frame, of a
data: URL, under a sandbox, of a domain that does not parse, is empty, is no suffix or is a top-level domain, what an
origin-keyed agent cluster ignores, and what the windows reach of each other as they set it, alike or not, or one alone,
by the named getter too, and from a document that the page's document.open() aliased, and what frames that take the
page's origin share of its domain and reach: an initial empty document, srcdocs, an about:blank and a sandboxed srcdoc,
and what commits: a frame's window kept or not as the page set its domain, a javascript: URL's result, a fragment
navigation, and the load that a frame's element hears after one, as the frame's popstate listener sets a domain; what
the named getter gives the page of a frame of another site's frame; which callbacks run once a frame's domain parts it
from the page: listeners that the page added at the frame's window, the frame's setTimeout that the page calls, and a
resolver of the frame whose first lookup parts them; and which element a frame's navigate event names as its source. A
cross-origin isolated top-level document at http://127.0.0.1 sets it too.
tests/document_domain_settings_cases.js runs in Pages whose header or settings change what document.domain does: a
site-keyed page at http://127.0.0.1 whose frame reads Notification.permission, the same page with two frames that
Document-Isolation-Policy isolates, one of which navigates itself to about:blank and the other of which the page
navigates to a fragment, a page at http://s3.amazonaws.com, a public suffix itself, whose frame at foo.amazonaws.com
sets the same domain as it, and Pages with OriginIsolationHeader off and with DocumentOpenOriginAliasRemoval on.

tests/data/document_domain_cases.json holds what headless Chrome for Testing 157.0.8103.79 gave for the same, with every
host mapped to 127.0.0.1 and those features switched as Chrome's --disable-blink-features and --enable-blink-features
switch them: each record, the console's warnings of document.domain and its uncaught errors, each sorted, with origins
named as the record names them.
"""

import contextlib
import dataclasses
import http.server
import json
import threading
import time
import urllib.parse
from collections.abc import Generator, Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._native import PrivateSettings
from tests.local_server import QuietServer

_TIMEOUT_SECONDS = 120
_TESTS = Path(__file__).parent
_CASES = (_TESTS / "document_domain_cases.js").read_text()
_SETTINGS_CASES = (_TESTS / "document_domain_settings_cases.js").read_text()
_FRAME_SCRIPT = (_TESTS / "document_domain_frame.js").read_bytes()
_FRAME = b'<!doctype html><title>frame</title><body><script src="/frame.js"></script>'
_PAGE = b"<!doctype html><title>page</title><body>"
_COI = b"<!doctype html><title>coi</title><body>"
_AS_CHROME = json.loads((_TESTS / "data" / "document_domain_cases.json").read_text())


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


class _Handler(http.server.BaseHTTPRequestHandler):
    """Answers /frame with a document of tests/document_domain_frame.js, /isolated-frame with one that
    Document-Isolation-Policy isolates, /coi with a cross-origin isolated empty one, /sitekeyed with an empty one that
    asks for a site-keyed agent cluster, and any other path with an empty document."""

    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        path = self.path.partition("?")[0]
        body, content_type, headers = _PAGE, "text/html", []
        if path == "/frame.js":
            body, content_type = _FRAME_SCRIPT, "text/javascript"
        elif path == "/frame":
            body = _FRAME
        elif path == "/isolated-frame":
            body = _FRAME
            headers = [("Document-Isolation-Policy", "isolate-and-require-corp")]
        elif path == "/coi":
            body = _COI
            headers = [("Cross-Origin-Opener-Policy", "same-origin"), ("Cross-Origin-Embedder-Policy", "require-corp")]
        elif path == "/sitekeyed":
            headers = [("Origin-Agent-Cluster", "?0")]
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@contextlib.contextmanager
def _serving(count: int) -> Generator[list[int]]:
    """The ports of `count` servers of _Handler on 127.0.0.1, which poll often, so that they all shut down quickly."""
    servers = [QuietServer(("127.0.0.1", 0), _Handler) for _ in range(count)]
    for server in servers:
        threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    try:
        yield [server.server_port for server in servers]
    finally:
        for server in servers:
            server.shutdown()
            server.server_close()


@pytest.fixture
def ports() -> Iterator[list[int]]:
    """The ports of the page's servers: its own, B's and IP's."""
    with _serving(3) as ports:
        yield ports


def _named(text: str, ports: list[int]) -> str:
    names = {
        f"http://dd.test:{ports[0]}": "PAGE",
        f"http://a.dd.test:{ports[0]}": "A",
        f"http://b.dd.test:{ports[1]}": "B",
        f"http://127.0.0.1:{ports[2]}": "IP",
    }
    for origin in sorted(names, key=len, reverse=True):
        text = text.replace(origin, names[origin])
    return text


def _warnings(page: Any, ports: list[int]) -> list[str]:
    lines: list[str] = []
    for message in page.console_messages:
        if message.text.startswith("document.domain "):
            assert message.level == "warning", message
            lines.append(_named(message.text, ports))
    return sorted(lines)


def _session() -> mitto.Session:
    return mitto.Session(_settings=PrivateSettings(host_resolver_rules="MAP * 127.0.0.1"))


@pytest.mark.usefixtures("page_program")
def test_document_domain_does_what_chrome_s_does(ports: list[int]) -> None:
    url = f"http://dd.test:{ports[0]}/app/page?{ports[1]},{ports[2]}"
    expected = _AS_CHROME["frames"]
    with _session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
        end = time.monotonic() + 15
        while len(page.uncaught_errors) < len(expected["uncaught"]) and time.monotonic() < end:
            time.sleep(0.05)
        uncaught = sorted(_named(text, ports) for text in page.uncaught_errors)
        warnings = _warnings(page, ports)

    assert set(record) == set(expected["record"])
    for section, cases in expected["record"].items():
        assert set(record[section]) == set(cases), section
        for case, value in cases.items():
            assert record[section][case] == value, f"{section}: {case}"
    assert warnings == expected["console"]
    # The console's message of each read that nothing caught names what parted the windows, as the SecurityError's
    # does not.
    assert uncaught == expected["uncaught"]


@pytest.mark.usefixtures("page_program")
def test_a_cross_origin_isolated_document_ignores_document_domain(ports: list[int]) -> None:
    expected = _AS_CHROME["cross-origin isolated top"]
    script = """(() => {
      let set;
      try {
        document.domain = "127.0.0.1";
        set = "set " + document.domain;
      } catch (error) {
        set = error.name + ": " + error.message;
      }
      return { coi: crossOriginIsolated, set };
    })()"""
    url = f"http://127.0.0.1:{ports[2]}/coi"
    with _session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(script, timeout=_TIMEOUT_SECONDS)
        warnings = _warnings(page, ports)

    assert record == expected["record"]
    assert warnings == expected["console"]


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize(
    ("case", "url", "enable", "disable"),
    [
        ("secure", "http://127.0.0.1:{port}/sitekeyed", (), ()),
        ("origin isolation header off", "http://127.0.0.1:{port}/page", (), ("OriginIsolationHeader",)),
        ("document.open alias removal", "http://dd.test:{port}/page", ("DocumentOpenOriginAliasRemoval",), ()),
        ("isolated frames", "http://127.0.0.1:{port}/sitekeyed", (), ()),
        ("public suffix host", "http://s3.amazonaws.com:{port}/page", (), ()),
    ],
    ids=[
        "secure",
        "origin-isolation-header-off",
        "document-open-alias-removal",
        "isolated-frames",
        "public-suffix-host",
    ],
)
def test_a_header_or_a_feature_changes_what_document_domain_does(
    case: str,
    url: str,
    enable: tuple[str, ...],
    disable: tuple[str, ...],
    ports: list[int],
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    to_option = _native.PageFeatures.to_option

    def switched(features: _native.PageFeatures) -> dict[str, object]:
        return to_option(
            dataclasses.replace(
                features,
                enable_blink_features=(*features.enable_blink_features, *enable),
                disable_blink_features=(*features.disable_blink_features, *disable),
            )
        )

    monkeypatch.setattr(_native.PageFeatures, "to_option", switched)
    expected = _AS_CHROME[case]
    origin = url.format(port=ports[0]).rsplit("/", 1)[0]
    page_url = f"{url.format(port=ports[0])}?case={urllib.parse.quote(case)}"
    with _session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        record = page.evaluate(_SETTINGS_CASES, timeout=_TIMEOUT_SECONDS)
        end = time.monotonic() + 15
        while len(page.uncaught_errors) < len(expected["uncaught"]) and time.monotonic() < end:
            time.sleep(0.05)
        # "public suffix host"'s frame, at foo.amazonaws.com on the page's port, is named FRAME.
        frame_origin = f"http://foo.amazonaws.com:{ports[0]}"
        uncaught = sorted(text.replace(origin, "PAGE").replace(frame_origin, "FRAME") for text in page.uncaught_errors)
        warnings = sorted(
            message.text.replace(origin, "PAGE")
            for message in page.console_messages
            if message.text.startswith("document.domain ")
        )

    assert record == expected["record"]
    assert warnings == expected["console"]
    assert uncaught == expected["uncaught"]
