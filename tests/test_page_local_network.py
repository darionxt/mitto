"""Tests of what a page reaches on the caller's machine and network, on local servers.

The pages and the servers are those of tests/local_network_pages.py, where a private setting says which server counts as
one of the internet or of a local network, as Chrome's `--ip-address-space-overrides` says it. The expected values in
tests/data/local_network_cases.json are what headless Chrome for Testing 157.0.8103.79 gave for the same pages, with the
same host rules, the same twice. That nothing reached a server is read from the server's own record, and never from what
the page saw.
"""

import contextlib
import time
from collections.abc import Generator, Iterable
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._native import PrivateSettings
from tests.local_network_pages import (
    CASES,
    HOST_RESOLVER_RULES,
    PRIVATE_CERTIFICATE_SPKI_HASH,
    PageCase,
    Servers,
    read_cases,
)

_TIMEOUT_SECONDS = 120
_AS_CHROME = read_cases(Path(__file__).parent / "data" / "local_network_cases.json")
# The servers of the caller's own machine and network.
_PRIVATE = ("near", "own", "own tls")
_HELD_KINDS = ("fetches", "streams", "elements", "frames", "worker")
# Chrome opens a connection for a navigation before it checks it, so the server of a frame that a policy blocks, or whose
# URL has a user and a password, sees one with no request. docs/runtime.md lists that among the Known Gaps.
_CONNECTED_BEFORE_ITS_CHECK = {"permission-blocked-frame": "own", "permission-not-started": "own"}
# What Chrome's console has more than once for one request of a frame, as the page and the frame each told the recorder.
_TOLD_TWICE = ("permission-frames", "permission-workers-of-frames", "permission-sandboxed-frames")
# What an error in the console says of a request that the address it reached ended.
_REFUSALS = (
    "blocked by CORS policy: Permission was denied for this request to access the `",
    "blocked by CORS policy: The request client is not a secure context and the resource is in more-private address",
    "blocked by CORS policy: Request had a target IP address space of `",
)


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@contextlib.contextmanager
def _session_of(case: PageCase) -> Generator[tuple[mitto.Session, Servers]]:
    """Give a Session, which goes through the servers' proxy if `case` does, and the servers of `case`."""
    servers = Servers(case)
    settings = PrivateSettings(
        host_resolver_rules=HOST_RESOLVER_RULES,
        ignore_certificate_errors_spki_list=[PRIVATE_CERTIFICATE_SPKI_HASH],
        address_space_overrides=servers.address_space_overrides,
    )
    proxy = f"socks5://127.0.0.1:{servers.proxy.server_port}" if case.proxied else None
    try:
        # Chrome has an HTTP cache unless it is told otherwise, and a Session has one only if it is told so.
        with mitto.Session(proxy=proxy, cache="memory", _settings=settings, _allow_popups=True) as session:
            yield session, servers
    finally:
        servers.close()


