"""Tests of what the library asks a Page for of each Cache API put's body, and when it lets each body go.

A fake Page program stands in for the Page, as in tests/test_page_contexts.py: a Python script beside a copy of the
library, which speaks the messages of native/page_messages.h and native/cache_storage_messages.h. Its top-level
document, of a local server on 127.0.0.1, opens caches and sends batches of puts, answers each request for a part of a
body, and records in order what the library sent: each request, each release of a body and each batch's answer. A
Session in another process opens the Page, with the setting failed_cache_puts, which fails the write of one put's body.
"""

import http.server
import json
import os
import shutil
import struct
import subprocess
import sys
import textwrap
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

from mitto import _native
from tests.local_server import QuietServer

pytestmark = [
    pytest.mark.usefixtures("native_library"),
    pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script"),
]

_TIMEOUT_SECONDS = 60

# What the tests look for in the Session's answers: a batch's errors, and the operation that ends a bucket's delete.
_CACHE_ERROR_SUCCESS = 0
_CACHE_ERROR_STORAGE = 2
_CACHE_ERROR_QUOTA_EXCEEDED = 4
_BUCKETS_DONE = 3

_FAKE_PAGE = textwrap.dedent(
    """\
    #!{python}
    # Stands in for the Page program: a top-level document whose Cache API puts the library writes.
    import json
    import socket
    import struct
    import sys

    channel = socket.socket(fileno=int(sys.argv[1].removeprefix("--session=").split(",")[0]))
    pending = b""

    def frame(message_type, payload):
        return struct.pack("<II", len(payload), message_type) + payload

    def send(message_type, payload):
        channel.sendall(frame(message_type, payload))

    def receive():
        global pending
        while len(pending) < 8 or len(pending) < 8 + struct.unpack_from("<I", pending)[0]:
            chunk = channel.recv(65536)
            if not chunk:
                sys.exit(0)
            pending += chunk
        size, message_type = struct.unpack_from("<II", pending)
        payload = pending[8 : 8 + size]
        pending = pending[8 + size :]
        return message_type, payload

    def hello():
        # The library's hello comes first: speak its version back, as a Page of the same tree does.
        message_type, payload = receive()
        assert message_type == 1, message_type
        send(1, payload)

    def sized(data):
        return struct.pack("<I", len(data)) + data

    def wait_for_end(number):
        while True:
            message_type, payload = receive()
            if message_type == 15 and struct.unpack_from("<Q", payload)[0] == number:
                return

    skipped = []

    def next_of(message_type):
        # The next message of `message_type`, past the others, which `skipped` keeps.
        while True:
            received, payload = receive()
            if received == message_type:
                return payload
            skipped.append([received, payload])

    # The document's Storage Buckets calls, of type 180, after its ID, and their answers, of type 181: an open of a
    # bucket, with a quota if `quota` is not None, which gives its number, and the frame of a delete of one.
    def open_bucket(question, name, quota=None):
        options = b"\\x00" if quota is None else b"\\x04" + struct.pack("<Q", quota)
        send(180, struct.pack("<QBQ", 2, 1, question) + sized(name) + options)
        opened = next_of(181)
        assert opened[0] == 1 and opened[9] == 0, opened
        return struct.unpack_from("<Q", opened, 10)[0]

    def bucket_deleted(question, name):
        return frame(180, struct.pack("<QBQ", 2, 3, question) + sized(name))

    # The document's Cache API calls, of type 40, after its ID, and their answers, of type 41.
    def cache_call(payload):
        send(40, struct.pack("<Q", 2) + payload)

    def open_cache(question, bucket):
        cache_call(struct.pack("<BQQI", 1, question, bucket, 1) + "c".encode("utf-16-le"))
        opened = next_of(41)
        assert opened[0] == 1 and opened[9] == 0, opened
        return struct.unpack_from("<Q", opened, 10)[0]

    def put(path, body, size):
        # A GET of the URL, and a basic 200 of it with no header lines, then the body's size and number.
        url = sized(("{origin}" + path).encode())
        return (
            b"\\x01" + url + sized(b"GET") + struct.pack("<I", 0)
            + struct.pack("<I", 1) + url + struct.pack("<H", 200) + sized(b"OK") + b"\\x00"
            + struct.pack("<IIqqQQ", 0, 0, 0, 0, size, body)
        )

    def batch_frame(question, cache, puts):
        return frame(40, struct.pack("<QBQQI", 2, 9, question, cache, len(puts)) + b"".join(puts))

    def batch(question, cache, puts):
        channel.sendall(batch_frame(question, cache, puts))

    def record(bodies, events, until):
        # Answers each request for a part of a body, and records each answer in order until `until` holds, with the
        # payload of one that is not about a put, in hex.
        while not until():
            payload = next_of(41)
            if payload[0] == 7:
                body, most = struct.unpack_from("<QI", payload, 1)
                events.append(["wanted", body])
                part, bodies[body] = bodies[body][:most], bodies[body][most:]
                cache_call(struct.pack("<BQ", 10, body) + part)
            elif payload[0] == 11:
                events.append(["released", struct.unpack_from("<Q", payload, 1)[0]])
            elif payload[0] == 6:
                events.append(["done", payload[9]])
            else:
                events.append(["other", payload[0], payload.hex()])

    def paths(requests):
        # The paths of the URLs of an answer of requests.
        offset = 10
        (count,) = struct.unpack_from("<I", requests, offset)
        offset += 4
        found = []
        for _ in range(count):
            for field in ("url", "method"):
                (size,) = struct.unpack_from("<I", requests, offset)
                if field == "url":
                    found.append(requests[offset + 4 : offset + 4 + size].decode().removeprefix("{origin}"))
                offset += 4 + size
            (lines,) = struct.unpack_from("<I", requests, offset)
            offset += 4
            for _ in range(lines * 2):
                offset += 4 + struct.unpack_from("<I", requests, offset)[0]
        return found

    def answered(events, op):
        return bool(events) and events[-1][0] == "other" and events[-1][1] == op

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    call = struct.unpack_from("<Q", next_of(4))[0]
    {actions}
    send(5, struct.pack("<QB", call, 0) + json.dumps(result).encode())
    while channel.recv(65536):
        pass
    """
)

