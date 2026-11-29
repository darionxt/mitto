"""Tests of a Page's EventSource, through Session._open_page() and AsyncSession._open_page(), which stay private until
M10.

Blink's EventSource and EventSourceParser decide what a page sees, and its Request Kind what goes on the wire: a GET of
text/event-stream in mode cors, of cache mode no-store, which says the last event's ID when it connects again. A local
server stands for the page's origin, and a caller's request of the same kind is held to the same lines as the Page's.
Each test needs a native library with the Page program beside it.
"""

from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._page import Page
from tests.test_page_requests import _Route, _Server, _value  # pyright: ignore[reportPrivateUsage]

pytestmark = pytest.mark.usefixtures("both_apis")

# Longer than any local load takes, even on a busy runner.
_TIMEOUT_SECONDS = 30.0

_EVENT_STREAM = "text/event-stream"


@pytest.fixture
def server() -> Iterator[_Server]:
    with _Server() as page_server:
        yield page_server


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session through each API in turn, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with mitto.Session() as session:
        yield session


def _open_page(session: mitto.Session, url: str) -> Page:
    return session._open_page(url, timeout=_TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]


def _stream(server: _Server, path: str, body: str, content_type: str = _EVENT_STREAM, status: int = 200) -> None:
    server.routes[path] = _Route(body.encode(), status, [("Content-Type", content_type)])


# What a page's script records of an EventSource of `url` until it has seen `messages` messages, or the source closes.
_WATCH = """
new Promise((resolve) => {
  const source = new EventSource(%s);
  const seen = [['created', source.readyState, source.url === new URL(%s, location.href).href]];
  let messages = 0;
  source.onopen = () => seen.push(['open', source.readyState]);
  source.onmessage = (event) => {
    seen.push(['message', event.data, event.lastEventId, event.origin === location.origin, event.isTrusted]);
    messages += 1;
    if (messages === %d) {
      source.close();
      seen.push(['closed', source.readyState]);
      resolve(seen);
    }
  };
  source.onerror = () => {
    seen.push(['error', source.readyState]);
    if (source.readyState === EventSource.CLOSED) resolve(seen);
  };
})
"""


def _watch(page: Page, url: str, messages: int) -> Any:
    return page.evaluate(_WATCH % (repr(url), repr(url), messages), timeout=_TIMEOUT_SECONDS)


def test_an_event_source_reconnects_with_the_last_event_id_as_a_callers_event_source(
    session: mitto.Session, server: _Server
) -> None:
    _stream(server, "/events", "retry: 50\nid: one\ndata: first\ndata: second\n\n")
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        seen = _watch(page, "/events", 2)

    assert seen == [
        ["created", 0, True],
        ["open", 1],
        ["message", "first\nsecond", "one", True, True],
        # The stream ended, and the source connects again after the time that it set.
        ["error", 0],
        ["open", 1],
        ["message", "first\nsecond", "one", True, True],
        ["closed", 2],
    ]
    first, again = server.headers_of("/events")
    session.get(server.url("/events"), kind="event_source", initiator=url)
    session.get(server.url("/events"), kind="event_source", initiator=url, headers={"Last-Event-ID": "one"})
    caller_first, caller_again = server.headers_of("/events")[2:]
    assert first == caller_first
    assert again == caller_again
    assert _value(first, "Accept") == _EVENT_STREAM
    assert _value(first, "Last-Event-ID") is None
    assert _value(again, "Last-Event-ID") == "one"
    assert _value(first, "Pragma") == "no-cache"
    assert _value(first, "Cache-Control") == "no-cache"
    assert _value(first, "Sec-Fetch-Mode") == "cors"
    assert _value(first, "Sec-Fetch-Dest") == "empty"


@pytest.mark.parametrize(
    ("content_type", "status", "message"),
    [
        (
            "text/plain",
            200,
            'EventSource\'s response has a MIME type ("text/plain") that is not "text/event-stream". Aborting the '
            "connection.",
        ),
        (
            "text/event-stream; charset=iso-8859-1",
            200,
            'EventSource\'s response has a charset ("iso-8859-1") that is not UTF-8. Aborting the connection.',
        ),
        (_EVENT_STREAM, 204, None),
        (_EVENT_STREAM, 500, None),
    ],
)
def test_an_event_source_gives_up_on_a_response_that_is_no_event_stream(
    session: mitto.Session, server: _Server, content_type: str, status: int, message: str | None
) -> None:
    _stream(server, "/events", "data: never\n\n", content_type, status)
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        seen = _watch(page, "/events", 1)
        console = [message.text for message in page.console_messages if "EventSource" in message.text]

    assert seen == [["created", 0, True], ["error", 2]]
    assert len(server.headers_of("/events")) == 1
    assert console == ([message] if message else [])


def test_an_invalid_url_throws_chromes_syntax_error(session: mitto.Session, server: _Server) -> None:
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        thrown = page.evaluate(
            "try { new EventSource('http://[/'); } catch (error) { [error.name, error.message]; }",
            timeout=_TIMEOUT_SECONDS,
        )

    assert thrown == [
        "SyntaxError",
        "Failed to construct 'EventSource': Cannot open an EventSource to 'http://[/'. The URL is invalid.",
    ]