@contextlib.contextmanager
def _page_of(case: PageCase) -> Generator[tuple[Any, Servers]]:
    """Open the page of `case`, and give its Page and the servers."""
    with (
        _session_of(case) as (session, servers),
        session._open_page(servers.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        yield page, servers


def _said(page: Any, servers: Servers) -> list[str]:
    """What the page logged once it has finished."""
    deadline = time.monotonic() + _TIMEOUT_SECONDS
    while not page.evaluate("window.finished === true", timeout=_TIMEOUT_SECONDS):
        assert time.monotonic() < deadline
        time.sleep(0.05)
    return [servers.clean(line) for line in page.evaluate("said", timeout=_TIMEOUT_SECONDS)]


def _without_frames_entries(said: list[str]) -> list[str]:
    """What Chrome's page logged, without the entries of its frames, which mitto gives no frame's navigation.

    docs/runtime.md lists that among the Known Gaps of the Performance Timeline.
    """
    lines: list[str] = []
    for line in said:
        name, colon, entries = line.partition("entries: ")
        if colon and not name:
            kept = [entry for entry in entries.split(", ") if entry.split(" ")[1] not in ("embed", "iframe", "object")]
            line = f"entries: {', '.join(kept)}"
        lines.append(line)
    return lines


def _refusals(console: Iterable[str]) -> list[str]:
    """The errors of `console` that tell of a refusal, in order of their text.

    docs/runtime.md lists the other CORS errors, such as that of a server that lets no other origin read it, among the
    Known Gaps.
    """
    return sorted(line for line in console if any(refusal in line for refusal in _REFUSALS))


def _console(page: Any, servers: Servers) -> list[str]:
    """What the console says, each line after its level, as the recording has it."""
    return [f"{message.level}: {servers.clean(message.text)}" for message in page.console_messages]


def _private(reached: dict[str, list[str]]) -> dict[str, list[str]]:
    return {name: requests for name, requests in reached.items() if name in _PRIVATE}


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("name", CASES)
def test_a_page_reaches_what_chrome_lets_it_reach(name: str) -> None:
    expected = _AS_CHROME[name]
    with _page_of(CASES[name]) as (page, servers):
        said = _said(page, servers)
        console = _console(page, servers)
        requests = servers.requests()
        connected = servers.connected()
    refusals, expected_refusals = _refusals(console), _refusals(expected["console"])
    if name in _TOLD_TWICE:
        refusals, expected_refusals = sorted(set(refusals)), sorted(set(expected_refusals))
    assert said == _without_frames_entries(expected["said"])
    assert refusals == expected_refusals
    assert requests == expected["requests"]
    assert connected == [server for server in expected["connected"] if server != _CONNECTED_BEFORE_ITS_CHECK.get(name)]


@pytest.mark.parametrize("address_space", ["loopback", "local"])
@pytest.mark.parametrize("scheme", ["secure", "http"])
def test_the_recorded_pages_of_the_internet_reach_nothing_private(scheme: str, address_space: str) -> None:
    """What the test above compares with is no request, or preflight, to the caller's own, whatever a page sends."""
    for kind in _HELD_KINDS:
        assert _private(_AS_CHROME[f"{scheme}-{address_space}-{kind}"]["requests"]) == {}
    assert _private(_AS_CHROME[f"{scheme}-redirects"]["requests"]) == {}


@pytest.mark.usefixtures("page_program")
@pytest.mark.parametrize("scheme", ["secure", "http"])
def test_a_page_through_a_proxy_on_loopback_counts_as_public(scheme: str) -> None:
    """Chrome gives such a page the proxy's address, and the recording is of a proxy that Chrome was told is public."""
    name = f"{scheme}-proxied"
    with _page_of(CASES[name]) as (page, servers):
        # No setting says anything of the proxy, so its address is loopback's.
        assert f"127.0.0.1:{servers.proxy.server_port}" not in servers.address_space_overrides
        said = _said(page, servers)
        console = _console(page, servers)
        requests = servers.requests()
        through_proxy = [target.partition(":")[0] for target in servers.proxy.socks_targets]
    assert "page.test" in through_proxy
    assert said == _AS_CHROME[name]["said"]
    assert _refusals(console) == _refusals(_AS_CHROME[name]["console"])
    assert _private(requests) == {}


@pytest.mark.usefixtures("page_program")
def test_a_page_of_loopback_through_a_proxy_reaches_its_own_server() -> None:
    """A server on loopback that a caller opens through a proxy is no private one to its page: both go through it."""
    case = PageCase("OWNNAME", "await tried('own', async () => (await fetch('/cors')).status);", proxied=True)
    with _page_of(case) as (page, servers):
        said = _said(page, servers)
        requests = servers.requests()
    assert said == ["own: 200"]
    assert requests == {"own": ["GET /cors"]}


@pytest.mark.usefixtures("page_program")
def test_a_frame_goes_back_to_loopback_only_where_every_document_is_of_it() -> None:
    """The Page does not say who asked for a traversal, so a document of the internet in the window holds it.

    The page's origin is an http: one of a name, as a secure one, such as 127.0.0.1's, reaches itself in any case.
    """
    script = (
        "const frame = document.createElement('iframe'); let loads = 0; frame.onload = () => { ++loads; };"
        " const loaded = async (count) => { while (loads < count) await pause(10); return 'load ' + shown(frame); };"
        " frame.src = '/frame?n=1'; document.body.append(frame); await tried('first', () => loaded(1));"
        " await tried('second', () => { frame.contentWindow.location.href = '/frame?n=2'; return loaded(2); });"
        "%s await tried('back', () => { history.back(); return loaded(3); });"
    )
    public_frame = " await added('iframe', {src: '{PUBLIC}/frame'});"
    for among, back in (("", "load http://own.test:own/frame?n=1"), (public_frame, "load SecurityError")):
        with _page_of(PageCase("OWNNAME", script % among)) as (page, servers):
            said = _said(page, servers)
            requests = servers.requests()
        assert said[-1] == f"back: {back}"
        # The request that goes through may be the cache's to answer, and the one that is held reaches no server.
        if among:
            assert requests["own"] == ["GET /frame?n=1", "GET /frame?n=2"]


@pytest.mark.usefixtures("page_program")
def test_a_caller_reaches_what_its_page_does_not() -> None:
    """Nothing holds session.get(), which the caller asks for, beside a page that the same Session holds."""
    with (
        _session_of(CASES["secure-loopback-fetches"]) as (session, servers),
        session._open_page(servers.url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        _said(page, servers)
        assert _private(servers.requests()) == {}
        for place in ("{OWN}", "{NEAR}"):
            assert session.get(servers.fill(f"{place}/cors")).status == 200
        assert _private(servers.requests()) == {"near": ["GET /cors"], "own": ["GET /cors"]}


_STATES = """(async () => {
  const states = [];
  for (const name of ['loopback-network', 'local-network', 'local-network-access']) {
    states.push((await navigator.permissions.query({name})).state);
  }
  return states.join(', ');
})()"""


@pytest.mark.usefixtures("page_program")
def test_a_session_keeps_a_refusal_for_its_site_alone() -> None:
    """As a Chrome profile keeps it, which the cases permission-again and permission-other-site show of one page."""
    case = CASES["permission-closed"]
    with _session_of(case) as (session, servers):
        states: dict[str, str] = {}
        with session._open_page(servers.url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            _said(page, servers)
        for place in ("PUBLICTLS", "OTHERTLS"):
            url = servers.fill(f"{{{place}}}/landing")
            with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
                states[place] = page.evaluate(_STATES, timeout=_TIMEOUT_SECONDS)
    with (
        _session_of(case) as (session, servers),
        session._open_page(  # pyright: ignore[reportPrivateUsage]
            servers.fill("{PUBLICTLS}/landing"), timeout=_TIMEOUT_SECONDS
        ) as page,
    ):
        states["another Session"] = page.evaluate(_STATES, timeout=_TIMEOUT_SECONDS)
    assert states == {
        "PUBLICTLS": "denied, prompt, denied",
        "OTHERTLS": "prompt, prompt, prompt",
        "another Session": "prompt, prompt, prompt",
    }


_HEARS_CHANGES = """(async () => {
  window.heard = [];
  for (const name of ['loopback-network', 'local-network', 'local-network-access']) {
    const status = await navigator.permissions.query({name});
    status.onchange = () => heard.push(name + ' ' + status.state);
  }
  return null;
})()"""


@pytest.mark.usefixtures("page_program")
def test_a_refusal_reaches_the_other_pages_of_its_site() -> None:
    """As Chrome's browser tells every document and worker of the site, which permission-changes-elsewhere shows."""
    case = CASES["permission-closed"]
    with (
        _session_of(case) as (session, servers),
        session._open_page(  # pyright: ignore[reportPrivateUsage]
            servers.fill("{PUBLICTLS}/landing"), timeout=_TIMEOUT_SECONDS
        ) as same_site,
        session._open_page(  # pyright: ignore[reportPrivateUsage]
            servers.fill("{PUBLICTLS}/landing?sandboxed"), timeout=_TIMEOUT_SECONDS
        ) as sandboxed,
        session._open_page(  # pyright: ignore[reportPrivateUsage]
            servers.fill("{OTHERTLS}/landing"), timeout=_TIMEOUT_SECONDS
        ) as other_site,
    ):
        for page in (same_site, sandboxed, other_site):
            page.evaluate(_HEARS_CHANGES, timeout=_TIMEOUT_SECONDS)
        with session._open_page(servers.url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            _said(page, servers)
        deadline = time.monotonic() + _TIMEOUT_SECONDS
        for page in (same_site, sandboxed):
            while page.evaluate("heard.length", timeout=_TIMEOUT_SECONDS) < 2 and time.monotonic() < deadline:
                time.sleep(0.05)
        heard = [page.evaluate("heard", timeout=_TIMEOUT_SECONDS) for page in (same_site, sandboxed, other_site)]
    of_the_site = ["loopback-network denied", "local-network-access denied"]
    assert heard == [of_the_site, of_the_site, []]