# A batch of three puts, whose first fails, then the cache's keys, which wait for the puts, and what came before them.
_FAILED_PUT = """\
cache = open_cache(1, 0)
bodies = {1: b"f" * 3, 2: b"s" * (1024 * 1024 + 5), 3: b"t" * 7}
batch(2, cache, [put("/fail", 1, 3), put("/second", 2, len(bodies[2])), put("/third", 3, 7)])
events = []
record(bodies, events, lambda: len([event for event in events if event[0] in ("released", "done")]) == 4)
later = []
cache_call(struct.pack("<BQQ?B", 8, 3, cache, False, 0))
record({}, later, lambda: answered(later, 5))
result = {"events": events, "later": later[:-1], "keys": paths(bytes.fromhex(later[-1][2]))}
"""

# A batch of two puts in a bucket that has gone, then an open of a cache of the default bucket, and what came before its
# answer.
_GONE_BUCKET = """\
cache = open_cache(1, open_bucket(1, b"b"))
channel.sendall(bucket_deleted(2, b"b"))
assert next_of(181)[:10] == struct.pack("<BQ?", 3, 2, True)
batch(2, cache, [put("/a", 4, 1), put("/b", 5, 1)])
events = []
record({4: b"a", 5: b"b"}, events, lambda: len(events) == 3)
later = []
cache_call(struct.pack("<BQQI", 1, 3, 0, 1) + "c".encode("utf-16-le"))
record({}, later, lambda: answered(later, 1))
result = {"events": events, "later": later[:-1]}
"""

# A batch that fails before any put runs, with two puts of one byte each, then an open of a cache of the default bucket,
# and what came before its answer: {batch} sends the batch, of question 2, to cache `cache`.
_FAILED_BATCH = """\
{setup}
{batch}
events = []
record({{4: b"a", 5: b"b"}}, events, lambda: len(events) == 3)
later = []
cache_call(struct.pack("<BQQI", 1, 3, 0, 1) + "d".encode("utf-16-le"))
record({{}}, later, lambda: answered(later, 1))
result = {{"events": events, "later": later[:-1]}}
"""
_FAILED_BATCHES = {
    # Two puts of one URL.
    "duplicate": ("cache = open_cache(1, 0)", 'batch(2, cache, [put("/same", 4, 1), put("/same", 5, 1)])'),
    # More than the quota of its bucket, a byte, takes.
    "quota": (
        'cache = open_cache(1, open_bucket(1, b"q", quota=1))',
        'batch(2, cache, [put("/a", 4, 1), put("/b", 5, 1)])',
    ),
}

# A batch of two puts of one byte each in a bucket whose data goes as the batch waits for the room it has or runs, then
# an open of a cache of the default bucket. What comes first, the room or the bucket's end, is the threads' to decide:
# the batch may fail as its cache's backend closes or as its bucket goes, before its puts run, or its puts may run, as
# they did in each run on a Mac.
_BUCKET_GOES_DURING_BATCH = """\
cache = open_cache(1, open_bucket(1, b"z"))
channel.sendall(batch_frame(2, cache, [put("/a", 4, 1), put("/b", 5, 1)]) + bucket_deleted(2, b"z"))
events = []
record(
    {4: b"a", 5: b"b"},
    events,
    lambda: sum(event[0] == "released" for event in events) == 2 and any(event[0] == "done" for event in events),
)
later = []
cache_call(struct.pack("<BQQI", 1, 3, 0, 1) + "d".encode("utf-16-le"))
record({}, later, lambda: answered(later, 1))
waited = len(skipped)
deleted = [payload for received, payload in skipped if received == 181] or [next_of(181)]
stray = [payload.hex() for received, payload in skipped[waited:] if received == 41]
result = {"events": events, "later": later[:-1], "deleted": deleted[0].hex(), "stray": stray}
"""

_SESSION = textwrap.dedent(
    """\
    import json
    import sys

    import mitto
    from mitto._native import PrivateSettings

    with mitto.Session(_settings=PrivateSettings(failed_cache_puts=[sys.argv[2]])) as session:
        with session._open_page(sys.argv[1], timeout=60) as page:
            print(json.dumps(page.evaluate("puts", timeout=60)))
    """
)


