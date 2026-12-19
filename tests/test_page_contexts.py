"""Tests of what the library works out for a Page's frames and dedicated workers, from what the Page tells it of each.

The Page program makes no frame or worker yet, so a fake Page program stands in for it: a Python script beside a copy of
the library, which speaks the messages of native/page_messages.h. It commits a frame of another site under the top-level
document, which fetches, and starts a worker, which fetches too. A Session in another process opens the Page, and two
local servers, on hosts of two sites, record what each request carried.
"""

import http.server
import os
import shutil
import socket
import subprocess
import sys
import textwrap
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

pytestmark = [
    pytest.mark.usefixtures("native_library"),
    pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script"),
]

_TIMEOUT_SECONDS = 60

# The version of the messages of native/page_messages.h.

_FAKE_PAGE = textwrap.dedent(
    """\
    #!{python}
    # Stands in for the Page program: a top-level document, a frame of another site in it, and a worker.
    import socket
    import struct
    import sys

    channel = socket.socket(fileno=int(sys.argv[1].removeprefix("--session=").split(",")[0]))
    pending = b""

    def send(message_type, payload):
        channel.sendall(struct.pack("<II", len(payload), message_type) + payload)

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

    def request(document, number, kind, url, target=0, flags=0):
        return (
            struct.pack("<QQBB", document, number, kind, flags)
            + struct.pack("<BBBBBBBBQ", 0, 0, 0, 0, 0, 0, 0, 0, target)
            + sized(url.encode()) + sized(b"GET") + sized(b"") + sized(b"") + b"\\x00" + bytes(16) + b"\\x00"
        )

    def wait_for_end(number):
        while True:
            message_type, payload = receive()
            if message_type == 15 and struct.unpack_from("<Q", payload)[0] == number:
                return

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    while True:
        message_type, payload = receive()
        if message_type == 4:
            call = struct.unpack_from("<Q", payload)[0]
            break
    # The frame's initial about:blank, then its navigation, of Kind iframe, whose document takes its place.
    send(70, struct.pack("<QBBQ", 3, 0, 0, 2))
    send(8, request(2, 1, 11, "{frame}", target=3))
    wait_for_end(1)
    send(70, struct.pack("<QBBQQ", 4, 1, 0, 2, 1))
    send(8, request(4, 2, 2, "{frame_fetch}"))
    wait_for_end(2)
    # A worker of the top-level document, from its script's response, which fetches.
    send(8, request(2, 3, 9, "{worker}"))
    wait_for_end(3)
    send(100, struct.pack("<QQBBQ", 5, 2, 1, 0, 3))
    send(8, request(5, 4, 2, "{worker_fetch}"))
    wait_for_end(4)
    # A frame's initial about:blank, of the top-level document's origin, whose CookieStore listens beside the
    # top-level document's. Each hears of a change, until the frame goes.
    send(70, struct.pack("<QBBQ", 6, 0, 0, 2))
    send(21, struct.pack("<QQ", 2, 1))
    send(21, struct.pack("<QQ", 6, 2))
    changes = []

    def wait_for_changes(count):
        while len(changes) < count:
            message_type, payload = receive()
            if message_type == 24:
                changes.append(struct.unpack_from("<QQ", payload))

    send(11, struct.pack("<Q", 2) + b"a=1")
    wait_for_changes(2)
    send(101, struct.pack("<Q", 6))
    send(11, struct.pack("<Q", 2) + b"b=1")
    wait_for_changes(3)
    # A worker of a blob: URL of the document's origin, which broadcasts as that origin.
    send(100, struct.pack("<QQBBQ", 7, 2, 2, 0, 0) + b"{blob}")
    send(25, struct.pack("<Q", 7) + sized(b"channel") + b"\\x00" + b"data")
    result = "[" + ",".join("[%d,%d]" % change for change in sorted(changes[:2]) + changes[2:]) + "]"
    send(5, struct.pack("<QB", call, 0) + result.encode())
    while channel.recv(65536):
        pass
    """
)

# The helpers of the fake Page above, before its first message.
_FAKE_PAGE_HELPERS = _FAKE_PAGE[: _FAKE_PAGE.index("\nhello()\n") + 1]

# A worker that posts as it ends: its request and its end go in one write, so the library reads both at once, as it
# can on a busy machine.
_FAKE_PAGE_OF_A_WORKER_THAT_POSTS_AS_IT_ENDS = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    while True:
        message_type, payload = receive()
        if message_type == 4:
            call = struct.unpack_from("<Q", payload)[0]
            break
    send(8, request(2, 1, 9, "{worker}"))
    wait_for_end(1)
    send(100, struct.pack("<QQBBQ", 3, 2, 1, 0, 1))
    post = (
        struct.pack("<QQBB", 3, 2, 2, 0)
        + struct.pack("<BBBBBBBBQ", 0, 0, 0, 0, 0, 0, 0, 0, 0)
        + sized("{beacon}".encode())
        + sized(b"POST")
        + sized(b"Content-Type: text/plain;charset=UTF-8\\n")
        + sized(b"")
        + b"\\x00" + bytes(16) + b"\\x01kept"
    )
    gone = struct.pack("<Q", 3)
    channel.sendall(struct.pack("<II", len(post), 8) + post + struct.pack("<II", len(gone), 101) + gone)
    send(5, struct.pack("<QB", call, 0) + b"0")
    while channel.recv(65536):
        pass
    """
)

# A top-level document that asks the Session to hold two deferred requests of 1,000 KiB, past three times what Blink's
# quotas let a document queue, and then to send both.
_FAKE_PAGE_OF_TOO_MANY_DEFERRED_BYTES = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    def deferred(number, url):
        return (
            struct.pack("<QQBB", 2, number, 2, 136)
            + struct.pack("<BBBBBBBBQ", 0, 0, 0, 0, 0, 0, 0, 0, 0)
            + sized(url.encode()) + sized(b"POST") + sized(b"") + sized(b"")
            + b"\\x00" + bytes(16) + b"\\x01" + b"a" * (1000 * 1024)
        )

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    while True:
        message_type, payload = receive()
        if message_type == 4:
            call = struct.unpack_from("<Q", payload)[0]
            break
    send(8, deferred(1, "{first}"))
    send(8, deferred(2, "{second}"))
    send(220, struct.pack("<Q", 2))
    send(220, struct.pack("<Q", 1))
    send(5, struct.pack("<QB", call, 0) + b"0")
    while channel.recv(65536):
        pass
    """
)

# A fake Page's start, its top-level document, whose call it waits for, and form_post(), a form's POST of that document
# as Request 8, of `number` to `url`.
_FORM_POST = textwrap.dedent(
    """\
    def form_post(number, url):
        return (
            struct.pack("<QQBB", 2, number, 3, 0)
            + struct.pack("<BBBBBBBBQ", 0, 0, 0, 0, 0, 0, 0, 0, 0)
            + sized(url.encode()) + sized(b"POST")
            + sized(b"Content-Type: application/x-www-form-urlencoded\\n") + sized(b"")
            + b"\\x00" + bytes(16) + b"\\x01" + b"a=1"
        )

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    while True:
        message_type, payload = receive()
        if message_type == 4:
            call = struct.unpack_from("<Q", payload)[0]
            break
    """
)

# A form's POST whose response comes whole but which the Page makes no document of, then requests that the server at
# {held} never answers, one more than the Page may have at once beside the POST.
_FAKE_PAGE_OF_A_POST_THAT_IT_HOLDS = (
    _FAKE_PAGE_HELPERS
    + _FORM_POST
    + textwrap.dedent(
        """\
        send(8, form_post(1, "{post}"))
        wait_for_end(1)
        for number in range(2, 2702):
            send(8, request(2, number, 2, "{held}"))
        send(5, struct.pack("<QB", call, 0) + b"1")
        while channel.recv(65536):
            pass
        """
    )
)

# Forms' POSTs, a hundred at a time, each of whose responses comes whole, but which the Page makes no document of, more
# than it may have requests at once.
_FAKE_PAGE_OF_POSTS_THAT_IT_PILES_UP = (
    _FAKE_PAGE_HELPERS
    + _FORM_POST
    + textwrap.dedent(
        """\
        for first in range(1, 3001, 100):
            for number in range(first, first + 100):
                send(8, form_post(number, "{post}"))
            ended = set()
            while len(ended) < 100:
                message_type, payload = receive()
                if message_type == 15:
                    ended.add(struct.unpack_from("<Q", payload)[0])
        send(5, struct.pack("<QB", call, 0) + b"1")
        while channel.recv(65536):
            pass
        """
    )
)

# How many bytes of a body a Page takes before it gives credit for more: kBodyWindow of native/page_messages.h.
_BODY_WINDOW = 64 * 1024

