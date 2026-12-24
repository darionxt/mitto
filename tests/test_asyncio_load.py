"""One event loop under load: 1000 requests at once take no thread each, and a large body leaves the loop running.

The client is tests/asyncio_load_client.py, in a process of its own, and this counts its threads from outside. The limits
leave room for a slow CI runner. What the code does here today is far below them, and the pull request has the numbers.

How late the loop runs is a time on the wall clock, which grows whenever the operating system has the client wait for a
CPU, so these tests run alone. Beside the tests of other pytest-xdist workers, the loop ran 0.64 seconds late once on a
macOS runner. On a Mac with the tests held to its efficiency cores (taskpolicy -b), the loop's thread used at most a
millisecond of CPU in each of the latest beats, of up to 0.2 seconds: the time went to waiting for a CPU, not to work.

GitHub's macOS runners change their own network now and then, which rightly fails the requests that wait for a connection.
So a load that ended through nothing else runs once more, and says so in a warning.
"""

import asyncio
import contextlib
import ctypes
import http.server
import json
import queue
import subprocess
import sys
import threading
import time
import warnings
from collections.abc import Generator
from pathlib import Path
from types import SimpleNamespace
from typing import Any, cast
from urllib.parse import parse_qs, urlsplit

import pytest

import mitto
from tests import event_loops
from tests.asyncio_load_client import (
    NETWORK_CHANGED_EXIT_CODE,
    _concurrent,  # pyright: ignore[reportPrivateUsage]
    only_network_changes,
)
from tests.local_server import QuietServer

pytestmark = pytest.mark.alone

_MIB = 1024**2
_CLIENT = Path(__file__).with_name("asyncio_load_client.py")
_RUN_SECONDS = 300
_READ_SIZE = _MIB
_PART = bytes(range(256)) * 256

# A thread per request would be 1000. The default executor of the loop alone may grow to 32, and asks for none here.
_MOST_NEW_THREADS = 32

# How late the loop may run. The body goes in parts of at most 64 KiB, so nothing on the loop should take this long.
_MOST_LAG_SECONDS = 0.5

# What holds each of 1000 requests up at the server, which has six connections to answer them on, so that they stay in the
# native core together for as long as it takes to count threads many times.
_SMALL_ANSWER_SECONDS = 0.005


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        url = urlsplit(self.path)
        if url.path == "/download":
            size = int(parse_qs(url.query)["size"][0])
            self.send_head(size)
            left = size
            while left > 0:
                part = _PART[: min(left, len(_PART))]
                self.wfile.write(part)
                left -= len(part)
        else:
            cast(_Server, self.server).count_answer()
            if url.query:
                time.sleep(_SMALL_ANSWER_SECONDS)
            self.send_head(len(b"small"))
            self.wfile.write(b"small")

    def do_POST(self) -> None:
        left = int(self.headers["Content-Length"])
        received = 0
        while left > 0:
            data = self.rfile.read(min(left, _READ_SIZE))
            assert data
            received += len(data)
            left -= len(data)
        body = str(received).encode()
        self.send_head(len(body))
        self.wfile.write(body)

    def send_head(self, size: int) -> None:
        self.send_response(200)
        self.send_header("Content-Length", str(size))
        self.end_headers()

    def log_message(self, format: str, *args: Any) -> None:
        pass


class _Server(QuietServer):
    def __init__(self, address: tuple[str, int], handler: type[_Handler]) -> None:
        super().__init__(address, handler)
        self._lock = threading.Lock()
        self.answers = 0

    def count_answer(self) -> None:
        with self._lock:
            self.answers += 1


@contextlib.contextmanager
def _running_server() -> Generator[_Server]:
    with _Server(("127.0.0.1", 0), _Handler) as server:
        threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.01}, daemon=True).start()
        try:
            yield server
        finally:
            server.shutdown()


class _ThreadEntry(ctypes.Structure):
    """THREADENTRY32 of the Windows API."""

    _fields_ = (
        ("dwSize", ctypes.c_uint32),
        ("cntUsage", ctypes.c_uint32),
        ("th32ThreadID", ctypes.c_uint32),
        ("th32OwnerProcessID", ctypes.c_uint32),
        ("tpBasePri", ctypes.c_int32),
        ("tpDeltaPri", ctypes.c_int32),
        ("dwFlags", ctypes.c_uint32),
    )


