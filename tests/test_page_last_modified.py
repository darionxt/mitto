"""Tests of document.lastModified in several time zones (#981).

Chrome on Windows writes it with Windows' own rules of the time zone, which a Date does not follow. The offset behind
each time here is the one that Windows Server 2025 gave for that moment, on GitHub's image, on 2027-01-02.
docs/runtime.md, "The window", says what those rules are.
"""

import json
from collections.abc import Iterator
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer, Route

# For each time zone, what document.lastModified gives for a response's Last-Modified. The first is the page's own.
_CASES = {
    # By the changes of 2006 in every year before it, and so not in the winter when New York kept summer time.
    "America/New_York": {
        "Sun, 20 Jan 1974 12:00:00 GMT": "01/20/1974 07:00:00",
        "Sun, 06 Apr 1980 06:59:59 GMT": "04/06/1980 01:59:59",
        "Sun, 06 Apr 1980 07:00:00 GMT": "04/06/1980 03:00:00",
        "Tue, 20 Mar 2007 12:00:00 GMT": "03/20/2007 08:00:00",
        "Wed, 01 Jul 2026 08:09:10 GMT": "07/01/2026 04:09:10",
        # Long ago, and after the last year that Windows has. No Windows was asked for these two.
        "Sun, 01 Jan 1899 12:00:00 GMT": "01/01/1899 07:00:00",
        "Sat, 01 Jan 32000 12:00:00 GMT": "00/00/0000 00:00:00",
    },
    # One time zone of Windows with Denver, which changed its clocks some weeks before Ciudad Juarez in 2008.
    "America/Denver": {"Thu, 20 Mar 2008 12:00:00 GMT": "03/20/2008 06:00:00"},
    "America/Ciudad_Juarez": {"Thu, 20 Mar 2008 12:00:00 GMT": "03/20/2008 06:00:00"},
    # One with Manila, though Singapore's clocks were half an hour behind.
    "Asia/Singapore": {"Sun, 01 Jun 1975 12:00:00 GMT": "06/01/1975 20:00:00"},
    "Asia/Manila": {"Sun, 01 Jun 1975 12:00:00 GMT": "06/01/1975 20:00:00"},
    # With summer time before Germany had it again.
    "Europe/Berlin": {
        "Tue, 01 Jul 1975 12:00:00 GMT": "07/01/1975 14:00:00",
        "Tue, 01 Dec 2026 23:30:00 GMT": "12/02/2026 00:30:00",
    },
    "Pacific/Kiritimati": {"Mon, 01 Jan 1990 12:00:00 GMT": "01/02/1990 02:00:00"},
}

_LAST_MODIFIED_OF_ALL = """(async (count) => {
    const all = [document.lastModified];
    for (let index = 1; index < count; ++index) {
        const request = new XMLHttpRequest();
        request.open("GET", `/${index}`);
        request.responseType = "document";
        await new Promise((resolve) => { request.onloadend = resolve; request.send(); });
        all.push(request.response.lastModified);
    }
    return JSON.stringify(all);
})"""


@pytest.fixture
def page_program(native_library: Any) -> None:
    """Skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def server() -> Iterator[RecordingServer]:
    with RecordingServer() as server:
        yield server


@pytest.mark.parametrize("time_zone", _CASES)
def test_last_modified_follows_the_rules_of_windows(
    page_program: None, server: RecordingServer, time_zone: str
) -> None:
    cases = _CASES[time_zone]
    for index, last_modified in enumerate(cases):
        headers = [("Content-Type", "text/html"), ("Last-Modified", last_modified)]
        server.routes[f"/{index}"] = Route(b"<!doctype html><title>modified</title>", headers=headers)

    with (
        mitto.Session(machine=mitto.Machine.draw(seed=1, time_zone=time_zone)) as session,
        session._open_page(server.url("/0"), timeout=TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        given = json.loads(page.evaluate(f"{_LAST_MODIFIED_OF_ALL}({len(cases)})"))

    assert given == list(cases.values())