# A document's fetch() of {url}, which the Page lets go once as many bytes of its body have come as it has room for, so
# that the Session may not read on, not even to the body's end, before it hears of the cancel, which {cancel} sends. The
# call gives what comes of that request from then on, in order: each part of its body, and its end, as its net error, the
# body's bytes on the wire, and whether it counts more bytes received and has a completion time. After the end the Page
# cancels it again, which the library would answer with a second end if the request still took one of the Page's places.
_FAKE_PAGE_OF_A_CANCEL_BEFORE_THE_END = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    import json

    def framed(message_type, payload):
        return struct.pack("<II", len(payload), message_type) + payload

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    while True:
        message_type, payload = receive()
        if message_type == 4:
            call = struct.unpack_from("<Q", payload)[0]
            break
    send(8, request(2, 1, 2, "{url}"))
    window = {window}
    size = 0
    while size < window:
        message_type, payload = receive()
        if message_type == 14:
            size += len(payload) - 8
    # The server answers this one once it has sent all that it sends of the first.
    send(8, request(2, 2, 2, "{sent}"))
    wait_for_end(2)
    came = []

    def follow_until_the_end_of(number):
        while True:
            message_type, payload = receive()
            if message_type not in (14, 15):
                continue
            of = struct.unpack_from("<Q", payload)[0]
            if of == 1 and message_type == 14:
                came.append(payload[8:].decode())
            elif of == 1:
                net_error, encoded, received, completed = struct.unpack_from("<iqqq", payload, 8)
                came.append([net_error, encoded, received > encoded, completed > 0])
            if of == number and message_type == 15:
                return

    channel.sendall({cancel})
    follow_until_the_end_of(1)
    send(17, struct.pack("<Q", 1))
    send(8, request(2, 3, 2, "{sent}"))
    follow_until_the_end_of(3)
    send(5, struct.pack("<QB", call, 0) + json.dumps(came).encode())
    while channel.recv(65536):
        pass
    """
)

# A frame's navigation to {url}. The call gives how many bytes of its body came before its end, and its end's net error
# and the bytes of the body in it. Once the body has all come before its end, the Page lets the navigation go.
_FAKE_PAGE_OF_A_FRAMES_NAVIGATION = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    import json

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    while True:
        message_type, payload = receive()
        if message_type == 4:
            call = struct.unpack_from("<Q", payload)[0]
            break
    send(70, struct.pack("<QBBQ", 3, 0, 0, 2))
    send(8, request(2, 1, 11, "{url}", target=3))
    before = 0
    while True:
        message_type, payload = receive()
        if message_type not in (14, 15) or struct.unpack_from("<Q", payload)[0] != 1:
            continue
        if message_type == 14:
            before += len(payload) - 8
            if before == {size}:
                send(17, struct.pack("<Q", 1))
            continue
        (net_error,) = struct.unpack_from("<i", payload, 8)
        break
    send(5, struct.pack("<QB", call, 0) + json.dumps([before, net_error, len(payload) - 36]).encode())
    while channel.recv(65536):
        pass
    """
)

# A frame's about:blank, of the top-level document's HTTP origin, that says a navigation within it gave it an HTTP URL of
# that origin, which no about:blank may take.
_FAKE_PAGE_OF_A_LOCAL_URL = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(70, struct.pack("<QBBQ", 3, 0, 0, 2))
    send(71, struct.pack("<Q", 3) + b"{other}")
    while channel.recv(65536):
        pass
    """
)

# A top-level document whose CookieStore listens as subscription 1, then as 3 in its place, stops, has a cookie set
# while it has stopped, listens as 4, and then asks for 4 again. It writes the subscription and the cookie's name of each
# change that it hears to the file {heard}.
_FAKE_PAGE_OF_COOKIE_STORE_SUBSCRIPTIONS = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    def set_and_hear(name):
        send(11, struct.pack("<Q", 2) + name + b"=1")
        while True:
            message_type, payload = receive()
            if message_type == 24:
                subscription = struct.unpack_from("<Q", payload, 8)[0]
                size = struct.unpack_from("<I", payload, 27)[0]
                with open({heard!r}, "a") as heard:
                    heard.write(str(subscription) + " " + payload[31 : 31 + size].decode() + "\\n")
                return

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(21, struct.pack("<QQ", 2, 1))
    set_and_hear(b"a")
    send(21, struct.pack("<QQ", 2, 3))
    set_and_hear(b"b")
    send(21, struct.pack("<QQ", 2, 0))
    send(11, struct.pack("<Q", 2) + b"c=1")
    send(21, struct.pack("<QQ", 2, 4))
    set_and_hear(b"d")
    send(21, struct.pack("<QQ", 2, 4))
    while channel.recv(65536):
        pass
    """
)

# A top-level document that starts a navigation to a blob: URL, or commits a blob: URL's document, as `steps` say.
_FAKE_PAGE_OF_A_BLOB_URL = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    {steps}
    while channel.recv(65536):
        pass
    """
)
_BLOB_START = 'send(72, struct.pack("<QQBI", 2, 2, 3, 0) + b"{url}")'
_BLOB_COMMIT = 'send(70, struct.pack("<QBBQQQ", 3, 6, 0, 0, 2, 2) + b"{url}")'

# A top-level document with two frames: the first goes to about:blank twice, as the top-level document starts each, so
# that the library keeps a record of each of documents 4 and 5, and the second, document 6, stays at its first. The
# library keeps one of each frame's first document too, 3 and 6, which the Page tells nothing of. Then
# what `steps` does, where answer(number) waits for the library's end of a local traversal and writes its net error to
# `answers`.
_FAKE_PAGE_OF_LOCAL_TRAVERSALS = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    def answer(number):
        while True:
            message_type, payload = receive()
            if message_type == 13 and struct.unpack_from("<Q", payload)[0] == number:
                raise AssertionError("a response of a local traversal")
            if message_type == 15 and struct.unpack_from("<Q", payload)[0] == number:
                with open("{answers}", "a") as answers:
                    answers.write(str(struct.unpack_from("<i", payload, 8)[0]) + "\\n")
                return

    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(70, struct.pack("<QBBQ", 3, 0, 0, 2))
    send(72, struct.pack("<QQBI", 3, 2, 0, 0))
    send(70, struct.pack("<QBBQQQ", 4, 2, 0, 2, 2, 3))
    send(72, struct.pack("<QQBI", 4, 2, 0, 0))
    send(70, struct.pack("<QBBQQQ", 5, 2, 0, 2, 2, 4))
    send(70, struct.pack("<QBBQ", 6, 0, 0, 2))
    {steps}
    while channel.recv(65536):
        pass
    """
)


def _local_traversal(document: int, record: int, url: str = "about:blank", policies: int = 0, number: int = 1) -> str:
    """The step of a fake Page that sends document `document`'s frame to the entry of document `record` at `url`, as
    the traversal numbered `number`."""
    return (
        f'send(72, struct.pack("<QQBI", {document}, {record}, 7, {policies}) + b"{url}" + struct.pack("<Q", {number}))'
    )


# A frame with an embedder policy, under a top-level document with none, and a frame under it whose document, of `source`,
# the top-level document starts, with no policy to take.
_FAKE_PAGE_OF_A_BLOCKED_DOCUMENT = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    send(70, struct.pack("<QBBQ", 3, 0, 0, 2))
    send(8, request(2, 1, 11, "{frame}", target=3))
    wait_for_end(1)
    send(70, struct.pack("<QBBQQ", 4, 1, 0, 2, 1))
    send(70, struct.pack("<QBBQ", 5, 0, 0, 4))
    send(72, struct.pack("<QQBI", 5, {initiator}, {kind}, 0))
    send(70, struct.pack("<QBBQQQ", 6, {source}, 0, 4, {initiator}, 5) + b"{url}")
    while channel.recv(65536):
        pass
    """
)

# A top-level document, its initial about:blank with the flags of `top`, and then what `steps` does with its frames'
# documents' credentialless bits and attributes.
_FAKE_PAGE_OF_CREDENTIALLESS_DOCUMENTS = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    hello()
    send(70, struct.pack("<QBBQ", 1, 0, {top}, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    {steps}
    while channel.recv(65536):
        pass
    """
)