def test_a_workers_event_source_asks_as_its_other_requests_do(session: mitto.Session, server: _Server) -> None:
    _stream(server, "/events", "id: two\ndata: from a worker\n\n")
    server.routes["/worker.js"] = _Route(
        b"const source = new EventSource('/events');"
        b" source.onmessage = (event) => { source.close(); postMessage([event.data, event.lastEventId, source.url]); };",
        200,
        [("Content-Type", "text/javascript")],
    )
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        got = page.evaluate(
            "new Promise((resolve) => { new Worker('/worker.js').onmessage = (event) => resolve(event.data); })",
            timeout=_TIMEOUT_SECONDS,
        )

    assert got == ["from a worker", "two", server.url("/events")]
    (lines,) = server.headers_of("/events")
    assert _value(lines, "Accept") == _EVENT_STREAM
    assert _value(lines, "Referer") == server.url("/worker.js")
    # A worker's requests carry no client hints.
    assert not [name for name, _ in lines if name.lower().startswith("sec-ch-")]


def test_an_event_source_of_a_local_scheme_or_a_url_with_credentials_does_as_chromes(
    session: mitto.Session, server: _Server
) -> None:
    _stream(server, "/events", "data: x\n\n")
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        seen = page.evaluate(
            """
            (async () => {
              const first = (source) => new Promise((resolve) => {
                const seen = [];
                source.onopen = () => seen.push(['open', source.readyState]);
                source.onmessage = (e) => { seen.push(['message', e.data, e.origin]); source.close(); resolve(seen); };
                source.onerror = () => { seen.push(['error', source.readyState]); source.close(); resolve(seen); };
              });
              const result = {};
              result.credentials = await first(new EventSource(location.href.replace('http://', 'http://user:pass@')
                + 'events'));
              const blob = URL.createObjectURL(new Blob(['data: from a blob\\n\\n'], {type: 'text/event-stream'}));
              const revoked = new EventSource(blob);
              URL.revokeObjectURL(blob);
              result.revoked = await first(revoked);
              const live = URL.createObjectURL(new Blob(['data: from a blob\\n\\n'], {type: 'text/event-stream'}));
              result.live = await first(new EventSource(live));
              result.data = await first(new EventSource('data:text/event-stream,data:%20from%20data%0A%0A'));
              return result;
            })()
            """,
            timeout=_TIMEOUT_SECONDS,
        )

    # As Chrome for Testing 157 does: a URL with a user or a password is refused before it goes, a blob that has gone
    # fails as the network does, and a blob or a data: URL streams with its own origin.
    assert seen == {
        "credentials": [["error", 2]],
        "revoked": [["error", 0]],
        "live": [["open", 1], ["message", "from a blob", server.origin]],
        "data": [["open", 1], ["message", "from data", "null"]],
    }
    assert not server.headers_of("/events")


def test_a_last_event_id_goes_as_its_utf_8_bytes_as_a_callers_latin_1_line(
    session: mitto.Session, server: _Server
) -> None:
    _stream(server, "/events", "retry: 50\nid: café ☕\ndata: x\n\n")
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        seen = _watch(page, "/events", 2)

    assert seen[2] == ["message", "x", "café ☕", True, True]
    _, again = server.headers_of("/events")
    last_event_id = "café ☕".encode().decode("latin-1")
    session.get(server.url("/events"), kind="event_source", initiator=url, headers={"Last-Event-ID": last_event_id})
    assert again == server.headers_of("/events")[-1]
    assert _value(again, "Last-Event-ID") == last_event_id


def test_a_charset_that_is_not_utf_8_counts_as_none(session: mitto.Session, server: _Server) -> None:
    # The bytes of the names as they go: a charset of UTF-8 "café", one of the UTF-8 of the noncharacter U+FDD0, and one
    # of a byte that is not UTF-8.
    _stream(server, "/utf8", "data: x\n\n", "text/event-stream; charset=cafÃ©")
    _stream(server, "/noncharacter", "data: x\n\n", "text/event-stream; charset=a\xef\xb7\x90")
    _stream(server, "/invalid", "data: x\n\n", "text/event-stream; charset=cafÿ")
    url = server.page("/", "<p>events</p>")

    with _open_page(session, url) as page:
        named = _watch(page, "/utf8", 1)
        noncharacter = _watch(page, "/noncharacter", 1)
        unnamed = _watch(page, "/invalid", 1)
        console = [message.text for message in page.console_messages if "EventSource" in message.text]

    # As Chrome for Testing 157 does: Blink reads the parsed charset as UTF-8, noncharacters and all, and has none where
    # it is not.
    assert named == [["created", 0, True], ["error", 2]]
    assert noncharacter == [["created", 0, True], ["error", 2]]
    assert unnamed[-2:] == [["message", "x", "", True, True], ["closed", 2]]
    assert console == [
        'EventSource\'s response has a charset ("café") that is not UTF-8. Aborting the connection.',
        'EventSource\'s response has a charset ("a\ufdd0") that is not UTF-8. Aborting the connection.',
    ]
