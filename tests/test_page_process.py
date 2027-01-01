"""Tests of a Page's process and its channel, through the C API, with the native core's C test program.

The library starts the Page program from the directory it was loaded from, so each test copies the test program, the
library beside it and the Page program into a directory of its own. They run where MITTO_CORE_TEST names the test
program and MITTO_PAGE_PROGRAM names a Page program built from the same tree: in CI, on every Host, the test program
of the native job's build and the Page program in the wheel that it installs.
"""

import http.server
import os
import re
import shutil
import signal
import subprocess
import sys
import textwrap
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

from mitto import _native
from tests.local_server import LocalHTTPServer
from tests.page_processes import process_is_gone, wait_until_gone

_CORE_TEST_ENV_VAR = "MITTO_CORE_TEST"
_PAGE_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_SETTINGS = '{"version": 1}'
_PAGE_PROGRAM_NAME = "mitto_page.exe" if sys.platform == "win32" else "mitto_page"
_BODY = b"a body"


class _Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Length", str(len(_BODY)))
        self.end_headers()
        self.wfile.write(_BODY)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture
def server_url() -> Iterator[str]:
    """Run a local HTTP server and return its URL."""
    with LocalHTTPServer(("127.0.0.1", 0), _Handler) as server:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        yield f"http://127.0.0.1:{server.server_port}/"
        server.shutdown()