@pytest.fixture
def origin() -> Iterator[str]:
    """The origin of a local server on 127.0.0.1, which answers each path with a small page."""

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            body = b"<p>page</p>"
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    yield f"http://127.0.0.1:{server.server_port}"
    server.shutdown()
    server.server_close()


def _run_page(tmp_path: Path, origin: str, actions: str) -> Any:
    """Run the fake Page with `actions`, which set `result`, in a Session of its own that fails the put of /fail, and
    return the result."""
    library = _native.find_library()
    assert library is not None
    directory = tmp_path / "library"
    directory.mkdir()
    copy = directory / library.name
    shutil.copy2(library, copy)
    page_program = directory / _native.PAGE_PROGRAM_NAME
    page_program.write_text(_FAKE_PAGE.format(python=sys.executable, origin=origin, actions=actions))
    page_program.chmod(0o755)
    environment = {**os.environ, _native.LIBRARY_ENV_VAR: str(copy)}
    finished = subprocess.run(
        [sys.executable, "-c", _SESSION, f"{origin}/page", f"{origin}/fail"],
        env=environment,
        check=True,
        capture_output=True,
        text=True,
        timeout=_TIMEOUT_SECONDS,
    )
    return json.loads(finished.stdout)


def test_each_put_of_a_batch_that_failed_reads_its_body_and_lets_it_go_once(tmp_path: Path, origin: str) -> None:
    # Chrome's batch answers at its first error and its other puts go on, each in turn, each with the blob it holds,
    # which goes as the put ends. Chrome 157 (157.0.8103.79), in an incognito window, rejected addAll() of three URLs
    # whose first response was too large for its memory backend, and kept the other two.
    outcome = _run_page(tmp_path, origin, _FAILED_PUT)

    assert outcome == {
        "events": [
            ["wanted", 1],
            ["released", 1],
            ["done", 2],
            ["wanted", 2],
            ["wanted", 2],
            ["released", 2],
            ["wanted", 3],
            ["released", 3],
        ],
        "later": [],
        "keys": ["/second", "/third"],
    }


def test_the_puts_of_a_batch_in_a_bucket_that_has_gone_let_their_bodies_go_unread(tmp_path: Path, origin: str) -> None:
    # Chrome's CacheStorageDispatcherHost answers a cache of a bucket whose data went with kErrorNotFound, and drops
    # the batch's operations with their blobs, which the Page then lets go.
    outcome = _run_page(tmp_path, origin, _GONE_BUCKET)

    assert outcome == {"events": [["done", 3], ["released", 4], ["released", 5]], "later": []}


@pytest.mark.parametrize(("case", "error"), [("duplicate", 8), ("quota", 4)])
def test_the_puts_of_a_batch_that_fails_before_they_run_let_their_bodies_go_unread(
    tmp_path: Path, origin: str, case: str, error: int
) -> None:
    # Chrome's CacheStorageCache answers a batch of a duplicate request with kErrorDuplicateOperation and one past its
    # quota with kErrorQuotaExceeded before any put runs, and drops its operations, each with its blob.
    setup, send_batch = _FAILED_BATCHES[case]
    outcome = _run_page(tmp_path, origin, _FAILED_BATCH.format(setup=setup, batch=send_batch))

    events = outcome["events"]
    assert events[0] == ["done", error]
    assert sorted(events[1:]) == [["released", 4], ["released", 5]]
    assert outcome["later"] == []


def test_each_put_body_of_a_batch_whose_bucket_goes_meanwhile_goes_once(tmp_path: Path, origin: str) -> None:
    # Chrome's CacheStorageCache answers a batch whose backend closed as it waited for its quota with kErrorStorage,
    # and one whose bucket went with kErrorQuotaExceeded, as the quota of a bucket that has gone is unknown, and drops
    # its operations with their blobs; a put that runs on a closed backend fails and drops its own. Whichever comes
    # first, each body goes once and the batch answers once.
    outcome = _run_page(tmp_path, origin, _BUCKET_GOES_DURING_BATCH)

    events = outcome["events"]
    assert sorted(event for event in events if event[0] == "released") == [["released", 4], ["released", 5]]
    assert [event for event in events if event[0] == "done"] in (
        [["done", _CACHE_ERROR_SUCCESS]],
        [["done", _CACHE_ERROR_STORAGE]],
        [["done", _CACHE_ERROR_QUOTA_EXCEEDED]],
    ), events
    assert all(event[0] in {"wanted", "released", "done"} for event in events), events
    # A batch that succeeded read both bodies.
    if ["done", _CACHE_ERROR_SUCCESS] in events:
        assert ["wanted", 4] in events, events
        assert ["wanted", 5] in events, events
    assert outcome["later"] == []
    assert outcome["stray"] == []
    # The bucket went: the answer to its delete, question 2, says so.
    assert outcome["deleted"] == (bytes([_BUCKETS_DONE]) + struct.pack("<Q", 2) + bytes([1])).hex()