def _threads_of(pid: int) -> int:
    """Return how many threads a process has now, the operating system's and all."""
    if sys.platform == "win32":
        # Windows lists the threads of every process at once.
        kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        kernel32.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
        kernel32.CreateToolhelp32Snapshot.argtypes = (ctypes.c_uint32, ctypes.c_uint32)
        kernel32.Thread32First.argtypes = (ctypes.c_void_p, ctypes.POINTER(_ThreadEntry))
        kernel32.Thread32Next.argtypes = (ctypes.c_void_p, ctypes.POINTER(_ThreadEntry))
        kernel32.CloseHandle.argtypes = (ctypes.c_void_p,)
        th32cs_snapthread = 0x4
        snapshot = kernel32.CreateToolhelp32Snapshot(th32cs_snapthread, 0)
        if snapshot in (None, ctypes.c_void_p(-1).value):
            raise ctypes.WinError(ctypes.get_last_error())
        try:
            entry = _ThreadEntry(dwSize=ctypes.sizeof(_ThreadEntry))
            count = 0
            found = kernel32.Thread32First(snapshot, ctypes.byref(entry))
            while found:
                count += entry.th32OwnerProcessID == pid
                found = kernel32.Thread32Next(snapshot, ctypes.byref(entry))
            return count
        finally:
            kernel32.CloseHandle(snapshot)
    if sys.platform == "linux":
        return sum(1 for _ in Path(f"/proc/{pid}/task").iterdir())
    listing = subprocess.run(["ps", "-M", "-p", str(pid)], capture_output=True, text=True, check=True).stdout
    return len(listing.splitlines()) - 1


class _ClientEndedError(Exception):
    """The client ended without the line that it had to print next. Its standard error is this test's, and says why."""

    def __init__(self, exit_code: int) -> None:
        super().__init__(f"the client ended with exit code {exit_code}; its standard error says why")
        self.exit_code = exit_code


def _lines_of(process: subprocess.Popen[str]) -> "queue.Queue[str | None]":
    """Return the lines that a process prints, as they come, and None once it can print no more."""
    lines: queue.Queue[str | None] = queue.Queue()

    def read() -> None:
        assert process.stdout is not None
        for line in process.stdout:
            lines.put(line)
        lines.put(None)

    threading.Thread(target=read, daemon=True).start()
    return lines


@pytest.fixture(params=event_loops.KINDS)
def kind_of_loop(request: pytest.FixtureRequest) -> str:
    """The way that the client's event loop hears of its Session's events, each in turn."""
    return request.param


def _next_line(process: subprocess.Popen[str], lines: "queue.Queue[str | None]") -> str:
    line = lines.get(timeout=_RUN_SECONDS)
    if line is None:
        raise _ClientEndedError(process.wait(timeout=_RUN_SECONDS))
    return line


def _run_client(client: Path, load: str, size: int, kind_of_loop: str) -> dict[str, Any]:
    wait_on_a_thread = ["--wait-on-a-thread"] if event_loops.waits_on_a_thread(kind_of_loop) else []
    with _running_server() as server:
        url = f"http://127.0.0.1:{server.server_port}/"
        arguments = [load, url, str(size), event_loops.loop_class_name(kind_of_loop), *wait_on_a_thread]
        with subprocess.Popen(
            [sys.executable, str(client), *arguments], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True
        ) as process:
            assert process.stdin is not None
            lines = _lines_of(process)
            try:
                ready, pid = _next_line(process, lines).split()
                assert ready == "ready"
                threads_before = _threads_of(int(pid))
                process.stdin.write("go\n")
                process.stdin.flush()
                most_threads = threads_before
                deadline = time.monotonic() + _RUN_SECONDS
                while lines.empty():
                    assert time.monotonic() < deadline, f"the load has not ended within {_RUN_SECONDS} seconds"
                    # A process that has ended before its line got here has no threads, and no list of them.
                    if process.poll() is None:
                        most_threads = max(most_threads, _threads_of(int(pid)))
                    time.sleep(0.01)
                result = json.loads(_next_line(process, lines))
            finally:
                process.kill()
        return {**result, "threads_before": threads_before, "most_threads": most_threads, "answers": server.answers}


def run_load(load: str, size: int, kind_of_loop: str, client: Path = _CLIENT) -> dict[str, Any]:
    """Run the client against a server of its own, and return what it printed, with more that was seen from outside.

    That is the threads that the client had before the load and at most during it, and how many small requests the server
    answered. A load that only a change of the machine's network ended runs once more, from the start.

    Raises:
        _ClientEndedError: If the client ended without its result, through anything else or for the second time.
    """
    try:
        return _run_client(client, load, size, kind_of_loop)
    except _ClientEndedError as error:
        if error.exit_code != NETWORK_CHANGED_EXIT_CODE:
            raise
    warnings.warn(f"ERR_NETWORK_CHANGED ended the load {load}, which runs once more", stacklevel=2)
    return _run_client(client, load, size, kind_of_loop)


@pytest.mark.usefixtures("native_library")
def test_a_thousand_requests_on_one_loop_take_no_thread_each(kind_of_loop: str) -> None:
    result = run_load("concurrent", 1000, kind_of_loop)
    print(result)

    assert result["right"] == 1000
    # And the one that the client made to be ready.
    assert result["answers"] == 1001
    assert result["most_threads"] - result["threads_before"] <= _MOST_NEW_THREADS
    assert result["lag_max"] < _MOST_LAG_SECONDS