def _named(env_var: str) -> Path:
    path = os.environ.get(env_var)
    if not path:
        pytest.skip(f"set {_CORE_TEST_ENV_VAR} and {_PAGE_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _copy_test_program(directory: Path) -> Path:
    """Copy the test program and the library beside it into `directory`, and return the copy of the program."""
    program = _named(_CORE_TEST_ENV_VAR)
    _named(_PAGE_PROGRAM_ENV_VAR)
    directory.mkdir()
    shutil.copy2(program.with_name(_native.LIBRARY_NAME), directory)
    return Path(shutil.copy2(program, directory))


@pytest.fixture
def program(tmp_path: Path) -> Path:
    """Return the test program, in a directory with the library and the Page program."""
    copy = _copy_test_program(tmp_path / "with-page")
    shutil.copy2(_named(_PAGE_PROGRAM_ENV_VAR), copy.with_name(_PAGE_PROGRAM_NAME))
    return copy


def _run(program: Path, scenario: str, url: str = "http://127.0.0.1:1/") -> str:
    result = subprocess.run(
        [program, url, _SETTINGS, scenario], capture_output=True, text=True, timeout=_TIMEOUT_SECONDS, check=False
    )
    assert result.returncode == 0, result.stderr
    return result.stdout


def _read_until(holder: subprocess.Popen[str], prefix: str) -> str:
    assert holder.stdout is not None
    while line := holder.stdout.readline():
        if line.startswith(prefix):
            return line.removeprefix(prefix).strip()
    holder.wait(_TIMEOUT_SECONDS)
    assert holder.stderr is not None
    pytest.fail(f"the test program ended without {prefix!r}: {holder.stderr.read()}")


def _hold(program: Path, scenario: str = "page-hold") -> subprocess.Popen[str]:
    return subprocess.Popen(
        [program, "http://127.0.0.1:1/", _SETTINGS, scenario],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )


def test_a_killed_page_fails_each_call_and_its_session_goes_on(program: Path, server_url: str) -> None:
    output = _run(program, "page-kill", server_url)

    # TerminateProcess() on Windows gives the code that the test program chose.
    how = "exited with code 9" if sys.platform == "win32" else f"was ended by signal {signal.SIGKILL.value}"
    lines = output.splitlines()
    assert lines[0] == "evaluated 2"
    # A call in progress when the process ended, and one after.
    assert lines.count(f"failed, process ended: the Page process {how}") == 2
    assert lines.count(f"ended, process ended: the Page process {how}") == 1
    assert "the Page process is gone\nstatus 200 over http/1.1\n" in output
    assert output.endswith(f"body: {len(_BODY)} bytes\n")


def test_a_page_plays_the_keys_that_its_caller_presses(program: Path) -> None:
    assert _run(program, "page-input").splitlines()[1:4] == [
        "played with outcome 0",
        'evaluated "keydown a,keypress a,keyup a"',
        "located with outcome 1 and the mouse at -1,-1",
    ]


def test_destroying_the_session_ends_its_page(program: Path) -> None:
    assert _run(program, "page-destroy-session") == (
        "evaluated 2\n"
        "ended, session destroyed: the Session was destroyed\n"
        "failed, session destroyed: the Session was destroyed\n"
        "closed\n"
    )


def test_the_page_process_ends_when_the_process_that_holds_the_library_is_killed(program: Path) -> None:
    holder = _hold(program)
    try:
        page_process = int(_read_until(holder, "page process "))
        assert not process_is_gone(page_process)
    finally:
        holder.kill()
        holder.wait(_TIMEOUT_SECONDS)

    wait_until_gone(page_process)


@pytest.mark.skipif(sys.platform == "win32", reason="Windows has no fork()")
def test_the_page_process_ends_with_its_parent_while_a_fork_holds_the_channel(program: Path) -> None:
    # The fork holds the parent's end of the channel, so the Page reads no end of the stream: the kernel on Linux and
    # the Page's watch on its parent on macOS end it.
    assert sys.platform != "win32"
    holder = _hold(program, "page-hold-forked")
    fork = 0
    try:
        fork = int(_read_until(holder, "fork "))
        page_process = int(_read_until(holder, "page process "))
    finally:
        holder.kill()
        holder.wait(_TIMEOUT_SECONDS)
    try:
        wait_until_gone(page_process)
    finally:
        if fork:
            os.kill(fork, signal.SIGKILL)


@pytest.mark.skipif(not sys.platform.startswith("linux"), reason="reads /proc")
def test_the_page_process_holds_no_file_or_socket_beyond_its_channel_on_linux(program: Path) -> None:
    holder = _hold(program)
    try:
        page_process = int(_read_until(holder, "page process "))
        held = {int(fd.name): str(fd.readlink()) for fd in Path(f"/proc/{page_process}/fd").iterdir()}
        started_with = {fd: str(Path(f"/proc/{holder.pid}/fd/{fd}").readlink()) for fd in (1, 2)}
    finally:
        holder.kill()
        holder.wait(_TIMEOUT_SECONDS)

    # Standard input is /dev/null, and standard output and error are the test program's.
    assert held.pop(0) == "/dev/null"
    assert {fd: held.pop(fd) for fd in (1, 2)} == started_with
    # The channel, which the library put at descriptor 3.
    assert re.fullmatch(r"socket:\[\d+\]", held.pop(3))
    # What the Page program made for itself: its message pumps' epoll and eventfd, which name no file.
    assert all(target.startswith("anon_inode:") for target in held.values()), held


_FAKE_PAGE = textwrap.dedent(
    """\
    #!{python}
    # Stands in for the Page program: speaks to the library over its channel as {name} says.
    import socket
    import struct
    import sys

    channel = socket.socket(fileno=int(sys.argv[1].removeprefix("--session=").split(",")[0]))

    def send(message_type, payload):
        channel.sendall(struct.pack("<II", len(payload), message_type) + payload)

    def receive_exactly(size):
        data = b""
        while len(data) < size:
            chunk = channel.recv(size - len(data))
            if not chunk:
                sys.exit(0)
            data += chunk
        return data

    def library_version():
        # The library's hello comes first.
        size, message_type = struct.unpack("<II", receive_exactly(8))
        assert message_type == 1, message_type
        return struct.unpack("<I", receive_exactly(size))[0]

    def next_input():
        # Waits for the library's next input, whatever else it says before, and returns the number of its call.
        while True:
            size, message_type = struct.unpack("<II", receive_exactly(8))
            payload = receive_exactly(size)
            if message_type == 440:
                return struct.unpack_from("<Q", payload)[0]

    def hello():
        # Speaks the library's version back, as a Page of the same tree does.
        send(1, struct.pack("<I", library_version()))

    {script}
    # The library ends this process, or closes the channel.
    while channel.recv(65536):
        pass
    """
)


def _fake_page_program(tmp_path: Path, name: str, script: str) -> Path:
    copy = _copy_test_program(tmp_path / name)
    page = copy.with_name(_PAGE_PROGRAM_NAME)
    page.write_text(_FAKE_PAGE.format(python=sys.executable, name=name, script=script))
    page.chmod(0o755)
    return copy


def _script_request(number: int, url: str) -> str:
    """The Python expression of a script Request's payload, which a fake Page program sends."""
    return _fetch_request(number, url, kind=1)


def _fetch_request(
    number: int,
    url: str,
    method: str = "GET",
    lines: str = "",
    kind: int = 2,
    document: int = 1,
    flags: int = 0,
    *,
    fixed: tuple[int, int, int, int, int] = (0, 0, 0, 0, 0),
    target: int = 0,
    referrer: str = "",
    keys: bytes = b"\x00",
    upgrade: int = 0,
    ping_from: int = 0,
    link_preload: int = 0,
    cache_mode: int = 0,
    cache_flags: int = 0,
    body: bytes | None = None,
) -> str:
    """The Python expression of a Request's payload, with `body` or none, from `document`, which a fake Page program
    sends.

    `fixed` holds its mode, credentials mode, referrer policy, priority and whether it is incremental, 0 each for the
    kind's own, `referrer` the referrer that it names, none for the document's own, and `keys` its expected public keys,
    their count and each one's size and bytes. No form submission and no source location follow them, then `upgrade`,
    the byte that says whether the Session upgrades its redirects to `http:` URLs, `ping_from`, the byte that says
    whether a ping sends Ping-From, and `link_preload`, the byte that says whether a fetch is a link's preload.
    `cache_mode` is the byte of its cache mode, 4 for force-cache, and `cache_flags` the byte of what it allows of
    the cache, whose bit 1 lets it take a stale response."""
    return (
        f"struct.pack('<QQBB', {document}, {number}, {kind}, {flags}) "
        f"+ struct.pack('<BBBBBBBBQ', *{fixed}, {cache_mode}, 0, {cache_flags}, {target}) "
        f"+ struct.pack('<I', {len(url)}) + b'{url}' + struct.pack('<I', {len(method)}) "
        f"+ b'{method}' + struct.pack('<I', {len(lines)}) + {lines.encode()!r} "
        f"+ struct.pack('<I', {len(referrer)}) + b'{referrer}' + {keys!r} + bytes(13) "
        f"+ {bytes([upgrade])!r} + {bytes([ping_from])!r} + {bytes([link_preload])!r} "
        f"+ {b'\x00' if body is None else b'\x01' + body!r}"
    )


# The lines of a hyperlink's ping that the Page names.
_PING_LINES = "Content-Type: text/ping\nPing-To: http://127.0.0.1:1/next\n"


def _ping_request(
    *,
    flags: int = 40,
    lines: str = _PING_LINES,
    document: int = 1,
    fixed: tuple[int, int, int, int, int] = (0, 0, 0, 0, 0),
) -> str:
    """The Python expression of a hyperlink's ping, with no body yet, keepalive with no referrer unless `flags` says
    otherwise, which a fake Page program sends."""
    return _fetch_request(
        1, "http://127.0.0.1:1/ping", method="POST", lines=lines, kind=18, document=document, flags=flags, fixed=fixed
    )


_BLOB_UUID = "0b5ee7a1-9c1c-4c1f-8f35-0d7a5f9c2e11"


def _put_of_a_blob(uuid: str, type_: str) -> str:
    """The Python expression of document 1's IndexedDB put of a value that names a blob of 1 byte, which a fake Page
    program sends."""
    return (
        "struct.pack('<QBQQQ', 1, 22, 1, 1, 1) + struct.pack('<I', 1) + b'x' + struct.pack('<I', 1) "
        f"+ struct.pack('<I', {len(uuid)}) + b'{uuid}' + struct.pack('<I', {len(type_)}) + {type_.encode()!r} "
        "+ struct.pack('<QBdBI', 1, 5, 1.0, 0, 0)"
    )


# The hello, and the Page's initial about:blank, document 1.
_HELLO = "hello()\nsend(70, struct.pack('<QBBQ', 1, 0, 0, 0))"
# A worker of a data: URL that document 1 started, as context 2.
_DATA_WORKER = "send(100, struct.pack('<QQBBQ', 2, 1, 3, 0, 0))"


@pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script")
@pytest.mark.parametrize(
    ("name", "script", "why"),
    [
        pytest.param(
            "unknown-message",
            f"{_HELLO}\nsend(77, b'')",
            "the library refused a message from the Page: message type 77 is unknown",
            id="unknown-message",
        ),
        pytest.param(
            "traversal-with-no-record",
            f"{_HELLO}\nsend(280, struct.pack('<QQQQBB', 1, 1, 5, 0, 0, 0) + b'http://127.0.0.1:1/')",
            "the library refused a message from the Page: a traversal to a document that the library has no record of",
            id="traversal-with-no-record",
        ),
        pytest.param(
            "before-hello",
            "send(5, struct.pack('<QB', 1, 0) + b'2')",
            "the library refused a message from the Page: message type 5 came before the hello",
            id="before-hello",
        ),
        pytest.param(
            "unasked-result",
            f"{_HELLO}\nsend(5, struct.pack('<QB', 9, 0) + b'2')",
            "the library refused a message from the Page: a result of call 9, which is not in progress",
            id="unasked-result",
        ),
        pytest.param(
            "too-large",
            f"{_HELLO}\nchannel.sendall(struct.pack('<II', 16 * 1024 * 1024 + 1, 5))",
            "the library refused a message from the Page: a frame of 16777217 bytes is larger than the channel carries",
            id="too-large",
        ),
        pytest.param(
            "unasked-cancel",
            f"{_HELLO}\nsend(17, struct.pack('<Q', 7))",
            "the library refused a message from the Page: a cancel of request 7, which the Page has not asked for",
            id="unasked-cancel",
        ),
        pytest.param(
            "forbidden-header",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', lines='Cookie: a=b' + chr(10))})",
            "the library refused a message from the Page: a request with the forbidden request header Cookie",
            id="forbidden-header",
        ),
        pytest.param(
            "forbidden-method",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='TRACE')})",
            "the library refused a message from the Page: a request with a method that a page cannot send",
            id="forbidden-method",
        ),
        pytest.param(
            "script-with-lines",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', lines='X-A: 1' + chr(10), kind=1)})",
            "the library refused a message from the Page: a request of an element's kind with a method, header lines or a body",
            id="script-with-lines",
        ),
        pytest.param(
            "unasked-credit",
            f"{_HELLO}\nsend(9, struct.pack('<QI', 7, 10))",
            "the library refused a message from the Page: credit for request 7, which the Page has not asked for",
            id="unasked-credit",
        ),
        pytest.param(
            "request-numbered-again",
            f"{_HELLO}\nsend(8, {_script_request(2, 'http://127.0.0.1:1/a.js')})"
            f"\nsend(8, {_script_request(2, 'http://127.0.0.1:1/b.js')})",
            "the library refused a message from the Page: a request numbered 2, after one numbered 2",
            id="request-numbered-again",
        ),
        pytest.param(
            "navigation-number",
            f"{_HELLO}\nsend(8, {_script_request(0, 'http://127.0.0.1:1/a.js')})",
            "the library refused a message from the Page: a request numbered 0, which is the navigation's",
            id="navigation-number",
        ),
        pytest.param(
            "unknown-document",
            f"{_HELLO}\nsend(10, struct.pack('<QQ', 5, 1))",
            "the library refused a message from the Page: message type 10 of context 5, which is not one of the Page's",
            id="unknown-document",
        ),
        pytest.param(
            "permissions-of-an-unknown-context",
            f"{_HELLO}\nsend(660, struct.pack('<QQB', 5, 1, 0))",
            "the library refused a message from the Page: message type 660 of context 5, which is not one of the Page's",
            id="permissions-of-an-unknown-context",
        ),
        pytest.param(
            "permissions-question-without-a-number",
            f"{_HELLO}\nsend(660, struct.pack('<QQB', 1, 0, 0))",
            "the library refused a message from the Page: a question for local network permissions without a number",
            id="permissions-question-without-a-number",
        ),
        pytest.param(
            "permissions-question-too-short",
            f"{_HELLO}\nsend(660, struct.pack('<QQ', 1, 1))",
            "the library refused a message from the Page: a question for local network permissions of 8 bytes",
            id="permissions-question-too-short",
        ),
        pytest.param(
            "permissions-question-of-neither",
            f"{_HELLO}\nsend(660, struct.pack('<QQB', 1, 0, 3))",
            "the library refused a message from the Page: a question for local network permissions that asks for neither",
            id="permissions-question-of-neither",
        ),
        pytest.param(
            "permission-ask-with-a-number",
            f"{_HELLO}\nsend(660, struct.pack('<QQB', 1, 1, 2))",
            "the library refused a message from the Page: an ask for a local network permission with a number",
            id="permission-ask-with-a-number",
        ),
        pytest.param(
            # The library takes each of the two asks without a word, as the refusal of what comes next shows.
            "permission-asks",
            f"{_HELLO}\nsend(660, struct.pack('<QQB', 1, 0, 1))\nsend(660, struct.pack('<QQB', 1, 0, 2))"
            "\nsend(77, b'')",
            "the library refused a message from the Page: message type 77 is unknown",
            id="permission-asks",
        ),
        pytest.param(
            "permission-ask-of-an-unknown-context",
            f"{_HELLO}\nsend(660, struct.pack('<QQB', 5, 0, 2))",
            "the library refused a message from the Page: message type 660 of context 5, which is not one of the Page's",
            id="permission-ask-of-an-unknown-context",
        ),
        pytest.param(
            "document-numbered-again",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 1, 0, 0, 0))",
            "the library refused a message from the Page: a document numbered 1, after a context numbered 1",
            id="document-numbered-again",
        ),
        pytest.param(
            "document-of-no-response",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQQ', 2, 1, 0, 0, 0))",
            "the library refused a message from the Page: a document of navigation 0, which has no response",
            id="document-of-no-response",
        ),
        pytest.param(
            "top-level-in-a-sandbox",
            "hello()\nsend(70, struct.pack('<QBBQ', 1, 0, 1, 0))",
            "the library refused a message from the Page: a top-level document in a sandbox",
            id="top-level-in-a-sandbox",
        ),
        pytest.param(
            "top-level-in-a-sandbox-of-downloads",
            "hello()\nsend(70, struct.pack('<QBBQ', 1, 0, 4, 0))",
            "the library refused a message from the Page: a top-level document in a sandbox",
            id="top-level-in-a-sandbox-of-downloads",
        ),
        pytest.param(
            "frame-outside-its-parent-s-sandbox",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 1, 1))\nsend(70, struct.pack('<QBBQ', 3, 0, 0, 2))",
            "the library refused a message from the Page: a document outside the sandbox of its parent",
            id="frame-outside-its-parent-s-sandbox",
        ),
        pytest.param(
            "frame-outside-its-parent-s-sandbox-of-downloads",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 4, 1))\nsend(70, struct.pack('<QBBQ', 3, 0, 0, 2))",
            "the library refused a message from the Page: a document outside the sandbox of its parent",
            id="frame-outside-its-parent-s-sandbox-of-downloads",
        ),
        pytest.param(
            "same-document-elsewhere",
            f"{_HELLO}\nsend(71, struct.pack('<Q', 1) + b'http://elsewhere.test/')",
            "the library refused a message from the Page: a same-document navigation to another origin",
            id="same-document-elsewhere",
        ),
        pytest.param(
            "navigation-with-a-method",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='POST', kind=3)})",
            "the library refused a message from the Page: a navigation that is not a POST of a body whose only line is "
            "a form's Content-Type, or a reload's with none",
            id="navigation-with-a-method",
        ),
        pytest.param(
            "navigation-that-upgrades",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=3, upgrade=1)})",
            "the library refused a message from the Page: a navigation that asks to upgrade its redirects",
            id="navigation-that-upgrades",
        ),
        pytest.param(
            "upgrade-of-two",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', upgrade=2)})",
            "the library refused a message from the Page: a request that does not hold what it says",
            id="upgrade-of-two",
        ),
        pytest.param(
            "ping-from-of-a-fetch",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', ping_from=1)})",
            "the library refused a message from the Page: a request that is not a ping with Ping-From",
            id="ping-from-of-a-fetch",
        ),
        pytest.param(
            "stale-post",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='POST', cache_flags=1, body=b'a')})",
            "the library refused a message from the Page: a request that allows a stale response but is not a "
            "subresource's GET",
            id="stale-post",
        ),
        pytest.param(
            "stale-navigation",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=3, cache_flags=1)})",
            "the library refused a message from the Page: a request that allows a stale response but is not a "
            "subresource's GET",
            id="stale-navigation",
        ),
        pytest.param(
            "cache-flag-unknown",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', cache_flags=2)})",
            "the library refused a message from the Page: a request with a value out of range",
            id="cache-flag-unknown",
        ),
        pytest.param(
            "ping-from-of-two",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', ping_from=2)})",
            "the library refused a message from the Page: a request that does not hold what it says",
            id="ping-from-of-two",
        ),
        pytest.param(
            "link-preload-of-two",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', link_preload=2)})",
            "the library refused a message from the Page: a request that does not hold what it says",
            id="link-preload-of-two",
        ),
        pytest.param(
            "link-preload-of-a-script",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=1, link_preload=1)})",
            "the library refused a message from the Page: a link's preload that is not a fetch's GET as an element "
            "makes one",
            id="link-preload-of-a-script",
        ),
        pytest.param(
            "link-preload-with-lines",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', lines='X-A: b\n', link_preload=1)})",
            "the library refused a message from the Page: a link's preload that is not a fetch's GET as an element "
            "makes one",
            id="link-preload-with-lines",
        ),
        pytest.param(
            "link-preload-keepalive",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', flags=8, link_preload=1)})",
            "the library refused a message from the Page: a link's preload that is not a fetch's GET as an element "
            "makes one",
            id="link-preload-keepalive",
        ),
        pytest.param(
            "link-preload-same-origin",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', fixed=(2, 0, 0, 0, 0), link_preload=1)})",
            "the library refused a message from the Page: a link's preload that is not a fetch's GET as an element "
            "makes one",
            id="link-preload-same-origin",
        ),
        pytest.param(
            "link-preload-without-credentials",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', fixed=(4, 1, 0, 0, 0), link_preload=1)})",
            "the library refused a message from the Page: a link's preload that is not a fetch's GET as an element "
            "makes one",
            id="link-preload-without-credentials",
        ),
        pytest.param(
            "link-preload-no-cors-same-origin",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', fixed=(3, 2, 0, 0, 0), link_preload=1)})",
            "the library refused a message from the Page: a link's preload that is not a fetch's GET as an element "
            "makes one",
            id="link-preload-no-cors-same-origin",
        ),
        pytest.param(
            "navigation-post-of-no-form-s-type",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='POST', lines='Content-Type: application/json\n', kind=11, body=b'{}')})",
            "the library refused a message from the Page: a navigation that is not a POST of a body whose only line is "
            "a form's Content-Type, or a reload's with none",
            id="navigation-post-of-no-form-s-type",
        ),
        pytest.param(
            "navigation-post-of-no-type-that-does-not-reload",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='POST', kind=3, body=b'a=1')})",
            "the library refused a message from the Page: a navigation that is not a POST of a body whose only line is "
            "a form's Content-Type, or a reload's with none",
            id="navigation-post-of-no-type-that-does-not-reload",
        ),
        pytest.param(
            "object-frame-with-a-method",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='POST', kind=20)})",
            "the library refused a message from the Page: a navigation with a method, header lines or a body",
            id="object-frame-with-a-method",
        ),
        pytest.param(
            "fetch-with-activation",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', flags=2)})",
            "the library refused a message from the Page: a request that is not a navigation with a navigation's flags",
            id="fetch-with-activation",
        ),
        pytest.param(
            "forced-preflight-of-a-fetch",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', flags=1)})",
            "the library refused a message from the Page: a forced preflight of a request not an XHR",
            id="forced-preflight-of-a-fetch",
        ),
        pytest.param(
            "keys-of-an-image",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=4, keys=b'\x01\x20' + b'k' * 32)})",
            "the library refused a message from the Page: expected public keys on a request of a kind without integrity",
            id="keys-of-an-image",
        ),
        pytest.param(
            "key-of-another-size",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', keys=b'\x01\x10' + b'k' * 16)})",
            "the library refused a message from the Page: a request that does not hold what it says",
            id="key-of-another-size",
        ),
        pytest.param(
            "two-empty-keys",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', keys=b'\x02\x00\x00')})",
            "the library refused a message from the Page: a request that does not hold what it says",
            id="two-empty-keys",
        ),
        pytest.param(
            "a-key-twice",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', keys=b'\x02' + (b'\x20' + b'k' * 32) * 2)})",
            "the library refused a message from the Page: a request that does not hold what it says",
            id="a-key-twice",
        ),
        pytest.param(
            "upload-of-a-fetch",
            f"{_HELLO}\nsend(8, ({_fetch_request(1, 'http://127.0.0.1:1/', method='POST')})[:-1] + b'\\x02x')",
            "the library refused a message from the Page: an upload to hear of, of a request not an asynchronous XHR",
            id="upload-of-a-fetch",
        ),
        pytest.param(
            "upload-of-a-synchronous-xhr",
            f"{_HELLO}\nsend(8, ({_fetch_request(1, 'http://127.0.0.1:1/', method='POST', kind=8, flags=16)})"
            "[:-1] + b'\\x02x')",
            "the library refused a message from the Page: an upload to hear of, of a request not an asynchronous XHR",
            id="upload-of-a-synchronous-xhr",
        ),
        pytest.param(
            "unknown-body",
            f"{_HELLO}\nsend(8, ({_fetch_request(1, 'http://127.0.0.1:1/', method='POST', kind=8)})[:-1] + b'\\x03x')",
            "the library refused a message from the Page: a request that does not hold what it says",
            id="unknown-body",
        ),
        pytest.param(
            "unasked-upload-progress-taken",
            f"{_HELLO}\nsend(222, struct.pack('<Q', 7))",
            "the library refused a message from the Page: upload progress taken of request 7, which the Page has not asked "
            "for",
            id="unasked-upload-progress-taken",
        ),
        pytest.param(
            "upload-progress-taken-of-no-size",
            f"{_HELLO}\nsend(222, b'')",
            "the library refused a message from the Page: a report of upload progress taken of 0 bytes",
            id="upload-progress-taken-of-no-size",
        ),
        pytest.param(
            "script-kept-alive",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/a.js', kind=1, flags=8)})",
            "the library refused a message from the Page: keepalive on a request that is not a fetch",
            id="script-kept-alive",
        ),
        pytest.param(
            "ping-not-kept-alive",
            f"{_HELLO}\nsend(8, ({_ping_request(flags=32)})[:-1] + b'\\x01PING')",
            "the library refused a message from the Page: a ping that is not a keepalive POST of PING as text/ping with "
            "no referrer and the line Ping-To",
            id="ping-not-kept-alive",
        ),
        pytest.param(
            "ping-with-another-line",
            f"{_HELLO}\nsend(8, ({_ping_request(lines=_PING_LINES + 'X-A: 1' + chr(10))})[:-1] + b'\\x01PING')",
            "the library refused a message from the Page: a ping that is not a keepalive POST of PING as text/ping with "
            "no referrer and the line Ping-To",
            id="ping-with-another-line",
        ),
        pytest.param(
            "ping-of-another-body",
            f"{_HELLO}\nsend(8, ({_ping_request()})[:-1] + b'\\x01PONG')",
            "the library refused a message from the Page: a ping that is not a keepalive POST of PING as text/ping with "
            "no referrer and the line Ping-To",
            id="ping-of-another-body",
        ),
        pytest.param(
            "ping-in-mode-cors",
            f"{_HELLO}\nsend(8, ({_ping_request(fixed=(4, 0, 0, 0, 0))})[:-1] + b'\\x01PING')",
            "the library refused a message from the Page: a ping with a mode or credentials mode of its own",
            id="ping-in-mode-cors",
        ),
        pytest.param(
            "ping-of-a-worker",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(8, ({_ping_request(document=2)})[:-1] + b'\\x01PING')",
            "the library refused a message from the Page: a ping that a worker sends",
            id="ping-of-a-worker",
        ),
        pytest.param(
            "link-preload-of-a-worker",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', document=2, link_preload=1)})",
            "the library refused a message from the Page: a link's preload that a worker makes",
            id="link-preload-of-a-worker",
        ),
        pytest.param(
            "worker-image-from-the-cache",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=4, document=2, cache_mode=4)})",
            "the library refused a message from the Page: a worker's request with its frame's cache mode",
            id="worker-image-from-the-cache",
        ),
        pytest.param(
            "script-of-no-cache",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=1, cache_mode=3)})",
            "the library refused a message from the Page: a request with a cache or redirect mode that its kind never has",
            id="script-of-no-cache",
        ),
        pytest.param(
            "event-source-from-the-cache",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=19, cache_mode=4)})",
            "the library refused a message from the Page: a request with a cache or redirect mode that its kind never has",
            id="event-source-from-the-cache",
        ),
        pytest.param(
            "event-source-with-another-line",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', lines='X-A: 1' + chr(10), kind=19)})",
            "the library refused a message from the Page: an EventSource's request that is not a GET with no body "
            "whose only line says the last event's ID",
            id="event-source-with-another-line",
        ),
        pytest.param(
            "event-source-posted",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='POST', kind=19)})",
            "the library refused a message from the Page: an EventSource's request that is not a GET with no body "
            "whose only line says the last event's ID",
            id="event-source-posted",
        ),
        pytest.param(
            "image-in-mode-same-origin-without-credentials",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=4, fixed=(2, 1, 0, 0, 0))})",
            "the library refused a message from the Page: an image's request in mode same-origin with a credentials mode "
            "of its own",
            id="image-in-mode-same-origin-without-credentials",
        ),
        pytest.param(
            "event-source-in-mode-no-cors",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=19, fixed=(3, 0, 0, 0, 0))})",
            "the library refused a message from the Page: an EventSource's request in a mode or credentials mode that "
            "its kind never has",
            id="event-source-in-mode-no-cors",
        ),
        pytest.param(
            "event-source-without-credentials",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=19, fixed=(0, 1, 0, 0, 0))})",
            "the library refused a message from the Page: an EventSource's request in a mode or credentials mode that "
            "its kind never has",
            id="event-source-without-credentials",
        ),
        pytest.param(
            "object-image-in-mode-same-origin",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=22, fixed=(2, 0, 0, 0, 0))})",
            "the library refused a message from the Page: an object's or an embed's image in a mode or credentials mode "
            "that its kind never has",
            id="object-image-in-mode-same-origin",
        ),
        pytest.param(
            "object-image-without-credentials",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=22, fixed=(0, 1, 0, 0, 0))})",
            "the library refused a message from the Page: an object's or an embed's image in a mode or credentials mode "
            "that its kind never has",
            id="object-image-without-credentials",
        ),
        pytest.param(
            "embed-image-in-mode-cors-without-credentials",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=23, fixed=(4, 1, 0, 0, 0))})",
            "the library refused a message from the Page: an object's or an embed's image in a mode or credentials mode "
            "that its kind never has",
            id="embed-image-in-mode-cors-without-credentials",
        ),
        pytest.param(
            "track-in-mode-same-origin",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=24, fixed=(2, 0, 0, 0, 0))})",
            "the library refused a message from the Page: a text track in a mode or credentials mode that its kind "
            "never has",
            id="track-in-mode-same-origin",
        ),
        pytest.param(
            "track-in-mode-cors-without-credentials",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=24, fixed=(4, 1, 0, 0, 0))})",
            "the library refused a message from the Page: a text track in a mode or credentials mode that its kind "
            "never has",
            id="track-in-mode-cors-without-credentials",
        ),
        pytest.param(
            "deferred-without-keepalive",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', flags=128)})",
            "the library refused a message from the Page: a deferred request that is not a keepalive fetch of a known "
            "body",
            id="deferred-without-keepalive",
        ),
        pytest.param(
            "deferred-of-a-worker",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:2/', document=2, flags=136)})",
            "the library refused a message from the Page: a deferred request of a worker",
            id="deferred-of-a-worker",
        ),
        pytest.param(
            "deferred-to-an-insecure-url",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://example.test/', flags=136)})",
            "the library refused a message from the Page: a deferred request to a URL that is not potentially trustworthy",
            id="deferred-to-an-insecure-url",
        ),
        pytest.param(
            "unasked-deferred-send",
            f"{_HELLO}\nsend(220, struct.pack('<Q', 7))",
            "the library refused a message from the Page: a send of deferred request 7, which the Page has not asked "
            "for",
            id="unasked-deferred-send",
        ),
        pytest.param(
            "unasked-priority",
            f"{_HELLO}\nsend(620, struct.pack('<QB', 7, 5))",
            "the library refused a message from the Page: a priority of request 7, which the Page has not asked for",
            id="unasked-priority",
        ),
        pytest.param(
            "priority-below-the-lowest",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=4)})\n"
            "send(620, struct.pack('<QB', 1, 2))",
            "the library refused a message from the Page: a priority of a request out of range",
            id="priority-below-the-lowest",
        ),
        pytest.param(
            "priority-above-the-highest",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=4)})\n"
            "send(620, struct.pack('<QB', 1, 7))",
            "the library refused a message from the Page: a priority of a request out of range",
            id="priority-above-the-highest",
        ),
        pytest.param(
            "priority-without-its-value",
            f"{_HELLO}\nsend(620, struct.pack('<Q', 1))",
            "the library refused a message from the Page: a priority of a request of 8 bytes",
            id="priority-without-its-value",
        ),
        pytest.param(
            "fetch-with-a-target",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', target=5)})",
            "the library refused a message from the Page: a target that only a navigation names, and a frame's always names",
            id="fetch-with-a-target",
        ),
        pytest.param(
            "priority-out-of-range",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', fixed=(0, 0, 0, 7, 0))})",
            "the library refused a message from the Page: a request with a value out of range",
            id="priority-out-of-range",
        ),
        pytest.param(
            "worker-in-no-cors-mode",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/w.js', kind=9, fixed=(3, 0, 0, 0, 0))})",
            "the library refused a message from the Page: a worker's script in a mode other than same-origin or cors",
            id="worker-in-no-cors-mode",
        ),
        pytest.param(
            "worker-module-of-a-document",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/w.js', kind=9, fixed=(4, 0, 0, 0, 0))})",
            "the library refused a message from the Page: a module of a worker's graph that no worker asks for",
            id="worker-module-of-a-document",
        ),
        pytest.param(
            "no-cors-put",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', method='PUT', fixed=(3, 0, 0, 0, 0))})",
            "the library refused a message from the Page: a request of mode no-cors with another method",
            id="no-cors-put",
        ),
        pytest.param(
            "frame-of-no-parent",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 9))",
            "the library refused a message from the Page: a frame's document whose parent is not one of the Page's"
            " documents",
            id="frame-of-no-parent",
        ),
        pytest.param(
            "own-parent",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 2))",
            "the library refused a message from the Page: a document that is its own parent",
            id="own-parent",
        ),
        pytest.param(
            "frame-of-no-navigation",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQQ', 2, 1, 0, 1, 7))",
            "the library refused a message from the Page: a frame's document of navigation 7, which has no response",
            id="frame-of-no-navigation",
        ),
        pytest.param(
            "document-of-an-unknown-flag",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 32, 1))",
            "the library refused a message from the Page: a document that is not valid",
            id="document-of-an-unknown-flag",
        ),
        pytest.param(
            "error-page-of-no-failed-navigation",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(70, struct.pack('<QBBQQ', 3, 4, 8, 1, 2))",
            "the library refused a message from the Page: an error page that holds the record of no navigation that"
            " failed",
            id="error-page-of-no-failed-navigation",
        ),
        pytest.param(
            "error-page-of-a-failed-object-navigation",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))"
            f"\nsend(8, {_fetch_request(1, 'http://:80/x', kind=20, target=2)})"
            "\nsend(70, struct.pack('<QBBQQ', 3, 4, 8, 1, 2))",
            "the library refused a message from the Page: an error page that holds the record of no navigation that"
            " failed",
            id="error-page-of-a-failed-object-navigation",
        ),
        pytest.param(
            "record-of-a-document-that-is-no-error-page",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 8, 1))",
            "the library refused a message from the Page: a document that is not valid",
            id="record-of-a-document-that-is-no-error-page",
        ),
        pytest.param(
            "about-blank-of-the-wrong-size",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQQ', 2, 2, 0, 1, 1))",
            "the library refused a message from the Page: a document that is not valid",
            id="about-blank-of-the-wrong-size",
        ),
        pytest.param(
            "srcdoc-of-no-frame",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQQ', 2, 3, 0, 0, 1))",
            "the library refused a message from the Page: a document that does not take the place of its frame's"
            " document",
            id="srcdoc-of-no-frame",
        ),
        pytest.param(
            "srcdoc-in-place-of-another-frames",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(70, struct.pack('<QBBQQ', 3, 3, 0, 2, 2))",
            "the library refused a message from the Page: a document that does not take the place of its frame's"
            " document",
            id="srcdoc-in-place-of-another-frames",
        ),
        pytest.param(
            "top-level-error-page",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQQ', 2, 4, 0, 0, 1))",
            "the library refused a message from the Page: a document that does not take the place of its frame's"
            " document",
            id="top-level-error-page",
        ),
        pytest.param(
            "top-level-data-url",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQQQ', 2, 5, 0, 0, 1, 1) + b'data:,a')",
            "the library refused a message from the Page: a document that does not take the place of its frame's"
            " document",
            id="top-level-data-url",
        ),
        pytest.param(
            "data-url-of-no-navigation",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))"
            f"\nsend(70, struct.pack('<QBBQQQ', 3, 5, 0, 1, 1, 2) + b'data:,a')",
            "the library refused a message from the Page: a data: URL's document whose navigation did not start",
            id="data-url-of-no-navigation",
        ),
        pytest.param(
            "blob-document",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))"
            f"\nsend(70, struct.pack('<QBBQQQ', 3, 6, 0, 1, 1, 2) + b'blob:http://a.test/x')",
            "the library refused a message from the Page: a blob: URL's document whose navigation did not start",
            id="blob-document",
        ),
        pytest.param(
            "data-url-of-an-about-blank-navigation",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 1, 0, 0))"
            f"\nsend(70, struct.pack('<QBBQQQ', 3, 5, 0, 1, 1, 2) + b'data:,a')",
            "the library refused a message from the Page: a data: URL's document whose navigation did not start",
            id="data-url-of-an-about-blank-navigation",
        ),
        pytest.param(
            "about-blank-of-a-data-url-navigation",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 1, 1, 0))"
            "\nsend(70, struct.pack('<QBBQQQ', 3, 2, 0, 1, 1, 2))",
            "the library refused a message from the Page: an about:blank whose navigation did not start",
            id="about-blank-of-a-data-url-navigation",
        ),
        pytest.param(
            "about-blank-whose-navigation-ended",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 1, 0, 0))"
            "\nsend(72, struct.pack('<QQBI', 2, 0, 2, 0))\nsend(70, struct.pack('<QBBQQQ', 3, 2, 0, 1, 1, 2))",
            "the library refused a message from the Page: an about:blank whose navigation did not start",
            id="about-blank-whose-navigation-ended",
        ),
        pytest.param(
            "local-navigation-of-no-kind",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 1, 8, 0))",
            "the library refused a message from the Page: a local navigation of no kind",
            id="local-navigation-of-no-kind",
        ),
        pytest.param(
            "blob-url-navigation-of-no-url",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 1, 3, 0))",
            "the library refused a message from the Page: a about:blank navigation of 13 bytes",
            id="blob-url-navigation-of-no-url",
        ),
        pytest.param(
            "download-that-names-a-url",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 0, 4, 0) + b'blob:x')",
            "the library refused a message from the Page: a about:blank navigation of 19 bytes",
            id="download-that-names-a-url",
        ),
        pytest.param(
            "about-blank-of-no-initiator",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 9, 0, 0))",
            "the library refused a message from the Page: an about:blank whose initiator is not one of the Page's"
            " documents",
            id="about-blank-of-no-initiator",
        ),
        pytest.param(
            "about-blank-that-did-not-start",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(70, struct.pack('<QBBQQQ', 3, 2, 0, 1, 1, 2))",
            "the library refused a message from the Page: an about:blank whose navigation did not start",
            id="about-blank-that-did-not-start",
        ),
        pytest.param(
            "about-blank-of-another-initiator",
            f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(72, struct.pack('<QQBI', 2, 1, 0, 0))"
            "\nsend(70, struct.pack('<QBBQQQ', 3, 2, 0, 1, 2, 2))",
            "the library refused a message from the Page: an about:blank whose navigation did not start",
            id="about-blank-of-another-initiator",
        ),
        pytest.param(
            "top-as-frame-target",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/f', kind=11, target=1)})",
            "the library refused a message from the Page: a frame's navigation whose target is not a frame's document",
            id="top-as-frame-target",
        ),
        pytest.param(
            "top-as-object-target",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/f', kind=20, target=1)})",
            "the library refused a message from the Page: a frame's navigation whose target is not a frame's document",
            id="top-as-object-target",
        ),
        pytest.param(
            "top-as-frame-element-target",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/f', kind=15, target=1)})",
            "the library refused a message from the Page: a frame's navigation whose target is not a frame's document",
            id="top-as-frame-element-target",
        ),
        pytest.param(
            "frame-element-navigation-without-a-target",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/f', kind=15)})",
            "the library refused a message from the Page: a target that only a navigation names, and a frame's always names",
            id="frame-element-navigation-without-a-target",
        ),
        pytest.param(
            "embed-navigation-without-a-target",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/f', kind=21)})",
            "the library refused a message from the Page: a target that only a navigation names, and a frame's always names",
            id="embed-navigation-without-a-target",
        ),
        pytest.param(
            "worker-of-no-creator",
            f"{_HELLO}\nsend(100, struct.pack('<QQBBQ', 2, 9, 3, 0, 0))",
            "the library refused a message from the Page: message type 100 of context 9, which is not one of the"
            " Page's",
            id="worker-of-no-creator",
        ),
        pytest.param(
            "worker-of-no-script",
            f"{_HELLO}\nsend(100, struct.pack('<QQBBQ', 2, 1, 1, 0, 5))",
            "the library refused a message from the Page: a worker whose script is not a response to its creator",
            id="worker-of-no-script",
        ),
        pytest.param(
            "worker-numbered-again",
            f"{_HELLO}\nsend(100, struct.pack('<QQBBQ', 1, 1, 3, 0, 0))",
            "the library refused a message from the Page: a worker that is not valid",
            id="worker-numbered-again",
        ),
        pytest.param(
            "worker-numbered-back",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(100, struct.pack('<QQBBQ', 2, 1, 3, 0, 0))",
            "the library refused a message from the Page: a worker numbered 2, after a context numbered 2",
            id="worker-numbered-back",
        ),
        pytest.param(
            "worker-of-another-origin",
            f"{_HELLO}\nsend(100, struct.pack('<QQBBQ', 2, 1, 2, 0, 0) + b'blob:http://elsewhere.test/1')",
            "the library refused a message from the Page: a worker of a blob: URL of another origin than its creator's",
            id="worker-of-another-origin",
        ),
        pytest.param(
            # A worker of a blob:null URL that the initial about:blank, of an opaque origin, started, which the library
            # takes, as the refusal of what it sent next shows.
            "blob-null-worker-of-an-opaque-creator",
            f"{_HELLO}\nsend(100, struct.pack('<QQBBQ', 2, 1, 2, 0, 0) + b'blob:null/1')"
            "\nsend(10, struct.pack('<QQ', 2, 1))",
            "the library refused a message from the Page: message type 10 of a worker, which only a document sends",
            id="blob-null-worker-of-an-opaque-creator",
        ),
        pytest.param(
            # Any other blob: URL of an opaque origin, which no context makes, is refused to that creator too.
            "opaque-blob-worker-of-an-opaque-creator",
            f"{_HELLO}\nsend(100, struct.pack('<QQBBQ', 2, 1, 2, 0, 0) + b'blob:data:1')",
            "the library refused a message from the Page: a worker of a blob: URL of another origin than its creator's",
            id="opaque-blob-worker-of-an-opaque-creator",
        ),
        pytest.param(
            "blob-worker-with-no-url",
            f"{_HELLO}\nsend(100, struct.pack('<QQBBQ', 2, 1, 2, 0, 0))",
            "the library refused a message from the Page: a worker whose source does not match the rest",
            id="blob-worker-with-no-url",
        ),
        pytest.param(
            "worker-cookies",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(10, struct.pack('<QQ', 2, 1))",
            "the library refused a message from the Page: message type 10 of a worker, which only a document sends",
            id="worker-cookies",
        ),
        pytest.param(
            "worker-navigates",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/', kind=3, document=2)})",
            "the library refused a message from the Page: a navigation that a worker starts",
            id="worker-navigates",
        ),
        pytest.param(
            "top-goes",
            f"{_HELLO}\nsend(101, struct.pack('<Q', 1))",
            "the library refused a message from the Page: the top-level document going while the Page stays",
            id="top-goes",
        ),
        pytest.param(
            "gone-twice",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(101, struct.pack('<Q', 2))\nsend(101, struct.pack('<Q', 2))",
            "the library refused a message from the Page: message type 101 of context 2, which is not one of the"
            " Page's",
            id="gone-twice",
        ),
        pytest.param(
            "module-referrer-of-no-precursor",
            f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/m.js', kind=7, referrer='data:,a')})",
            "the library refused a message from the Page: a request whose referrer is neither a URL of its document's origin "
            "nor that of a response it has had",
            id="module-referrer-of-no-precursor",
        ),
        pytest.param(
            "storage-of-opaque-origin",
            f"{_HELLO}\nsend(27, struct.pack('<QQBQ', 1, 1, 1, 1))",
            "the library refused a message from the Page: a storage area of a document that has no storage key",
            id="storage-of-opaque-origin",
        ),
        pytest.param(
            "storage-unbound-question",
            f"{_HELLO}\nsend(28, struct.pack('<QQ', 5, 6))",
            "the library refused a message from the Page: a question for a storage area that is not bound",
            id="storage-unbound-question",
        ),
        pytest.param(
            "storage-unbound-change",
            f"{_HELLO}\nsend(30, struct.pack('<QQQI', 5, 1, 2, 0) + b'\\x01k')",
            "the library refused a message from the Page: a change to a storage area that is not bound",
            id="storage-unbound-change",
        ),
        pytest.param(
            "storage-unbound-unbind",
            f"{_HELLO}\nsend(32, struct.pack('<Q', 3))",
            "the library refused a message from the Page: a storage area that is not bound",
            id="storage-unbound-unbind",
        ),
        pytest.param(
            "hint-of-unknown-type",
            f"{_HELLO}\nsend(140, struct.pack('<QBB', 1, 2, 0) + b'http://a.test/')",
            "the library refused a message from the Page: a network hint of type 2",
            id="hint-of-unknown-type",
        ),
        pytest.param(
            "dns-prefetch-with-credentials",
            f"{_HELLO}\nsend(140, struct.pack('<QBB', 1, 0, 1) + b'http://a.test/')",
            "the library refused a message from the Page: a network hint whose credentials byte is 1",
            id="dns-prefetch-with-credentials",
        ),
        pytest.param(
            "hint-of-no-origin",
            f"{_HELLO}\nsend(140, struct.pack('<QBB', 1, 1, 1) + b'http://a.test/path')",
            "the library refused a message from the Page: a network hint that is not an HTTP or HTTPS origin",
            id="hint-of-no-origin",
        ),
        pytest.param(
            "hint-of-another-scheme",
            f"{_HELLO}\nsend(140, struct.pack('<QBB', 1, 0, 0) + b'ftp://a.test/')",
            "the library refused a message from the Page: a network hint that is not an HTTP or HTTPS origin",
            id="hint-of-another-scheme",
        ),
        pytest.param(
            "worker-hints",
            f"{_HELLO}\n{_DATA_WORKER}\nsend(140, struct.pack('<QBB', 2, 1, 1) + b'http://a.test/')",
            "the library refused a message from the Page: message type 140 of a worker, which only a document sends",
            id="worker-hints",
        ),
        # A put that names no transaction goes nowhere, with its blob's bytes, so only what comes after is refused.
        pytest.param(
            "blob",
            f"{_HELLO}\nsend(42, struct.pack('<QBQB', 1, 31, 1, 1) + b'b')\n"
            f"send(42, {_put_of_a_blob(_BLOB_UUID, 'a/b')})\nsend(77, b'')",
            "the library refused a message from the Page: message type 77 is unknown",
            id="blob",
        ),
        pytest.param(
            "blob-part",
            f"{_HELLO}\nsend(42, struct.pack('<QBQB', 1, 31, 1, 2) + b'b')",
            "the library refused a message from the Page: an IndexedDB call that is not valid",
            id="blob-part",
        ),
        pytest.param(
            "blob-uuid",
            f"{_HELLO}\nsend(42, {_put_of_a_blob(_BLOB_UUID.upper(), 'a/b')})",
            "the library refused a message from the Page: an IndexedDB call that is not valid",
            id="blob-uuid",
        ),
        pytest.param(
            "blob-type",
            f"{_HELLO}\nsend(42, {_put_of_a_blob(_BLOB_UUID, 'a/b' + chr(10))})",
            "the library refused a message from the Page: an IndexedDB call that is not valid",
            id="blob-type",
        ),
        pytest.param(
            "page-refuses",
            f"{_HELLO}\nsend(2, 'it does not like you'.encode())",
            "the Page refused a message from the library: it does not like you",
            id="page-refuses",
        ),
    ],
)
def test_a_message_that_one_side_does_not_take_ends_the_page_with_an_error_that_says_so(
    tmp_path: Path, name: str, script: str, why: str
) -> None:
    assert _run(_fake_page_program(tmp_path, name, script), "page-first-call") == (
        f"failed, refused: {why}\nended, refused: {why}\nthe Page process is gone\n"
    )


@pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script")
@pytest.mark.parametrize(
    ("kind", "why"),
    [
        # What it is refused for is the message after the form's.
        pytest.param(11, "message type 77 is unknown", id="an-iframe"),
        pytest.param(15, "message type 77 is unknown", id="a-frame-element"),
        pytest.param(20, "a navigation with a method, header lines or a body", id="an-object"),
        pytest.param(21, "a navigation with a method, header lines or a body", id="an-embed"),
    ],
)
def test_a_form_posts_into_the_frame_of_an_iframe_or_a_frame_element_alone(tmp_path: Path, kind: int, why: str) -> None:
    url, lines = "http://127.0.0.1:1/f", "Content-Type: application/x-www-form-urlencoded\n"
    post = _fetch_request(1, url, method="POST", lines=lines, kind=kind, target=2, body=b"a=1")
    script = f"{_HELLO}\nsend(70, struct.pack('<QBBQ', 2, 0, 0, 1))\nsend(8, {post})\nsend(77, b'')"

    output = _run(_fake_page_program(tmp_path, "posts", script), "page-first-call")

    assert output.startswith(f"failed, refused: the library refused a message from the Page: {why}\n")


# The first window that document 1 opens, and the second.
_WINDOW = "send(340, struct.pack('<QQB', 2, 1, 0))"
_SECOND_WINDOW = "send(340, struct.pack('<QQB', 3, 1, 0))"
_WITHOUT_INPUT = "the library refused a message from the Page: a window opened without an input that allows it"