# A frame in a sandbox without allow-same-origin, whose document of the top-level document's URL's origin fetches, asks for
# its cookies, and then for storage, which it has none of.
_FAKE_PAGE_OF_A_SANDBOX = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    while True:
        message_type, payload = receive()
        if message_type == 4:
            call = struct.unpack_from("<Q", payload)[0]
            break
    send(70, struct.pack("<QBBQ", 3, 0, 1, 2))
    send(8, request(2, 1, 11, "{frame}", target=3))
    wait_for_end(1)
    send(70, struct.pack("<QBBQQ", 4, 1, 1, 2, 1))
    send(8, request(4, 2, 2, "{fetch}"))
    wait_for_end(2)
    answers = []
    for document in (2, 4):
        send(10, struct.pack("<QQ", document, document))
        while True:
            message_type, payload = receive()
            if message_type == 16:
                answers.append('"' + payload[8:].decode() + '"')
                break
    send(5, struct.pack("<QB", call, 0) + ("[" + ",".join(answers) + "]").encode())
    if {bind}:
        send(27, struct.pack("<QQBQ", 4, 1, 1, 1))
    while channel.recv(65536):
        pass
    """
)

# The top-level document opens a cache of the Cache API, whose keys a frame's initial about:blank of its origin then asks.
_FAKE_PAGE_OF_ANOTHER_CONTEXTS_CACHE = _FAKE_PAGE_HELPERS + textwrap.dedent(
    """\
    hello()
    send(70, struct.pack("<QBBQ", 1, 0, 0, 0))
    wait_for_end(0)
    send(70, struct.pack("<QBBQQ", 2, 1, 0, 0, 0))
    send(12, struct.pack("<Q", 2))
    send(70, struct.pack("<QBBQ", 3, 0, 0, 2))
    calls = []

    def wait_for_answer():
        while True:
            message_type, payload = receive()
            if message_type == 41:
                return
            if message_type == 4:
                calls.append(struct.unpack_from("<Q", payload)[0])

    name = "c".encode("utf-16-le")
    send(40, struct.pack("<QBQQI", 2, 1, 1, 0, 1) + name)
    wait_for_answer()
    send(40, {call})
    # The keys come back to the opener, and the Page then answers the caller's script.
    wait_for_answer()
    while not calls:
        message_type, payload = receive()
        if message_type == 4:
            calls.append(struct.unpack_from("<Q", payload)[0])
    send(5, struct.pack("<QB", calls[0], 0) + b"1")
    while channel.recv(65536):
        pass
    """
)

# Opens a Page at the URL in argv[1] and prints why it ended.
_SESSION_OF_AN_ENDED_PAGE = textwrap.dedent(
    """\
    import sys

    import mitto

    with mitto.Session() as session:
        try:
            with session._open_page(sys.argv[1], timeout=60) as page:
                page.evaluate("1", timeout=60)
        except Exception as error:
            print(error)
    """
)

# Opens a Page at the URL in argv[1], asks it for something, and then, while the Page is open, waits at the URL in argv[2]
# for the server's word.
_SESSION_THAT_WAITS = textwrap.dedent(
    """\
    import sys

    import mitto

    with mitto.Session() as session, session._open_page(sys.argv[1], timeout=60) as page:
        page.evaluate("1", timeout=60)
        print(session.get(sys.argv[2]).text)
    """
)

# Opens a Page at the URL in argv[1] in a Session that has the frame site's cookie, and asks it for something.
_SESSION = textwrap.dedent(
    """\
    import sys

    import mitto

    with mitto.Session() as session:
        session.get(sys.argv[2])
        with session._open_page(sys.argv[1], timeout=60) as page:
            print(page.evaluate("contexts", timeout=60))
    """
)


class _Server:
    """A local server that answers each path with a small text and records the header lines of each request."""

    def __init__(self, host: str) -> None:
        self.host = host
        self.requests: list[tuple[str, list[tuple[str, str]]]] = []
        # The path and body of each POST, and whether one has come.
        self.posted: list[tuple[str, bytes]] = []
        self.post_came = threading.Event()
        # Whether all that the server sends of /body, /body-and-tail or /body-and-open-end has gone.
        self.body_sent = threading.Event()
        self.lock = threading.Lock()
        server = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def do_GET(self) -> None:
                with server.lock:
                    seen = [requested for requested, _ in server.requests]
                    server.requests.append((self.path, list(self.headers.items())))
                # /moving-page answers once, and then redirects to /moved-page.
                if self.path == "/moving-page" and self.path in seen:
                    self.send_response(302)
                    self.send_header("Location", "/moved-page")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                body = b"<p>page</p>"
                if self.path == "/wait-post":
                    body = b"posted" if server.post_came.wait(_TIMEOUT_SECONDS) else b"nothing"
                if self.path == "/body-sent":
                    server.body_sent.wait(_TIMEOUT_SECONDS)
                elif self.path.startswith("/body"):
                    body = b"a" * _BODY_WINDOW + (b"tail" if self.path == "/body-and-tail" else b"")
                self.send_response(200)
                self.send_header("Content-Type", "text/html" if self.path.endswith("page") else "text/javascript")
                if self.path == "/set":
                    self.send_header("Set-Cookie", "f=1")
                if self.path == "/coep-page":
                    self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
                # A body with no length ends only as its connection closes.
                open_end = self.path in ("/body-and-open-end", "/open-end-page")
                if open_end:
                    self.send_header("Connection", "close")
                else:
                    self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
                if self.path.startswith("/body"):
                    server.body_sent.set()
                if open_end:
                    # Until the client closes it.
                    self.rfile.read(1)

            def do_POST(self) -> None:
                body = self.rfile.read(int(self.headers.get("Content-Length", "0")))
                with server.lock:
                    server.posted.append((self.path, body))
                server.post_came.set()
                self.send_response(200)
                self.send_header("Content-Length", "0")
                self.end_headers()

            def log_message(self, format: str, *args: Any) -> None:
                pass

        self._server = QuietServer(("127.0.0.1", 0), Handler)
        self._thread = threading.Thread(target=self._server.serve_forever, daemon=True)

    def url(self, path: str) -> str:
        return f"http://{self.host}:{self._server.server_port}{path}"

    def headers_of(self, path: str) -> list[list[tuple[str, str]]]:
        with self.lock:
            return [headers for requested, headers in self.requests if requested == path]

    def __enter__(self) -> "_Server":
        self._thread.start()
        return self

    def __exit__(self, *exc_info: object) -> None:
        self._server.shutdown()
        self._server.server_close()


@pytest.fixture
def top() -> Iterator[_Server]:
    with _Server("127.0.0.1") as server:
        yield server


@pytest.fixture
def frame_site() -> Iterator[_Server]:
    # localhost is another site than 127.0.0.1, and resolves to it.
    with _Server("localhost") as server:
        yield server


def _value(lines: list[tuple[str, str]], name: str) -> str | None:
    return next((value for line_name, value in lines if line_name.lower() == name.lower()), None)


def _run_page(tmp_path: Path, top: _Server, frame_site: _Server) -> str:
    """Run the fake Page in a Session of its own, and return what its call gave, as Python prints it."""
    program = _FAKE_PAGE.format(
        python=sys.executable,
        frame=frame_site.url("/frame-page"),
        frame_fetch=frame_site.url("/frame-fetch"),
        worker=top.url("/worker.js"),
        worker_fetch=top.url("/worker-fetch"),
        blob=top.url("/blob-1").replace("http://", "blob:http://"),
    )
    return _run_fake_page(tmp_path, program, _SESSION, top.url("/page"), frame_site.url("/set"))


def _run_fake_page(tmp_path: Path, program: str, session: str, *arguments: str) -> str:
    """Run `program` as the Page program of a copy of the library, and `session` in a Session of its own with
    `arguments`, and return what it printed."""
    library = _native.find_library()
    assert library is not None
    directory = tmp_path / "library"
    directory.mkdir()
    copy = directory / library.name
    shutil.copy2(library, copy)
    page_program = directory / _native.PAGE_PROGRAM_NAME
    page_program.write_text(program)
    page_program.chmod(0o755)
    environment = {**os.environ, _native.LIBRARY_ENV_VAR: str(copy)}
    finished = subprocess.run(
        [sys.executable, "-c", session, *arguments],
        env=environment,
        check=True,
        capture_output=True,
        text=True,
        timeout=_TIMEOUT_SECONDS,
    )
    return finished.stdout.strip()


def test_a_frames_requests_have_its_place_in_the_frame_tree(tmp_path: Path, top: _Server, frame_site: _Server) -> None:
    _run_page(tmp_path, top, frame_site)

    # The frame's navigation goes as a frame of another site's does, from the top-level document, whose origin
    # alone is its Referer under the default referrer policy.
    (navigation,) = frame_site.headers_of("/frame-page")
    assert (_value(navigation, "Sec-Fetch-Dest"), _value(navigation, "Sec-Fetch-Mode")) == ("iframe", "navigate")
    assert _value(navigation, "Sec-Fetch-Site") == "cross-site"
    assert _value(navigation, "Referer") == top.url("/")
    # Its fetch to its own origin is same-origin, from the frame's URL, but has no site for cookies under a top-level
    # document of another site, so its Lax cookie stays home, where a caller's fetch from that URL as a top-level
    # page takes it.
    (fetched,) = frame_site.headers_of("/frame-fetch")
    assert _value(fetched, "Sec-Fetch-Site") == "same-origin"
    assert _value(fetched, "Referer") == frame_site.url("/frame-page")
    assert _value(fetched, "Cookie") is None
    with mitto.Session() as session:
        session.get(frame_site.url("/set"))
        session.get(frame_site.url("/frame-fetch"), kind="fetch", initiator=frame_site.url("/frame-page"))
    assert _value(frame_site.headers_of("/frame-fetch")[-1], "Cookie") == "f=1"


def test_a_request_that_a_worker_sends_as_it_ends_goes_out(tmp_path: Path, top: _Server) -> None:
    # Chrome ends a worker's loaders with it, but that end reaches its network service only after the worker's thread has
    # gone, when a request that has started is on the wire: Chrome 157 sent a POST that a worker made as it closed each
    # time. The worker's end, read with the request, ends it only once //net has sent it.
    program = _FAKE_PAGE_OF_A_WORKER_THAT_POSTS_AS_IT_ENDS.format(
        python=sys.executable, worker=top.url("/worker.js"), beacon=top.url("/beacon")
    )
    printed = _run_fake_page(tmp_path, program, _SESSION_THAT_WAITS, top.url("/page"), top.url("/wait-post"))

    assert printed == "posted"
    assert top.posted == [("/beacon", b"kept")]


_CANCEL = "framed(17, struct.pack('<Q', 1))"
_CREDIT_AND_CANCEL = f"framed(9, struct.pack('<QI', 1, window)) + {_CANCEL}"
_CUT_OFF = "[[-3, 0, False, False]]"


@pytest.mark.parametrize(
    ("path", "cancel", "printed"),
    [
        pytest.param("/body", _CANCEL, f"[[0, {_BODY_WINDOW}, True, True]]", id="all-of-it-sent"),
        pytest.param(
            "/body-and-tail", _CREDIT_AND_CANCEL, f"['tail', [0, {_BODY_WINDOW + 4}, True, True]]", id="the-rest-unread"
        ),
        pytest.param("/body-and-tail", _CANCEL, _CUT_OFF, id="no-room-for-the-rest"),
        pytest.param("/body-and-open-end", _CREDIT_AND_CANCEL, _CUT_OFF, id="its-end-yet-to-come"),
    ],
)
def test_a_cancel_ends_a_request_whose_body_has_all_come_as_one_that_has_ended(
    tmp_path: Path, top: _Server, path: str, cancel: str, printed: str
) -> None:
    # Chrome's URLLoader reads a body into its pipe as it comes, so it has told the renderer of a body that has all come,
    # and of what the request took, by the time the renderer's cancel reaches it. The Session reads such a body to its end
    # as it hears of the cancel, so it sends what the Page has yet to get, and the end with its sizes and its time. One
    # that has more to come, or only its end, is cut off, and so is one with more left than the Page has room for, a
    # Known Gap. Each gets one end, with nothing after it, and then leaves its place among the Page's requests. The
    # credit and the cancel go in one write, so that the library handles both before the read that the credit allows, and
    # what comes is the same if it does not.
    program = _FAKE_PAGE_OF_A_CANCEL_BEFORE_THE_END.format(
        python=sys.executable, window=_BODY_WINDOW, url=top.url(path), sent=top.url("/body-sent"), cancel=cancel
    )

    assert _run_fake_page(tmp_path, program, _SESSION, top.url("/page"), top.url("/set")) == printed


@pytest.mark.parametrize(
    ("path", "printed"),
    [
        # All of it in the end, which the Page takes with its end.
        pytest.param("/whole-page", [0, 0, len(b"<p>page</p>")], id="whole"),
        # All of it before an end that waits for the network, which the Page's cancel brings.
        pytest.param("/open-end-page", [len(b"<p>page</p>"), -3, 0], id="its-end-yet-to-come"),
    ],
)
def test_a_navigations_body_that_has_all_come_comes_in_its_end(
    tmp_path: Path, top: _Server, path: str, printed: list[int]
) -> None:
    # Chrome's commit finds a body that has all come with its loader's completion, so the Session holds back what it
    # reads of a navigation's body at once, and sends the last of it in the end. What it has read goes as soon as a
    # read waits for the network, so a body whose end has yet to come is not held back.
    program = _FAKE_PAGE_OF_A_FRAMES_NAVIGATION.format(
        python=sys.executable, url=top.url(path), size=len(b"<p>page</p>")
    )

    assert _run_fake_page(tmp_path, program, _SESSION, top.url("/page"), top.url("/set")) == str(printed)


def test_a_workers_requests_send_no_client_hints_and_its_script_as_referrer(
    tmp_path: Path, top: _Server, frame_site: _Server
) -> None:
    _run_page(tmp_path, top, frame_site)

    (script,) = top.headers_of("/worker.js")
    assert (_value(script, "Sec-Fetch-Dest"), _value(script, "Sec-Fetch-Mode")) == ("worker", "same-origin")
    assert _value(script, "Referer") == top.url("/page")
    (fetched,) = top.headers_of("/worker-fetch")
    assert _value(fetched, "Referer") == top.url("/worker.js")
    assert _value(fetched, "Sec-Fetch-Site") == "same-origin"
    assert [name for name, _ in fetched if name.lower().startswith("sec-ch-")] == []
    # The document's own fetch sends the hints that go by default.
    with mitto.Session() as session:
        session.get(top.url("/worker-fetch"), kind="fetch", initiator=top.url("/page"))
    assert _value(top.headers_of("/worker-fetch")[-1], "sec-ch-ua") is not None


def test_each_documents_cookie_store_listens_on_its_own_and_a_blob_worker_speaks_for_its_origin(
    tmp_path: Path, top: _Server, frame_site: _Server
) -> None:
    # The top-level document and a frame's about:blank of its origin each hear of the change to the cookie that the
    # document set, under their own IDs, and once the frame goes only the document hears. The broadcast of a worker of
    # a blob: URL goes as its origin's, where the library would refuse one of a URL that is not HTTP or HTTPS.
    assert _run_page(tmp_path, top, frame_site) == "[[2, 1], [6, 2], [2, 1]]"


def test_a_cookie_store_s_changes_name_the_subscription_that_heard_of_them(tmp_path: Path, top: _Server) -> None:
    # Each listen is a new subscription, which takes the place of the one before it, as Blink's CookieStore binds a new
    # pipe for each: the changes that it hears carry its number, none comes while the store has stopped, and the
    # library refuses a number that is not larger than the one before.
    heard = tmp_path / "heard"
    program = _FAKE_PAGE_OF_COOKIE_STORE_SUBSCRIPTIONS.format(python=sys.executable, heard=str(heard))

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert output == "the library refused a message from the Page: a CookieStore subscription numbered as one before it"
    assert heard.read_text() == "1 a\n3 b\n4 d\n"


def test_an_about_blank_takes_no_http_url_from_a_navigation_within_it(tmp_path: Path, top: _Server) -> None:
    # Its origin is the top-level document's, but its URL may only change to another about:blank one, as the
    # renderer's own check has it.
    program = _FAKE_PAGE_OF_A_LOCAL_URL.format(python=sys.executable, other=top.url("/other-page"))

    printed = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert printed == "the library refused a message from the Page: a same-document navigation to another origin"


@pytest.mark.parametrize(
    ("steps", "printed"),
    [
        pytest.param(
            [
                _local_traversal(5, 4),
                "answer(1)",
                'send(70, struct.pack("<QBBQQQ", 7, 2, 0, 2, 4, 5))',
                _local_traversal(7, 9, number=2),
            ],
            "a local traversal to a document that the library has no record of",
            id="heard-then-no-record",
        ),
        pytest.param(
            [_local_traversal(5, 4, number=0)],
            "a local traversal numbered 0, after a request numbered 0",
            id="number-not-larger",
        ),
        pytest.param(
            [_local_traversal(5, 9)],
            "a local traversal to a document that the library has no record of",
            id="no-record",
        ),
        pytest.param([_local_traversal(5, 2)], "a local traversal to a document that the network gave", id="network"),
        pytest.param([_local_traversal(6, 4)], "a local traversal to a document of another frame", id="another-frame"),
        pytest.param(
            [_local_traversal(2, 4)], "a local traversal to a document of another frame", id="top-level-frame"
        ),
        pytest.param(
            [_local_traversal(5, 4, "data:,a")],
            "a local traversal to another URL than its document's",
            id="another-url",
        ),
        pytest.param(
            [_local_traversal(5, 4), 'send(70, struct.pack("<QBBQQQ", 7, 5, 0, 2, 4, 5) + b"data:,a")'],
            "a local traversal's document of another source than its record's",
            id="another-source",
        ),
        pytest.param(
            ['send(100, struct.pack("<QQBBQ", 8, 2, 2, 0, 0) + b"{own}")', _local_traversal(8, 4)],
            "message type 72 of a worker, which only a document sends",
            id="worker",
        ),
        pytest.param(
            [_local_traversal(5, 4, policies=1)], "a local traversal that takes policies", id="takes-policies"
        ),
        pytest.param(
            ['send(280, struct.pack("<QQQQBB", 5, 1, 4, 0, 0, 0) + b"http://example.test/")'],
            "a traversal through the Session to a document that the Page made",
            id="through-the-session",
        ),
        pytest.param(
            ['send(72, struct.pack("<QQBI", 5, 4, 7, 0) + struct.pack("<Q", 1))'],
            "a about:blank navigation of 21 bytes",
            id="no-url",
        ),
    ],
)
def test_a_frames_local_traversal_takes_only_a_record_that_the_library_kept_for_its_frame(
    tmp_path: Path, top: _Server, steps: list[str], printed: str
) -> None:
    # A frame's traversal to the entry of an about:blank, a data: or a blob: URL commits a document with what the
    # library kept of that document's navigation, so the library holds it to a record of a document that the Page made,
    # of the same frame, at the same URL, and the document that it commits to that one's source.
    own = top.url("/1").replace("http://", "blob:http://")
    answers = tmp_path / "answers"
    program = _FAKE_PAGE_OF_LOCAL_TRAVERSALS.format(
        python=sys.executable, answers=answers, steps="\n".join(step.replace("{own}", own) for step in steps)
    )

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert output == f"the library refused a message from the Page: {printed}"
    # The one that the library heard it answered, with net::OK.
    assert (answers.read_text() if answers.exists() else "") == ("0\n" if "answer(1)" in steps else "")


@pytest.mark.parametrize(
    ("steps", "answered"),
    [
        pytest.param(
            [
                "for document in range(7, 117):",
                '    send(72, struct.pack("<QQBI", document - 1 if document > 7 else 5, 2, 0, 0))',
                '    send(70, struct.pack("<QBBQQQ", document, 2, 0, 2, 2, document - 1 if document > 7 else 5))',
                _local_traversal(116, 4),
                "answer(1)",
                _local_traversal(116, 115, number=2),
                "answer(2)",
            ],
            "-3\n0\n",
            id="evicted-record",
        ),
        pytest.param(
            [
                'send(72, struct.pack("<QQBI", 5, 2, 1, 0))',
                'send(70, struct.pack("<QBBQQQ", 7, 5, 0, 2, 2, 5) + b"data:,a")',
                "for fragment in range(201):",
                '    send(71, struct.pack("<Q", 7) + b"data:,a#" + str(fragment).encode())',
                'send(72, struct.pack("<QQBI", 7, 2, 0, 0))',
                'send(70, struct.pack("<QBBQQQ", 8, 2, 0, 2, 2, 7))',
                _local_traversal(8, 7, "data:,a#0"),
                "answer(1)",
                _local_traversal(8, 7, "data:,a#200", number=2),
                "answer(2)",
            ],
            "-3\n0\n",
            id="dropped-url",
        ),
    ],
)
def test_a_frames_local_traversal_to_what_the_library_let_go_of_goes_nowhere(
    tmp_path: Path, top: _Server, steps: list[str], answered: str
) -> None:
    # The library keeps 100 records and the last 200 URLs that navigations within a document gave it, as for
    # traversals through the Session, and answers a local traversal to a record or a URL that it let go of with
    # ERR_ABORTED, so that it goes nowhere, where the Page lives on and its next traversal is heard.
    answers = tmp_path / "answers"
    program = _FAKE_PAGE_OF_LOCAL_TRAVERSALS.format(
        python=sys.executable, answers=answers, steps="\n".join([*steps, _local_traversal(6, 999, number=3)])
    )

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert answers.read_text() == answered
    # Then one to a record that the library never kept is refused, as the Page still runs.
    assert output == (
        "the library refused a message from the Page: a local traversal to a document that the library has no record of"
    )


def test_the_records_of_frames_first_documents_have_a_bound_of_their_own(tmp_path: Path, top: _Server) -> None:
    # The library makes a record of each frame's first document, and keeps 100 of them apart from the records of
    # navigations, so that frames that never navigate take none of those. 101 more frames let the oldest first document's
    # go, 3, whose local traversal goes nowhere, while 4, the record of a navigation of that frame from before them all,
    # takes its frame there, and the top-level response's, 2, is still one that the network gave.
    answers = tmp_path / "answers"
    steps = [
        "for document in range(7, 108):",
        '    send(70, struct.pack("<QBBQ", document, 0, 0, 2))',
        _local_traversal(5, 4),
        "answer(1)",
        _local_traversal(5, 3, number=2),
        "answer(2)",
        _local_traversal(5, 2, number=3),
    ]
    program = _FAKE_PAGE_OF_LOCAL_TRAVERSALS.format(python=sys.executable, answers=answers, steps="\n".join(steps))

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert answers.read_text() == "0\n-3\n"
    assert (
        output == "the library refused a message from the Page: a local traversal to a document that the network gave"
    )


@pytest.mark.parametrize(
    ("steps", "printed"),
    [
        pytest.param(
            [
                _local_traversal(5, 3),
                "answer(1)",
                'send(70, struct.pack("<QBBQQQ", 7, 2, 0, 2, 3, 5))',
                _local_traversal(6, 3, number=2),
            ],
            "a local traversal to a document of another frame",
            id="from-a-later-document",
        ),
        pytest.param(
            [
                _local_traversal(6, 6),
                "answer(1)",
                'send(70, struct.pack("<QBBQQQ", 7, 2, 0, 2, 6, 6))',
                _local_traversal(7, 3, number=2),
            ],
            "a local traversal to a document of another frame",
            id="from-itself",
        ),
        pytest.param(
            ['send(281, struct.pack("<Q", 3))', _local_traversal(5, 3)],
            "a local traversal to a document that the library has no record of",
            id="released",
        ),
    ],
)
def test_a_frames_local_traversal_to_its_first_document_takes_the_record_that_the_library_made_of_it(
    tmp_path: Path, top: _Server, steps: list[str], printed: str
) -> None:
    # The library makes a record of each frame's first document as the frame is made, of what it took of its parent,
    # with no message of the Page's, as the about:blank that the frame commits at once as it is inserted goes on as that
    # document. The frame's traversal to that document's entry may name it, from that document itself too, and commits
    # an about:blank with it. Another frame's is refused, as is one after the Page released it.
    answers = tmp_path / "answers"
    program = _FAKE_PAGE_OF_LOCAL_TRAVERSALS.format(python=sys.executable, answers=answers, steps="\n".join(steps))

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert output == f"the library refused a message from the Page: {printed}"
    assert (answers.read_text() if answers.exists() else "") == ("0\n" if "answer(1)" in steps else "")


def _opened(document: int, opener: int) -> str:
    """The step of a fake Page that tells of the document.open() of document `document` by document `opener`."""
    return f'send(73, struct.pack("<QQ", {document}, {opener}))'


def _within(document: int, url: str) -> str:
    """The step of a fake Page that moves document `document` to `url` within itself."""
    return f'send(71, struct.pack("<Q", {document}) + b"{url}")'


_GOES_ON = 16
"""Type 70's flag for a document that goes on with the document sequence of the entry before it."""


