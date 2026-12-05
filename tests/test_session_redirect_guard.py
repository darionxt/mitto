"""A plain Session's redirects, held to what the Session did before a Page's redirects waited for the Page.

A Page's own requests hold each redirect until the Page has checked it against its Content-Security-Policies (messages
320 and 321). A request of a Session without a Page must go on exactly as before. tests/data/redirect_guard.json holds
what these scenarios gave on main 7421eeef's build, before that change: the events of each request in order, what each
hop sent to each origin, and how the request ended. The read timer of a hop after a redirect is checked by its rule, as
timing tests are: it runs from the next hop, not from the redirect, as it did on main, where it ended the request about a
second after that hop arrived with a read timeout of half a second, as a timer that saw bytes sent starts again once.

They need a native library.
"""

from __future__ import annotations

import functools
import json
import threading
import time
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

from mitto._native import (
    BodyAvailable,
    Finished,
    NativeEvent,
    NativeRequest,
    RedirectFollowed,
    ResponseStarted,
    Session,
)
from mitto._timeout import Timeout
from tests.test_redirects import REQUEST_BODY, SECRET, RedirectServer

pytestmark = pytest.mark.usefixtures("native_library")

_RECORD_FILE = Path(__file__).parent / "data" / "redirect_guard.json"
_EVENT_TIMEOUT_SECONDS = 30.0
# Response lines that change with the time or the machine.
_UNSTABLE_LINES = frozenset({"date", "server"})
# The read timer of the scenario whose next hop holds its answer, and how long that hop holds it.
_READ_TIMEOUT_SECONDS = 0.5
_HOLD_MILLISECONDS = 3000


@pytest.fixture
def origins() -> Iterator[tuple[RedirectServer, RedirectServer]]:
    """Two servers, origins {A} and {B}."""
    servers = (RedirectServer(), RedirectServer())
    for server in servers:
        threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
    try:
        yield servers
    finally:
        for server in servers:
            server.shutdown()
            server.server_close()


@functools.cache
def _record() -> dict[str, Any]:
    """What main 7421eeef's build gave for the scenarios below."""
    return json.loads(_RECORD_FILE.read_text(encoding="utf-8"))


def _labelled(text: str, servers: tuple[RedirectServer, RedirectServer]) -> str:
    return text.replace(servers[0].url, "{A}").replace(servers[1].url, "{B}")


def _lines(headers: tuple[tuple[str, str], ...], servers: tuple[RedirectServer, RedirectServer]) -> list[list[str]]:
    return [[name, _labelled(value, servers)] for name, value in headers if name.lower() not in _UNSTABLE_LINES]


def _record_of(event: NativeEvent, servers: tuple[RedirectServer, RedirectServer]) -> list[Any]:
    match event:
        case RedirectFollowed(status=status, url=url, headers=headers):
            return ["redirect", status, _labelled(url, servers), _lines(headers, servers)]
        case ResponseStarted(status=status, protocol=protocol, url=url, headers=headers, from_cache=from_cache):
            return ["response", status, protocol, _labelled(url, servers), _lines(headers, servers), from_cache]
        case Finished(net_error=net_error):
            return ["finished", net_error]
        case _:
            return ["body"]


def _run(request: NativeRequest, servers: tuple[RedirectServer, RedirectServer]) -> dict[str, Any]:
    """Take every event of `request`, reading its body as it comes: the events, without BodyAvailable, whose number
    depends on how the body comes, and the size of the body."""
    events: list[list[Any]] = []
    size = 0
    while True:
        event = request.next_event(_EVENT_TIMEOUT_SECONDS)
        assert event is not None
        if not isinstance(event, BodyAvailable):
            events.append(_record_of(event, servers))
        if isinstance(event, Finished):
            return {"events": events, "body": size}
        if isinstance(event, ResponseStarted | BodyAvailable):
            while chunk := request.read():
                size += len(chunk)


def _sent(server: RedirectServer, servers: tuple[RedirectServer, RedirectServer]) -> list[list[Any]]:
    """What each hop sent to `server`: its method, path, the names of its lines, whether it had Authorization and its
    body."""
    return [
        [
            received.method,
            _labelled(received.path, servers),
            sorted(received.headers),
            "authorization" in received.headers,
            received.body.decode("latin-1"),
        ]
        for received in server.received
    ]


def chain_scenario(servers: tuple[RedirectServer, RedirectServer]) -> dict[str, Any]:
    """A POST with a body and Authorization, through a 307 and a 301 on {A}, a 302 and a 303 on {B}, back to {A}."""
    a, b = servers
    final = f"{a.url}/final"
    hop4 = f"{b.url}/status/303?to={final}"
    hop3 = f"{b.url}/status/302?to={hop4}"
    hop2 = f"{a.url}/status/301?to={hop3}"
    first = f"{a.url}/status/307?to={hop2}"
    with (
        Session() as session,
        session.start(first, headers=(("Authorization", SECRET),), method="POST", body=REQUEST_BODY) as request,
    ):
        run = _run(request, servers)
    return {**run, "sent": {"A": _sent(a, servers), "B": _sent(b, servers)}}


def unfollowed_scenario(servers: tuple[RedirectServer, RedirectServer]) -> dict[str, Any]:
    """A redirect that the request does not follow, which is its response."""
    a, b = servers
    with Session() as session, session.start(f"{a.url}/status/302?to={b.url}/final", follow_redirects=False) as request:
        run = _run(request, servers)
    return {**run, "sent": {"A": _sent(a, servers), "B": _sent(b, servers)}}


def read_timeout_scenario(servers: tuple[RedirectServer, RedirectServer]) -> tuple[dict[str, Any], float]:
    """A redirect to a hop that holds its answer past the read timer: the run, and how long after that hop arrived the
    request ended."""
    a, b = servers
    url = f"{a.url}/status/302?to={b.url}/hold/{_HOLD_MILLISECONDS}"
    with Session() as session, session.start(url, timeout=Timeout(read=_READ_TIMEOUT_SECONDS)) as request:
        run = _run(request, servers)
        ended = time.monotonic()
    assert len(b.held_at) == 1
    return {**run, "sent": {"A": _sent(a, servers), "B": _sent(b, servers)}}, ended - b.held_at[0]


def test_a_chain_of_redirects_goes_as_it_went(origins: tuple[RedirectServer, RedirectServer]) -> None:
    assert chain_scenario(origins) == _record()["chain"]


def test_a_redirect_that_is_not_followed_goes_as_it_went(origins: tuple[RedirectServer, RedirectServer]) -> None:
    assert unfollowed_scenario(origins) == _record()["unfollowed"]


@pytest.mark.alone
def test_the_read_timer_of_the_next_hop_runs_from_that_hop(origins: tuple[RedirectServer, RedirectServer]) -> None:
    run, after_hop = read_timeout_scenario(origins)

    assert run == _record()["read_timeout"]
    # The timer ran from the next hop, as it did on main: not out before a read timeout had passed since that hop
    # arrived, and out before the hop answered.
    assert _READ_TIMEOUT_SECONDS * 0.8 <= after_hop < _HOLD_MILLISECONDS / 1000