_UNTIL_REQUEST_ENDED = """
while True:
    size, message_type = struct.unpack("<II", receive_exactly(8))
    receive_exactly(size)
    if message_type == 15:
        break
"""


@pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script")
@pytest.mark.parametrize(
    ("name", "script", "played", "why"),
    [
        pytest.param("no-input", _WINDOW, 0, _WITHOUT_INPUT, id="none-left"),
        pytest.param("a-move", f"next_input()\n{_WINDOW}", 0, _WITHOUT_INPUT, id="a-move-alone"),
        # What it is refused for is the message after the window.
        pytest.param(
            "a-click",
            f"send(441, struct.pack('<QB', next_input(), 0))\nnext_input()\n{_WINDOW}\nsend(77, b'')",
            1,
            "the library refused a message from the Page: message type 77 is unknown",
            id="one-left",
        ),
        pytest.param(
            "two-windows",
            f"send(441, struct.pack('<QB', next_input(), 0))\nnext_input()\n{_WINDOW}\n{_SECOND_WINDOW}",
            1,
            _WITHOUT_INPUT,
            id="used-up",
        ),
    ],
)
def test_a_page_opens_a_window_for_each_input_that_can_activate_it(
    tmp_path: Path, name: str, script: str, played: int, why: str
) -> None:
    """The test program moves the mouse and, once the Page has played that, clicks, in a Page that may open no window
    without the user's activation."""
    program = _fake_page_program(tmp_path, name, f"{_HELLO}\n{script}")

    assert _run(program, "page-move-and-click") == (
        "played with outcome 0\n" * played
        + f"failed, refused: {why}\nended, refused: {why}\nthe Page process is gone\n"
    )


@pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script")
@pytest.mark.parametrize(
    ("kind", "then", "why"),
    [
        pytest.param(2, "", "a priority of request 1, which is no image's", id="of-a-fetch"),
        pytest.param(3, "", "a priority of request 1, which is no image's", id="of-a-navigation"),
        # The rest is ignored, so what is refused is the priority of request 7, which comes after it.
        pytest.param(4, "send(620, struct.pack('<QB', 1, 4))", None, id="of-an-image-then-a-lower-one"),
        pytest.param(22, "send(620, struct.pack('<QB', 1, 5))", None, id="of-an-objects-image-twice"),
        pytest.param(23, "send(620, struct.pack('<QB', 1, 6))", None, id="of-an-embeds-image-then-a-higher-one"),
    ],
)
def test_a_page_raises_the_priority_of_an_image_alone(tmp_path: Path, kind: int, then: str, why: str | None) -> None:
    # The request runs when its priority comes: the fake Page has taken its connection, which it never answers. A frame's
    # document asks, as the first one may ask for nothing.
    script = "\n".join((
        _HELLO,
        "send(70, struct.pack('<QBBQ', 2, 0, 0, 1))",
        "server = socket.create_server(('127.0.0.1', 0))",
        "server.settimeout(30)",
        "port = b'%05d' % server.getsockname()[1]",
        f"send(8, ({_fetch_request(1, 'http://127.0.0.1:00000/', kind=kind, document=2)}).replace(b'00000', port))",
        "connection = server.accept()",
        "send(620, struct.pack('<QB', 1, 5))",
        then,
        "send(620, struct.pack('<QB', 7, 5))",
    ))  # fmt: skip

    output = _run(_fake_page_program(tmp_path, "raises", script), "page-first-call")

    why = why or "a priority of request 7, which the Page has not asked for"
    assert output.startswith(f"failed, refused: the library refused a message from the Page: {why}\n")


@pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script")
def test_the_priority_of_a_request_that_has_ended_is_ignored_whatever_its_kind(tmp_path: Path) -> None:
    script = (
        f"{_HELLO}\nsend(8, {_fetch_request(1, 'http://127.0.0.1:1/')}){_UNTIL_REQUEST_ENDED}"
        "send(620, struct.pack('<QB', 1, 5))\nsend(620, struct.pack('<QB', 7, 5))"
    )

    output = _run(_fake_page_program(tmp_path, "raises-late", script), "page-first-call")

    why = "a priority of request 7, which the Page has not asked for"
    assert output.startswith(f"failed, refused: the library refused a message from the Page: {why}\n")


@pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script")
def test_a_page_of_another_version_of_the_messages_is_refused_with_both_versions(tmp_path: Path) -> None:
    program = _fake_page_program(
        tmp_path, "another-version", "send(1, struct.pack('<I', (library_version() + 1) % 2**32))"
    )

    output = _run(program, "page-first-call")

    ended = re.fullmatch(r"failed, refused: (.*)\nended, refused: \1\nthe Page process is gone\n", output)
    assert ended, output
    versions = re.fullmatch(
        r"the library refused a message from the Page: the Page speaks version 0x([0-9a-f]{8}) of the messages, and"
        r" the library speaks 0x([0-9a-f]{8})",
        ended[1],
    )
    assert versions, ended[1]
    assert int(versions[1], 16) == (int(versions[2], 16) + 1) % 2**32


@pytest.mark.skipif(sys.platform == "win32", reason="the fake Page program is a script")
def test_a_page_that_ends_without_a_word_fails_its_calls(tmp_path: Path) -> None:
    program = _fake_page_program(tmp_path, "exits", f"{_HELLO}\nsys.exit(5)")

    assert _run(program, "page-first-call") == (
        "failed, process ended: the Page process exited with code 5\n"
        "ended, process ended: the Page process exited with code 5\n"
        "the Page process is gone\n"
    )


def test_a_library_with_no_page_program_beside_it_refuses_to_open_a_page(tmp_path: Path) -> None:
    program = _copy_test_program(tmp_path / "no-page")

    result = subprocess.run(
        [program, "http://127.0.0.1:1/", _SETTINGS, "page"],
        capture_output=True,
        text=True,
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert result.returncode == 1
    assert result.stderr == "opening a Page failed with net error -6\n"