def _about_blank(document: int, replaces: int, flags: int = 0) -> list[str]:
    """The steps of a fake Page that commit about:blank document `document` in place of `replaces`, under the top-level
    document, which starts it, with type 70's `flags`."""
    return [
        f'send(72, struct.pack("<QQBI", {replaces}, 2, 0, 0))',
        f'send(70, struct.pack("<QBBQQQ", {document}, 2, {flags}, 2, 2, {replaces}))',
    ]


def _blob_document(document: int, replaces: int, url: str) -> list[str]:
    """The steps of a fake Page that commit document `document` of blob: URL `url` in place of `replaces`, under the
    top-level document, which starts it."""
    return [
        f'send(72, struct.pack("<QQBI", {replaces}, 2, 3, 0) + b"{url}")',
        f'send(70, struct.pack("<QBBQQQ", {document}, 6, 0, 2, 2, {replaces}) + b"{url}")',
    ]


_MIB_AND_A_HALF = 3 * 1024 * 1024 // 2


def _long_blob_document(document: int, replaces: int, name: str, size: int) -> list[str]:
    """The steps of a fake Page that commit document `document` of a blob: URL named `name` and `size` bytes more in
    place of `replaces`, under the top-level document, which starts it."""
    url = f'b"{{blob}}{name}" + b"a" * {size}'
    return [
        f'send(72, struct.pack("<QQBI", {replaces}, 2, 3, 0) + {url})',
        f'send(70, struct.pack("<QBBQQQ", {document}, 6, 0, 2, 2, {replaces}) + {url})',
    ]