@pytest.mark.usefixtures("native_library")
@pytest.mark.parametrize(
    ("load", "size"),
    [
        ("stream_download", 1024 * _MIB),
        ("whole_download", 256 * _MIB),
        ("iterable_upload", 256 * _MIB),
        ("async_iterable_upload", 256 * _MIB),
    ],
    ids=["stream_download_1GiB", "whole_download_256MiB", "iterable_upload_256MiB", "async_iterable_upload_256MiB"],
)
def test_the_loop_stays_responsive_during_a_large_body(load: str, size: int, kind_of_loop: str) -> None:
    result = run_load(load, size, kind_of_loop)
    print(result)

    assert result["received"] == size
    assert result["lag_max"] < _MOST_LAG_SECONDS
    assert result["small_requests"] > 0
    assert result["small_max"] < _MOST_LAG_SECONDS * 2


# What run_load() makes of a client that ends early


# Asks the server for one answer, as the client does, then ends with the next of the exit codes in the file beside it.
_STAND_IN_CLIENT = """
import http.client, json, os, pathlib, sys, urllib.parse

connection = http.client.HTTPConnection(urllib.parse.urlsplit(sys.argv[2]).netloc)
connection.request("GET", "/small")
connection.getresponse().read()
print("ready", os.getpid(), flush=True)
sys.stdin.readline()
left = pathlib.Path(__file__).with_suffix(".json")
exit_code, *others = json.loads(left.read_text())
left.write_text(json.dumps(others))
if exit_code:
    print("what went wrong", file=sys.stderr)
    sys.exit(exit_code)
print("{}")
"""


@pytest.fixture
def stand_in(tmp_path: Path) -> Path:
    client = tmp_path / "client.py"
    client.write_text(_STAND_IN_CLIENT)
    return client


def test_a_load_that_a_network_change_ended_runs_once_more_with_a_new_server(stand_in: Path) -> None:
    left = stand_in.with_suffix(".json")
    left.write_text(json.dumps([NETWORK_CHANGED_EXIT_CODE, 0]))

    with pytest.warns(UserWarning, match="ERR_NETWORK_CHANGED ended the load concurrent"):
        result = run_load("concurrent", 1, event_loops.KINDS[0], stand_in)

    assert result["answers"] == 1
    assert json.loads(left.read_text()) == []


@pytest.mark.parametrize(
    "exit_codes", [[1], [NETWORK_CHANGED_EXIT_CODE, 1], [NETWORK_CHANGED_EXIT_CODE, NETWORK_CHANGED_EXIT_CODE]]
)
@pytest.mark.filterwarnings("ignore:ERR_NETWORK_CHANGED")
def test_a_load_that_ends_through_anything_else_or_a_second_network_change_fails_at_once(
    stand_in: Path, exit_codes: list[int], capfd: pytest.CaptureFixture[str]
) -> None:
    left = stand_in.with_suffix(".json")
    # A run more than the client may have would end well.
    left.write_text(json.dumps([*exit_codes, 0]))

    with pytest.raises(_ClientEndedError, match=f"exit code {exit_codes[-1]}"):
        run_load("concurrent", 1, event_loops.KINDS[0], stand_in)

    assert json.loads(left.read_text()) == [0]
    assert capfd.readouterr().err.splitlines() == ["what went wrong"] * len(exit_codes)


def test_a_client_tells_a_network_change_from_every_other_end() -> None:
    changed = mitto.ConnectionFailedError("http://127.0.0.1/", -21, "GET", "ERR_NETWORK_CHANGED")
    reset = mitto.ConnectionFailedError("http://127.0.0.1/", -101, "GET", "ERR_CONNECTION_RESET")

    assert only_network_changes(changed)
    assert only_network_changes(ExceptionGroup("", [changed, ExceptionGroup("", [changed, changed])]))
    assert not only_network_changes(reset)
    assert not only_network_changes(ExceptionGroup("", [changed, ExceptionGroup("", [changed, reset])]))
    assert not only_network_changes(ValueError("ERR_NETWORK_CHANGED"))


def test_a_network_change_does_not_hide_a_wrong_answer_before_it() -> None:
    class StandInSession:
        async def get(self, url: str) -> SimpleNamespace:
            if url.endswith("?0"):
                return SimpleNamespace(status=200, content=b"sma")
            raise mitto.ConnectionFailedError(url, -21, "GET", "ERR_NETWORK_CHANGED")

    with pytest.raises(ExceptionGroup) as raised:
        asyncio.run(_concurrent(cast(mitto.AsyncSession, StandInSession()), "http://127.0.0.1/", 2))

    assert [type(error) for error in raised.value.exceptions] == [AssertionError, mitto.ConnectionFailedError]
    assert not only_network_changes(raised.value)