def _remade(document: int, record: int, replaces: int) -> str:
    """The step of a fake Page that commits about:blank document `document` in place of `replaces`, as the local
    traversal to the entry of document `record` makes it again, which goes on with that entry's document sequence."""
    return f'send(70, struct.pack("<QBBQQQ", {document}, 2, {_GOES_ON}, 2, {record}, {replaces}))'


def _classes_opened(blob_urls: int) -> list[str]:
    """The steps of a fake Page whose first frame goes to document 7 of a blob: URL, which documents 8 and on, of
    `blob_urls` other blob: URLs one after another in the second frame, open, and then the first of those again."""
    steps = _blob_document(7, 5, "{blob}u0")
    for count in range(1, blob_urls + 1):
        steps += [
            *_blob_document(7 + count, 6 if count == 1 else 6 + count, f"{{blob}}u{count}"),
            _opened(7, 7 + count),
        ]
    last = 7 + blob_urls
    return [*steps, *_blob_document(last + 1, last, "{blob}u1"), _opened(7, last + 1)]


def _frame_page_of_eight_classes() -> list[str]:
    """The steps of a fake Page whose second frame goes to document 7 of /moving-page, which documents 8 to 14, of seven
    blob: URLs one after another in the first frame, open."""
    steps = [
        'send(8, request(2, 1, 11, "{moving}", target=6))',
        "wait_for_end(1)",
        'send(70, struct.pack("<QBBQQ", 7, 1, 0, 2, 1))',
    ]
    for count in range(1, 8):
        steps += [
            *_blob_document(7 + count, 5 if count == 1 else 6 + count, f"{{blob}}u{count}"),
            _opened(7, 7 + count),
        ]
    return steps


def _about_blank_of_eight_classes() -> list[str]:
    """The steps of a fake Page whose first frame's about:blank, document 5, documents 7 to 13 of seven blob: URLs one
    after another in the second frame open."""
    steps: list[str] = []
    for count in range(1, 8):
        steps += [
            *_blob_document(6 + count, 6 if count == 1 else 5 + count, f"{{blob}}u{count}"),
            _opened(5, 6 + count),
        ]
    return steps


def _opening_a_ninth_class(document: int) -> list[str]:
    """The steps of a fake Page whose second frame goes from document 13 to one of an eighth blob: URL, which opens
    document `document`, and then a local traversal to a record that the library has none of."""
    return [*_blob_document(15, 13, "{blob}u8"), _opened(document, 15), _local_traversal(document, 999)]


_NO_RECORD = "a local traversal to a document that the library has no record of"
_ANOTHER_ORIGIN = "a same-document navigation to another origin"


@pytest.mark.parametrize(
    ("steps", "printed"),
    [
        # The about:blank of the first frame, which the top-level document opens, goes back to its own URL within
        # itself, as a traversal back to its own entry has it, and on to its parent's.
        pytest.param(
            [
                _opened(5, 2),
                _within(5, "{page}#x"),
                _within(5, "about:blank"),
                _within(5, "{page}#y"),
                _within(5, "about:blank#z"),
                _local_traversal(6, 999),
            ],
            _NO_RECORD,
            id="commit-url-and-opened-class",
        ),
        # But not to a URL of no class that the document had, though of its origin.
        pytest.param(
            [_opened(5, 2), _within(5, "about:blank"), _within(5, "{blob}u")],
            _ANOTHER_ORIGIN,
            id="outside-every-class",
        ),
        # The top-level document is held as before.
        pytest.param(
            [*_blob_document(7, 5, "{blob}u0"), _opened(2, 7), _within(2, "{page}#x")],
            _ANOTHER_ORIGIN,
            id="top-level",
        ),
        # The about:blank that a local traversal to the opened one's entry makes again shares its history bases.
        pytest.param(
            [
                _opened(5, 2),
                _within(5, "{page}#x"),
                *_about_blank(7, 5),
                _local_traversal(7, 5),
                "answer(1)",
                _remade(8, 5, 7),
                _within(8, "{page}#x"),
                _local_traversal(8, 999, number=2),
            ],
            _NO_RECORD,
            id="made-again-by-a-local-traversal",
        ),
        # Another about:blank, which takes its place in a new document sequence, does not.
        pytest.param(
            [_opened(5, 2), _within(5, "{page}#x"), *_about_blank(7, 5), _within(7, "{page}#x")],
            _ANOTHER_ORIGIN,
            id="another-document",
        ),
        # Nor does the record keep only what the document had when it left. The first frame's about:blank has an
        # older entry at about:blank#f, which keeps its record. The frame goes to document 8 and back to the
        # about:blank's own entry, which a traversal makes again as document 9; a blob: URL's document opens it, and
        # it replaces its entry's URL with one of that class. The frame goes on to document 8's entry and back to the
        # older entry at about:blank#f, made again as document 11 from the first record, and on from there to the
        # newer entry, within the document, as the entries of one document share their history bases.
        pytest.param(
            [
                _within(5, "about:blank#f"),
                *_blob_document(7, 6, "{blob}u1"),
                *_about_blank(8, 5),
                _local_traversal(8, 5),
                "answer(1)",
                _remade(9, 5, 8),
                _opened(9, 7),
                _within(9, "{blob}u1#y"),
                _local_traversal(9, 8, number=2),
                "answer(2)",
                _remade(10, 8, 9),
                _local_traversal(10, 5, "about:blank#f", number=3),
                "answer(3)",
                _remade(11, 5, 10),
                _within(11, "{blob}u1#y"),
                _local_traversal(11, 999, number=4),
            ],
            _NO_RECORD,
            id="older-sibling-to-a-class-opened-after-it-was-made-again",
        ),
        # The second frame's document of the network, which a blob: URL's document opens, and the one that a traversal
        # through the Session to its entry makes again.
        pytest.param(
            [
                'send(8, request(2, 1, 11, "{frame}", target=6))',
                "wait_for_end(1)",
                'send(70, struct.pack("<QBBQQ", 7, 1, 0, 2, 1))',
                *_blob_document(8, 5, "{blob}u1"),
                _opened(7, 8),
                _within(7, "{blob}u1#x"),
                *_about_blank(9, 7),
                'send(280, struct.pack("<QQQQBB", 9, 2, 7, 0, 0, 0) + b"{frame}")',
                "wait_for_end(2)",
                f'send(70, struct.pack("<QBBQQ", 10, 1, {_GOES_ON}, 2, 2))',
                _within(10, "{blob}u1#x"),
                _local_traversal(10, 999, number=3),
            ],
            _NO_RECORD,
            id="made-again-by-a-traversal-through-the-session",
        ),
        # The second frame's document of the network, which a blob: URL's document opens, goes back within itself
        # to the URL that it committed at, and reloads it, which goes on with its document sequence, and the new
        # document takes the URL that document.open() gave the first.
        pytest.param(
            [
                'send(8, request(2, 1, 11, "{frame}", target=6))',
                "wait_for_end(1)",
                'send(70, struct.pack("<QBBQQ", 7, 1, 0, 2, 1))',
                *_blob_document(8, 5, "{blob}u1"),
                _opened(7, 8),
                _within(7, "{blob}u1#x"),
                _within(7, "{frame}"),
                'send(8, request(7, 2, 11, "{frame}", target=7, flags=4))',
                "wait_for_end(2)",
                f'send(70, struct.pack("<QBBQQ", 9, 1, {_GOES_ON}, 2, 2))',
                _within(9, "{blob}u1#x"),
                _local_traversal(9, 999, number=3),
            ],
            _NO_RECORD,
            id="reload-at-the-url-that-it-committed-at",
        ),
        # The first frame's about:blank, which the top-level document opens, goes within itself to another about:blank
        # URL, and an about:blank takes its place, as a reload makes it, which goes on with its document sequence, and
        # the new document takes the URL that document.open() gave the first.
        pytest.param(
            [
                _opened(5, 2),
                _within(5, "{page}#x"),
                _within(5, "about:blank?v=1"),
                *_about_blank(7, 5, _GOES_ON),
                _within(7, "{page}#x"),
                _local_traversal(7, 999),
            ],
            _NO_RECORD,
            id="reload-of-an-about-blank",
        ),
        # The second frame's document of the network, which a blob: URL's document opens, goes within itself to the
        # opener's URL and back to its own, a second blob: URL's document opens it, and it reloads, which goes on
        # with its document sequence, and the new document takes the URL that the first opener gave it.
        pytest.param(
            [
                'send(8, request(2, 1, 11, "{frame}", target=6))',
                "wait_for_end(1)",
                'send(70, struct.pack("<QBBQQ", 7, 1, 0, 2, 1))',
                *_blob_document(8, 5, "{blob}u1"),
                _opened(7, 8),
                _within(7, "{blob}u1#x"),
                _within(7, "{frame}"),
                *_blob_document(9, 8, "{blob}u2"),
                _opened(7, 9),
                'send(8, request(7, 2, 11, "{frame}", target=7, flags=4))',
                "wait_for_end(2)",
                f'send(70, struct.pack("<QBBQQ", 10, 1, {_GOES_ON}, 2, 2))',
                _within(10, "{blob}u1#x"),
                _local_traversal(10, 999, number=3),
            ],
            _NO_RECORD,
            id="reload-at-its-url-after-document-open",
        ),
        # The first frame's about:blank, which the top-level document opens, goes within itself to an about:blank
        # URL, and an about:blank that the second frame's document of another origin starts takes its place, which
        # the Page says goes on with its document sequence, so it shares its history bases, but takes no URL of the
        # top-level document's origin, which is not its own.
        pytest.param(
            [
                'send(8, request(2, 1, 11, "{elsewhere}", target=6))',
                "wait_for_end(1)",
                'send(70, struct.pack("<QBBQQ", 7, 1, 0, 2, 1))',
                _opened(5, 2),
                _within(5, "{page}#x"),
                _within(5, "about:blank#y"),
                'send(72, struct.pack("<QQBI", 5, 7, 0, 0))',
                f'send(70, struct.pack("<QBBQQQ", 8, 2, {_GOES_ON}, 2, 7, 5))',
                _within(8, "{page}#x"),
                _local_traversal(8, 999, number=2),
            ],
            _ANOTHER_ORIGIN,
            id="about-blank-of-another-origin-at-its-url",
        ),
        # Nor does one that a document of an opaque origin starts, which the history bases of the top-level
        # document's origin do not count for, as for a frame that a sandbox came to since.
        pytest.param(
            [
                'send(72, struct.pack("<QQBI", 6, 2, 1, 0))',
                'send(70, struct.pack("<QBBQQQ", 7, 5, 0, 2, 2, 6) + b"data:,a")',
                _opened(5, 2),
                _within(5, "{page}#x"),
                _within(5, "about:blank#y"),
                'send(72, struct.pack("<QQBI", 5, 7, 0, 0))',
                f'send(70, struct.pack("<QBBQQQ", 8, 2, {_GOES_ON}, 2, 7, 5))',
                _within(8, "{page}#x"),
                _local_traversal(8, 999),
            ],
            _ANOTHER_ORIGIN,
            id="about-blank-of-an-opaque-origin-at-its-url",
        ),
        # A traversal through the Session that a redirect takes elsewhere makes a document of a new document
        # sequence, which has history bases of its own: a blob: URL's document opens it, though the record's
        # document had eight classes. The Page cannot say that it goes on with the record's.
        pytest.param(
            [
                *_frame_page_of_eight_classes(),
                *_about_blank(15, 7),
                'send(280, struct.pack("<QQQQBB", 15, 2, 7, 0, 0, 0) + b"{moving}")',
                "wait_for_end(2)",
                'send(70, struct.pack("<QBBQQ", 16, 1, 0, 2, 2))',
                *_blob_document(17, 14, "{blob}u8"),
                _opened(16, 17),
                _local_traversal(16, 999, number=3),
            ],
            _NO_RECORD,
            id="traversal-that-a-redirect-took-elsewhere",
        ),
        pytest.param(
            [
                *_frame_page_of_eight_classes(),
                *_about_blank(15, 7),
                'send(280, struct.pack("<QQQQBB", 15, 2, 7, 0, 0, 0) + b"{moving}")',
                "wait_for_end(2)",
                f'send(70, struct.pack("<QBBQQ", 16, 1, {_GOES_ON}, 2, 2))',
            ],
            "a document that goes on with the document sequence of a record that a redirect left",
            id="traversal-that-a-redirect-took-elsewhere-going-on",
        ),
        # One that a redirect takes to the URL of the document that it leaves, which has eight classes, makes a
        # document of a new document sequence too, which a blob: URL's document opens.
        pytest.param(
            [
                'send(8, request(2, 1, 11, "{moving}", target=6))',
                "wait_for_end(1)",
                'send(70, struct.pack("<QBBQQ", 7, 1, 0, 2, 1))',
                'send(8, request(7, 2, 11, "{moved}", target=7))',
                "wait_for_end(2)",
                'send(70, struct.pack("<QBBQQ", 8, 1, 0, 2, 2))',
                *_blob_document(9, 5, "{blob}u1"),
                _opened(8, 9),
                *_blob_document(10, 9, "{blob}u2"),
                _opened(8, 10),
                *_blob_document(11, 10, "{blob}u3"),
                _opened(8, 11),
                *_blob_document(12, 11, "{blob}u4"),
                _opened(8, 12),
                *_blob_document(13, 12, "{blob}u5"),
                _opened(8, 13),
                *_blob_document(14, 13, "{blob}u6"),
                _opened(8, 14),
                *_blob_document(15, 14, "{blob}u7"),
                _opened(8, 15),
                _within(8, "{moved}"),
                'send(280, struct.pack("<QQQQBB", 8, 3, 7, 0, 0, 0) + b"{moving}")',
                "wait_for_end(3)",
                'send(70, struct.pack("<QBBQQ", 16, 1, 0, 2, 3))',
                *_blob_document(17, 15, "{blob}u8"),
                _opened(16, 17),
                _local_traversal(16, 999, number=4),
            ],
            _NO_RECORD,
            id="traversal-that-a-redirect-took-to-the-url-that-it-left",
        ),
        # A record's history bases go only to a document of its own frame: a traversal through the Session that names
        # another frame's record is refused, as a local one is
        # (test_a_frames_local_traversal_takes_only_a_record_that_the_library_kept_for_its_frame).
        pytest.param(
            [
                'send(8, request(2, 1, 11, "{frame}", target=6))',
                "wait_for_end(1)",
                'send(70, struct.pack("<QBBQQ", 7, 1, 0, 2, 1))',
                *_blob_document(8, 5, "{blob}u1"),
                _opened(7, 8),
                'send(280, struct.pack("<QQQQBB", 8, 2, 7, 0, 0, 0) + b"{frame}")',
            ],
            "a traversal to a document of another frame",
            id="through-the-session-to-another-frames-record",
        ),
        # They hold at most 4 MiB of URLs, the URL that the document committed at among them: a blob: URL's
        # document of 1.5 MiB, which a second of 1.5 MiB opens, takes its URL within itself.
        pytest.param(
            [
                *_long_blob_document(7, 5, "u0", _MIB_AND_A_HALF),
                *_long_blob_document(8, 6, "u1", _MIB_AND_A_HALF),
                _opened(7, 8),
                _local_traversal(7, 999),
            ],
            _NO_RECORD,
            id="bytes-within-the-budget",
        ),
        # A third of 1.5 MiB that opens it would pass them.
        pytest.param(
            [
                *_long_blob_document(7, 5, "u0", _MIB_AND_A_HALF),
                *_long_blob_document(8, 6, "u1", _MIB_AND_A_HALF),
                _opened(7, 8),
                *_long_blob_document(9, 8, "u2", _MIB_AND_A_HALF),
                _opened(7, 9),
                _local_traversal(7, 999),
            ],
            "a document that document.open() gave more than 4 MiB of URLs",
            id="bytes-past-the-budget",
        ),
        # A URL that the document committed at that passes them alone stays the document's, which takes it within
        # itself after a blob: URL's document opens it.
        pytest.param(
            [
                *_long_blob_document(7, 5, "u0", _MIB_AND_A_HALF * 3),
                *_blob_document(8, 6, "{blob}u1"),
                _opened(7, 8),
                f'send(71, struct.pack("<Q", 7) + b"{{blob}}u0" + b"a" * {_MIB_AND_A_HALF * 3} + b"#x")',
                _local_traversal(7, 999),
            ],
            _NO_RECORD,
            id="committed-url-past-the-budget",
        ),
        # Eight classes of URL, one of each, however often one opens it.
        pytest.param([*_classes_opened(7), _within(7, "http://localhost:1/")], _ANOTHER_ORIGIN, id="eight-classes"),
        pytest.param(
            [*_classes_opened(7), *_blob_document(16, 15, "{blob}u8"), _opened(7, 16)],
            "a document that document.open() gave more than 8 classes of URL",
            id="ninth-class",
        ),
        # The first frame's about:blank, which seven blob: URLs' documents open, has eight classes. Another about:blank
        # that takes its place in a new document sequence has its own, and a blob: URL's document opens it; one that
        # goes on with its document sequence shares them, and is refused a ninth.
        pytest.param(
            [*_about_blank_of_eight_classes(), *_about_blank(14, 5), *_opening_a_ninth_class(14)],
            _NO_RECORD,
            id="about-blank-in-a-new-document-sequence",
        ),
        pytest.param(
            [*_about_blank_of_eight_classes(), *_about_blank(14, 5, _GOES_ON), *_opening_a_ninth_class(14)],
            "a document that document.open() gave more than 8 classes of URL",
            id="about-blank-in-the-same-document-sequence",
        ),
        # A frame's first document goes on from no document sequence.
        pytest.param(
            [f'send(70, struct.pack("<QBBQ", 7, 0, {_GOES_ON}, 2))'],
            "a frame's first document that goes on with a document sequence",
            id="first-document-going-on",
        ),
        # The library takes nothing of it for a top-level document.
        pytest.param(
            [
                'send(72, struct.pack("<QQBI", 2, 2, 0, 0))',
                f'send(70, struct.pack("<QBBQQQ", 7, 2, {_GOES_ON}, 0, 2, 2))',
                _local_traversal(7, 999),
            ],
            _NO_RECORD,
            id="top-level-going-on",
        ),
    ],
)
def test_a_frames_document_takes_the_urls_of_its_history_bases_within_itself(
    tmp_path: Path, top: _Server, frame_site: _Server, steps: list[str], printed: str
) -> None:
    # A traversal takes a frame's document to the URL of any of its entries, the URL that it committed at or one that
    # document.open() gave it, of the classes that CanChangeToUrlForHistoryApi() makes of URLs, and so may a
    # document that a traversal makes again under those entries. Each step before the last is heard.
    replacements = {
        "{page}": top.url("/page"),
        "{frame}": top.url("/frame-page"),
        "{moving}": top.url("/moving-page"),
        "{moved}": top.url("/moved-page"),
        "{elsewhere}": frame_site.url("/frame-page"),
        "{blob}": top.url("/").replace("http://", "blob:http://"),
    }
    lines: list[str] = []
    for step in steps:
        for placeholder, value in replacements.items():
            step = step.replace(placeholder, value)
        lines.append(step)
    program = _FAKE_PAGE_OF_LOCAL_TRAVERSALS.format(
        python=sys.executable, answers=tmp_path / "answers", steps="\n".join(lines)
    )

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert output == f"the library refused a message from the Page: {printed}"


@pytest.mark.parametrize(
    ("steps", "printed"),
    [
        pytest.param(
            [_BLOB_START.format(url="blob:http://example.test/1")],
            "a blob: navigation to a URL of another origin than its initiator's",
            id="another-origin",
        ),
        pytest.param(
            [_BLOB_START.format(url="{plain}")],
            "a blob: navigation to a URL that is not a blob: one",
            id="not-blob",
        ),
        pytest.param(
            [_BLOB_COMMIT.format(url="{own}")],
            "a blob: URL's document whose navigation did not start",
            id="no-start",
        ),
        pytest.param(
            [_BLOB_START.format(url="{own}"), _BLOB_COMMIT.format(url="{own}2")],
            "a blob: URL's document whose navigation did not start",
            id="another-url",
        ),
    ],
)
def test_a_blob_urls_document_is_tied_to_a_navigation_of_its_initiators_origin(
    tmp_path: Path, top: _Server, steps: list[str], printed: str
) -> None:
    # The Page answers a blob: URL from its own Blob, so the library holds the URL to its initiator's origin as the
    # navigation starts, as for a worker of a blob: URL, and the document to the navigation, before it takes the URL's
    # origin.
    plain = top.url("/1")
    own = plain.replace("http://", "blob:http://")
    program = _FAKE_PAGE_OF_A_BLOB_URL.format(
        python=sys.executable,
        steps="\n".join(step.replace("{own}", own).replace("{plain}", plain) for step in steps),
    )

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert output == f"the library refused a message from the Page: {printed}"


def test_a_worker_of_a_blob_null_url_is_refused_to_a_creator_of_a_tuple_origin(tmp_path: Path, top: _Server) -> None:
    # A blob:null URL is of an opaque origin, which only a context of an opaque origin makes, and whose worker takes
    # that context's origin, but the top-level document is of the server's.
    program = _FAKE_PAGE_OF_A_BLOB_URL.format(
        python=sys.executable, steps='send(100, struct.pack("<QQBBQ", 3, 2, 2, 0, 0) + b"blob:null/1")'
    )

    output = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert output == (
        "the library refused a message from the Page: a worker of a blob: URL of another origin than its creator's"
    )


def test_a_deferred_request_past_what_the_session_holds_goes_nowhere(tmp_path: Path, top: _Server) -> None:
    # A document queues no more than the 512 KiB that Blink's quota gives a top-level control document, counted as
    # FetchLaterUtil counts each request, a string body by its UTF-16 length, so the Session holds no more than three
    # times that for it, as UTF-8 may take, and drops one more without a word: a send of it sends nothing.
    program = _FAKE_PAGE_OF_TOO_MANY_DEFERRED_BYTES.format(
        python=sys.executable, first=top.url("/later-first"), second=top.url("/later-second")
    )

    printed = _run_fake_page(tmp_path, program, _SESSION_THAT_WAITS, top.url("/page"), top.url("/wait-post"))

    assert printed == "posted"
    assert [path for path, _ in top.posted] == ["/later-first"]


def test_a_post_whose_document_the_page_has_not_made_counts_among_its_requests(tmp_path: Path, top: _Server) -> None:
    # The library holds a navigation's POST for the record of the document that the Page makes of its response, so the
    # POST counts as one of the Page's requests until the Page makes it or lets it go, and the Page holds no more of
    # their bodies at once than of the 2700 requests that Chrome's network service allows a renderer process.
    with socket.create_server(("127.0.0.1", 0), backlog=64) as held:
        program = _FAKE_PAGE_OF_A_POST_THAT_IT_HOLDS.format(
            python=sys.executable, post=top.url("/post"), held=f"http://127.0.0.1:{held.getsockname()[1]}/held"
        )

        printed = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert printed == "the library refused a message from the Page: more than 2700 requests at once"
    assert [path for path, _ in top.posted] == ["/post"]


def test_a_page_that_piles_up_posts_whose_documents_it_has_not_made_is_refused(tmp_path: Path, top: _Server) -> None:
    # A hundred POSTs at once count no more than 200 with their bodies, so the Page reaches the bound with the bodies of
    # those whose responses came whole.
    program = _FAKE_PAGE_OF_POSTS_THAT_IT_PILES_UP.format(python=sys.executable, post=top.url("/post"))

    printed = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert printed == "the library refused a message from the Page: more than 2700 requests at once"
    assert 2500 <= len(top.posted) <= 2700


@pytest.mark.parametrize(
    ("kind", "source", "url"),
    [pytest.param(0, 2, "", id="about-blank"), pytest.param(1, 5, "data:,a", id="data-url")],
)
def test_a_frames_local_document_with_no_embedder_policy_is_refused_under_a_parent_that_has_one(
    tmp_path: Path, top: _Server, kind: int, source: int, url: str
) -> None:
    # The Page commits Chrome's error page in place of a document that NavigationRequest::CheckResponseAdherenceToCoep()
    # blocks, so a Page that commits it all the same is refused.
    program = _FAKE_PAGE_OF_A_BLOCKED_DOCUMENT.format(
        python=sys.executable,
        frame=top.url("/coep-page"),
        initiator=2,
        kind=kind,
        source=source,
        url=url,
    )

    printed = _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page"))

    assert printed == "the library refused a message from the Page: a document that its parent's embedder policy blocks"


def test_a_sandboxed_documents_requests_and_cookies_are_an_opaque_origins(tmp_path: Path, top: _Server) -> None:
    program = _FAKE_PAGE_OF_A_SANDBOX.format(
        python=sys.executable,
        frame=top.url("/frame-page"),
        fetch=top.url("/frame-fetch"),
        bind=False,
    )

    printed = _run_fake_page(tmp_path, program, _SESSION, top.url("/page"), top.url("/set"))

    # The top-level document reads its cookie, and the frame's, of the same URL's origin, none.
    assert printed == "['f=1', '']"
    (navigation,) = top.headers_of("/frame-page")
    assert _value(navigation, "Cookie") == "f=1"
    (fetched,) = top.headers_of("/frame-fetch")
    assert (_value(fetched, "Origin"), _value(fetched, "Sec-Fetch-Site")) == ("null", "cross-site")
    assert (_value(fetched, "Cookie"), _value(fetched, "Referer")) == (None, None)


def test_a_sandboxed_document_binds_no_storage(tmp_path: Path, top: _Server) -> None:
    program = _FAKE_PAGE_OF_A_SANDBOX.format(
        python=sys.executable,
        frame=top.url("/frame-page"),
        fetch=top.url("/frame-fetch"),
        bind=True,
    )
    session = _SESSION_OF_AN_ENDED_PAGE.replace(
        'page.evaluate("1"', 'page.evaluate("1", timeout=60); page.evaluate("2"'
    )

    printed = _run_fake_page(tmp_path, program, session, top.url("/page"))

    assert (
        printed == "the library refused a message from the Page: a storage area of a document that has no storage key"
    )


_FRAME = 'send(70, struct.pack("<QBBQ", 3, 0, {flags}, 2))'
_ATTRIBUTES = 'send(250, struct.pack("<QB", {document}, {attributes}))'
_NAVIGATE = 'send(8, request(2, 1, 11, "{frame}", target=3))'
_COMMIT = 'wait_for_end(1); send(70, struct.pack("<QBBQQ", 4, 1, {flags}, 2, 1))'
_UNDER = 'send(70, struct.pack("<QBBQ", 5, 0, 0, 4))'
_ABOUT_BLANK = 'send(72, struct.pack("<QQBI", 3, 2, 0, 0))'
_BLANK_COMMIT = 'send(70, struct.pack("<QBBQQQ", 4, 2, {flags}, 2, 2, 3))'
_CREDENTIALLESS = (
    "the library refused a message from the Page: a document that is not credentialless under a credentialless one"
)
_OF_THE_TOP = "the library refused a message from the Page: a frame's attributes of the top-level document"


@pytest.mark.parametrize(
    ("top_flags", "steps", "printed"),
    [
        pytest.param(
            2,
            [],
            "the library refused a message from the Page: a top-level document that is credentialless",
            id="top-level",
        ),
        pytest.param(
            0,
            [_FRAME.format(flags=0), _NAVIGATE, _COMMIT.format(flags=2)],
            "the library refused a message from the Page: a document whose flags its source does not take",
            id="bit-on-a-response",
        ),
        pytest.param(
            0,
            [
                _FRAME.format(flags=0),
                _ATTRIBUTES.format(document=3, attributes=1),
                _ABOUT_BLANK,
                _BLANK_COMMIT.format(flags=2),
                _UNDER,
            ],
            _CREDENTIALLESS,
            id="under-a-credentialless-document",
        ),
        pytest.param(
            0,
            [
                _FRAME.format(flags=2),
                'send(70, struct.pack("<QBBQ", 4, 0, 0, 3))',
                _ATTRIBUTES.format(document=2, attributes=0),
            ],
            _OF_THE_TOP,
            id="under-a-credentialless-initial-about-blank",
        ),
        pytest.param(0, [_ATTRIBUTES.format(document=2, attributes=1)], _OF_THE_TOP, id="attributes-of-the-top"),
        pytest.param(
            0,
            [_FRAME.format(flags=0), _ATTRIBUTES.format(document=3, attributes=4)],
            "the library refused a message from the Page: a frame's attributes that are not valid",
            id="attributes-not-valid",
        ),
        pytest.param(
            0,
            [
                _FRAME.format(flags=0),
                _ATTRIBUTES.format(document=3, attributes=1),
                _NAVIGATE,
                _COMMIT.format(flags=0),
                _UNDER,
            ],
            _CREDENTIALLESS,
            id="attribute-as-the-navigation-starts",
        ),
        pytest.param(
            0,
            [_FRAME.format(flags=0), _ABOUT_BLANK, _BLANK_COMMIT.format(flags=2)],
            "the library refused a message from the Page: a document that is not as credentialless as its navigation",
            id="about-blank-unlike-its-start",
        ),
        pytest.param(
            0,
            [
                _FRAME.format(flags=0),
                _ATTRIBUTES.format(document=3, attributes=1),
                _ABOUT_BLANK,
                _ATTRIBUTES.format(document=3, attributes=0),
                _BLANK_COMMIT.format(flags=2),
                _ATTRIBUTES.format(document=2, attributes=0),
            ],
            _OF_THE_TOP,
            id="about-blank-as-it-started",
        ),
        pytest.param(
            0,
            [
                _FRAME.format(flags=0),
                _NAVIGATE,
                _ATTRIBUTES.format(document=3, attributes=1),
                _COMMIT.format(flags=0),
                _UNDER,
                _ATTRIBUTES.format(document=2, attributes=0),
            ],
            _OF_THE_TOP,
            id="attribute-after-the-navigation-starts",
        ),
    ],
)
def test_the_library_holds_a_pages_credentialless_documents_to_their_frames(
    tmp_path: Path, top: _Server, top_flags: int, steps: list[str], printed: str
) -> None:
    # A navigation's response is credentialless as its frame's element was when it started, as the Page last said with
    # message 250, or as its parent is, which the library works out itself; a document of no network says so, and none
    # under a credentialless one, or at the top, may say otherwise, as Chrome's RenderFrameHostImpl has them. The last
    # case ends with a refusal of its own, which shows that nothing before it was refused.
    program = _FAKE_PAGE_OF_CREDENTIALLESS_DOCUMENTS.format(
        python=sys.executable,
        top=top_flags,
        steps="\n".join(steps).replace("{frame}", top.url("/frame-page")),
    )

    assert _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page")) == printed


_KEYS = 'struct.pack("<QBQQBB", {document}, 8, 2, 1, 0, 0)'
_RELEASE = 'struct.pack("<QBQ", {document}, 14, 1)'
_REFUSED = "the library refused a message from the Page: a Cache API call of cache 1, which another context opened"


@pytest.mark.parametrize(
    ("call", "printed"),
    [
        pytest.param(_KEYS.format(document=3), _REFUSED, id="keys-of-another-context"),
        pytest.param(_RELEASE.format(document=3), _REFUSED, id="release-of-another-context"),
        pytest.param(_KEYS.format(document=2), "", id="keys-of-its-opener"),
    ],
)
def test_a_cache_answers_the_context_that_opened_it_alone(
    tmp_path: Path, top: _Server, call: str, printed: str
) -> None:
    # Chrome's CacheImpl is bound to the pipe of the context that opened it, whose embedder policy its matches are held
    # to, so a Page that calls or releases a cache from another context is refused.
    program = _FAKE_PAGE_OF_ANOTHER_CONTEXTS_CACHE.format(python=sys.executable, call=call)

    assert _run_fake_page(tmp_path, program, _SESSION_OF_AN_ENDED_PAGE, top.url("/page")) == printed
