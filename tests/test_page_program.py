"""Tests of the Page program, mitto_page, which runs the script on its command line on V8 and prints what it returns.

These run where MITTO_PAGE_PROGRAM names a program built with tools/workspace/runtime_args.gn: in CI, the one installed
from the wheel that the native job builds, and the Sanitizers workflow's builds of it with ASan and UBSan. What a page
sees is compared with Chrome elsewhere: these check what holds of any Chrome, such as compilers that give a page
WebAssembly, and ICU's whole data behind Intl.

The program also serves a Page for the library, over the channel that its --session= argument names. The tests of that
here stand in for the library on macOS and Linux, where the channel is a socket, so that they run under the sanitizers,
which cannot load the library into Python. tests/test_page_process.py tests the two together on every Host.
"""

import base64
import json
import os
import re
import socket
import struct
import subprocess
import sys
import time
from collections.abc import Callable, Iterator
from dataclasses import replace
from pathlib import Path
from typing import Any

import pytest

from mitto._persona import ENGINE_RELEASE_PERSONA, load_persona
from tests import image_priorities
from tests.page_protocol import NATIVE, hashed_files, protocol_version
from tools.parity import BASELINES_DIRECTORY

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_SCRIPT_THREW = 1
_WRONG_ARGUMENTS = 2


@pytest.fixture
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _run(program: Path, *arguments: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [program, *arguments], capture_output=True, encoding="utf-8", timeout=_TIMEOUT_SECONDS, check=False
    )


def _evaluate(program: Path, script: str) -> str:
    result = _run(program, script)
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout.removesuffix("\n")


def test_it_prints_the_version_of_v8(program: Path) -> None:
    result = _run(program, "--version")

    assert result.returncode == 0
    assert re.fullmatch(r"\d+\.\d+\.\d+\.\d+\n", result.stdout)


@pytest.mark.parametrize(
    ("script", "printed"),
    [
        pytest.param("1 + 1", "2", id="number"),
        pytest.param("[1, 'two', null]", "1,two,", id="array"),
        pytest.param("'b\\u00fccher \\u{1F600}'", "bücher \U0001f600", id="utf-8"),
        pytest.param("let a = 6; a * 7", "42", id="last-statement"),
        pytest.param("undefined", "undefined", id="undefined"),
    ],
)
def test_it_prints_what_the_script_returns_as_string_writes_it(program: Path, script: str, printed: str) -> None:
    assert _evaluate(program, script) == printed


def test_its_compilers_give_a_page_webassembly(program: Path) -> None:
    # V8 leaves WebAssembly out of the global object without its compilers.
    assert _evaluate(program, "typeof WebAssembly") == "object"


def test_v8_can_deoptimize_what_it_optimized(program: Path) -> None:
    # A loop that V8 optimizes and then deoptimizes. Its deoptimizer rewrites return addresses, for which Windows'
    # hardware-enforced shadow stacks end a program linked as compatible with them (native/page/BUILD.gn).
    assert _evaluate(program, "for (let i = 0; i < 200000; i++) new Array(64).fill(i); 'done'") == "done"


def test_intl_has_icus_whole_data(program: Path) -> None:
    # With only the few items that the library holds, Intl would know the root locale alone.
    script = """
        [
          Intl.DateTimeFormat.supportedLocalesOf(["ar", "de", "hi", "ja", "zh-Hant"]).length,
          Intl.supportedValuesOf("timeZone").length > 400,
          new Intl.Collator("de").resolvedOptions().locale,
        ].join(" ")
    """

    assert _evaluate(program, script) == "5 true de"


def test_a_timer_that_a_later_task_sets_keeps_the_program_running(program: Path) -> None:
    # The first task leaves nothing waiting, and the messages' tasks set the first timer: the program runs it before it
    # ends.
    script = """
        (async () => {
          const { port1, port2 } = new MessageChannel();
          port2.onmessage = (e) => port2.postMessage(e.data + 1);
          const got = await new Promise((resolve) => {
            port1.onmessage = (e) => resolve(e.data);
            port1.postMessage(1);
          });
          await new Promise((resolve) => setTimeout(resolve, 20));
          return got;
        })()
    """

    assert _evaluate(program, script) == "2"


def test_string_of_the_result_runs_while_the_window_has_its_constructs(program: Path) -> None:
    # String() of what the script gave may run its script, before the window goes: an interface object that it reads
    # for the first time then is still there, where it would give undefined once the window had gone.
    assert _evaluate(program, "({toString() { return new TextEncoder().encoding; }})") == "utf-8"


def test_a_script_that_throws_prints_what_it_threw(program: Path) -> None:
    result = _run(program, "throw new TypeError('no ' + 'good')")

    assert (result.returncode, result.stdout, result.stderr) == (_SCRIPT_THREW, "", "Uncaught TypeError: no good\n")


def test_a_script_that_does_not_compile_prints_why(program: Path) -> None:
    result = _run(program, "let = ;")

    assert result.returncode == _SCRIPT_THREW
    assert result.stderr.startswith("Uncaught SyntaxError: ")


def test_a_result_that_string_cannot_write_counts_as_thrown(program: Path) -> None:
    result = _run(program, "Symbol('x')")

    assert result.returncode == _SCRIPT_THREW
    assert result.stderr.startswith("Uncaught TypeError: ")


@pytest.mark.parametrize("arguments", [(), ("1", "2")], ids=["none", "two"])
def test_it_takes_exactly_one_argument(program: Path, arguments: tuple[str, ...]) -> None:
    result = _run(program, *arguments)

    assert result.returncode == _WRONG_ARGUMENTS
    assert result.stderr.startswith("usage: ")


# The messages of native/page_messages.h.
_HELLO = 1
_REFUSED = 2
_START = 3
_EVALUATE = 4
_EVALUATED = 5
_CONSOLE = 6
_UNCAUGHT_ERROR = 7
_KNOWN_GAP = 18
_INDEXED_DB_CALLBACK = 43
_DOCUMENT_COMMITTED = 70
_SAME_DOCUMENT_NAVIGATION = 71
_DOCUMENT_STORED = 282
_EVICT_DOCUMENT = 286
_MAX_PAYLOAD_SIZE = 16 * 1024 * 1024
_PAGE_REFUSED = 1
# What a Machine drawn from the table and an en-US Persona start a Page with.
_DEFAULT_START: dict[str, object] = {
    "time_zone": "America/New_York",
    "locale": "en-US",
    "processors": 8,
    "touch_points": 0,
    "work_area_x": 0,
    "work_area_y": 0,
    "work_area_width": 1920,
    "work_area_height": 1032,
    "window_state": "maximised",
    "window_x": 0,
    "window_y": 0,
    "window_width": 1920,
    "window_height": 1032,
    "contrast_theme": "none",
    "inverted_colors": "none",
    "memory": 8,
    "screen_width": 1920,
    "screen_height": 1080,
    "scale": 1,
    "refresh_rate": 60,
    "viewport_width": 1920,
    "viewport_height": 945,
    "color_scheme": "light",
    "reduced_motion": "no-preference",
    "reduced_transparency": "no-preference",
    "effective_type": "4g",
    "navigator": {
        "user_agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko)"
        " Chrome/157.0.0.0 Safari/537.36",
        "platform": "Win32",
        "languages": "en-US,en",
        "user_agent_data": {
            "brands": [
                {"brand": "Not-A.Brand", "version": "99"},
                {"brand": "Google Chrome", "version": "157"},
                {"brand": "Chromium", "version": "157"},
            ],
            "full_version_list": [
                {"brand": "Not-A.Brand", "version": "99.0.0.0"},
                {"brand": "Google Chrome", "version": "157.0.8103.39"},
                {"brand": "Chromium", "version": "157.0.8103.39"},
            ],
            "mobile": False,
            "platform": "Windows",
            "platform_version": "19.0.0",
            "architecture": "x86",
            "bitness": "64",
            "model": "",
            "ua_full_version": "157.0.8103.39",
            "wow64": False,
            "form_factors": ["Desktop"],
        },
    },
    # Which the library adds: what about:blank's navigator.connection gives.
    "connection": {"rtt": 100, "downlink": 2.65},
    # And whether the Session has a folder of the caller's fonts.
    "windows_fonts": False,
    "features": {
        "enable_blink_features": [],
        "disable_blink_features": [],
        "v8_flags": [],
        "deprecated_unload": {"enabled": False, "allow_list": None, "by_bucket": None},
    },
    "media_devices": {"audio_input": True, "video_input": False, "audio_output": True},
    "gpu": {
        "vendor": "Google Inc. (Intel)",
        "renderer": "ANGLE (Intel, Intel(R) Iris(R) Xe Graphics (0x00009A49) Direct3D11 vs_5_0 ps_5_0, D3D11)",
        "max_vertex_uniform_vectors": 4096,
        "max_samples": 8,
        "video_formats": ["h264", "hevc-main", "hevc-main-10", "hevc-rext", "vp9-profile-0", "av1-main"],
    },
    "audio_output_sample_rate": 48000,
    "audio_output_period_frames": 480,
    "audio_output_channels": 2,
}

_NO_GPU = 'a start whose "gpu" is not a GPU\'s vendor, renderer, vertex uniform vectors, samples and video formats'


def _with_gpu(**values: object) -> dict[str, object]:
    """Return the default start with each of `values` in place in its GPU."""
    gpu = _DEFAULT_START["gpu"]
    assert isinstance(gpu, dict)
    return {**_DEFAULT_START, "gpu": {**gpu, **values}}


def _with_features(**values: object) -> dict[str, object]:
    """Return the default start with each of `values` in place in its features."""
    features = _DEFAULT_START["features"]
    assert isinstance(features, dict)
    return {**_DEFAULT_START, "features": {**features, **values}}


# SO_NOSIGPIPE of macOS's <sys/socket.h>, which Python's socket module does not name.
_SO_NOSIGPIPE = 0x1022


def _channel() -> tuple[socket.socket, socket.socket]:
    """Return both ends of a Page's channel, made as CreatePageChannel() in native/page_channel_posix.cc makes them.

    A Page may have a message to send just as a test closes its end. With the option the write fails and the Page ends
    by itself, as it does for the library. Without it, macOS raises SIGPIPE, which kills the Page.
    """
    ours, theirs = socket.socketpair()
    if sys.platform == "darwin":
        for end in (ours, theirs):
            end.setsockopt(socket.SOL_SOCKET, _SO_NOSIGPIPE, 1)
    return ours, theirs


class _Session:
    """Stands in for the library at the other end of a Page program's channel."""

    def __init__(self, program: Path) -> None:
        # The console messages and uncaught errors that came before a result, as (type, payload).
        self.reports: list[tuple[int, bytes]] = []
        # The documents that the Page has told of, as the payloads of their messages, in order.
        self.documents: list[bytes] = []
        # The requests for the icon that each document asks for once it has loaded, as Chrome's favicon driver does,
        # as the payloads of their messages, in order. Nothing answers them.
        self.favicons: list[bytes] = []
        ours, theirs = _channel()
        self.socket = ours
        self.socket.settimeout(_TIMEOUT_SECONDS)
        self.process = subprocess.Popen(
            [program, f"--session={theirs.fileno()},{os.getpid()}"],
            pass_fds=[theirs.fileno()],
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        theirs.close()

    def send(self, message_type: int, payload: bytes = b"") -> None:
        self.socket.sendall(struct.pack("<II", len(payload), message_type) + payload)

    def receive(self) -> tuple[int, bytes]:
        """Return the next message, as (type, payload), but for the documents that the Page tells of, which go to
        `documents`, and its requests for icons, which go to `favicons`."""
        while True:
            size, message_type = struct.unpack("<II", self._read(8))
            payload = self._read(size)
            if message_type == _DOCUMENT_COMMITTED:
                self.documents.append(payload)
            elif message_type == _REQUEST and payload[16] == _FAVICON_KIND:
                self.favicons.append(payload)
            else:
                return message_type, payload

    def page_version(self) -> int:
        """Return the version of the messages that the Page's hello, its first message, speaks."""
        message_type, payload = self.receive()
        assert message_type == _HELLO
        (version,) = struct.unpack("<I", payload)
        return version

    def hello(self) -> int:
        """Speak the Page's version of the messages back to it, as a library of the same tree does, and return it."""
        version = self.page_version()
        self.send(_HELLO, struct.pack("<I", version))
        return version

    def start(self, start: dict[str, object] = _DEFAULT_START) -> None:
        self.hello()
        self.send(_START, json.dumps(start).encode())

    def evaluate(self, script: str, call: int = 1) -> tuple[bool, str]:
        """Return whether the script failed, and its result as JSON or why it failed."""
        self.send(_EVALUATE, struct.pack("<QQ", call, 0) + script.encode())
        answered, failed, text = self.evaluated()
        assert answered == call
        return failed, text

    def evaluated(self) -> tuple[int, bool, str]:
        """Return the next result's call, whether it failed, and its result as JSON or why it failed.

        The console messages, uncaught errors and Known Gaps before it go to `reports`.
        """
        while (message := self.receive())[0] in {_CONSOLE, _UNCAUGHT_ERROR, _KNOWN_GAP}:
            self.reports.append(message)
        message_type, payload = message
        assert message_type == _EVALUATED, payload
        answered, outcome = struct.unpack("<QB", payload[:9])
        return answered, outcome == 1, payload[9:].decode()

    def refusal(self) -> str:
        """Return why the Page refused what it got, and check that it ended for it."""
        message_type, payload = self.receive()
        assert message_type == _REFUSED, payload
        assert self.process.wait(_TIMEOUT_SECONDS) == _PAGE_REFUSED
        return payload.decode()

    def close(self) -> int:
        """Close the channel, and return the exit code of the Page program."""
        self.socket.close()
        returncode = self.process.wait(_TIMEOUT_SECONDS)
        assert self.process.stderr is not None
        assert b"Sanitizer" not in self.process.stderr.read()
        return returncode

    def _read(self, size: int) -> bytes:
        data = b""
        while len(data) < size:
            chunk = self.socket.recv(size - len(data))
            assert chunk, "the Page closed the channel"
            data += chunk
        return data


@pytest.fixture
def session(program: Path) -> Iterator[_Session]:
    """Start the Page program with a channel whose other end the test holds, on macOS and Linux."""
    if sys.platform == "win32":
        pytest.skip("the channel is a named pipe on Windows, which tests/test_page_process.py drives")
    page = _Session(program)
    yield page
    page.socket.close()
    if page.process.poll() is None:
        page.process.kill()
    page.process.wait(_TIMEOUT_SECONDS)


def test_a_page_says_hello_and_runs_scripts_until_the_channel_closes(session: _Session) -> None:
    session.start()

    assert session.evaluate("1 + 1") == (False, "2")
    assert session.close() == 0


@pytest.mark.parametrize(
    ("script", "json_text"),
    [
        pytest.param("'b\\u00fccher'", '"bücher"', id="string"),
        pytest.param("({a: [1, null, 'x']})", '{"a":[1,null,"x"]}', id="object"),
        pytest.param("undefined", "", id="undefined"),
        pytest.param("(function () {})", "", id="function"),
        pytest.param("'\\ud800'", '"\\ud800"', id="lone-surrogate"),
        pytest.param("({toJSON() { return 7; }})", "7", id="to-json"),
    ],
)
def test_a_result_comes_as_json_stringify_writes_it(session: _Session, script: str, json_text: str) -> None:
    session.start()

    assert session.evaluate(script) == (False, json_text)


@pytest.mark.parametrize(
    ("script", "why"),
    [
        pytest.param("throw new TypeError('no ' + 'good')", "Uncaught TypeError: no good", id="throws"),
        pytest.param("let = ;", "Uncaught SyntaxError: ", id="does-not-compile"),
        pytest.param("10n", "Uncaught TypeError: Do not know how to serialize a BigInt", id="bigint"),
        pytest.param(
            "const a = []; a.push(a); a", "Uncaught TypeError: Converting circular structure to JSON", id="cycle"
        ),
    ],
)
def test_a_script_that_fails_says_why_and_the_page_goes_on(session: _Session, script: str, why: str) -> None:
    session.start()

    failed, text = session.evaluate(script)

    assert failed
    assert text.startswith(why)
    assert session.evaluate("2 + 2", call=2) == (False, "4")


@pytest.mark.parametrize(
    ("script", "outcome"),
    [
        pytest.param("Promise.resolve({a: 1})", (False, '{"a":1}'), id="fulfilled"),
        pytest.param("(async () => { await null; await null; return 'x'; })()", (False, '"x"'), id="async-function"),
        pytest.param(
            "Promise.reject(new RangeError('no'))", (True, "Uncaught (in promise) RangeError: no"), id="rejected"
        ),
        pytest.param(
            "Promise.resolve(10n)", (True, "Uncaught TypeError: Do not know how to serialize a BigInt"), id="bigint"
        ),
        pytest.param("({then(resolve) { resolve(1); }})", (False, "{}"), id="thenable-is-no-promise"),
    ],
)
def test_a_promise_gives_what_it_settles_with(session: _Session, script: str, outcome: tuple[bool, str]) -> None:
    session.start()

    assert session.evaluate(script) == outcome
    assert session.reports == []


def test_a_promise_that_a_later_script_settles_gives_its_result_then(session: _Session) -> None:
    session.start()
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"new Promise(resolve => globalThis.settle = resolve)")
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"settle([1, 2]); 'settled'")
    session.send(_EVALUATE, struct.pack("<QQ", 3, 0) + b"new Promise((_, reject) => globalThis.fail = reject)")
    session.send(_EVALUATE, struct.pack("<QQ", 4, 0) + b"fail(new Error('later')); 4")

    assert [session.evaluated() for _ in range(4)] == [
        (1, False, "[1,2]"),
        (2, False, '"settled"'),
        (3, True, "Uncaught (in promise) Error: later"),
        (4, False, "4"),
    ]
    assert session.reports == []


def test_a_promise_settled_by_a_later_script_gives_its_result_after_that_scripts_uncaught_errors(
    session: _Session,
) -> None:
    session.start()
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"new Promise(resolve => globalThis.settle = resolve)")
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"settle({toJSON() { Promise.reject('lost'); return 1; }}); 2")

    assert session.evaluated() == (1, False, "1")
    assert session.reports == [(_UNCAUGHT_ERROR, b"Uncaught (in promise) lost")]
    assert session.evaluated() == (2, False, "2")


def test_a_page_sends_what_its_scripts_write_to_the_console_before_their_result(session: _Session) -> None:
    session.start()
    script = """
        console.debug('d'); console.log('a', 1, [2, 3], {}); console.info('i'); console.warn('w');
        console.error('e', '\u00e9'); console.assert(false, 'f'); console.trace('t'); 0
    """

    assert session.evaluate(script) == (False, "0")
    assert session.reports == [
        (_CONSOLE, b"\x01d"),
        (_CONSOLE, b"\x02a 1 2,3 [object Object]"),
        (_CONSOLE, b"\x03i"),
        (_CONSOLE, b"\x04w"),
        (_CONSOLE, b"\x05e \xc3\xa9"),
        (_CONSOLE, b"\x05f"),
        (_CONSOLE, b"\x03t"),
    ]


def test_the_console_of_a_page_is_v8s_own_with_what_its_inspector_adds(session: _Session) -> None:
    session.start()

    assert session.evaluate("[typeof console.log, String(console.log), typeof console.createTask]") == (
        False,
        '["function","function log() { [native code] }","function"]',
    )


def test_a_page_reports_a_promise_rejected_with_no_handler_once_its_script_has_run(session: _Session) -> None:
    session.start()
    script = """
        Promise.reject(new Error('lost'));
        const handled = Promise.reject(new Error('handled'));
        handled.catch(() => {});
        Promise.resolve().then(() => { throw new TypeError('in a microtask'); });
        Promise.reject(Symbol('no string'));
        'done'
    """

    assert session.evaluate(script) == (False, '"done"')
    assert session.reports == [
        (_UNCAUGHT_ERROR, b"Uncaught (in promise) Error: lost"),
        (_UNCAUGHT_ERROR, b"Uncaught (in promise) exception"),
        (_UNCAUGHT_ERROR, b"Uncaught (in promise) TypeError: in a microtask"),
    ]


def test_scripts_share_one_context(session: _Session) -> None:
    session.start()

    assert session.evaluate("var total = 6", call=1) == (False, "")
    assert session.evaluate("total * 7", call=2) == (False, "42")


def test_a_page_reports_the_time_zone_and_locale_it_starts_with(session: _Session) -> None:
    session.start({**_DEFAULT_START, "time_zone": "Asia/Tokyo", "locale": "de-DE"})
    script = """
        [
          Intl.DateTimeFormat().resolvedOptions().timeZone,
          new Date(0).getTimezoneOffset(),
          Intl.NumberFormat().resolvedOptions().locale,
          (1234.5).toLocaleString(),
        ].join(" ")
    """

    assert session.evaluate(script) == (False, '"Asia/Tokyo -540 de-DE 1.234,5"')


def test_a_page_refuses_a_time_zone_that_icu_does_not_know(session: _Session) -> None:
    session.start({**_DEFAULT_START, "time_zone": "Mars/Olympus_Mons"})

    assert session.refusal() == 'the time zone "Mars/Olympus_Mons" is unknown'


@pytest.mark.parametrize(("processors", "tier"), [(1, 1), (2, 2), (4, 2), (5, 3), (10, 3), (11, 4), (32, 4)])
def test_cpu_performance_is_chromes_tier_of_the_machines_processors(
    session: _Session, processors: int, tier: int
) -> None:
    # content::cpu_performance's GetTierFromCpuInfo() for an AMD or Intel CPU of none of the models it singles out.
    session.start({**_DEFAULT_START, "processors": processors})
    _loaded(session, _SECURE_URL)

    assert session.evaluate("[navigator.cpuPerformance, navigator.hardwareConcurrency]") == (
        False,
        json.dumps([tier, processors], separators=(",", ":")),
    )


_ENUMERATE_DEVICES = """(async () => {
    const order = [];
    const pending = navigator.mediaDevices.enumerateDevices();
    pending.then(() => order.push("resolved"));
    await Promise.resolve();
    order.push("microtask");
    const devices = await pending;
    const again = await navigator.mediaDevices.enumerateDevices();
    return [order, devices.map((device) => [Object.prototype.toString.call(device), device.toJSON()]),
        devices.length === 0 || devices[0] !== again[0], navigator.mediaDevices === navigator.mediaDevices];
})()"""


def _device(kind: str) -> list[object]:
    # What Chrome's browser gives a page that may not capture: no ID, group or label, and an InputDeviceInfo for a
    # device that records.
    interface = "MediaDeviceInfo" if kind == "audiooutput" else "InputDeviceInfo"
    return [f"[object {interface}]", {"deviceId": "", "kind": kind, "label": "", "groupId": ""}]


@pytest.mark.parametrize(
    ("devices", "kinds"),
    [
        ({"audio_input": True, "video_input": False, "audio_output": True}, ["audioinput", "audiooutput"]),
        ({"audio_input": True, "video_input": True, "audio_output": True}, ["audioinput", "videoinput", "audiooutput"]),
        ({"audio_input": False, "video_input": True, "audio_output": False}, ["videoinput"]),
        ({"audio_input": False, "video_input": False, "audio_output": False}, []),
    ],
    ids=str,
)
def test_enumerate_devices_lists_one_entry_of_each_kind_of_device_the_machine_has(
    session: _Session, devices: dict[str, bool], kinds: list[str]
) -> None:
    # MediaDevicesManager: the first device of each kind, in the order of MediaDeviceType, from a task of its own, as
    # new objects each time.
    session.start({**_DEFAULT_START, "media_devices": devices})
    _loaded(session, _SECURE_URL)

    assert session.evaluate(_ENUMERATE_DEVICES) == (
        False,
        json.dumps([["microtask", "resolved"], [_device(kind) for kind in kinds], True, True], separators=(",", ":")),
    )


def test_a_page_starts_with_a_gpu_that_decodes_no_video(session: _Session) -> None:
    session.start(_with_gpu(video_formats=[]))

    assert session.evaluate("1") == (False, "1")


def test_a_page_starts_with_the_features_and_v8_flags_of_its_start(session: _Session) -> None:
    session.start(
        _with_features(
            enable_blink_features=["HasUAVisualTransition", "CSSTextDecorationSkipSpaces"],
            disable_blink_features=["NewHTMLSettingMethods", "HasUAVisualTransition"],
            v8_flags=["--no-js_iterator_join", "--sqrt_allocation_limits"],
        )
    )
    script = "['afterHTML' in CharacterData.prototype, 'hasUAVisualTransition' in PopStateEvent.prototype,"
    script += " 'join' in Iterator.prototype]"

    assert session.evaluate(script) == (False, "[false,false,false]")


def test_a_page_with_no_features_in_its_start_has_the_engine_releases(session: _Session) -> None:
    session.start()
    script = "['afterHTML' in CharacterData.prototype, 'hasUAVisualTransition' in PopStateEvent.prototype,"
    script += " 'join' in Iterator.prototype]"

    assert session.evaluate(script) == (False, "[true,true,true]")


@pytest.mark.parametrize(
    ("start", "why"),
    [
        ({**_DEFAULT_START, "display_width": 1920}, 'a start with the unknown key "display_width"'),
        (
            {name: value for name, value in _DEFAULT_START.items() if name != "locale"},
            'a start whose "locale" is not a name',
        ),
        ({**_DEFAULT_START, "processors": 0}, 'a start whose "processors" is not a whole number from 1 to 64'),
        ({**_DEFAULT_START, "touch_points": 1.5}, 'a start whose "touch_points" is not a whole number from 0 to 256'),
        ({**_DEFAULT_START, "window_state": "first"}, 'a start whose "window_state" is not "maximised" or "normal"'),
        ({**_DEFAULT_START, "contrast_theme": "black"}, 'a start whose "contrast_theme" is not a contrast theme'),
        ({**_DEFAULT_START, "inverted_colors": True}, 'a start whose "inverted_colors" is not "none" or "inverted"'),
        ({**_DEFAULT_START, "memory": 12}, 'a start whose "memory" is not 2, 4, 8, 16 or 32'),
        ({**_DEFAULT_START, "scale": 0.5}, 'a start whose "scale" is not a number from 1 to 5'),
        ({**_DEFAULT_START, "refresh_rate": 23}, 'a start whose "refresh_rate" is not a whole number from 24 to 1000'),
        (
            {**_DEFAULT_START, "viewport_height": 0},
            'a start whose "viewport_height" is not a whole number from 1 to 2147483647',
        ),
        ({**_DEFAULT_START, "color_scheme": "blue"}, 'a start whose "color_scheme" is not one of "light", "dark"'),
        (
            {**_DEFAULT_START, "effective_type": "5g"},
            'a start whose "effective_type" is not one of "slow-2g", "2g", "3g", "4g"',
        ),
        (
            {**_DEFAULT_START, "navigator": {"user_agent": "Mozilla/5.0"}},
            'a start whose "navigator" is not a user agent, a platform, languages and their data',
        ),
        (
            {name: value for name, value in _DEFAULT_START.items() if name != "connection"},
            'a start whose "connection" is not an rtt and a downlink that Chrome gives',
        ),
        (
            {**_DEFAULT_START, "connection": {"rtt": 125, "downlink": 2.65}},
            'a start whose "connection" is not an rtt and a downlink that Chrome gives',
        ),
        (
            {name: value for name, value in _DEFAULT_START.items() if name != "windows_fonts"},
            'a start whose "windows_fonts" is not true or false',
        ),
        ({**_DEFAULT_START, "windows_fonts": 1}, 'a start whose "windows_fonts" is not true or false'),
        (
            {name: value for name, value in _DEFAULT_START.items() if name != "features"},
            'a start whose "features" is not an object',
        ),
        (_with_features(js_flags=[]), 'a start whose features have the unknown key "js_flags"'),
        (
            _with_features(enable_blink_features=["A,B"]),
            "a start whose features' \"enable_blink_features\" holds what is not a feature's name",
        ),
        (_with_features(v8_flags=["--a b"]), 'a start whose features\' "v8_flags" holds what is not a V8 flag'),
        (_with_features(disable_blink_features=["NoSuchFeature"]), "no runtime-enabled feature is named NoSuchFeature"),
        (
            {name: value for name, value in _DEFAULT_START.items() if name != "media_devices"},
            'a start whose "media_devices" is not whether there is an audio input, a video input and an audio output',
        ),
        (
            {**_DEFAULT_START, "media_devices": {"audio_input": 1, "video_input": False, "audio_output": True}},
            'a start whose "media_devices" is not whether there is an audio input, a video input and an audio output',
        ),
        ({name: value for name, value in _DEFAULT_START.items() if name != "gpu"}, _NO_GPU),
        (_with_gpu(driver="31.0.101.2125"), _NO_GPU),
        (_with_gpu(vendor=""), _NO_GPU),
        (_with_gpu(renderer="a" * 1025), _NO_GPU),
        (_with_gpu(max_vertex_uniform_vectors=255), _NO_GPU),
        (_with_gpu(max_vertex_uniform_vectors=4097), _NO_GPU),
        (_with_gpu(max_samples=3), _NO_GPU),
        (_with_gpu(max_samples=33), _NO_GPU),
        (_with_gpu(max_samples=None), _NO_GPU),
        (_with_gpu(video_formats=["h265"]), _NO_GPU),
        (_with_gpu(video_formats=["h264", "h264"]), _NO_GPU),
        (_with_gpu(video_formats=[1]), _NO_GPU),
        (_with_gpu(video_formats=None), _NO_GPU),
        (
            {**_DEFAULT_START, "audio_output_sample_rate": 768_001},
            'a start whose "audio_output_sample_rate" is not a whole number from 3000 to 768000',
        ),
        (
            {**_DEFAULT_START, "audio_output_period_frames": 0},
            'a start whose "audio_output_period_frames" is not a whole number from 1 to 768000',
        ),
        (
            {name: value for name, value in _DEFAULT_START.items() if name != "audio_output_channels"},
            'a start whose "audio_output_channels" is not a whole number from 1 to 32',
        ),
        (
            _with_features(deprecated_unload=None),
            'a start whose features\' "deprecated_unload" is not an object',
        ),
        (
            _with_features(deprecated_unload={"enabled": True, "allow_list": None}),
            'a start whose features\' "deprecated_unload" has no "by_bucket"',
        ),
        (
            _with_features(deprecated_unload={"enabled": True, "allow_list": [""], "by_bucket": None}),
            'a start whose features\' "deprecated_unload" has an "allow_list" that is not a list of hosts',
        ),
        (
            _with_features(
                deprecated_unload={"enabled": True, "allow_list": None, "by_bucket": {"percent": 101, "bucket": 0}}
            ),
            'a start whose features\' "deprecated_unload" has a "by_bucket" that is not a percent and a bucket or null',
        ),
        (
            _with_features(deprecated_unload={"enabled": True, "allow_list": None, "by_bucket": None, "x": 1}),
            'a start whose features\' "deprecated_unload" has the unknown key "x"',
        ),
    ],
    ids=str,
)
def test_a_page_refuses_a_start_that_is_not_what_a_machine_gives(
    session: _Session, start: dict[str, object], why: str
) -> None:
    session.start(start)

    assert session.refusal() == why


def test_a_page_speaks_the_version_that_this_trees_message_files_give(session: _Session, tmp_path: Path) -> None:
    # The Page program under test comes from this tree, so its hello carries what the build works out from these files.
    assert session.page_version() == protocol_version(NATIVE, hashed_files(), tmp_path)


def test_a_page_refuses_another_version_of_the_messages(session: _Session) -> None:
    version = session.page_version()
    other = (version + 1) % 2**32
    session.send(_HELLO, struct.pack("<I", other))

    assert session.refusal() == (
        f"the library speaks version 0x{other:08x} of the messages, and the Page speaks 0x{version:08x}"
    )


def test_a_page_refuses_a_second_hello(session: _Session) -> None:
    version = session.hello()
    session.send(_START, json.dumps(_DEFAULT_START).encode())

    session.send(_HELLO, struct.pack("<I", version))

    assert session.refusal() == "a second hello"


@pytest.mark.parametrize(
    ("message_type", "payload", "why"),
    [
        pytest.param(77, b"", "message type 77 is unknown", id="unknown"),
        pytest.param(_EVALUATED, struct.pack("<QB", 1, 0), "message type 5 only goes to a Session", id="wrong-way"),
        pytest.param(_CONSOLE, b"\x02log", "message type 6 only goes to a Session", id="console-wrong-way"),
        pytest.param(_UNCAUGHT_ERROR, b"no", "message type 7 only goes to a Session", id="uncaught-wrong-way"),
        pytest.param(_START, b"[]", "a start that is not a JSON object", id="start-not-object"),
        pytest.param(_EVALUATE, b"\x01", "a script of 1 bytes", id="short-script"),
        pytest.param(_EVICT_DOCUMENT, struct.pack("<Q", 0), "an eviction of document 0", id="eviction-of-none"),
        # The end of a transaction says whether its connection keeps its client active, as 0 or 1.
        pytest.param(
            _INDEXED_DB_CALLBACK,
            struct.pack("<BQQB", 10, 1, 2, 2),
            "the end of an IndexedDB transaction whose active byte is neither 0 nor 1",
            id="complete-active-byte-2",
        ),
        pytest.param(
            _INDEXED_DB_CALLBACK,
            struct.pack("<BQQB", 9, 1, 2, 255),
            "the end of an IndexedDB transaction whose active byte is neither 0 nor 1",
            id="abort-active-byte-255",
        ),
    ],
)
def test_a_page_refuses_a_message_it_does_not_know_and_says_why(
    session: _Session, message_type: int, payload: bytes, why: str
) -> None:
    session.start()

    session.send(message_type, payload)

    assert session.refusal() == why


def test_a_page_refuses_a_script_before_its_start(session: _Session) -> None:
    session.hello()
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"1")

    assert session.refusal() == "a script came before the start"


def test_a_page_refuses_a_frame_larger_than_the_channel_carries(session: _Session) -> None:
    session.start()

    session.socket.sendall(struct.pack("<II", _MAX_PAYLOAD_SIZE + 1, _EVALUATE))

    assert session.refusal() == f"a frame of {_MAX_PAYLOAD_SIZE + 1} bytes is larger than the channel carries"


def test_a_page_ends_when_its_channel_closes_even_in_a_script_that_never_ends(session: _Session) -> None:
    session.start()
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"while (true) {}")

    assert session.close() == 0


@pytest.mark.parametrize(
    "argument",
    ["--session=", "--session=3", "--session=x,1", "--session=1,1", "--session=0,1"],
    ids=["empty", "no-parent", "not-a-number", "standard-output", "standard-input"],
)
def test_a_session_argument_that_names_no_channel_is_wrong(program: Path, argument: str) -> None:
    result = _run(program, argument)

    assert result.returncode == _WRONG_ARGUMENTS
    assert result.stderr == "--session= names no channel and process\n"


@pytest.mark.parametrize(
    "option", ["--enable-blink-features=HasUAVisualTransition", "--disable-blink-features=", "--html=<p>"]
)
@pytest.mark.skipif(sys.platform == "win32", reason="the channel is a named pipe on Windows")
def test_a_sessions_page_takes_its_features_and_document_from_the_session(program: Path, option: str) -> None:
    ours, theirs = _channel()
    with ours, theirs:
        result = subprocess.run(
            [program, option, f"--session={theirs.fileno()},{os.getpid()}"],
            pass_fds=[theirs.fileno()],
            capture_output=True,
            encoding="utf-8",
            timeout=_TIMEOUT_SECONDS,
            check=False,
        )

    assert result.returncode == _WRONG_ARGUMENTS
    assert result.stderr.startswith("usage: ")


# The messages of a Page's requests, in native/page_messages.h.
_REQUEST = 8
_CREDIT = 9
_GET_COOKIES = 10
_SET_COOKIE = 11
_LOADED = 12
_RESPONSE_STARTED = 13
_RESPONSE_BODY = 14
_RESPONSE_ENDED = 15
_COOKIES = 16
_COOKIE_STORE_GET = 19
_COOKIE_STORE_LISTEN = 21
_COOKIE_STORE_COOKIES = 22
_COOKIE_STORE_STORED = 23
_COOKIE_STORE_CHANGE = 24
_BROADCAST_RECEIVED = 26
_UPLOAD_PROGRESS = 221
_UPLOAD_PROGRESS_TAKEN = 222
_PERMISSIONS_POLICY = 251
_GET_LOCAL_NETWORK_PERMISSIONS = 660
_LOCAL_NETWORK_PERMISSIONS = 661
_ADDRESS_ERROR = 662
_SEND_DEFERRED_REQUEST = 220
# What the first does: it reads the permissions, or asks for one of them for a request.
_READS = 0
_ASKS_FOR_LOCAL_NETWORK = 1
_ASKS_FOR_LOOPBACK_NETWORK = 2
# The flags of the second.
_LOCAL_NETWORK_REFUSED = 1
_LOOPBACK_NETWORK_REFUSED = 2
_BOTH_REFUSED = 3
_ISOLATION = 300
_AGENT_CLUSTER_REQUEST = 301
_REDIRECT = 320
_FOLLOW_REDIRECT = 321
_BODY_WINDOW = 64 * 1024
_SCRIPT_KIND = 1
_FAVICON_KIND = 12
# The Kinds of a navigation and of a frame's, which never take a stale response.
_NAVIGATION_KINDS = frozenset({3, 11, 20, 21})
_DOCUMENT_URL = "http://www.example.test/page"
# A document of a potentially trustworthy origin, for what Web IDL's [SecureContext] puts behind one, which the Page's
# first document, about:blank with an opaque origin, is not, as in Chrome.
_SECURE_URL = "https://www.example.test/page"
# The ID that the Page gives the document of its navigation, after about:blank's 1, as its messages carry it.
_DOCUMENT = struct.pack("<Q", 2)


def _cookie_store_change(subscription: int, name: bytes) -> bytes:
    """The payload of a change to the document's cookie `name`, a secure, strict session cookie of value 1 at /, for
    its CookieStore's subscription `subscription`."""
    return (
        _DOCUMENT
        + struct.pack("<QBBBq", subscription, 0, 1, 1, 0)
        + _sized(name)
        + _sized(b"1")
        + _sized(b"")
        + _sized(b"/")
    )


def _sized(data: bytes) -> bytes:
    return struct.pack("<I", len(data)) + data


def _request(
    number: int,
    kind: int,
    url: str,
    method: str = "GET",
    headers: str = "",
    body: bytes | None = None,
    *,
    same_origin: bool = False,
    flags: int = 0,
    mode: int = 0,
    credentials: int = 0,
    referrer_policy: int = 0,
    priority: int = 0,
    referrer: str = "",
    expected_public_keys: tuple[bytes, ...] = (),
    source_url: str = "",
    source_location: tuple[int, int] = (0, 0),
    upgrade_if_insecure: bool = False,
    ping_from: bool = False,
    link_preload: bool = False,
    allows_stale: bool | None = None,
) -> bytes:
    """The payload of a Request of the navigation's document: its number, Kind, flags, mode (same-origin, `mode`, or the
    kind's own), credentials mode, referrer policy and priority, the kind's own incremental, the default cache and
    redirect modes, whether it allows a stale response (by default as any GET but a navigation's), no target, its URL,
    method, lines and referrer, the public keys that its integrity metadata expects, each after its size, no form
    submission, a source location of `source_url` at `source_location`'s line and column, whether the Session upgrades
    its redirects to `http:` URLs, whether it sends Ping-From, whether it is a link's preload, and its body, if it has
    one."""
    if allows_stale is None:
        allows_stale = method == "GET" and kind not in _NAVIGATION_KINDS
    has_body = b"\x00" if body is None else b"\x01" + body
    keys = bytes([len(expected_public_keys)]) + b"".join(bytes([len(key)]) + key for key in expected_public_keys)
    return (
        _DOCUMENT
        + struct.pack("<QBB", number, kind, flags)
        + struct.pack(
            "<BBBBBBBBQ", 2 if same_origin else mode, credentials, referrer_policy, priority, 0, 0, 0, allows_stale, 0
        )
        + _sized(url.encode())
        + _sized(method.encode())
        + _sized(headers.encode())
        + _sized(referrer.encode())
        + keys
        + b"\x00"
        + _sized(source_url.encode())
        + struct.pack("<II", *source_location)
        + bytes([upgrade_if_insecure])
        + bytes([ping_from])
        + bytes([link_preload])
        + has_body
    )


def _timing(
    times: tuple[int, ...] = (0,) * 10,
    flags: tuple[int, ...] = (0,) * 6,
    received_bytes: int = 0,
    redirect_count: int = 0,
    ends: tuple[int, int, int] = (0, 0, 0),
    padding: int = 0,
    *,
    posted: int = 0,
    async_revalidation_requested: int = 0,
) -> bytes:
    """The Performance Timeline's part of a response: //net's ten times of its last hop, its six flags (socket reused,
    TAO passed, validated, cross-origin redirect, Critical-CH restart, opaque), whether its last hop was a POST and
    whether the HTTP cache asked for its stale revalidation, the bytes that had come, its redirects, and when its first
    hop started, its last redirect ended and the navigation restarted for Critical-CH. Then an opaque response's
    padding."""
    return struct.pack(
        "<10q8BqI3qq",
        *times,
        *flags,
        posted,
        async_revalidation_requested,
        received_bytes,
        redirect_count,
        *ends,
        padding,
    )


def _agent_cluster_request(number: int, url: str, value: int = 0) -> bytes:
    """The payload of an Agent cluster request: the navigation, the Origin-Agent-Cluster that its response asks for in
    the low two bits (none, ?1 or ?0), and 4 if the Session refused it after it picked the frame host, then its URL."""
    return struct.pack("<QB", number, value) + url.encode()


def _ask_for_agent_cluster(session: _Session, number: int, url: str, value: int = 0) -> None:
    session.send(_AGENT_CLUSTER_REQUEST, _agent_cluster_request(number, url, value))


def _respond(
    session: _Session,
    number: int,
    url: str,
    content_type: str,
    status: int = 200,
    *,
    status_text: str = "OK",
    redirected: bool = False,
    cors: bool = False,
    headers: str = "",
    connection: tuple[int, float] = (0, 0.0),
    timing: bytes | None = None,
    referrer: str = "",
    sniffed_mime_type: str = "",
    navigation: bool | None = None,
    agent_cluster: int = 0,
    protocol: str = "http/1.1",
) -> None:
    """Send the start of a response: for the navigation, `connection` is the rtt and downlink of its document, and
    `referrer` the Referer that its last hop sent; `sniffed_mime_type` the type that the Session sniffed, if any;
    `protocol` what the connection spoke.

    A navigation's response, which request 0 is unless `navigation` says otherwise, comes after its agent cluster
    request, whose byte is `agent_cluster`."""
    if number == 0 if navigation is None else navigation:
        _ask_for_agent_cluster(session, number, url, agent_cluster)
    lines = f"Content-Type: {content_type}\n{headers}".encode()
    session.send(
        _RESPONSE_STARTED,
        struct.pack("<QiBBBBqId", number, status, int(redirected), int(cors), 0, 0, 0, *connection)
        + (_timing() if timing is None else timing)
        + _sized(url.encode())
        + _sized(status_text.encode("latin-1"))
        + _sized(protocol.encode())
        + _sized(b"unknown")
        + _sized(referrer.encode())
        + _sized(sniffed_mime_type.encode())
        # No digests that an Unencoded-Digest line asserts.
        + b"\x00"
        + lines,
    )


def _body(session: _Session, number: int, data: bytes) -> None:
    session.send(_RESPONSE_BODY, struct.pack("<Q", number) + data)


def _ended(number: int, net_error: int = 0, totals: tuple[int, int, int] = (0, 0, 0)) -> bytes:
    """The payload of a Response ended: its net error, then its encoded body size, the bytes it received in all and
    when it completed."""
    return struct.pack("<Qi3q", number, net_error, *totals)


def _end(session: _Session, number: int, net_error: int = 0) -> None:
    session.send(_RESPONSE_ENDED, _ended(number, net_error))


def _nothing_comes(session: _Session, seconds: float = 0.3) -> bool:
    """Return whether the Page sends nothing for `seconds`."""
    session.socket.settimeout(seconds)
    try:
        session.socket.recv(1, socket.MSG_PEEK)
    except TimeoutError:
        return True
    finally:
        session.socket.settimeout(_TIMEOUT_SECONDS)
    return False


def test_a_page_loads_the_document_that_its_session_sends_and_asks_for_its_scripts(session: _Session) -> None:
    session.start()
    document = b"<!doctype html><p id=a>a</p><script src=app.js></script><p id=b>b</p>"
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, document)

    # It takes what came, and asks for the script it reaches, with the URL resolved against the document's.
    assert session.receive() == (_CREDIT, struct.pack("<QI", 0, len(document)))
    assert session.receive() == (_REQUEST, _request(1, _SCRIPT_KIND, "http://www.example.test/app.js"))
    _end(session, 0)
    script = b"document.cookie = 'set=by script'; window.seen = [document.cookie, !!document.getElementById('b')];"
    _respond(session, 1, "http://www.example.test/app.js", "text/javascript")
    _body(session, 1, script)
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, len(script)))
    _end(session, 1)

    # The script's write goes first, then its read waits for the answer.
    assert session.receive() == (_SET_COOKIE, _DOCUMENT + b"set=by script")
    message_type, question = session.receive()
    assert (message_type, question[:8]) == (_GET_COOKIES, _DOCUMENT)
    session.send(_COOKIES, question[8:] + b"from=session; set=by script")
    assert session.receive() == (_LOADED, _DOCUMENT)

    assert session.evaluate("[document.URL, document.readyState, seen, document.body.lastChild.id]") == (
        False,
        f'["{_DOCUMENT_URL}","complete",["from=session; set=by script",false],"b"]',
    )
    assert session.close() == 0


def test_a_page_tells_its_session_of_each_document_before_anything_the_document_sends(session: _Session) -> None:
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, b"<script src=app.js></script>")

    # about:blank's first, as the Page's initial document, then the navigation's, each before its own messages.
    assert session.receive()[0] == _CREDIT
    assert session.documents == [struct.pack("<QBBQ", 1, 0, 0, 0), struct.pack("<QBBQQ", 2, 1, 0, 0, 0)]
    assert session.receive() == (_REQUEST, _request(1, _SCRIPT_KIND, "http://www.example.test/app.js"))
    assert session.close() == 0


def test_a_documents_event_handler_attributes_run_as_it_loads(session: _Session) -> None:
    # The handlers are listeners of their targets, which the loading's events reach in Chrome's order.
    session.start()
    document = (
        b"<!doctype html><script>window.seen = [];"
        b"document.onreadystatechange = () => seen.push(document.readyState);"
        b"window.onload = (event) => seen.push('load ' + event.target.nodeName);</script>"
    )
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, document)
    assert session.receive() == (_CREDIT, struct.pack("<QI", 0, len(document)))
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)

    assert session.evaluate("seen.join()") == (False, '"interactive,complete,load #document"')
    assert session.close() == 0


def test_a_page_takes_what_comes_while_its_parser_waits(session: _Session) -> None:
    session.start()
    first = b"<script src=/wait.js></script>"
    second = b"<p id=later>" + b"x" * 2000 + b"</p>"
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, first)
    assert session.receive()[0] == _CREDIT
    assert session.receive()[0] == _REQUEST

    # The parser waits for the script, and what comes meanwhile goes into its input, as Chrome's loader appends it
    # for the preload scanner to read, so the Session gets room for more.
    _body(session, 0, second)
    assert session.receive() == (_CREDIT, struct.pack("<QI", 0, len(second)))

    _respond(session, 1, "http://www.example.test/wait.js", "text/javascript")
    _end(session, 1)
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    assert session.evaluate("document.getElementById('later').textContent.length") == (False, "2000")


@pytest.mark.parametrize(
    ("before_its_end", "seen"),
    [
        pytest.param(0, "load,message complete", id="all-with-its-end"),
        pytest.param(len(b"<!doctype html>"), "load,message complete", id="the-rest-with-its-end"),
        pytest.param(None, "message loading,load", id="all-before-its-end"),
    ],
)
def test_a_documents_last_bytes_that_come_with_its_end_load_it_before_what_its_script_posts_runs(
    session: _Session, before_its_end: int | None, seen: str
) -> None:
    # Chrome's commit finds the completion of a body that has all come before its parser's pump runs, so the parse
    # ends, and the load event fires, in the task that runs the document's script, before what the script posts runs.
    # The Session sends the last bytes of such a body in its end, which the Page takes with the end, in one task, also
    # after a piece that came before. A body whose end comes later lets the message run first.
    session.start()
    document = (
        b"<!doctype html><script>window.seen = [];"
        b"onload = () => seen.push('load');"
        b"onmessage = () => { seen.push('message ' + document.readyState); console.log('message'); };"
        b"postMessage('', '*');</script>"
    )
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    if before_its_end is None:
        _body(session, 0, document)
        assert session.receive() == (_CREDIT, struct.pack("<QI", 0, len(document)))
        assert session.receive()[0] == _CONSOLE
        _end(session, 0)
    else:
        if before_its_end:
            _body(session, 0, document[:before_its_end])
            assert session.receive() == (_CREDIT, struct.pack("<QI", 0, before_its_end))
        # The end comes before the parser takes the rest, which then needs no credit.
        session.send(_RESPONSE_ENDED, _ended(0) + document[before_its_end:])
    assert session.receive() == (_LOADED, _DOCUMENT)

    assert session.evaluate("seen.join()") == (False, f'"{seen}"')
    assert session.close() == 0


def test_a_page_refuses_bytes_of_the_body_in_the_end_of_a_request_that_is_not_a_navigation(session: _Session) -> None:
    # Only a navigation's end brings the last of its body.
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"fetch('/a').catch(() => null); null")
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, "null")
    _respond(session, 1, "http://www.example.test/a", "text/plain")

    session.send(_RESPONSE_ENDED, _ended(1) + b"a")

    assert session.refusal() == "bytes of the body in the end of request 1, which is not a navigation"


_FETCH_KIND = 2
_NAVIGATION_KIND = 3
_IMAGE_KIND = 4
_CANCEL = 17
_ERR_ABORTED = -3
_ERR_BLOCKED_BY_RESPONSE = -27


def _loaded(session: _Session, url: str = _DOCUMENT_URL, connection: tuple[int, float] = (0, 0.0)) -> None:
    """Give the Page an empty document at `url`, and wait until it has loaded. Its icon is a data: URL, which asks for
    nothing, so that the requests after it are its scripts' alone."""
    _respond(session, 0, url, "text/html", connection=connection)
    _body(session, 0, b"<link rel=icon href='data:,'><p>fetch</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)


# The storage messages of native/page_messages.h.
_STORAGE_BIND = 27
_STORAGE_GET_ALL = 28
_STORAGE_PUT = 29
_STORAGE_ENTRIES = 33
_STORAGE_KEY_CHANGED = 34
_STORAGE_KEY_CHANGE_FAILED = 35
_STORAGE_PART = 38
# A byte that says Latin-1, as Blink writes a key or value of localStorage that fits, or UTF-16.
_LATIN_1 = b"\x01"
_UTF_16 = b"\x00"


def _storage_source(token: bytes, url: str) -> bytes:
    return token + _sized(url.encode())


def test_a_page_keeps_local_storage_in_its_session(session: _Session) -> None:
    session.start()
    _loaded(session)

    # The first read binds the area for the document, with its observer, and waits for all it holds, which may come
    # in more than one frame.
    session.send(
        _EVALUATE, struct.pack("<QQ", 1, 0) + rb"[localStorage.getItem('k'), localStorage.getItem('\u00e9\u65e5')]"
    )
    assert session.receive() == (_STORAGE_BIND, _DOCUMENT + struct.pack("<QBQ", 1, 1, 1))
    assert session.receive() == (_STORAGE_GET_ALL, struct.pack("<QQ", 1, 2))
    session.send(_STORAGE_ENTRIES, struct.pack("<QB", 1, 0) + _sized(_LATIN_1 + b"k") + _sized(_LATIN_1 + b"v"))
    session.send(
        _STORAGE_ENTRIES,
        struct.pack("<QB", 1, 1) + _sized(_UTF_16 + "é日".encode("utf-16-le")) + _sized(_LATIN_1 + b"\xe9"),
    )
    assert session.evaluated() == (1, False, '["v","é"]')

    # A write goes on its own, before the script ends, with the window's token and its document's URL.
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 2, 0)
        + "localStorage.setItem('n', '\u00e9'); addEventListener('storage', (e) => "
        "(window.heard = [e.key, e.oldValue, e.newValue, e.url, e.storageArea === localStorage]))"
        "; localStorage.n".encode(),
    )
    message_type, payload = session.receive()
    assert message_type == _STORAGE_PUT
    token = payload[8:24]
    assert payload == struct.pack("<Q", 1) + _storage_source(token, _DOCUMENT_URL) + _sized(_LATIN_1 + b"n") + (
        _LATIN_1 + b"\xe9"
    )
    # A listener of storage events makes the window's Storage objects, as Blink's does, so sessionStorage's area is bound.
    assert session.receive() == (_STORAGE_BIND, _DOCUMENT + struct.pack("<QBQ", 2, 2, 3))
    assert session.evaluated() == (2, False, '"é"')

    # Another Page's change reaches the window, and one for the observer that the read replaced does not.
    other = bytes(range(16))
    for observer, value in ((1, b"stale"), (2, b"w")):
        session.send(
            _STORAGE_KEY_CHANGED,
            struct.pack("<Q", observer)
            + _storage_source(other, "http://www.example.test/other")
            + _sized(_LATIN_1 + b"k")
            + _sized(_LATIN_1 + value)
            + b"\x01"
            + _LATIN_1
            + b"v",
        )
    assert session.evaluate("new Promise((r) => setTimeout(() => r([localStorage.k, window.heard]), 50))") == (
        False,
        '["w",["k","v","w","http://www.example.test/other",true]]',
    )

    # The Session refuses the window's own write for the quota, so the key goes back to what it was.
    session.send(
        _STORAGE_KEY_CHANGE_FAILED, struct.pack("<Q", 2) + _storage_source(token, _DOCUMENT_URL) + _LATIN_1 + b"n"
    )
    assert session.evaluate("new Promise((r) => setTimeout(() => r(localStorage.getItem('n')), 50))") == (
        False,
        "null",
    )
    assert session.close() == 0


def test_a_cookie_store_hears_no_change_of_a_subscription_that_has_ended(session: _Session) -> None:
    # The Session sent a change of the store's first subscription before it read that the store stopped listening, and
    # it reaches the Page only once the store listens again. Chrome 157 drops it with the first subscription's pipe, so
    # the second listener hears only the changes of its own, as tests/test_page_cookie_store.py's cases of Chrome for
    # Testing 157.0.8103.79 have it.
    session.start()
    _loaded(session, _SECURE_URL)

    first = "window.heard = []; cookieStore.onchange = (e) => heard.push(['first', e.changed[0].name]); 0"
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + first.encode())
    assert session.receive() == (_COOKIE_STORE_LISTEN, _DOCUMENT + struct.pack("<Q", 1))
    assert session.evaluated() == (1, False, "0")
    second = "cookieStore.onchange = null; cookieStore.onchange = (e) => heard.push(['second', e.changed[0].name]); 0"
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + second.encode())
    assert session.receive() == (_COOKIE_STORE_LISTEN, _DOCUMENT + struct.pack("<Q", 0))
    assert session.receive() == (_COOKIE_STORE_LISTEN, _DOCUMENT + struct.pack("<Q", 2))
    assert session.evaluated() == (2, False, "0")

    session.send(_COOKIE_STORE_CHANGE, _cookie_store_change(1, b"a"))
    session.send(_COOKIE_STORE_CHANGE, _cookie_store_change(2, b"b"))
    assert session.evaluate("new Promise((r) => setTimeout(() => r(heard), 50))", call=3) == (
        False,
        '[["second","b"]]',
    )
    # The Session cannot name a subscription that the Page has not made.
    session.send(_COOKIE_STORE_CHANGE, _cookie_store_change(3, b"c"))
    assert session.refusal() == "a change of CookieStore subscription 3, which the Page has not made"


# What a page reads of the browser and the machine, from what the Page starts with.
_NAVIGATOR_AND_SCREEN = """
    ({
      userAgent: navigator.userAgent,
      appVersion: navigator.appVersion,
      platform: navigator.platform,
      language: navigator.language,
      languages: navigator.languages,
      hardwareConcurrency: navigator.hardwareConcurrency,
      deviceMemory: navigator.deviceMemory,
      maxTouchPoints: navigator.maxTouchPoints,
      brands: navigator.userAgentData.brands,
      mobile: navigator.userAgentData.mobile,
      uaPlatform: navigator.userAgentData.platform,
      screen: [screen.width, screen.height, screen.availLeft, screen.availTop, screen.availWidth, screen.availHeight],
      window: [screenX, screenY, screenLeft, screenTop, outerWidth, outerHeight, innerWidth, innerHeight],
      devicePixelRatio,
      connection: [navigator.connection.effectiveType, navigator.connection.rtt, navigator.connection.downlink],
    })
"""


def test_a_page_reads_the_browser_and_the_machine_that_it_starts_with(session: _Session) -> None:
    session.start()
    # navigator.userAgentData is there only in a secure context. The document keeps about:blank's connection.
    _loaded(session, _SECURE_URL, connection=(100, 2.65))

    failed, text = session.evaluate(_NAVIGATOR_AND_SCREEN)

    assert not failed, text
    navigator: Any = _DEFAULT_START["navigator"]
    data = navigator["user_agent_data"]
    assert json.loads(text) == {
        "userAgent": navigator["user_agent"],
        "appVersion": navigator["user_agent"].removeprefix("Mozilla/"),
        "platform": "Win32",
        "language": "en-US",
        "languages": ["en-US", "en"],
        "hardwareConcurrency": 8,
        "deviceMemory": 8,
        "maxTouchPoints": 0,
        "brands": data["brands"],
        "mobile": False,
        "uaPlatform": "Windows",
        "screen": [1920, 1080, 0, 0, 1920, 1032],
        "window": [0, 0, 0, 0, 1920, 1032, 1920, 945],
        "devicePixelRatio": 1,
        "connection": ["4g", 100, 2.65],
    }


def test_a_page_tells_its_session_of_each_known_gap_once_for_each_document(session: _Session) -> None:
    # A constructor, then an attribute whose setter and getter are one Known Gap, as Chrome's use counters count one
    # feature once for each document.
    script = (
        "const r = new SpeechRecognition(); r.maxAlternatives = 2;"
        " [r.maxAlternatives, r.maxAlternatives, new SpeechRecognition().maxAlternatives].join()"
    )
    session.start()

    assert session.evaluate(script) == (False, '"2,2,0"')
    assert session.evaluate("new SpeechRecognition().maxAlternatives") == (False, "0")
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, b"<p>another document</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    assert session.evaluate("new SpeechRecognition().maxAlternatives") == (False, "0")
    assert session.reports == [
        (_KNOWN_GAP, b"new SpeechRecognition"),
        (_KNOWN_GAP, b"SpeechRecognition.prototype.maxAlternatives"),
        (_KNOWN_GAP, b"new SpeechRecognition"),
        (_KNOWN_GAP, b"SpeechRecognition.prototype.maxAlternatives"),
    ]


def test_a_page_takes_its_documents_connection_from_the_navigation(session: _Session) -> None:
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html", connection=(150, 2.4))
    _body(session, 0, b"<p>connection</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)

    assert session.evaluate("[navigator.connection.rtt, navigator.connection.downlink]") == (False, "[150,2.4]")


@pytest.mark.parametrize(
    ("languages", "expected"),
    [
        pytest.param("de-DE,de,en", ["de-DE", "de", "en"], id="three"),
        pytest.param(" en_GB , fr ", ["en-GB", "fr"], id="sanitized"),
        pytest.param("", ["en-US"], id="none-gives-the-locale"),
    ],
)
def test_a_page_reads_its_languages_as_chrome_parses_its_setting(
    session: _Session, languages: str, expected: list[str]
) -> None:
    navigator: Any = _DEFAULT_START["navigator"]
    session.start({**_DEFAULT_START, "navigator": {**navigator, "languages": languages}})

    failed, text = session.evaluate("[navigator.language, navigator.languages]")

    assert (failed, json.loads(text)) == (False, [expected[0], expected])


def test_high_entropy_values_resolve_with_what_the_hints_send(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    script = """
        navigator.userAgentData.getHighEntropyValues(
          ["wow64", "platformVersion", "architecture", "model", "bitness", "uaFullVersion", "fullVersionList",
           "formFactors", "unknown"])
          .then((values) => [Object.keys(values), values])
    """

    failed, text = session.evaluate(script)

    assert not failed, text
    navigator: Any = _DEFAULT_START["navigator"]
    data = navigator["user_agent_data"]
    keys, values = json.loads(text)
    # A dictionary's members in their sorted order.
    assert keys == sorted(keys)
    assert values == {
        "architecture": "x86",
        "bitness": "64",
        "brands": data["brands"],
        "formFactors": ["Desktop"],
        "fullVersionList": data["full_version_list"],
        "mobile": False,
        "model": "",
        "platform": "Windows",
        "platformVersion": "19.0.0",
        "uaFullVersion": "157.0.8103.39",
        "wow64": False,
    }


def test_screen_orientation_cannot_be_locked_as_on_windows(session: _Session) -> None:
    session.start()
    script = """
        screen.orientation.lock("portrait").then(
          () => "locked",
          (error) => [error.name, error.message, screen.orientation.type, screen.orientation.angle])
    """

    assert session.evaluate(script) == (
        False,
        '["NotSupportedError","screen.orientation.lock() is not available on this device.","landscape-primary",0]',
    )


def test_a_fetch_asks_the_session_for_what_its_script_gives_and_resolves_with_the_response(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0) + b"fetch('/data', {method: 'POST', body: 'hi', headers: {'X-A': '1'}})"
        b".then(async r => [r.status, r.statusText, r.redirected, r.headers.get('x-b'), await r.text()])",
    )

    assert session.receive() == (
        _REQUEST,
        _request(
            1,
            _FETCH_KIND,
            "http://www.example.test/data",
            "POST",
            "X-A: 1\nContent-Type: text/plain;charset=UTF-8\n",
            b"hi",
        ),
    )
    _respond(
        session,
        1,
        "http://www.example.test/moved",
        "text/plain",
        201,
        status_text="Made",
        redirected=True,
        headers="X-B: 2\n",
    )
    _body(session, 1, b"the body")
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, 8))
    _end(session, 1)
    assert session.evaluated() == (1, False, '[201,"Made",true,"2","the body"]')
    assert session.close() == 0


def test_a_page_takes_a_response_whose_sniffed_type_is_the_longest_that_chrome_sniffs(session: _Session) -> None:
    # net::SniffMimeType() gives OOXML's presentation type, of 73 characters, for a held-back response.
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"fetch('/deck').then(r => r.text())")
    assert session.receive()[0] == _REQUEST
    _respond(
        session,
        1,
        "http://www.example.test/deck",
        "application/octet-stream",
        sniffed_mime_type="application/vnd.openxmlformats-officedocument.presentationml.presentation",
    )
    _body(session, 1, b"PK")
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, 2))
    _end(session, 1)
    assert session.evaluated() == (1, False, '"PK"')
    assert session.close() == 0


def test_a_document_takes_the_mime_type_that_the_session_sniffed(session: _Session) -> None:
    # URLLoader::DidRead() gives the head the type that it sniffed, which Blink's document takes in place of the
    # Content-Type line's: HTML, here, for text/plain.
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/plain", sniffed_mime_type="text/html")
    _body(session, 0, b"<link rel=icon href='data:,'><p>fetch</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    session.send(
        _EVALUATE, struct.pack("<QQ", 1, 0) + b"document.contentType + ' ' + document.querySelector('p').localName"
    )
    assert session.evaluated() == (1, False, '"text/html p"')
    assert session.close() == 0


_WORKER_KIND = 9
_WORKER_STARTED = 100
_CONTEXT_GONE = 101


def test_a_fetch_that_a_worker_starts_as_it_closes_reaches_the_session_before_the_worker_goes(
    session: _Session,
) -> None:
    # Whether the network sends it before the Session lets the worker's request go is a race, in Chrome too, whose
    # POST reached its server each time. What the Page owes is the order: the request before the worker's end.
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"new Worker('/closing.js'); 'started'")
    script = b"fetch('/beacon', { method: 'POST', body: 'kept' }); close();"
    # What came of anything but the document, in order: the worker's start, its requests, any cancel and its end. A
    # cancel before the end would let the Session abort the POST before it heard that the worker went.
    seen: list[tuple[object, ...]] = []
    while not seen or seen[-1][0] != "gone":
        message_type, payload = session.receive()
        context = payload[:8]
        if message_type == _REQUEST and context == _DOCUMENT and payload[16] == _WORKER_KIND:
            number = struct.unpack_from("<Q", payload, 8)[0]
            _respond(session, number, "http://www.example.test/closing.js", "text/javascript")
            _body(session, number, script)
            _end(session, number)
        elif message_type == _WORKER_STARTED:
            seen.append(("started", context))
        elif message_type == _REQUEST and context != _DOCUMENT:
            # Its URL, method, lines and referrer follow its number, Kind, flags and the 16 bytes of its mode and the
            # rest, each with its size, then its count of expected public keys, none here, no form submission, no
            # source location, no upgrade, no Ping-From and no link's preload, whether it has a body, and the body.
            fields: list[bytes] = []
            at = 34
            for _ in range(4):
                size = struct.unpack_from("<I", payload, at)[0]
                fields.append(payload[at + 4 : at + 4 + size])
                at += 4 + size
            number = struct.unpack_from("<Q", payload, 8)[0]
            assert payload[at : at + 17] == bytes(17)
            seen.append(("request", context, number, payload[16], fields[0], fields[1], payload[at + 17 :]))
        elif message_type == _CANCEL:
            seen.append(("cancel", struct.unpack("<Q", payload)[0]))
        elif message_type == _CONTEXT_GONE:
            seen.append(("gone", context))

    assert [event[0] for event in seen] == ["started", "request", "gone"]
    worker = seen[0][1]
    number = seen[1][2]
    assert seen == [
        ("started", worker),
        ("request", worker, number, _FETCH_KIND, b"http://www.example.test/beacon", b"POST", b"\x01kept"),
        ("gone", worker),
    ]
    assert session.close() == 0


def test_a_workers_endless_recursion_throws_and_the_worker_goes_on(session: _Session) -> None:
    # Here as well as in test_page_workers.py, since the sanitizers' jobs run this file and have no library for that one.
    # AddressSanitizer keeps local variables off the thread's stack. A limit that comes from the address of one is either
    # above the stack, where no script runs at all, or so far below it that the recursion ends the Page.
    session.start()
    _loaded(session)
    script = b"""new Promise((resolve) => {
        const worker = new Worker('data:text/javascript,' + encodeURIComponent(`
            const recurse = () => recurse() + 1;
            try { recurse(); } catch (error) { postMessage([error.name, [1, 2].map((number) => number + 1)]); }`));
        worker.onmessage = (event) => resolve(event.data);
        worker.onerror = (event) => resolve(event.message);
    })"""
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)

    assert session.receive()[0] == _WORKER_STARTED
    assert session.evaluated() == (1, False, '["RangeError",[2,3]]')
    assert session.close() == 0


@pytest.mark.parametrize("when", ["response", "end"])
def test_a_fetch_that_page_code_aborts_while_its_promise_resolves_outlives_the_call(
    session: _Session, when: str
) -> None:
    # Resolving a promise reads the `then` of the Response, or of the last read's result, whose getter aborts the fetch
    # under the call that the request makes. What it makes after that has the sizes of what the abort would have
    # destroyed, so that a call that goes on in a request that is gone meets its bytes.
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0)
        + b"""(async () => {
            const controller = new AbortController(); const { signal } = controller; window.kept = [];
            const aborts = (value) => %s;
            Object.defineProperty(Object.prototype, 'then', { configurable: true, get() {
                if (aborts(this) && !signal.aborted) {
                    controller.abort();
                    for (let i = 0; i < 4000; ++i) kept.push(new Blob(['a'.repeat(16 * (1 + i %% 60))]));
                }
                return undefined;
            } });
            const response = await fetch('/a', { signal });
            let end = response.type;
            if (!signal.aborted) {
                const reader = response.body.getReader();
                await reader.read();
                window.reading = true;
                end = (await reader.read()).done;
            }
            delete Object.prototype.then;
            return [end, signal.aborted, kept.length];
        })()"""
        % (b"value instanceof Response" if when == "response" else b"value.done === true"),
    )
    assert session.receive()[0] == _REQUEST

    _respond(session, 1, "http://www.example.test/a", "text/plain", headers="Cache-Control: no-store\n")
    if when == "response":
        assert session.receive() == (_CANCEL, struct.pack("<Q", 1))
        assert session.evaluated() == (1, False, '["basic",true,4000]')
        _end(session, 1, _ERR_ABORTED)
    else:
        _body(session, 1, b"body")
        assert session.receive() == (_CREDIT, struct.pack("<QI", 1, 4))
        assert session.evaluate("window.reading", 2) == (False, "true")
        _end(session, 1)
        assert session.evaluated() == (1, False, "[true,true,4000]")
    assert session.evaluate("1 + 1", 3) == (False, "2")
    assert session.close() == 0


def test_a_keepalive_fetch_that_page_code_aborts_frees_its_bytes_at_once(session: _Session) -> None:
    # Two bodies of 40 KiB are past the quota of 64 KiB that the keepalive requests in flight share.
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0)
        + b"""(() => {
            const controller = new AbortController(); const { signal } = controller;
            const init = { method: 'POST', body: 'a'.repeat(40 * 1024), keepalive: true };
            Object.defineProperty(Response.prototype, 'then', { configurable: true, get() {
                if (!signal.aborted) { controller.abort(); fetch('/b', init).catch(() => {}); }
                return undefined;
            } });
            fetch('/a', { ...init, signal });
        })()""",
    )
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, "")

    _respond(session, 1, "http://www.example.test/a", "text/plain")

    assert session.receive() == (_CANCEL, struct.pack("<Q", 1))
    message_type, payload = session.receive()
    assert message_type == _REQUEST
    assert b"http://www.example.test/b" in payload
    _end(session, 1, _ERR_ABORTED)
    assert session.close() == 0


_ABORTS_AT_RESPONSE = (
    b"const controller = new AbortController();"
    b" fetch('/a', { signal: controller.signal }).then(() => controller.abort()).catch(() => {}); 1"
)
_ABORTED_ENTRY = (
    "performance.getEntriesByType('resource')"
    ".map((e) => [e.name, e.responseStatus, e.contentType, e.encodedBodySize, e.decodedBodySize])"
)


@pytest.mark.parametrize("end", ["before the cancel", "answering the cancel", "cut off by the cancel"])
def test_an_aborted_fetchs_entry_counts_the_body_only_of_an_end_that_came_with_all_of_it(
    session: _Session, end: str
) -> None:
    # fetch()'s abort fails the response, as Blink's ThreadableLoader::Cancel() does, so the entry shows no status or
    # content type. Blink cancels the loader only from a later task, after what had come, so the entry waits for the
    # Session's end. All of the body counts if it had come to the Session as the cancel reached it, which sent the end
    # before that, or answers the cancel with the rest of the body and its end. The end of a body that the cancel cut off,
    # ERR_ABORTED with no completion time, counts none of it, whatever came.
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + _ABORTS_AT_RESPONSE)
    message_type, payload = session.receive()
    assert message_type == _REQUEST
    number = struct.unpack_from("<Q", payload, 8)[0]
    assert session.evaluated() == (1, False, "1")

    # The TAO check passed, so that the entry shows the sizes.
    _respond(session, number, "http://www.example.test/a", "application/json", timing=_timing(flags=(0, 1, 0, 0, 0, 0)))
    if end == "before the cancel":
        _body(session, number, b'"body"')
        session.send(_RESPONSE_ENDED, _ended(number, 0, (6, 306, time.monotonic_ns() // 1000)))
    else:
        _body(session, number, b'"bo')
    while (message := session.receive())[0] == _CREDIT:
        pass
    assert message == (_CANCEL, struct.pack("<Q", number))
    if end == "answering the cancel":
        _body(session, number, b'dy"')
        session.send(_RESPONSE_ENDED, _ended(number, 0, (6, 306, time.monotonic_ns() // 1000)))
    elif end == "cut off by the cancel":
        _end(session, number, _ERR_ABORTED)

    sizes = [0, 0] if end == "cut off by the cancel" else [6, 6]
    assert session.evaluate(_ABORTED_ENTRY, 2) == (
        False,
        json.dumps([["http://www.example.test/a", 0, "", *sizes]], separators=(",", ":")),
    )
    assert session.close() == 0


def test_a_response_that_comes_after_an_aborted_fetchs_cancel_leaves_its_entry_an_errors(session: _Session) -> None:
    # A fetch() that its signal aborts before its response is let go at once, and a response that the Session sent
    # before it heard of the cancel comes to no loader, as Blink's cancelled loader hears nothing more. The Session's
    # answer to the cancel ends the entry as of the cancel, so it shows neither the response's status and content type
    # nor its times, which came later, even though the TAO check passed.
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0) + b"const controller = new AbortController();"
        b" fetch('/a', { signal: controller.signal }).catch(() => {}); controller.abort(); 1",
    )
    message_type, payload = session.receive()
    assert message_type == _REQUEST
    number = struct.unpack_from("<Q", payload, 8)[0]
    assert session.receive() == (_CANCEL, struct.pack("<Q", number))
    assert session.evaluated() == (1, False, "1")

    later = time.monotonic_ns() // 1000 + 60_000_000
    _respond(
        session,
        number,
        "http://www.example.test/a",
        "application/json",
        timing=_timing(times=(later,) * 10, flags=(0, 1, 0, 0, 0, 0), received_bytes=300),
    )
    _end(session, number, _ERR_ABORTED)

    assert session.evaluate(_ABORTED_ENTRY, 2) == (False, '[["http://www.example.test/a",0,"",0,0]]')
    assert session.evaluate(
        "(() => { const [e] = performance.getEntriesByType('resource');"
        " return [e.transferSize, e.responseStart <= e.responseEnd]; })()",
        3,
    ) == (False, "[0,true]")
    assert session.close() == 0


def test_a_keepalive_fetch_that_page_code_aborts_as_its_frame_goes_ends_before_the_frame(session: _Session) -> None:
    # fetch()'s abort cancels the request at once, before the frame that goes in the same task tells the Session of
    # its end, so that the Session, which lets a keepalive request outlive its document, never lets an aborted one go
    # on.
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0)
        + b"""(() => {
            const f = document.createElement('iframe'); document.body.append(f);
            const controller = new AbortController();
            f.contentWindow.fetch('/k', { method: 'POST', body: 'kept', keepalive: true, signal: controller.signal })
                .catch(() => {});
            controller.abort();
            f.remove();
        })()""",
    )
    seen: list[tuple[str, bytes | int]] = []
    number = 0
    while (message := session.receive())[0] != _EVALUATED:
        message_type, payload = message
        if message_type == _REQUEST and payload[:8] != _DOCUMENT:
            seen.append(("request", payload[:8]))
            number = struct.unpack_from("<Q", payload, 8)[0]
        elif message_type == _CANCEL:
            seen.append(("cancel", struct.unpack("<Q", payload)[0]))
        elif message_type == _CONTEXT_GONE:
            seen.append(("gone", payload[:8]))
    assert [event[0] for event in seen] == ["request", "cancel", "gone"]
    frame = seen[0][1]
    assert seen == [("request", frame), ("cancel", number), ("gone", frame)]
    _end(session, number, _ERR_ABORTED)
    assert session.close() == 0


def test_a_fetchs_request_init_reaches_the_session_in_its_request(session: _Session) -> None:
    # Mode no-cors takes only the no-CORS-safelisted lines, a referrer of the document's origin goes as a URL, and a
    # fetch's priority "low" is LOWEST, sent as one more than net::LOWEST. Keepalive is flag 8.
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0) + b"fetch('/a', {mode: 'no-cors', credentials: 'include', referrer: '/from',"
        b" referrerPolicy: 'origin', priority: 'low', keepalive: true, headers: {'X-A': '1', 'Accept': 'text/plain'}})"
        b".catch(() => null); null",
    )

    assert session.receive() == (
        _REQUEST,
        _request(
            1,
            _FETCH_KIND,
            "http://www.example.test/a",
            headers="Accept: text/plain\n",
            flags=8,
            mode=3,
            credentials=3,
            referrer_policy=3,
            priority=3,
            referrer="http://www.example.test/from",
        ),
    )
    assert session.evaluated() == (1, False, "null")
    # No referrer is flag 32, and a referrer of another origin leaves the document's.
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 2, 0) + b"fetch('/b', {referrer: ''}).catch(() => null);"
        b" fetch('/c', {referrer: 'http://other.test/', credentials: 'omit'}).catch(() => null); null",
    )
    assert session.receive() == (_REQUEST, _request(2, _FETCH_KIND, "http://www.example.test/b", flags=32))
    assert session.receive() == (_REQUEST, _request(3, _FETCH_KIND, "http://www.example.test/c", credentials=1))
    assert session.evaluated() == (2, False, "null")
    for number in (1, 2, 3):
        _end(session, number, -2)
    assert session.close() == 0


def test_a_broadcast_from_another_page_reaches_only_the_channels_of_its_storage_key(session: _Session) -> None:
    # The Session names the storage key of the context that sent it, which for a frame under another site's document has
    # that site. A channel that it reaches fires an event, whatever its bytes read back as.
    session.start()
    _loaded(session)
    assert session.evaluate(
        "window.heard = []; const channel = new BroadcastChannel('news');"
        " channel.onmessage = channel.onmessageerror = (e) => heard.push(e.type); 'listening'"
    ) == (False, '"listening"')
    for key in (
        b"http://elsewhere.test/",
        b"http://www.example.test/^0http://elsewhere.test",
        b"http://www.example.test/^31",
        b"http://www.example.test",
        b"http://www.example.test/",
    ):
        session.send(_BROADCAST_RECEIVED, _sized(key) + _sized(b"news") + b"\x00" + b"not a value")

    assert session.evaluate("new Promise((resolve) => setTimeout(() => resolve(heard.length), 50))", call=2) == (
        False,
        "1",
    )
    assert session.close() == 0


def test_a_broadcast_whose_trailer_is_broken_or_names_what_the_page_lacks_is_a_messageerror(session: _Session) -> None:
    # Blink's envelope of a value says where a trailer lies that names the interfaces of the objects in it. The page is
    # not a secure context, and so has no CryptoKey.
    def value(trailer: bytes = b"", *, offset: int | None = None, size: int | None = None) -> bytes:
        one = b"\xff\x0fI\x02"
        after = len(b"\xff\x15\xfe") + 12 + len(one) if trailer else 0
        place = struct.pack(">QI", after if offset is None else offset, len(trailer) if size is None else size)
        return b"\xff\x15\xfe" + place + one + trailer

    def names(*tags: bytes) -> bytes:
        return b"\xa0" + struct.pack(">I", len(tags)) + b"".join(tags)

    readable = {
        "no trailer": value(),
        "a trailer that names a Blob": value(names(b"b")),
        "a trailer that names nothing": value(names()),
    }
    broken = {
        "a CryptoKey": value(names(b"K")),
        "a CryptoKey after a Blob": value(names(b"b", b"K")),
        "an interface that Chrome does not know": value(names(b"\x00")),
        "an unknown interface after a Blob": value(names(b"b", b"\x00")),
        "a cut envelope": b"\xff\x15\xfe\x00\x00",
        "a cut version": b"\xff\x95",
        "a version after Chrome 157's": b"\xff\x16" + value()[2:],
        "no place of a trailer": b"\xff\x15\xff\x0fI\x02",
        "a trailer within the envelope": value(names(b"b"), offset=3),
        "a trailer after the end": value(names(b"b"), offset=1 << 40),
        "a trailer that is too long": value(names(b"b"), size=7),
        "an unknown trailer": value(b"\xa1" + names(b"b")[1:]),
        "fewer names than the trailer says": value(b"\xa0" + struct.pack(">I", 2) + b"b"),
        "a cut count": value(b"\xa0\x00\x00"),
        "two lists of names": value(names(b"b") + names(b"b")),
    }
    session.start()
    _loaded(session)
    assert session.evaluate(
        "window.heard = []; const channel = new BroadcastChannel('news');"
        " channel.onmessage = channel.onmessageerror = (e) => heard.push([e.type, e.data]); 'listening'"
    ) == (False, '"listening"')
    for data in (*readable.values(), *broken.values()):
        session.send(_BROADCAST_RECEIVED, _sized(b"http://www.example.test/") + _sized(b"news") + b"\x00" + data)

    failed, heard = session.evaluate("new Promise((resolve) => setTimeout(() => resolve(heard), 50))", call=2)
    assert not failed
    assert dict(zip((*readable, *broken), json.loads(heard), strict=True)) == {
        **{name: ["message", 1] for name in readable},
        **{name: ["messageerror", None] for name in broken},
    }
    assert session.close() == 0


def test_a_no_store_fetchs_body_gets_credit_only_once_a_script_reads_it(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE, struct.pack("<QQ", 1, 0) + b"window.got = fetch('/large').then(r => { window.response = r; }); null"
    )
    # fetch() asks the Session at once, before the script that calls it returns.
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, "null")
    _respond(session, 1, "http://www.example.test/large", "text/plain", headers="Cache-Control: no-store\n")
    _body(session, 1, b"x" * _BODY_WINDOW)

    # Blink buffers no body of a no-store response, so it waits in its window, which no script reads, and the Session
    # gets no room for more.
    assert _nothing_comes(session)

    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"response.text().then(text => text.length)")
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, _BODY_WINDOW))
    _body(session, 1, b"y" * 10)
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, 10))
    _end(session, 1)
    assert session.evaluated() == (2, False, str(_BODY_WINDOW + 10))
    assert session.close() == 0


def test_a_requests_integrity_carries_its_public_keys_to_the_session(session: _Session) -> None:
    # Each Ed25519 key of 32 bytes goes once, in its order, base64url too, and keys of any other size go as one empty
    # entry, which asks for a signature that none can give. A hash goes as nothing.
    key_a = bytes(range(32))
    key_b = bytes(range(32, 64))
    a = base64.b64encode(key_a).decode()
    b = base64.urlsafe_b64encode(key_b).decode().rstrip("=")
    integrity = f"ed25519-{a} sha256-abc ed25519-{a} ed25519-AAAA ed25519-{b} ed25519-AAAAAAAA"
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0)
        + f"fetch('/a', {{integrity: '{integrity}'}}).catch(() => null);"
        f" document.body.append(Object.assign(document.createElement('script'),"
        f" {{src: '/s.js', integrity: 'ed25519-{a}'}})); null".encode(),
    )

    assert session.receive() == (
        _REQUEST,
        _request(1, _FETCH_KIND, "http://www.example.test/a", expected_public_keys=(key_a, key_b, b"")),
    )
    assert session.receive() == (
        _REQUEST,
        _request(2, _SCRIPT_KIND, "http://www.example.test/s.js", priority=3, expected_public_keys=(key_a,)),
    )
    assert session.evaluated() == (1, False, "null")
    for number in (1, 2):
        _end(session, number, -2)
    assert session.close() == 0


# The Kinds of an image's request, of an object's and of an embed's.
_IMAGE_KINDS = frozenset({4, 22, 23})
_REQUEST_PRIORITY = 620
# What a priority's byte says: the Kind's own, which is LOWEST for an image, or one more than the net::RequestPriority.
_PRIORITIES = {0: "LOWEST", 2: "IDLE", 3: "LOWEST", 4: "LOW", 5: "MEDIUM", 6: "HIGHEST"}


# The Performance Timeline's part of an answer that came over the network.
_FROM_NETWORK = _timing(received_bytes=100)


def _image_priorities(
    session: _Session,
    page: str,
    *,
    protocol: str = "h2",
    timing: bytes = _FROM_NETWORK,
    start: dict[str, object] = _DEFAULT_START,
    ends_late: bool = False,
) -> tuple[dict[str, list[str]], dict[str, int]]:
    """Load `page`, which came over `protocol`, until its promise `done` settles, and return the priorities that each
    image's request had, by the name of the image, and the request's number. One that `ends_late` ends once it has asked
    for its first image."""
    numbers: dict[str, int] = {}
    images: dict[int, str] = {}
    priorities: dict[str, list[str]] = {}
    script = None
    session.start(start)
    _respond(session, 0, _DOCUMENT_URL, "text/html", protocol=protocol, timing=timing)
    _body(session, 0, page.encode())
    if not ends_late:
        _end(session, 0)

    while (message := session.receive())[0] != _EVALUATED:
        message_type, payload = message
        if message_type == _REQUEST:
            ((number, kind),) = struct.iter_unpack("<QB", payload[8:17])
            (size,) = struct.unpack("<I", payload[34:38])
            path = payload[38 : 38 + size].decode().rpartition("/")[2]
            if path == image_priorities.BLOCKING_SCRIPT:
                script = number
            if kind in _IMAGE_KINDS:
                assert path not in priorities
                numbers[path] = number
                images[number] = path
                priorities[path] = [_PRIORITIES[payload[21]]]
                if len(images) == 1:
                    # The document is there, whose script defines `done`.
                    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"done")
                    if ends_late:
                        _end(session, 0)
            if script is not None and len(images) == 2:
                _respond(
                    session, script, f"http://www.example.test/{image_priorities.BLOCKING_SCRIPT}", "text/javascript"
                )
                _end(session, script)
                script = None
        elif message_type == _REQUEST_PRIORITY:
            number, priority = struct.unpack("<QB", payload)
            priorities[images[number]].append(_PRIORITIES[priority])
        else:
            assert message_type not in {_CONSOLE, _UNCAUGHT_ERROR, _KNOWN_GAP, _REFUSED}, payload

    assert message[1] == struct.pack("<QB", 1, 0) + b"null"
    return priorities, numbers


@pytest.mark.parametrize("name", list(image_priorities.CASES))
def test_an_images_request_gets_chromes_priorities(session: _Session, name: str) -> None:
    priorities, _ = _image_priorities(session, image_priorities.CASES[name].page())

    assert priorities == image_priorities.CHROME[name]
    assert session.close() == 0


@pytest.mark.parametrize("name", ["object", "embed"])
def test_a_plugins_image_is_raised_if_a_frame_comes_before_the_parse_ends(session: _Session, name: str) -> None:
    # Their images start as the elements attach, most others before the first frame. Chrome raises these too.
    priorities, _ = _image_priorities(session, image_priorities.CASES[name].page(), ends_late=True)

    assert priorities == image_priorities.CHROME[name]
    assert session.close() == 0


def _after_the_first_paint(case: image_priorities.Case) -> image_priorities.Case:
    """The case with its markup inserted once the page has painted a text, which takes a layout itself."""
    script = f"document.body.insertAdjacentHTML('beforeend', `{case.markup}`);"
    return replace(case, markup="text", script=script)


@pytest.mark.parametrize("name", ["img", "input"])
@pytest.mark.parametrize(("protocol", "is_laid_out"), [("h2", True), ("http/1.1", False)])
def test_a_page_lays_out_nothing_for_an_image_of_a_server_that_speaks_http1(
    session: _Session, name: str, protocol: str, is_laid_out: bool
) -> None:
    # A layout would raise the image, as the new priority would show over HTTP/2.
    [(image, (first, *raised))] = image_priorities.CHROME[name].items()
    assert raised
    case = _after_the_first_paint(image_priorities.CASES[name])

    priorities, _ = _image_priorities(session, case.page(), protocol=protocol)

    assert priorities == {image: [first, *raised] if is_laid_out else [first]}
    assert session.close() == 0


def test_a_layout_of_the_pages_own_raises_an_image_over_any_protocol(session: _Session) -> None:
    case = replace(image_priorities.CASES["img"], script="document.body.offsetHeight;")

    priorities, _ = _image_priorities(session, case.page(), protocol="http/1.1")

    assert priorities == image_priorities.CHROME["img"]
    assert session.close() == 0


@pytest.mark.parametrize(
    ("protocol", "timing"),
    [
        pytest.param("h3", _FROM_NETWORK, id="http3"),
        # What the server spoke when the cache took it may be long ago.
        pytest.param("http/1.1", _timing(), id="from-the-cache"),
        pytest.param("http/1.1", _timing(flags=(0, 0, 1, 0, 0, 0), received_bytes=100), id="validated"),
    ],
)
def test_an_image_is_raised_where_its_server_may_see_it(session: _Session, protocol: str, timing: bytes) -> None:
    priorities, _ = _image_priorities(session, image_priorities.CASES["img"].page(), protocol=protocol, timing=timing)

    assert priorities == image_priorities.CHROME["img"]
    assert session.close() == 0


def test_an_image_of_another_server_than_the_documents_is_raised(session: _Session) -> None:
    case = image_priorities.CASES["img"]
    case = replace(case, markup=case.markup.replace("src=", "src=http://images.example.test/"))

    priorities, _ = _image_priorities(session, case.page(), protocol="http/1.1")

    assert priorities == image_priorities.CHROME["img"]
    assert session.close() == 0


@pytest.mark.parametrize(
    ("url", "raised"),
    [
        pytest.param("http://images.example.test/seen", True, id="to-another-server"),
        pytest.param("http://www.example.test/other", False, id="to-the-same-server"),
    ],
)
def test_an_image_is_raised_before_it_follows_a_redirect_to_a_server_that_may_see_it(
    session: _Session, url: str, raised: bool
) -> None:
    # Chrome has raised it in the frames before, and its next request goes with that.
    case = _after_the_first_paint(image_priorities.CASES["img"])
    priorities, numbers = _image_priorities(session, case.page(), protocol="http/1.1")
    [(first, *_)] = priorities.values()
    [(_, in_view)] = image_priorities.CHROME["img"].values()
    assert first != in_view

    session.send(_REDIRECT, struct.pack("<QB", numbers["seen"], 0) + url.encode())

    if raised:
        message_type, payload = session.receive()
        number, priority = struct.unpack("<QB", payload)
        assert (message_type, number, _PRIORITIES[priority]) == (_REQUEST_PRIORITY, numbers["seen"], in_view)
    assert session.receive() == (_FOLLOW_REDIRECT, struct.pack("<Q", numbers["seen"]))
    assert session.close() == 0


def test_an_image_is_raised_after_the_collection_of_another_with_its_load(session: _Session) -> None:
    # A lazy image out of the document waits for ever, and nothing keeps it. The load that it asked for first starts for
    # the other one, and then holds a client that is gone.
    case = image_priorities.Case(
        "",
        script="""
          const gone = (() => {
            const image = new Image(9, 9);
            image.loading = "lazy";
            image.src = "seen";
            return new WeakRef(image);
          })();
          await frames(1);
          document.body.insertAdjacentHTML("beforeend", `<img src=seen width=9 height=9 class=below>`);
          await frames(2);
          await gc({type: "major", execution: "async"});
          if (gone.deref()) finish("not collected");
          document.querySelector("img").className = "in";
        """,
    )

    priorities, _ = _image_priorities(session, case.page(), start=_with_features(v8_flags=["--expose-gc"]))

    assert priorities == image_priorities.CHROME["img"]
    assert session.close() == 0


def test_an_image_that_comes_into_view_after_a_redirect_is_raised(session: _Session) -> None:
    page = image_priorities.CASES["img_below"].page()
    _, numbers = _image_priorities(session, page, protocol="http/1.1")
    [number] = numbers.values()

    session.send(_REDIRECT, struct.pack("<QB", number, 0) + b"http://images.example.test/below")
    assert session.receive() == (_FOLLOW_REDIRECT, struct.pack("<Q", number))
    session.send(
        _EVALUATE, struct.pack("<QQ", 2, 0) + b"document.querySelector('img').className = 'in'; frames(3).then(() => 1)"
    )

    message_type, payload = session.receive()
    assert (message_type, payload[:8]) == (_REQUEST_PRIORITY, struct.pack("<Q", number))
    assert session.evaluated() == (2, False, "1")
    assert session.close() == 0


def test_an_xml_http_request_hears_how_its_body_goes(session: _Session) -> None:
    session.start()
    _loaded(session)
    script = """
      window.log = [];
      const xhr = new XMLHttpRequest();
      for (const type of ['loadstart', 'progress', 'load', 'loadend']) {
        xhr.upload.addEventListener(type, (e) => log.push(`${type} ${e.loaded}/${e.total}`));
      }
      xhr.addEventListener('progress', (e) => log.push(`response ${e.loaded}/${e.total}`));
      xhr.open('POST', '/upload');
      xhr.send('0123456789');
      null
    """
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.encode())
    message_type, payload = session.receive()
    # Kind xhr, with a forced preflight because the upload has listeners, and no other flag, and a body whose upload the
    # Page hears of.
    assert (message_type, payload[8:18]) == (_REQUEST, struct.pack("<QBB", 1, 8, 1))
    assert payload.endswith(b"\x020123456789")
    assert session.evaluated() == (1, False, "null")

    for position in (4, 10):
        session.send(_UPLOAD_PROGRESS, struct.pack("<QQQ", 1, position, 10))
        assert session.receive() == (_UPLOAD_PROGRESS_TAKEN, struct.pack("<Q", 1))
    _respond(session, 1, "http://www.example.test/upload", "text/plain", headers="Content-Length: 2\n")
    _body(session, 1, b"ok")
    _end(session, 1)
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"log.join()")

    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, 2))
    assert session.evaluated() == (
        2,
        False,
        '"loadstart 0/10,progress 4/10,progress 10/10,load 10/10,loadend 10/10,response 2/2"',
    )
    assert session.close() == 0


@pytest.mark.parametrize(
    "script",
    [
        pytest.param(b"fetch('/a', {method: 'POST', body: 'x'}); null", id="fetch"),
        pytest.param(b"const xhr = new XMLHttpRequest(); xhr.open('POST', '/a'); xhr.send('x'); null", id="no upload"),
        pytest.param(
            b"const xhr = new XMLHttpRequest(); xhr.open('POST', '/a'); xhr.upload; xhr.send(); null", id="no body"
        ),
    ],
)
def test_a_page_refuses_the_upload_progress_of_a_request_that_asked_for_none(session: _Session, script: bytes) -> None:
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    message_type, payload = session.receive()
    assert message_type == _REQUEST
    assert payload.endswith((b"\x01x", b"\x00"))
    assert session.evaluated() == (1, False, "null")

    session.send(_UPLOAD_PROGRESS, struct.pack("<QQQ", 1, 1, 1))

    assert session.refusal() == "upload progress of request 1, which hears of none"


def test_a_page_refuses_the_upload_progress_of_a_synchronous_request(session: _Session) -> None:
    session.start()
    _loaded(session)
    script = b"const xhr = new XMLHttpRequest(); xhr.open('POST', '/a', false); xhr.upload; xhr.send('x'); null"
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    assert session.receive()[0] == _REQUEST

    session.send(_UPLOAD_PROGRESS, struct.pack("<QQQ", 1, 1, 1))

    assert session.refusal() == "upload progress of request 1, which hears of none"


def test_a_fetchs_body_gets_credit_once_blink_would_buffer_it(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE, struct.pack("<QQ", 1, 0) + b"window.got = fetch('/large').then(r => { window.response = r; }); null"
    )
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, "null")
    _respond(session, 1, "http://www.example.test/large", "text/plain")
    _body(session, 1, b"x" * _BODY_WINDOW)

    # Blink's BufferingBytesConsumer takes the body 50 ms after it starts, though no script reads it.
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, _BODY_WINDOW))
    _body(session, 1, b"y" * 10)
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, 10))
    _end(session, 1)
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"got.then(() => response.text()).then(text => text.length)")
    assert session.evaluated() == (2, False, str(_BODY_WINDOW + 10))
    assert session.close() == 0


def test_a_fetch_that_the_session_fails_rejects_and_a_failed_body_rejects_its_read(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"fetch('/a').then(() => 'ok', e => String(e))")
    assert session.receive()[0] == _REQUEST
    _end(session, 1, -102)
    assert session.evaluated() == (1, False, '"TypeError: Failed to fetch"')

    session.send(
        _EVALUATE, struct.pack("<QQ", 2, 0) + b"fetch('/b').then(r => r.text()).then(() => 'ok', e => String(e))"
    )
    assert session.receive()[0] == _REQUEST
    _respond(session, 2, "http://www.example.test/b", "text/plain")
    _body(session, 2, b"part")
    assert session.receive()[0] == _CREDIT
    _end(session, 2, -100)
    assert session.evaluated() == (2, False, '"TypeError: Failed to fetch"')
    assert session.close() == 0


def test_a_fetch_whose_body_cannot_fit_in_a_frame_rejects_and_the_page_goes_on(session: _Session) -> None:
    session.start()
    _loaded(session)
    script = (
        b"fetch('/upload', {method: 'POST', body: new Uint8Array(16 * 1024 * 1024)})"
        b".then(() => 'sent', error => String(error))"
    )

    assert session.evaluate(script.decode()) == (False, '"TypeError: Failed to fetch"')
    assert session.evaluate("1 + 1", call=2) == (False, "2")
    assert session.close() == 0


def test_a_document_gives_the_referer_that_its_navigation_sent_last(session: _Session) -> None:
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html", referrer="http://www.example.test/")
    _body(session, 0, b"<p>referred</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)

    assert session.evaluate("document.referrer") == (False, '"http://www.example.test/"')
    assert session.close() == 0


def test_a_fetch_whose_body_fills_a_frame_after_its_documents_id_is_sent_and_one_byte_more_rejects(
    session: _Session,
) -> None:
    session.start()
    _loaded(session)
    script = "fetch('/upload', {{method: 'POST', body: new Uint8Array({})}}).then(() => 'sent', error => String(error))"

    # What the frame holds beside the body: the document's ID, the number, the kind, the flags, seven bytes of modes,
    # policy and priority, the byte of what it allows of the cache, and the target, then the URL, the method, the header lines and the referrer, each after its
    # size, the count of expected public keys, none here, the form byte, the size of an empty source URL, its line and
    # column, the upgrade byte, the Ping-From byte, the link's preload byte, and the byte that says a body follows.
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.format(1).encode())
    message_type, payload = session.receive()
    assert message_type == _REQUEST
    (number,) = struct.unpack_from("<Q", payload, 8)
    offset = 34
    for _ in range(4):
        (size,) = struct.unpack_from("<I", payload, offset)
        offset += 4 + size
    assert payload[offset : offset + 17] == bytes(17)
    offset += 17
    assert len(payload) == offset + 2
    room = _MAX_PAYLOAD_SIZE - offset - 1
    _end(session, number, -100)
    assert session.evaluated() == (1, False, '"TypeError: Failed to fetch"')

    assert session.evaluate(script.format(room + 1), call=2) == (False, '"TypeError: Failed to fetch"')
    session.send(_EVALUATE, struct.pack("<QQ", 3, 0) + script.format(room).encode())
    message_type, payload = session.receive()
    assert (message_type, len(payload)) == (_REQUEST, _MAX_PAYLOAD_SIZE)
    (number,) = struct.unpack_from("<Q", payload, 8)
    _end(session, number, -100)
    assert session.evaluated() == (3, False, '"TypeError: Failed to fetch"')
    assert session.close() == 0


def test_a_cors_response_shows_only_the_header_names_that_cors_lets_through(session: _Session) -> None:
    # The Session says the response's tainting is cors, which a redirect back to the document's origin keeps.
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0)
        + b"fetch('/back').then(r => [r.type, r.headers.get('x-hidden'), r.headers.get('x-shown'),"
        b" r.headers.get('content-type')])",
    )
    assert session.receive()[0] == _REQUEST
    _respond(
        session,
        1,
        _DOCUMENT_URL,
        "text/plain",
        redirected=True,
        cors=True,
        headers="X-Hidden: 1\nX-Shown: 2\nAccess-Control-Expose-Headers: X-Shown\n",
    )
    _end(session, 1)
    assert session.evaluated() == (1, False, '["cors",null,"2","text/plain"]')
    assert session.close() == 0


def test_timers_run_while_the_page_waits_for_a_response(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 1, 0) + b"window.ticks = 0; const id = setInterval(() => ++ticks, 5);"
        b"fetch('/slow').then(r => r.text()).then(text => { clearInterval(id); return [text, ticks > 2]; })",
    )
    assert session.receive()[0] == _REQUEST
    assert _nothing_comes(session, 0.2)
    _respond(session, 1, "http://www.example.test/slow", "text/plain")
    _end(session, 1)
    assert session.evaluated() == (1, False, '["",true]')
    assert session.close() == 0


def test_a_page_refuses_more_of_a_body_than_it_has_given_credit_for(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"fetch('/large').then(r => { window.response = r; }); null")
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, "null")
    # The body of a no-store response waits in its window until a script reads it, which none does here.
    _respond(session, 1, "http://www.example.test/large", "text/plain", headers="Cache-Control: no-store\n")
    _body(session, 1, b"x" * _BODY_WINDOW)
    _body(session, 1, b"x")

    assert session.refusal() == "more of the body of request 1 than the Page has given credit for"


def test_a_page_refuses_an_end_that_brings_bytes_of_a_body_whose_response_has_not_started(session: _Session) -> None:
    # The bytes are refused as any body before its response is, and the end that brought them with them.
    session.start()

    session.send(_RESPONSE_ENDED, _ended(0) + b"x")

    assert session.refusal() == "more of the body of request 0 than the Page has given credit for"


def _started_with_digests(digests: bytes, sniffed_mime_type: bytes = b"") -> bytes:
    """The start of a response of request 1 whose digests of an Unencoded-Digest line are `digests`, as the Session
    writes them, after the type that it sniffed, and which has no header lines after them."""
    return (
        struct.pack("<QiBBBBqId", 1, 200, 0, 0, 0, 0, 0, 0, 0.0)
        + _timing()
        + _sized(_DOCUMENT_URL.encode())
        + _sized(b"OK")
        + _sized(b"http/1.1")
        + _sized(b"unknown")
        + _sized(b"")
        + _sized(sniffed_mime_type)
        + digests
    )


@pytest.mark.parametrize(
    ("message_type", "payload", "why"),
    [
        pytest.param(
            _RESPONSE_BODY,
            struct.pack("<Q", 5) + b"x",
            "a body of request 5, which is not in progress",
            id="body-of-no-request",
        ),
        pytest.param(_RESPONSE_ENDED, _ended(5), "the end of request 5, which is not in progress", id="end"),
        pytest.param(
            _REDIRECT,
            struct.pack("<QB", 5, 2) + b"https://a.test/",
            "a redirect whose upgrade byte is neither 0 nor 1",
            id="redirect-upgrade-byte-2",
        ),
        pytest.param(
            _REDIRECT, struct.pack("<QB", 5, 1), "a redirect that names no URL in UTF-8", id="redirect-without-url"
        ),
        pytest.param(
            _UPLOAD_PROGRESS,
            struct.pack("<QQQ", 5, 1, 2),
            "upload progress of request 5, which is not in progress",
            id="upload-of-no-request",
        ),
        pytest.param(
            _UPLOAD_PROGRESS,
            struct.pack("<QQQ", 1, 3, 2),
            "an upload past the end of its body",
            id="upload-past-its-end",
        ),
        pytest.param(
            _UPLOAD_PROGRESS, struct.pack("<QQQ", 1, 0, 0), "an upload past the end of its body", id="upload-of-nothing"
        ),
        pytest.param(
            _UPLOAD_PROGRESS,
            struct.pack("<QQ", 1, 1),
            "a report of upload progress of 16 bytes",
            id="upload-of-no-size",
        ),
        pytest.param(
            _COOKIES, struct.pack("<Q", 1) + b"a=b", "cookies for question 1, which no script waits for", id="cookies"
        ),
        pytest.param(
            _COOKIE_STORE_COOKIES,
            struct.pack("<QI", 3, 0),
            "cookies for CookieStore question 3, which no script waits for",
            id="cookie-store-cookies",
        ),
        pytest.param(
            _COOKIE_STORE_STORED,
            struct.pack("<QB", 4, 1),
            "an answer for CookieStore question 4, which no script waits for",
            id="cookie-store-stored",
        ),
        pytest.param(
            _COOKIE_STORE_COOKIES,
            struct.pack("<QI", 3, 1),
            "cookies of a CookieStore that are not valid",
            id="cookie-store-missing-cookie",
        ),
        pytest.param(
            _COOKIE_STORE_STORED, struct.pack("<QB", 4, 2), "a CookieStore answer of 9 bytes", id="cookie-store-byte-2"
        ),
        pytest.param(
            _COOKIE_STORE_CHANGE,
            _DOCUMENT + struct.pack("<Q", 1) + b"\x01\x08\x00" + bytes(8) + bytes(16),
            "a change of cookies that is not valid",
            id="cookie-store-unknown-flag",
        ),
        pytest.param(
            _COOKIE_STORE_CHANGE,
            _cookie_store_change(0, b"a"),
            "a change of CookieStore subscription 0, which the Page has not made",
            id="cookie-store-change-of-no-subscription",
        ),
        pytest.param(
            _COOKIE_STORE_CHANGE,
            _cookie_store_change(1, b"a"),
            "a change of CookieStore subscription 1, which the Page has not made",
            id="cookie-store-change-of-a-subscription-not-made",
        ),
        pytest.param(
            _COOKIE_STORE_GET, struct.pack("<QB", 1, 1), "message type 19 only goes to a Session", id="cookie-store-get"
        ),
        pytest.param(
            _STORAGE_ENTRIES,
            struct.pack("<QB", 9, 1),
            "entries of storage area 9, which no script waits for",
            id="storage-entries",
        ),
        pytest.param(
            _STORAGE_KEY_CHANGED,
            struct.pack("<Q", 1) + bytes(16) + _sized(b"") + _sized(b"k"),
            "a storage event that is not valid",
            id="storage-event-without-value",
        ),
        pytest.param(
            _STORAGE_BIND, struct.pack("<QQBQ", 1, 1, 1, 1), "message type 27 only goes to a Session", id="storage-bind"
        ),
        pytest.param(_REQUEST, struct.pack("<QB", 1, 1) + b"x", "message type 8 only goes to a Session", id="request"),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIIIIB", 5, 0, 0, 0, 0, 0),
            "a permissions policy of request 5, which is not in progress",
            id="permissions-policy-of-no-request",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIIIIB", 5, 0, 0, 0, 1, 0),
            "a permissions policy that is not valid",
            id="permissions-policy-too-short",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIIII", 5, 0, 0, 0, 0),
            "a permissions policy that is not valid",
            id="permissions-policy-without-flags",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIIIIB", 5, 0, 0, 0, 0, 2),
            "a permissions policy with the unknown flags 2",
            id="permissions-policy-of-an-unknown-flag",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIBIIIIB", 5, 1, 2, 0, 0, 0, 0, 0),
            "a permissions policy that is not valid",
            id="permissions-policy-of-an-unknown-level",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIIIIB", 5, 0, 0, 0, 0, 0) + b"x",
            "a permissions policy that is not valid",
            id="permissions-policy-too-long",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIBI", 5, 1, 0, 1) + b"\xff" + struct.pack("<IIIB", 0, 0, 0, 0),
            "a permissions policy that is not valid",
            id="permissions-policy-of-a-message-not-utf-8",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIII", 5, 0, 1, 1) + b"\xff" + struct.pack("<IIIB", 0, 0, 0, 0),
            "a permissions policy that is not valid",
            id="permissions-policy-of-a-feature-not-utf-8",
        ),
        pytest.param(
            _PERMISSIONS_POLICY,
            struct.pack("<QIII", 5, 0, 1, 1) + b"a" + struct.pack("<II", 1, 1) + b"\xff" + struct.pack("<IIB", 0, 0, 0),
            "a permissions policy that is not valid",
            id="permissions-policy-of-a-token-not-utf-8",
        ),
        pytest.param(
            _ISOLATION,
            struct.pack("<QBBBB", 5, 1, 2, 3, 1),
            "a cross-origin isolation of request 5, which is not in progress",
            id="isolation-of-no-request",
        ),
        pytest.param(
            _ISOLATION,
            struct.pack("<QBBBB", 5, 4, 0, 0, 0),
            "an isolation of the unknown kind 4",
            id="isolation-of-unknown-kind",
        ),
        pytest.param(
            _ISOLATION,
            struct.pack("<QBBBB", 5, 0, 3, 0, 0),
            "an embedder policy of the unknown kind 3",
            id="embedder-policy-of-unknown-kind",
        ),
        pytest.param(
            _ISOLATION,
            struct.pack("<QBBBB", 5, 0, 0, 5, 0),
            "an opener policy of the unknown kind 5",
            id="opener-policy-of-unknown-kind",
        ),
        pytest.param(
            _ISOLATION,
            struct.pack("<QBBBB", 5, 0, 0, 2, 2),
            "an isolation with the unknown flags 2",
            id="isolation-with-unknown-flags",
        ),
        pytest.param(
            _ISOLATION, struct.pack("<QB", 5, 1), "a cross-origin isolation of 9 bytes", id="isolation-too-short"
        ),
        pytest.param(
            _ISOLATION,
            struct.pack("<QBB", 5, 1, 0),
            "a cross-origin isolation of 10 bytes",
            id="isolation-without-its-opener-policy",
        ),
        pytest.param(
            _AGENT_CLUSTER_REQUEST,
            _agent_cluster_request(5, _DOCUMENT_URL, 1),
            "an agent cluster request of request 5, which is not in progress",
            id="agent-cluster-request-of-no-request",
        ),
        *(
            pytest.param(
                _AGENT_CLUSTER_REQUEST,
                _agent_cluster_request(0, _DOCUMENT_URL, value),
                f"an agent cluster request of the unknown value {value}",
                id=f"agent-cluster-request-of-value-{value}",
            )
            for value in (3, 7, 8, 0x80)
        ),
        pytest.param(
            _AGENT_CLUSTER_REQUEST,
            struct.pack("<QB", 0, 1),
            "an agent cluster request that names no URL in UTF-8",
            id="agent-cluster-request-without-url",
        ),
        pytest.param(
            _AGENT_CLUSTER_REQUEST,
            struct.pack("<QB", 0, 1) + b"http://\xff/",
            "an agent cluster request that names no URL in UTF-8",
            id="agent-cluster-request-of-a-url-not-utf-8",
        ),
        *(
            pytest.param(
                _AGENT_CLUSTER_REQUEST,
                _agent_cluster_request(0, url, 1),
                "an agent cluster request of request 0 at a URL that is not valid",
                id=f"agent-cluster-request-at-{name}",
            )
            for name, url in (("an-invalid-url", "http://"), ("a-data-url", "data:text/html,x"), ("a-path", "/page"))
        ),
        pytest.param(
            _RESPONSE_STARTED,
            _started_with_digests(b"\x03"),
            "a response that does not hold what it says",
            id="three-digests",
        ),
        pytest.param(
            _RESPONSE_STARTED,
            _started_with_digests(b"\x01\x03" + bytes(32)),
            "a response that does not hold what it says",
            id="digest-of-unknown-algorithm",
        ),
        pytest.param(
            _RESPONSE_STARTED,
            _started_with_digests(b"\x01\x02" + bytes(32)),
            "a response that does not hold what it says",
            id="sha-512-digest-of-32-bytes",
        ),
        pytest.param(
            _RESPONSE_STARTED,
            _started_with_digests(b"\x02\x01" + bytes(32) + b"\x01" + bytes(32)),
            "a response that does not hold what it says",
            id="two-sha-256-digests",
        ),
        *(
            pytest.param(
                _RESPONSE_STARTED,
                _started_with_digests(b"\x00", sniffed),
                "a response whose sniffed type is not a type",
                id=f"sniffed-type-{name}",
            )
            for name, sniffed in (
                ("without-subtype", b"text"),
                ("in-upper-case", b"Text/HTML"),
                ("with-parameters", b"text/html; charset=utf-8"),
                ("of-two-slashes", b"text/html/x"),
                ("with-empty-subtype", b"text/"),
            )
        ),
        pytest.param(_RESPONSE_ENDED, _ended(0, 1), "the end of a response with the net error 1", id="positive-error"),
        pytest.param(
            _RESPONSE_ENDED, struct.pack("<Qi", 0, 0), "an end of a response of 12 bytes", id="end-without-totals"
        ),
        pytest.param(
            _RESPONSE_ENDED,
            _ended(0, 0, (-1, 0, 0)),
            "the end of a response that //net cannot give",
            id="negative-body-size",
        ),
        pytest.param(
            _RESPONSE_ENDED,
            _ended(0) + b"x" * (_BODY_WINDOW + 1),
            f"an end of a response with {_BODY_WINDOW + 1} bytes of its body",
            id="end-with-more-than-a-window",
        ),
        pytest.param(
            _LOCAL_NETWORK_PERMISSIONS,
            struct.pack("<QQ", 1, 0),
            "a report of local network permissions of 16 bytes",
            id="local-network-permissions-too-short",
        ),
        pytest.param(
            _LOCAL_NETWORK_PERMISSIONS,
            struct.pack("<QQB", 1, 0, 4),
            "a report of local network permissions with an unknown flag",
            id="local-network-permissions-of-an-unknown-flag",
        ),
        pytest.param(
            _LOCAL_NETWORK_PERMISSIONS,
            struct.pack("<QQB", 0, 0, 1),
            "a report of local network permissions for no context",
            id="local-network-permissions-of-no-context",
        ),
        pytest.param(
            _LOCAL_NETWORK_PERMISSIONS,
            struct.pack("<QQB", 1, 5, 1),
            "an answer to local network permissions question 5, which no script waits for",
            id="local-network-permissions-that-nothing-asked-for",
        ),
    ],
)
def test_a_page_refuses_what_a_session_should_not_send_of_its_requests(
    session: _Session, message_type: int, payload: bytes, why: str
) -> None:
    session.start()

    session.send(message_type, payload)

    assert session.refusal() == why


def test_permission_queries_settle_in_order_behind_those_that_the_session_answers(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    script = (
        b"window.log = []; const ask = (name) =>"
        b" navigator.permissions.query({name}).then((status) => log.push(name + ' ' + status.state));"
        b"Promise.all(['loopback-network', 'geolocation', 'local-network-access', 'midi'].map(ask)).then(() => 'all')"
    )

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    asked = [session.receive(), session.receive()]
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"log.join()")
    before = session.evaluated()
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, 0))
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 2, _LOOPBACK_NETWORK_REFUSED))
    settled = session.evaluated()
    session.send(_EVALUATE, struct.pack("<QQ", 3, 0) + b"log.join()")

    # Each question has a number of its own, and only the permissions of Local Network Access ask one.
    assert asked == [
        (_GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", number, _READS)) for number in (1, 2)
    ]
    assert before == (2, False, '""')
    assert settled == (1, False, '"all"')
    call, failed, log = session.evaluated()
    assert (call, failed) == (3, False)
    names, states = zip(*(entry.split(" ") for entry in json.loads(log).split(",")), strict=True)
    assert names == ("loopback-network", "geolocation", "local-network-access", "midi")
    # Each has the answer to its own question, whatever came behind it.
    assert states == ("prompt", "prompt", "denied", "prompt")
    assert session.close() == 0


def test_what_a_permission_query_left_runs_before_the_query_behind_it_settles(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    script = (
        b"window.log = []; const ask = (name) => navigator.permissions.query({name});"
        b" Promise.all([ask('loopback-network').then(() => log.push('first')).then(() => log.push('left')),"
        b" ask('geolocation').then(() => log.push('second'))]).then(() => log.join())"
    )

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    assert session.receive() == (_GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, _READS))
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, 0))

    assert session.evaluated() == (1, False, '"first,left,second"')
    assert session.close() == 0


def test_a_permission_status_hears_a_refusal_right_behind_the_answer_that_made_it(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    script = (
        b"navigator.permissions.query({name: 'loopback-network'}).then((status) => {"
        b" const first = status.state; return new Promise((done) => {"
        b" status.onchange = () => done(first + ', then ' + status.state); }); })"
    )

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    assert session.receive() == (_GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, _READS))
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, 0))
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 0, _LOOPBACK_NETWORK_REFUSED))

    assert session.evaluated() == (1, False, '"prompt, then denied"')
    assert session.close() == 0


@pytest.mark.parametrize("withheld", [False, True])
def test_a_permission_status_listens_as_the_document_that_its_window_has_once_it_is_made(
    session: _Session, withheld: bool
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    url = "https://www.example.test/frame"
    # The frame's initial about:blank gives its window to the document of its origin, and the answer comes after that.
    script = (
        f"const frame = document.createElement('iframe'); frame.src = '{url}';"
        " window.load = new Promise((done) => { frame.onload = done; }); document.body.append(frame);"
        " const { permissions } = frame.contentWindow.navigator;"
        " window.heard = permissions.query({name: 'loopback-network'}).then((status) => new Promise((done) => {"
        " const first = status.state; status.onchange = () => done(first + ', then ' + status.state); }));"
        " window.keeps = () => frame.contentWindow.navigator.permissions === permissions; 1"
    )

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.encode())
    said: dict[int, bytes] = {}
    while not {_REQUEST, _GET_LOCAL_NETWORK_PERMISSIONS, _EVALUATED} <= said.keys():
        message_type, payload = session.receive()
        said[message_type] = payload
    number = struct.unpack_from("<Q", said[_REQUEST], 8)[0]
    blank = struct.unpack_from("<Q", said[_GET_LOCAL_NETWORK_PERMISSIONS])[0]
    headers = "Permissions-Policy: loopback-network=()\n" if withheld else ""
    _respond(session, number, url, "text/html", headers=headers, navigation=True)
    _body(session, number, b"a frame")
    _end(session, number)
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"load.then(keeps)")
    assert _next(session, _EVALUATED) == struct.pack("<QB", 2, 0) + b"true"

    # The document that came asks too, as the other one's observer is none of its own.
    session.send(_LOCAL_NETWORK_PERMISSIONS, struct.pack("<QQB", blank, 1, 0))
    document, question, _ = struct.unpack("<QQB", _next(session, _GET_LOCAL_NETWORK_PERMISSIONS))
    session.send(_LOCAL_NETWORK_PERMISSIONS, struct.pack("<QQB", document, question, 0))
    if not withheld:
        session.send(_LOCAL_NETWORK_PERMISSIONS, struct.pack("<QQB", document, 0, _LOOPBACK_NETWORK_REFUSED))
    session.send(_EVALUATE, struct.pack("<QQ", 3, 0) + b"heard")

    assert (document != blank, question) == (True, 2)
    assert session.evaluated() == (3, False, '"prompt, then denied"')
    assert session.close() == 0


def test_a_permission_question_takes_one_answer_for_its_own_context(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    script = b"navigator.permissions.query({name: 'loopback-network'}).then((status) => (window.held = status).state)"

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    assert session.receive() == (_GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, _READS))
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, 0))
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, _BOTH_REFUSED))
    first = session.evaluated()
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"held.state")
    second = session.evaluated()
    session.send(_EVALUATE, struct.pack("<QQ", 3, 0) + script)
    assert session.receive() == (_GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 2, _READS))
    session.send(_LOCAL_NETWORK_PERMISSIONS, struct.pack("<QQB", 1000, 2, 0))

    assert (first, second) == ((1, False, '"prompt"'), (2, False, '"prompt"'))
    assert session.refusal() == "an answer to local network permissions question 2, which no script waits for"


def test_a_change_of_a_local_network_permission_fires_an_event_at_each_status_once(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    script = (
        b"window.log = []; (async () => {"
        b" for (const name of ['local-network', 'local-network-access', 'loopback-network', 'loopback-network']) {"
        b" const status = await navigator.permissions.query({name});"
        b" status.onchange = (e) => log.push([name, e.type, e.isTrusted, e.target === status, status.state].join(' '));"
        b" } return null; })()"
    )

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    for question in range(1, 5):
        assert session.receive() == (_GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", question, _READS))
        session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", question, 0))
    assert session.evaluated() == (1, False, "null")
    # A context that has gone hears nothing, and what a context knows already is no change.
    session.send(_LOCAL_NETWORK_PERMISSIONS, struct.pack("<QQB", 1, 0, _LOCAL_NETWORK_REFUSED))
    for flags in (_LOOPBACK_NETWORK_REFUSED, _LOOPBACK_NETWORK_REFUSED, _BOTH_REFUSED):
        session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 0, flags))

    # The permission that was refused changes before the one that stands for either.
    said = json.dumps(
        ",".join(
            f"{name} change true true denied"
            for name in ("loopback-network", "loopback-network", "local-network-access", "local-network")
        )
    )
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 2, 0)
        + b"new Promise((done) => { const wait = () => log.length < 4 ? setTimeout(wait, 5) : done(log.join());"
        b" wait(); })",
    )
    assert session.evaluated() == (2, False, said)
    assert session.close() == 0


def _asks_for(space: int) -> tuple[int, bytes]:
    return _GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 0, space)


@pytest.mark.parametrize(
    ("url", "name", "space", "address_space", "by_its_url"),
    [
        # The URL alone says where it leads, so the document asks as it starts.
        pytest.param(
            "https://127.0.0.1/a", "loopback-network", _ASKS_FOR_LOOPBACK_NETWORK, 1, True, id="loopback-address"
        ),
        pytest.param("https://printer.local/a", "local-network", _ASKS_FOR_LOCAL_NETWORK, 2, True, id="local-name"),
        # Only the connection says so.
        pytest.param("https://a.test/a", "loopback-network", _ASKS_FOR_LOOPBACK_NETWORK, 1, False, id="name"),
    ],
)
def test_a_refused_request_asks_for_its_permission_before_its_page_hears_of_the_failure(
    session: _Session, url: str, name: str, space: int, address_space: int, by_its_url: bool
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    # The handler asks at once, with no pause.
    script = (
        f"fetch({json.dumps(url)}, {{mode: 'no-cors'}}).catch(async (error) =>"
        f" error.message + ': ' + (await navigator.permissions.query({{name: {json.dumps(name)}}})).state)"
    )

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.encode())
    assert session.receive()[0] == _REQUEST
    if by_its_url:
        assert session.receive() == _asks_for(space)
    session.send(_ADDRESS_ERROR, struct.pack("<QBBB", 1, 3, address_space, 0))
    session.send(_RESPONSE_ENDED, _ended(1, -385))

    assert session.receive() == _asks_for(space)
    while (message := session.receive())[0] == _CONSOLE:
        assert b"has been blocked by CORS policy: Permission was denied" in message[1]
    assert message == (_GET_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, _READS))
    flag = _LOCAL_NETWORK_REFUSED if space == _ASKS_FOR_LOCAL_NETWORK else _LOOPBACK_NETWORK_REFUSED
    session.send(_LOCAL_NETWORK_PERMISSIONS, _DOCUMENT + struct.pack("<QB", 1, flag))
    assert session.evaluated() == (1, False, '"Failed to fetch: denied"')
    assert session.close() == 0


def test_a_deferred_request_asks_for_its_permission_once_it_is_sent(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"fetchLater('https://127.0.0.1/a', {activateAfter: 0}); 1")
    said = [session.receive() for _ in range(4)]

    assert sorted(message_type for message_type, _ in said) == sorted(
        [_REQUEST, _SEND_DEFERRED_REQUEST, _GET_LOCAL_NETWORK_PERMISSIONS, _EVALUATED]
    )
    asked = said.index(_asks_for(_ASKS_FOR_LOOPBACK_NETWORK))
    assert said[asked - 1][0] == _SEND_DEFERRED_REQUEST
    assert session.close() == 0


def test_a_request_that_its_mode_holds_to_its_own_origin_asks_for_no_permission(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    script = b"fetch('https://127.0.0.1/a', {mode: 'same-origin'}).catch((error) => error.message)"

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    assert session.receive()[0] == _REQUEST
    session.send(_RESPONSE_ENDED, _ended(1, -2))

    assert session.evaluated() == (1, False, '"Failed to fetch"')
    assert session.close() == 0


def test_a_request_to_the_documents_own_origin_or_of_no_secure_context_asks_for_no_permission(
    session: _Session,
) -> None:
    session.start()
    _loaded(session, "https://127.0.0.1/page")

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"fetch('/a').catch(() => {}); fetch('/b').catch(() => {}); 1")
    first, second = session.receive(), session.receive()
    # Error 1 is that of a client that is no secure context, which no permission would let through.
    session.send(_ADDRESS_ERROR, struct.pack("<QBBB", 1, 1, 1, 0))
    session.send(_RESPONSE_ENDED, _ended(1, -385))

    assert (first[0], second[0]) == (_REQUEST, _REQUEST)
    assert session.evaluated() == (1, False, "1")
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"2")
    assert session.evaluated() == (2, False, "2")
    assert session.close() == 0


_ISOLATION_OF_NAVIGATION = struct.pack("<QBBBB", 0, 0, 0, 0, 0)
_POLICY_OF_NAVIGATION = struct.pack("<QIIIIB", 0, 0, 0, 0, 0, 0)
_NOT_THE_FIRST_SAID = (
    "an agent cluster request of request 0, which is not a navigation whose response has yet to start and has said "
    "nothing yet"
)
_ISOLATION_OUT_OF_TURN = (
    "a cross-origin isolation of request 0, which is not a navigation whose response has yet to start, that the "
    "Session has not refused, after its agent cluster request"
)
_POLICY_OUT_OF_TURN = (
    "a permissions policy of request 0, which is not a navigation whose response has yet to start, that the Session "
    "has not refused, after its agent cluster request"
)


@pytest.mark.parametrize(
    ("before", "message_type", "payload", "why"),
    [
        pytest.param(
            [(_AGENT_CLUSTER_REQUEST, _agent_cluster_request(0, _DOCUMENT_URL))],
            _AGENT_CLUSTER_REQUEST,
            _agent_cluster_request(0, _DOCUMENT_URL),
            _NOT_THE_FIRST_SAID,
            id="second-agent-cluster-request",
        ),
        pytest.param(
            [
                (_AGENT_CLUSTER_REQUEST, _agent_cluster_request(0, _DOCUMENT_URL)),
                (_ISOLATION, _ISOLATION_OF_NAVIGATION),
            ],
            _AGENT_CLUSTER_REQUEST,
            _agent_cluster_request(0, _DOCUMENT_URL),
            _NOT_THE_FIRST_SAID,
            id="agent-cluster-request-after-isolation",
        ),
        pytest.param(
            [
                (_AGENT_CLUSTER_REQUEST, _agent_cluster_request(0, _DOCUMENT_URL)),
                (_PERMISSIONS_POLICY, _POLICY_OF_NAVIGATION),
            ],
            _AGENT_CLUSTER_REQUEST,
            _agent_cluster_request(0, _DOCUMENT_URL),
            _NOT_THE_FIRST_SAID,
            id="agent-cluster-request-after-permissions-policy",
        ),
        pytest.param([], _ISOLATION, _ISOLATION_OF_NAVIGATION, _ISOLATION_OUT_OF_TURN, id="isolation-before-it"),
        *(
            pytest.param(
                [(_AGENT_CLUSTER_REQUEST, _agent_cluster_request(0, _DOCUMENT_URL, value))],
                _ISOLATION,
                _ISOLATION_OF_NAVIGATION,
                _ISOLATION_OUT_OF_TURN,
                id=f"isolation-after-refusal-{value}",
            )
            for value in (4, 5, 6)
        ),
        pytest.param(
            [], _PERMISSIONS_POLICY, _POLICY_OF_NAVIGATION, _POLICY_OUT_OF_TURN, id="permissions-policy-before-it"
        ),
        pytest.param(
            [(_AGENT_CLUSTER_REQUEST, _agent_cluster_request(0, _DOCUMENT_URL, 6))],
            _PERMISSIONS_POLICY,
            _POLICY_OF_NAVIGATION,
            _POLICY_OUT_OF_TURN,
            id="permissions-policy-after-refusal",
        ),
    ],
)
def test_a_page_refuses_what_a_session_says_of_a_navigation_out_of_turn(
    session: _Session, before: list[tuple[int, bytes]], message_type: int, payload: bytes, why: str
) -> None:
    session.start()
    for said in before:
        session.send(*said)

    session.send(message_type, payload)

    assert session.refusal() == why


@pytest.mark.parametrize(
    ("value", "why"),
    [
        pytest.param(None, "a response of navigation 0 before its agent cluster request", id="before-it"),
        *(
            pytest.param(value, "a response of navigation 0, which the Session said it refused", id=f"refused-{value}")
            for value in (4, 5, 6)
        ),
    ],
)
def test_a_page_refuses_a_navigation_response_that_its_agent_cluster_request_does_not_let_come(
    session: _Session, value: int | None, why: str
) -> None:
    session.start()
    if value is not None:
        _ask_for_agent_cluster(session, 0, _DOCUMENT_URL, value)

    _respond(session, 0, _DOCUMENT_URL, "text/html", navigation=False)

    assert session.refusal() == why


def test_a_page_refuses_an_agent_cluster_request_after_the_response(session: _Session) -> None:
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html")

    session.send(_AGENT_CLUSTER_REQUEST, _agent_cluster_request(0, _DOCUMENT_URL))

    assert session.refusal() == _NOT_THE_FIRST_SAID


def test_a_page_refuses_an_agent_cluster_request_of_a_request_that_is_not_a_navigation(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"fetch('/a'); null")
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, "null")

    session.send(_AGENT_CLUSTER_REQUEST, _agent_cluster_request(1, "http://www.example.test/a"))

    assert session.refusal() == (
        "an agent cluster request of request 1, which is not a navigation whose response has yet to start and has "
        "said nothing yet"
    )


def test_a_page_refuses_a_response_at_another_url_than_its_agent_cluster_request(session: _Session) -> None:
    session.start()
    _ask_for_agent_cluster(session, 0, _DOCUMENT_URL, 2)

    _respond(session, 0, "http://other.example.test/page", "text/html", navigation=False)

    assert session.refusal() == "a response of navigation 0 at another URL than its agent cluster request's"


_TRAVERSAL_REQUEST = 280
_RESTORE = 283


def test_a_page_refuses_a_restore_after_an_agent_cluster_request(session: _Session) -> None:
    session.start()
    _loaded(session)
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"location.href = '/next'; 'set'")
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, '"set"')
    document = b"<title>Next</title>"
    _respond(session, 1, "http://www.example.test/next", "text/html", navigation=True)
    _body(session, 1, document)
    assert session.receive() == (_DOCUMENT_STORED, _DOCUMENT)
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, len(document)))
    _end(session, 1)
    assert session.receive() == (_LOADED, struct.pack("<Q", 3))
    # A traversal back to the document that the back/forward cache keeps, which the Session may restore, until it says
    # that a final response came.
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"history.back(); 'back'")
    while (message := session.receive())[0] != _TRAVERSAL_REQUEST:
        pass
    number, _record, stored = struct.unpack("<QQQ", message[1][8:32])
    assert stored == 2
    _ask_for_agent_cluster(session, number, _DOCUMENT_URL)

    session.send(_RESTORE, struct.pack("<Q", number))

    assert session.refusal() == (
        f"a restore of request {number}, which is no traversal to a document that the back/forward cache keeps"
    )


@pytest.mark.parametrize("value", [4, 5, 6])
def test_a_page_lets_go_of_a_navigation_that_the_session_refused_after_its_agent_cluster_request(
    session: _Session, value: int
) -> None:
    session.start()

    # The Session refused the response after Chrome would have picked the frame host for it, and ends the navigation
    # with the error, of which nothing comes.
    _ask_for_agent_cluster(session, 0, _DOCUMENT_URL, value)
    _end(session, 0, _ERR_BLOCKED_BY_RESPONSE)

    assert session.evaluate("document.URL") == (False, '"about:blank"')
    assert session.close() == 0


@pytest.mark.parametrize(("value", "line", "expected"), [(0, "?0", "true"), (1, "?0", "true"), (2, "?1", "false")])
def test_a_document_keys_its_agent_cluster_by_what_the_session_says_its_response_asked_for(
    session: _Session, value: int, line: str, expected: str
) -> None:
    session.start()

    # The Session reads Origin-Agent-Cluster, and the Page goes by what it says, not by the line, which here says
    # otherwise. A potentially trustworthy origin that asks for nothing is origin-keyed, as in Chrome.
    _respond(session, 0, _SECURE_URL, "text/html", headers=f"Origin-Agent-Cluster: {line}\n", agent_cluster=value)
    _body(session, 0, b"<link rel=icon href='data:,'><p>keyed")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)

    assert session.evaluate("originAgentCluster") == (False, expected)
    assert session.close() == 0


# A frame's document at an origin of the page's site, which tells the page its originAgentCluster.
_FRAME_ORIGIN = "https://a.example.test"
_TELLS_AGENT_CLUSTER = b"<script>parent.postMessage(originAgentCluster, '*')</script>"


def _run_for_request(session: _Session, call: int, script: str) -> int:
    """Run `script`, which starts a navigation, and return the navigation's number, once both have come."""
    session.send(_EVALUATE, struct.pack("<QQ", call, 0) + script.encode())
    number = None
    evaluated = False
    while number is None or not evaluated:
        message_type, payload = session.receive()
        if message_type == _REQUEST:
            assert number is None, payload
            (number,) = struct.unpack("<Q", payload[8:16])
        elif message_type == _EVALUATED:
            assert struct.unpack("<QB", payload[:9]) == (call, 0), payload
            evaluated = True
    return number


def _later_frame_s_agent_cluster(session: _Session, call: int, agent_cluster: int = 0) -> str:
    """Add a frame at _FRAME_ORIGIN whose response asks for nothing, or what the byte `agent_cluster` says, and return
    its originAgentCluster, as JSON."""
    number = _run_for_request(
        session,
        call,
        "addEventListener('message', (event) => { window.told = event.data; });"
        f"later = document.createElement('iframe'); later.src = '{_FRAME_ORIGIN}/later';"
        "document.body.append(later); 'added'",
    )
    _respond(session, number, f"{_FRAME_ORIGIN}/later", "text/html", navigation=True, agent_cluster=agent_cluster)
    _body(session, number, _TELLS_AGENT_CLUSTER)
    _end(session, number)
    session.send(
        _EVALUATE,
        struct.pack("<QQ", call + 1, 0)
        + b"new Promise((resolve) => { const tell = () => window.told === undefined ? setTimeout(tell, 10) : "
        b"resolve(window.told); tell(); })",
    )
    while (message := session.receive())[0] != _EVALUATED:
        pass
    assert struct.unpack("<QB", message[1][:9]) == (call + 1, 0), message
    return message[1][9:].decode()


def test_a_frame_s_response_fixes_its_agent_cluster_once_it_starts_whether_or_not_the_frame_is_there(
    session: _Session,
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    asking = _run_for_request(
        session,
        1,
        f"asking = document.createElement('iframe'); asking.src = '{_FRAME_ORIGIN}/asks';"
        "document.body.append(asking); 'added'",
    )
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"asking.remove(); 'removed'")
    assert _CANCEL in _types_until_evaluated(session, 2)

    # The Session had passed the response, which asks for ?0, before it heard that the frame went: Chrome's browser
    # picked its frame host, and its browsing instance keeps ?0 for the origin, so a later frame that asks for nothing
    # is site-keyed.
    _respond(session, asking, f"{_FRAME_ORIGIN}/asks", "text/html", navigation=True, agent_cluster=2)
    _end(session, asking, _ERR_ABORTED)

    assert _later_frame_s_agent_cluster(session, 3) == "false"
    assert session.close() == 0


def test_a_frame_s_response_that_waits_behind_a_traversal_fixes_its_agent_cluster_as_it_comes(
    session: _Session,
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    first, second = (
        _run_for_request(
            session,
            call,
            f"frame = document.createElement('iframe'); frame.src = '{_FRAME_ORIGIN}/{call}';"
            "document.body.append(frame); 'added'",
        )
        for call in (1, 2)
    )
    session.send(_EVALUATE, struct.pack("<QQ", 3, 0) + b"history.pushState(null, '', '#pushed')")
    assert _SAME_DOCUMENT_NAVIGATION in _types_until_evaluated(session, 3)
    # What comes during the synchronous request finds the traversal on its way through Chrome's browser. The first
    # response commits behind it, and the second, which the Session refused after Chrome's browser had picked its frame
    # host, has no document that could wait.
    session.send(
        _EVALUATE,
        struct.pack("<QQ", 4, 0)
        + b"history.back(); request = new XMLHttpRequest(); request.open('GET', '/', false); request.send(); 'back'",
    )
    while (message := session.receive())[0] != _REQUEST:
        pass
    (synchronous,) = struct.unpack("<Q", message[1][8:16])
    _respond(session, first, f"{_FRAME_ORIGIN}/1", "text/html", navigation=True, agent_cluster=2)
    _body(session, first, b"<title>First</title>")
    _ask_for_agent_cluster(session, second, f"{_FRAME_ORIGIN}/2", 5)
    _end(session, second, _ERR_BLOCKED_BY_RESPONSE)
    _respond(session, synchronous, "https://www.example.test/", "text/html")
    _end(session, synchronous)

    # The body that waits takes the Session's credit until the document has it.
    seen: list[int] = []
    while _CREDIT not in seen:
        seen.append(session.receive()[0])
    assert seen.index(_SAME_DOCUMENT_NAVIGATION) < seen.index(_CREDIT)
    _end(session, first)
    # The first asked for ?0 and the second for ?1, and the browsing instance keeps what came first.
    assert _later_frame_s_agent_cluster(session, 5) == "false"
    assert session.close() == 0


def test_a_frame_s_late_refusal_fixes_its_agent_cluster_in_its_old_page_s_browsing_instance(
    session: _Session,
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    asking = _run_for_request(
        session,
        1,
        f"asking = document.createElement('iframe'); asking.src = '{_FRAME_ORIGIN}/asks';"
        "document.body.append(asking); 'added'",
    )
    # A navigation of the page to another URL, which goes to another browsing instance, as Chrome swaps it.
    navigation = _run_for_request(session, 2, "location.href = '/next'; 'set'")
    document = b"<title>Next</title>"
    _respond(session, navigation, "https://www.example.test/next", "text/html", navigation=True)
    _body(session, navigation, document)
    _end(session, navigation)
    while session.receive()[0] != _LOADED:
        pass

    # The Session refused the old page's frame's response, which asks for ?0, after Chrome's browser picked its frame
    # host, before it heard that the frame went. That was in the old page's browsing instance, so a frame of the new
    # page that asks for nothing is origin-keyed, as the origin has asked.
    _ask_for_agent_cluster(session, asking, f"{_FRAME_ORIGIN}/asks", 6)
    _end(session, asking, _ERR_BLOCKED_BY_RESPONSE)

    assert _later_frame_s_agent_cluster(session, 3) == "true"
    assert session.close() == 0


@pytest.mark.parametrize(
    ("case", "counts"),
    [
        pytest.param("response-waits", True, id="response-waits"),
        pytest.param("redirected-to-the-origin", True, id="redirected-to-the-origin"),
        pytest.param("xml-response-waits-for-its-body", True, id="xml-response-waits-for-its-body"),
        pytest.param("redirected-away", False, id="redirected-away"),
        pytest.param("no-response-yet", False, id="no-response-yet"),
        pytest.param("ended-without-a-document", False, id="ended-without-a-document"),
    ],
)
def test_a_frame_s_navigation_counts_for_its_response_s_origin_from_its_agent_cluster_request_until_it_commits(
    session: _Session, case: str, counts: bool
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    start = "https://c.example.test/start" if case == "redirected-to-the-origin" else f"{_FRAME_ORIGIN}/start"
    waiting = _run_for_request(
        session,
        1,
        f"waiting = document.createElement('iframe'); waiting.src = '{start}'; document.body.append(waiting); 'added'",
    )
    final = "https://c.example.test/final" if case == "redirected-away" else f"{_FRAME_ORIGIN}/final"
    if case != "no-response-yet":
        _ask_for_agent_cluster(session, waiting, final)
    if case == "xml-response-waits-for-its-body":
        _respond(session, waiting, final, "text/xml", navigation=False)
    if case == "ended-without-a-document":
        _end(session, waiting, _ERR_ABORTED)

    # A later frame's response of _FRAME_ORIGIN asks for ?0, the origin's first request, and the walk of the frames
    # finds the waiting frame's navigation where its response at a URL of the origin has reached Chrome's browser and
    # has yet to commit, as NavigationRequest::HasCommittingOrigin() has it: the browsing instance keeps the default
    # for the origin, so the later frame is origin-keyed all the same. A navigation whose response has not come, is at
    # another origin, or made no document, does not count.
    assert _later_frame_s_agent_cluster(session, 2, agent_cluster=2) == json.dumps(counts)
    assert session.close() == 0


@pytest.mark.parametrize(
    ("script", "after", "counts"),
    [
        pytest.param("location.href = '{url}'", "", False, id="to-a-new-browsing-instance"),
        pytest.param("location.replace('{url}')", "", True, id="in-the-same-browsing-instance"),
        pytest.param(
            "location.href = '{url}'",
            "addEventListener('unload', () => {})",
            False,
            id="unload-listener-after-the-response-started",
        ),
    ],
)
def test_a_top_level_response_that_has_started_counts_in_the_browsing_instance_it_commits_in(
    session: _Session, script: str, after: str, counts: bool
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    url = f"{_FRAME_ORIGIN}/next"
    navigation = _run_for_request(session, 1, script.format(url=url) + "; 'set'")
    # The page's navigation has its response at _FRAME_ORIGIN, which asks for nothing and has started: an XML
    # document's, which waits for the first piece of its body, where Chrome's browser has picked its frame host, by the
    # page as it was then, whatever the page does after.
    _respond(session, navigation, url, "text/xml", navigation=True)
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + (after or "'nothing'").encode())
    _types_until_evaluated(session, 2)

    # A frame that the page adds asks for ?0, the origin's first request. The navigation counts in the browsing
    # instance of the frame host that Chrome picked: the page's own for one that replaces the entry, so the frame is
    # origin-keyed all the same, and a new one where the browser swaps proactively, so the frame is site-keyed.
    assert _later_frame_s_agent_cluster(session, 3, agent_cluster=2) == json.dumps(counts)
    assert session.close() == 0


def test_the_page_s_opening_navigation_counts_for_its_response_s_origin_until_it_commits(session: _Session) -> None:
    session.start()
    # The response of the navigation that opens the Page, which asks for nothing, has reached Chrome's browser at
    # _FRAME_ORIGIN, and waits there.
    _ask_for_agent_cluster(session, 0, f"{_FRAME_ORIGIN}/page")

    # A frame that a script of the initial about:blank adds asks for ?0, the origin's first request, which the
    # waiting navigation counts for, so the frame is origin-keyed all the same, and so is the document that the
    # navigation commits.
    assert _later_frame_s_agent_cluster(session, 1, agent_cluster=2) == "true"
    _respond(session, 0, f"{_FRAME_ORIGIN}/page", "text/html", navigation=False)
    _body(session, 0, b"<link rel=icon href='data:,'><p>opened")
    _end(session, 0)
    while session.receive()[0] != _LOADED:
        pass
    session.send(_EVALUATE, struct.pack("<QQ", 3, 0) + b"originAgentCluster")
    while (message := session.receive())[0] != _EVALUATED:
        pass
    assert message[1] == struct.pack("<QB", 3, 0) + b"true"
    assert session.close() == 0


_ERR_CONNECTION_REFUSED = -102
_ERR_INVALID_RESPONSE = -320


@pytest.mark.parametrize(
    ("opener_policy", "flags"),
    [pytest.param(2, 0, id="opener-policy"), pytest.param(0, 1, id="swap")],
)
def test_the_page_refuses_an_opener_policy_or_a_swap_for_a_frame_s_navigation(
    session: _Session, opener_policy: int, flags: int
) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    asking = _run_for_request(
        session,
        1,
        f"asking = document.createElement('iframe'); asking.src = '{_FRAME_ORIGIN}/asks';"
        "document.body.append(asking); 'added'",
    )
    _ask_for_agent_cluster(session, asking, f"{_FRAME_ORIGIN}/asks")

    # Only a top-level document has an opener policy, and only its window goes into a browsing context group of its
    # own.
    session.send(_ISOLATION, struct.pack("<QBBBB", asking, 0, 0, opener_policy, flags))
    assert session.refusal() == f"an opener policy of request {asking}, a frame's navigation"


def _add_failing_frame(session: _Session, call: int, url: str) -> int:
    """Add a frame at `url`, whose navigation the caller fails, and return the navigation's number."""
    return _run_for_request(
        session,
        call,
        f"failing = document.createElement('iframe'); failing.src = '{url}';"
        "failing.loaded = new Promise((resolve) => failing.addEventListener('load', resolve, { once: true }));"
        "document.body.append(failing); 'added'",
    )


def _wait_for_error_page(session: _Session, call: int) -> None:
    """Wait until the frame that _add_failing_frame() added has loaded its error page."""
    session.send(_EVALUATE, struct.pack("<QQ", call, 0) + b"failing.loaded.then(() => 'loaded')")
    _types_until_evaluated(session, call)


def test_a_frame_s_error_page_comes_of_the_url_that_its_parent_s_policy_upgraded(session: _Session) -> None:
    session.start()
    _respond(session, 0, _SECURE_URL, "text/html", headers="Content-Security-Policy: upgrade-insecure-requests\n")
    _body(session, 0, b"<link rel=icon href='data:,'><p>upgrades")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    failing = _add_failing_frame(session, 1, f"{_FRAME_ORIGIN.replace('https:', 'http:')}/fails")
    _end(session, failing, _ERR_CONNECTION_REFUSED)
    _wait_for_error_page(session, 2)

    # The page's policy upgraded the frame's navigation to https:, where it failed, so its error page's opaque origin
    # comes of the https: URL, as NavigationRequest::GetURL() has it, and the walk of the frames that a later frame's
    # request of that origin makes finds it: the later frame, which asks for ?0, is origin-keyed all the same.
    assert _later_frame_s_agent_cluster(session, 3, agent_cluster=2) == "true"
    assert session.close() == 0


def test_a_frame_s_error_page_comes_of_its_final_response_s_url(session: _Session) -> None:
    session.start()
    _loaded(session, _SECURE_URL)
    failing = _add_failing_frame(session, 1, "https://c.example.test/start")
    # A redirect took the navigation to _FRAME_ORIGIN, where its response was a download that failed, which the
    # Session refused after Chrome's browser picked the frame host.
    _ask_for_agent_cluster(session, failing, f"{_FRAME_ORIGIN}/final", 4)
    _end(session, failing, _ERR_INVALID_RESPONSE)
    _wait_for_error_page(session, 2)

    # The error page's opaque origin comes of the final response's URL, as NavigationRequest::GetURL() has it after
    # the redirect, so the walk finds it there: a later frame that asks for ?0 is origin-keyed all the same.
    assert _later_frame_s_agent_cluster(session, 3, agent_cluster=2) == "true"
    assert session.close() == 0


def _value_of(session: _Session, call: int, script: str) -> Any:
    """Return the value of `script`, which succeeds, as JSON gives it; the console messages and uncaught errors before
    it go to `reports`."""
    session.send(_EVALUATE, struct.pack("<QQ", call, 0) + script.encode())
    while (message := session.receive())[0] != _EVALUATED:
        if message[0] in {_CONSOLE, _UNCAUGHT_ERROR}:
            session.reports.append(message)
    assert struct.unpack("<QB", message[1][:9]) == (call, 0), message
    return json.loads(message[1][9:])


# DOMException's default message for a SecurityError.
_SECURITY_POLICY = "An attempt was made to break through the security policy of the user agent."
_READ_DOCUMENT = f"SecurityError: Failed to read a named property 'document' from 'Window': {_SECURITY_POLICY}"


def test_a_read_of_another_origin_s_frame_from_the_top_level_initial_about_blank_names_no_origin(
    session: _Session,
) -> None:
    session.start()
    # The first navigation's response was a 204, so the page keeps its initial about:blank, which Blink's
    # FrameLoader::Init() commits with an empty URL, which a top-level document does not take.
    _end(session, 0, _ERR_ABORTED)
    failing = _add_failing_frame(session, 1, f"{_FRAME_ORIGIN}/fails")
    _end(session, failing, _ERR_CONNECTION_REFUSED)
    _wait_for_error_page(session, 2)
    other = _run_for_request(
        session,
        3,
        "other = document.createElement('iframe'); other.src = 'https://b.example.test/other';"
        "other.loaded = new Promise((resolve) => other.addEventListener('load', resolve, { once: true }));"
        "document.body.append(other); 'added'",
    )
    _respond(session, other, "https://b.example.test/other", "text/html", navigation=True)
    _body(session, other, b"<p>other")
    _end(session, other)
    assert _value_of(session, 4, "other.loaded.then(() => 'loaded')") == "loaded"

    # A document whose window's Url() is null gets DOMException's default message, which names no origin, for an error
    # page and for another site's document alike, as DOMWindow::CrossDomainAccessErrorMessage() and its sanitized kin
    # give none, and the console has no more of it, caught or not. Its history state can take no URL, as its own is
    # null, and the message names none. Chrome for Testing 157 gave the same, twice alike.
    read = "(frame) => { try { frame.contentWindow.document; return 'read'; } catch (e) { return `${e.name}: ${e.message}`; } }"
    assert _value_of(session, 5, f"[location.href, document.URL, origin, ...[failing, other].map({read})]") == [
        "about:blank",
        "about:blank",
        "null",
        _READ_DOCUMENT,
        _READ_DOCUMENT,
    ]
    thrown = "new Promise((resolve) => setTimeout(() => { setTimeout(resolve, 50, 'thrown'); FRAME.contentWindow.document; }))"
    assert _value_of(session, 6, thrown.replace("FRAME", "failing")) == "thrown"
    assert _value_of(session, 7, thrown.replace("FRAME", "other")) == "thrown"
    assert session.reports == [(_UNCAUGHT_ERROR, f"Uncaught {_READ_DOCUMENT}".encode())] * 2
    replace = (
        "(args) => { try { history.replaceState(...args); return `replaced: ${location.href}`; }"
        " catch (e) { return `${e.name}: ${e.message}`; } }"
    )
    refused = (
        "SecurityError: Failed to execute 'replaceState' on 'History': A history state object with URL '{}' cannot"
    )
    assert _value_of(
        session, 8, f"[[null, ''], [null, '', 'about:blank'], [null, '', 'about:blank#x']].map({replace})"
    ) == [
        f"{refused.format(url)} be created in a document with origin 'null' and URL ''."
        for url in ("", "about:blank", "about:blank#x")
    ]

    # document.open() gives the document about:blank, as Document::SetURL() gives a URL that is empty, so that its
    # history state can take that.
    assert (
        _value_of(session, 9, f"document.open(); document.close(); ({replace})([null, ''])") == "replaced: about:blank"
    )
    assert session.close() == 0


# Mixed content that the Session found of a frame's navigation (native/page_messages.h).
_MIXED_CONTENT_FOUND = 324


def _mixed_content(
    document: int,
    navigation: int,
    flags: int = 0,
    mixed: int | None = None,
    *,
    committed: bytes | None = b"https://www.example.test/",
) -> bytes:
    """A message of mixed content for `document`, which document `mixed`, or its own, makes mixed content, of
    navigation `navigation`, with `flags`, an insecure URL, the same before redirects, no source location and
    `committed`, the URL that the browser last committed for the mixed document, unless None."""
    url = _sized(b"http://www.example.test/frame")
    return (
        struct.pack("<QQQB", document, document if mixed is None else mixed, navigation, flags)
        + url
        + url
        + _sized(b"")
        + (b"" if committed is None else _sized(committed))
        + bytes(8)
    )


@pytest.mark.parametrize(
    ("payload", "why"),
    [
        pytest.param(_mixed_content(2, 7)[:24], "a mixed content message of 24 bytes", id="short"),
        pytest.param(_mixed_content(2, 7, flags=4), "mixed content that does not hold what it says", id="unknown-flag"),
        pytest.param(_mixed_content(2, 7) + b"x", "mixed content that does not hold what it says", id="trailing-byte"),
        pytest.param(
            _mixed_content(2, 7, committed=None),
            "mixed content that does not hold what it says",
            id="no-committed-url",
        ),
        pytest.param(
            _mixed_content(2, 7, committed=b"not a url"),
            "mixed content of a page whose URL is not valid",
            id="invalid-committed-url",
        ),
        pytest.param(
            _mixed_content(2, 7, committed=b""),
            "mixed content of a page whose URL is not valid",
            id="empty-committed-url",
        ),
        pytest.param(
            _mixed_content(99, 7), "mixed content for document 99, which the Page never named", id="unknown-document"
        ),
        pytest.param(
            _mixed_content(2, 7),
            "mixed content for document 2, which document 2 does not make mixed content",
            id="of-the-top-level-document",
        ),
    ],
)
def test_a_page_refuses_mixed_content_that_no_navigation_of_its_frame_found(
    session: _Session, payload: bytes, why: str
) -> None:
    session.start()
    _loaded(session)

    session.send(_MIXED_CONTENT_FOUND, payload)

    assert session.refusal() == why


_IFRAME_KIND = 11


@pytest.mark.parametrize("case", ["let-go", "ended", "never-a-navigation", "of-its-own-document"])
def test_a_page_takes_mixed_content_of_a_frames_navigation_only_until_its_end(session: _Session, case: str) -> None:
    # A frame's navigation that a second one takes the place of, which the Page lets go of: mixed content of it is
    # dropped until its end comes, and refused after, as the Session sends it before the end, as is mixed content of a
    # number that was never the frame's navigation, or that the frame's own document makes mixed content.
    session.start()
    _loaded(session)
    numbers: list[int] = []
    cancelled: list[int] = []
    for call, script in enumerate(
        (
            "const f = document.createElement('iframe'); document.body.append(f); f.src = '/first'; 1",
            "f.src = '/second'; 2",
        ),
        start=1,
    ):
        session.send(_EVALUATE, struct.pack("<QQ", call, 0) + script.encode())
        # The frame's request, and the script's result, in either order.
        answered = False
        while len(numbers) < call or not answered:
            message_type, payload = session.receive()
            if message_type == _REQUEST and payload[16] == _IFRAME_KIND:
                numbers.append(struct.unpack_from("<Q", payload, 8)[0])
            elif message_type == _CANCEL:
                cancelled.append(struct.unpack("<Q", payload)[0])
            elif message_type == _EVALUATED:
                assert struct.unpack_from("<QB", payload) == (call, 0), payload
                answered = True
    assert cancelled == numbers[:1]
    # The frame's initial about:blank, whose parent is the page's document.
    frame = next(
        struct.unpack_from("<Q", document)[0]
        for document in session.documents
        if struct.unpack_from("<Q", document, 10)[0] == 2
    )
    if case == "ended":
        _end(session, numbers[0], _ERR_ABORTED)
    number = numbers[1] + 100 if case == "never-a-navigation" else numbers[0]

    session.send(
        _MIXED_CONTENT_FOUND, _mixed_content(frame, number, mixed=frame if case == "of-its-own-document" else 2)
    )

    if case == "let-go":
        assert session.evaluate("'alive'", call=3) == (False, '"alive"')
    elif case == "of-its-own-document":
        assert (
            session.refusal()
            == f"mixed content for document {frame}, which document {frame} does not make mixed content"
        )
    else:
        assert session.refusal() == (
            f"mixed content of request {number}, which is no open navigation of the frame of document {frame}"
        )


_ABOUT_BLANK_NAVIGATION = 72
_RECORDS_RELEASED = 281
# The kinds of type 72: a data: URL, the end of one that waited, a blob: URL, one that names no Blob, and a traversal.
_LOCAL_DATA_URL = 1
_LOCAL_ENDED = 2
_LOCAL_BLOB_URL = 3
_LOCAL_BLOB_URL_NOT_FOUND = 5
_LOCAL_TRAVERSAL = 7
_ABOUT_BLANK_SOURCE = 2
_DATA_URL_SOURCE = 5
_BLOB_SOURCE = 6
_ERROR_PAGE_SOURCE = 4


def _local_traversal(session: _Session) -> tuple[int, int, list[int]]:
    """Start the Page with a frame that goes to two data: URLs, then back to the first, a document that the Page made,
    and return the number of the traversal's type 72 of kind 7, the record that it names, and the kinds of the type 72
    messages before it."""
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.src = 'data:text/html,a';
        await wait(200);
        f.src = 'data:text/html,b';
        await wait(200);
        history.back();
        await wait(200);
        return history.length;
      })()
    """
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.encode())
    kinds: list[int] = []
    released: list[int] = []
    traversal: tuple[int, int] | None = None
    while True:
        message_type, payload = session.receive()
        if message_type == _RECORDS_RELEASED:
            released.extend(struct.unpack(f"<{len(payload) // 8}Q", payload))
        elif message_type == _ABOUT_BLANK_NAVIGATION:
            kind = payload[16]
            if kind == _LOCAL_TRAVERSAL:
                assert payload[17:21] == bytes(4)
                assert payload[21:-8] == b"data:text/html,a"
                traversal = (
                    struct.unpack_from("<Q", payload, len(payload) - 8)[0],
                    struct.unpack_from("<Q", payload, 8)[0],
                )
            else:
                kinds.append(kind)
        elif message_type == _EVALUATED:
            assert payload == struct.pack("<QB", 1, 0) + b"2", payload
            break
        else:
            # The frame's documents load too.
            assert message_type in {_CONSOLE, _KNOWN_GAP, _LOADED}, message_type
    assert traversal is not None
    # The Page lets go of the record of the frame's first document, whose entry the first data: URL took, and holds that
    # of the document that the traversal goes to.
    assert len(released) == 1, released
    assert traversal[1] not in released, released
    return *traversal, kinds


def _messages_until(
    session: _Session,
    call: int,
    script: str,
    done: Callable[[list[tuple[int, bytes]]], bool] = lambda _: True,
) -> tuple[str, list[tuple[int, bytes]]]:
    """Run `script` as `call`, and return its result as JSON once it has come and `done` holds of the messages that
    came meanwhile, but for the frames' loads and the records that the Page releases, with those messages."""
    session.send(_EVALUATE, struct.pack("<QQ", call, 0) + script.encode())
    seen: list[tuple[int, bytes]] = []
    result: str | None = None
    while result is None or not done(seen):
        message_type, payload = session.receive()
        if message_type == _EVALUATED:
            assert payload[:9] == struct.pack("<QB", call, 0), payload
            result = payload[9:].decode()
        elif message_type not in {_LOADED, _RECORDS_RELEASED, _CONSOLE}:
            seen.append((message_type, payload))
    return result, seen


def _local_navigation_kinds(messages: list[tuple[int, bytes]]) -> list[int]:
    """Return the kind of each type 72 among `messages`."""
    return [payload[16] for message_type, payload in messages if message_type == _ABOUT_BLANK_NAVIGATION]


def _data_url_documents(session: _Session) -> list[tuple[int, str]]:
    """Return the record of the navigation of each data: URL's document that the Page has told of, the document that
    started it, and its URL."""
    return [
        (struct.unpack_from("<Q", document, 18)[0], document[34:].decode())
        for document in session.documents
        if document[8] == _DATA_URL_SOURCE
    ]


@pytest.mark.parametrize("net_error", [0, _ERR_ABORTED])
def test_a_page_commits_a_frames_local_traversal_only_once_the_session_answers_it(
    session: _Session, net_error: int
) -> None:
    # The traversal to the entry of a data: URL's document waits for the Session's end of its number: net::OK commits
    # the document again, with the entry's record as what started it, and ERR_ABORTED, for a record that the Session
    # let go of, leaves the frame where it is, as the Page goes on.
    number, record, kinds = _local_traversal(session)
    assert kinds == [_LOCAL_DATA_URL, _LOCAL_DATA_URL]
    before = _data_url_documents(session)
    assert [url for _, url in before] == ["data:text/html,a", "data:text/html,b"]

    _end(session, number, net_error)

    result, _ = _messages_until(session, 2, "new Promise((resolve) => setTimeout(() => resolve(history.length), 300))")
    assert result == "2"
    after = _data_url_documents(session)[len(before) :]
    assert after == ([(record, "data:text/html,a")] if net_error == 0 else [])


@pytest.mark.parametrize(
    ("answer", "why"),
    [
        pytest.param("started", "a response of local traversal {number}", id="response"),
        pytest.param("failed", "an end of local traversal {number} with net error -2", id="failed"),
        pytest.param("redirect", "a redirect of request {number}, which follows none", id="redirect"),
        pytest.param("another-number", "the end of request {other}, which is not in progress", id="another-number"),
    ],
)
def test_a_page_takes_only_an_end_of_net_ok_or_err_aborted_for_a_local_traversal(
    session: _Session, answer: str, why: str
) -> None:
    # The Session answers a local traversal with an end alone, and a net::OK end with no response is one for no other
    # number.
    number, _, _ = _local_traversal(session)

    if answer == "started":
        _respond(session, number, "data:text/html,a", "text/html", navigation=False)
    elif answer == "failed":
        _end(session, number, -2)
    elif answer == "redirect":
        session.send(_REDIRECT, struct.pack("<QB", number, 0) + b"https://a.test/")
    else:
        _end(session, number + 1, 0)

    assert session.refusal() == why.format(number=number, other=number + 1)


def test_a_page_sends_no_local_traversal_for_a_blob_url_revoked_since(session: _Session) -> None:
    # The Page resolves a blob: URL as its frame's traversal starts, as Chrome's browser does: one revoked since fails
    # at once as a navigation to it does, with type 72 of kind 5 that the frame's document starts with no policies, as
    # the traversal takes nothing of an initiator, and the frame commits Chrome's error page in the entry, with no
    # traversal for the Session to answer, so the data: URL's entry is still the next one.
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        const url = URL.createObjectURL(new Blob(['<p>b'], {type: 'text/html'}));
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.src = url;
        await wait(200);
        f.src = 'data:text/html,b';
        await wait(200);
        URL.revokeObjectURL(url);
        history.back();
        await wait(300);
        const length = history.length;
        history.forward();
        await wait(300);
        return length;
      })()
    """
    result, seen = _messages_until(session, 1, script)

    assert result == "2"
    assert _local_navigation_kinds(seen) == [
        _LOCAL_BLOB_URL,
        _LOCAL_DATA_URL,
        _LOCAL_BLOB_URL_NOT_FOUND,
        _LOCAL_TRAVERSAL,
    ]
    local_navigations = [payload for message_type, payload in seen if message_type == _ABOUT_BLANK_NAVIGATION]
    not_found = local_navigations[2]
    assert not_found[8:16] == not_found[:8]
    assert not_found[17:21] == bytes(4)
    assert session.documents[-1][8] == _ERROR_PAGE_SOURCE
    # The traversal forward from the error page goes to the data: URL's entry, which the error page did not prune.
    assert local_navigations[3][21:-8] == b"data:text/html,b"


def test_a_page_moves_the_history_to_the_entry_that_a_frame_is_at_already(session: _Session) -> None:
    # The traversal back to the entry that document.open() and replaceState() moved to the parent's URL goes nowhere,
    # and the history moves there while the frame stays at data:,z. The traversal forward to data:,z, the entry that the
    # frame is at already, commits nothing and moves the history there, as Chrome's controller does a redundant
    # traversal's, so the next one back goes nowhere again, and never on to data:,start, whose kind 7 would follow.
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.src = 'data:text/html,start';
        await wait(200);
        f.src = 'about:blank';
        await wait(200);
        f.contentDocument.open();
        f.contentDocument.close();
        f.contentWindow.history.replaceState(null, '', f.contentWindow.location.href + '#r');
        f.contentWindow.location.href = 'data:text/html,z';
        await wait(200);
        for (const delta of [-1, 1, -1]) {
          history.go(delta);
          await wait(200);
        }
        return history.length;
      })()
    """
    result, seen = _messages_until(session, 1, script)

    assert result == "3"
    assert _LOCAL_TRAVERSAL not in _local_navigation_kinds(seen)
    assert _TRAVERSAL_REQUEST not in [message_type for message_type, _ in seen]
    # The frame keeps the data: URL's document, the last that the Page told of.
    assert session.documents[-1][34:] == b"data:text/html,z"


def test_a_page_sends_no_traversal_request_for_an_entry_of_a_document_that_it_made(session: _Session) -> None:
    # An about:blank that document.open() gave the opener's URL, whose fragment then made an entry of that URL: the
    # Session has no request of the document to repeat, so the frame's traversal to that entry goes nowhere, with no
    # type 280, and no kind 7, which an entry takes only where its document may take each of its entries' URLs within
    # itself, a Known Gap where Chrome's browser loads the URL from the network.
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.src = 'about:blank';
        await wait(200);
        f.contentDocument.open();
        f.contentDocument.close();
        f.contentWindow.location.hash = 'x';
        await wait(200);
        f.src = 'data:text/html,b';
        await wait(200);
        history.back();
        await wait(300);
        return history.length;
      })()
    """
    result, seen = _messages_until(session, 1, script)

    assert _TRAVERSAL_REQUEST not in [message_type for message_type, _ in seen]
    assert _LOCAL_TRAVERSAL not in _local_navigation_kinds(seen)
    assert result == "3"
    # The frame keeps the data: URL's document, the last that the Page told of.
    assert session.documents[-1][8] == _DATA_URL_SOURCE
    assert session.documents[-1][34:] == b"data:text/html,b"


@pytest.mark.parametrize(
    "opened",
    [
        pytest.param("'about:blank'", id="about-blank"),
        pytest.param("URL.createObjectURL(new Blob(['<p>a'], {type: 'text/html'}))", id="another-blob"),
    ],
)
def test_a_page_sends_no_local_traversal_for_an_entry_that_document_open_moved_to_another_url(
    session: _Session, opened: str
) -> None:
    # An about:blank, or a blob: URL's document, that its parent, a document of another blob: URL, opened takes the
    # parent's URL, and a fragment then makes an entry of it. The Session keeps the record of the document's own URL,
    # so the frame's traversal to that entry goes nowhere, a Known Gap where Chrome's browser loads the URL. It sends
    # no kind 7, as the document that one made again from that record would be at the record's URL, not the entry's.
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        const inner = `
          const i = document.createElement('iframe');
          document.body.append(i);
          i.src = 'data:text/html,a';
          setTimeout(() => {
            i.src = OPENED;
            setTimeout(() => {
              i.contentDocument.open();
              i.contentDocument.close();
              i.contentWindow.location.hash = 'x';
              setTimeout(() => {
                i.src = 'data:text/html,b';
                setTimeout(() => history.back(), 200);
              }, 200);
            }, 200);
          }, 200);
        `;
        const html = '<body><script>' + inner + '</scr' + 'ipt>';
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.src = URL.createObjectURL(new Blob([html], {type: 'text/html'}));
        await wait(1500);
        return history.length;
      })()
    """
    result, seen = _messages_until(session, 1, script.replace("OPENED", opened))

    assert _LOCAL_TRAVERSAL not in _local_navigation_kinds(seen)
    assert _TRAVERSAL_REQUEST not in [message_type for message_type, _ in seen]
    assert result == "4"
    # The frame keeps the data: URL's document, the last that the Page told of.
    assert session.documents[-1][34:] == b"data:text/html,b"


def _same_document_urls(messages: list[tuple[int, bytes]]) -> list[bytes]:
    """Return the URL of each same-document navigation (type 71) among `messages`."""
    return [payload[8:] for message_type, payload in messages if message_type == _SAME_DOCUMENT_NAVIGATION]


def test_a_page_traverses_to_the_own_entry_of_a_document_that_document_open_moved_and_on_within_it(
    session: _Session,
) -> None:
    # A blob: URL's document that its parent, a document of another blob: URL, opened takes the parent's URL, and a
    # fragment makes an entry of it. A traversal back to the document's own entry makes it again from its record, with
    # that entry's document sequence number, and the library lets it take the URL that document.open() gave the
    # document before, so a traversal from there on to the parent's URL stays within it, as in Chrome.
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        const inner = `
          const i = document.createElement('iframe');
          document.body.append(i);
          i.src = 'data:text/html,a';
          setTimeout(() => {
            i.src = URL.createObjectURL(new Blob(['<p>a'], {type: 'text/html'}));
            setTimeout(() => {
              i.contentDocument.open();
              i.contentDocument.close();
              i.contentWindow.location.hash = 'x';
              setTimeout(() => {
                i.src = 'data:text/html,b';
                setTimeout(() => history.go(-2), 200);
              }, 200);
            }, 200);
          }, 200);
        `;
        const html = '<body><script>' + inner + '</scr' + 'ipt>';
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.src = URL.createObjectURL(new Blob([html], {type: 'text/html'}));
        await wait(1500);
        return history.length;
      })()
    """
    result, seen = _messages_until(session, 1, script, lambda seen: _LOCAL_TRAVERSAL in _local_navigation_kinds(seen))
    assert result == "4"
    (traversal,) = [
        payload
        for message_type, payload in seen
        if message_type == _ABOUT_BLANK_NAVIGATION and payload[16] == _LOCAL_TRAVERSAL
    ]
    blob_url = traversal[21:-8]
    assert blob_url.startswith(b"blob:"), blob_url

    _end(session, struct.unpack_from("<Q", traversal, len(traversal) - 8)[0])
    result, seen = _messages_until(
        session, 2, "new Promise((resolve) => setTimeout(() => { history.forward(); setTimeout(resolve, 300); }, 300))"
    )

    assert _TRAVERSAL_REQUEST not in [message_type for message_type, _ in seen]
    # The forward moves the document made again within itself, to the parent's URL at the fragment.
    (moved,) = _same_document_urls(seen)
    assert moved.startswith(b"blob:"), moved
    assert moved.endswith(b"#x"), moved
    assert not moved.startswith(blob_url), moved
    # The frame keeps the blob: URL's document that the traversal made again.
    assert session.documents[-1][8] == _BLOB_SOURCE
    assert session.documents[-1][34:] == blob_url


def test_a_page_does_not_traverse_to_a_srcdoc_whose_document_document_open_moved(session: _Session) -> None:
    # A srcdoc that its parent opened takes the parent's URL, and a fragment makes an entry of it. A traversal back to
    # the srcdoc's own entry would load it again with that entry's document sequence number, and a traversal from
    # there to the parent's URL would stay within it, at a URL that the library refuses for it, where Chrome's browser
    # moves the document there: both go nowhere, a Known Gap.
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.srcdoc = '<p>a';
        await wait(200);
        f.contentDocument.open();
        f.contentDocument.close();
        f.contentWindow.location.hash = 'x';
        await wait(200);
        f.contentWindow.location.href = 'data:text/html,b';
        await wait(200);
        history.go(-2);
        await wait(300);
        history.forward();
        await wait(300);
        return history.length;
      })()
    """
    result, seen = _messages_until(session, 1, script)

    assert result == "3"
    assert _same_document_urls(seen) == [f"{_DOCUMENT_URL}#x".encode()]
    # The frame keeps the data: URL's document, the last that the Page told of.
    assert session.documents[-1][8] == _DATA_URL_SOURCE
    assert session.documents[-1][34:] == b"data:text/html,b"


def test_a_page_traverses_locally_to_an_entry_whose_query_a_data_url_s_document_changed(session: _Session) -> None:
    # A data: URL's document, whose origin is opaque, may change its URL's query as well as its fragment with the
    # history API, and a traversal to such an entry makes the document again, as Chrome's browser does.
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        window.f = document.createElement('iframe');
        document.body.append(f);
        f.src = "data:text/html,<script>history.pushState(null,'',location.href+'%3Fq')</scr" + "ipt>";
        await wait(200);
        f.src = 'data:text/html,b';
        await wait(200);
        history.back();
        await wait(200);
        return history.length;
      })()
    """
    result, seen = _messages_until(session, 1, script, lambda seen: _LOCAL_TRAVERSAL in _local_navigation_kinds(seen))

    assert result == "3"
    (traversal,) = [
        payload
        for message_type, payload in seen
        if message_type == _ABOUT_BLANK_NAVIGATION and payload[16] == _LOCAL_TRAVERSAL
    ]
    assert traversal[21:-8].endswith(b"%3Fq')</script>?q")


def test_a_page_lets_a_local_traversal_go_with_its_frame(session: _Session) -> None:
    # As an HTTP traversal: a frame that goes while its traversal waits for the Session's answer cancels the number and
    # ends the local navigation that the Session took for it, and the end that comes late goes nowhere. The page's own
    # navigations of the frame meanwhile are ignored, as Chrome's browser ignores them while a traversal runs.
    number, _, _ = _local_traversal(session)
    before = _data_url_documents(session)

    def let_go(messages: list[tuple[int, bytes]]) -> bool:
        return (_CANCEL, struct.pack("<Q", number)) in messages and bool(_local_navigation_kinds(messages))

    _, seen = _messages_until(session, 2, "f.src = 'data:text/html,c'; f.remove(); 2", let_go)
    # The end of what the Session took for the traversal, and no other local navigation.
    assert _local_navigation_kinds(seen) == [_LOCAL_ENDED]
    _end(session, number, 0)

    result, _ = _messages_until(session, 3, "new Promise((resolve) => setTimeout(() => resolve('alive'), 300))")
    assert result == '"alive"'
    assert _data_url_documents(session) == before


def test_a_page_lets_go_of_the_record_of_a_frames_first_document_as_its_frame_goes(session: _Session) -> None:
    # The library keeps a record of each frame's first document, which the Page holds while the frame shows it or an
    # entry names it. A script that removes frame f takes it from the current entry, and the Page lets the record go
    # once the task ends, or before the library makes another frame's, as frame g's here, so that the records of frames
    # that are gone take no place in the bound. The release that pushState() makes after it lets go of nothing more.
    session.start()
    _loaded(session)
    script = (
        "const f = document.createElement('iframe'); document.body.append(f); f.remove();"
        " const g = document.createElement('iframe'); document.body.append(g);"
        " history.pushState(null, '', '#next'); 1"
    )
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.encode())
    released: list[int] = []
    same_document_urls: list[bytes] = []
    documents_before_release = 0
    evaluated = False
    while not (evaluated and released):
        message_type, payload = session.receive()
        if message_type == _RECORDS_RELEASED:
            released.extend(struct.unpack(f"<{len(payload) // 8}Q", payload))
            documents_before_release = len(session.documents)
        elif message_type == _EVALUATED:
            assert struct.unpack_from("<QB", payload) == (1, 0), payload
            evaluated = True
        elif message_type == _SAME_DOCUMENT_NAVIGATION:
            same_document_urls.append(payload[8:])
        else:
            assert message_type in {_CONSOLE, _KNOWN_GAP, _LOADED, _CONTEXT_GONE}, message_type
    assert same_document_urls == [f"{_DOCUMENT_URL}#next".encode()]
    first_documents = [
        (index, struct.unpack_from("<Q", document)[0])
        for index, document in enumerate(session.documents)
        if document[8] == 0 and struct.unpack_from("<Q", document, 10)[0] != 0
    ]
    assert len(first_documents) == 2
    (_, f), (g_index, _) = first_documents
    assert released == [f]
    assert g_index >= documents_before_release


def _local_traversal_numbers(messages: list[tuple[int, bytes]]) -> list[tuple[str, int]]:
    """Return the URL and the number of each type 72 of kind 7 among `messages`."""
    return [
        (payload[21:-8].decode(), struct.unpack_from("<Q", payload, len(payload) - 8)[0])
        for message_type, payload in messages
        if message_type == _ABOUT_BLANK_NAVIGATION and payload[16] == _LOCAL_TRAVERSAL
    ]


def _about_blank_documents(session: _Session) -> int:
    """Return how many about:blank documents that a navigation committed the Page has told of."""
    return sum(document[8] == _ABOUT_BLANK_SOURCE for document in session.documents)


def test_a_newer_traversal_leaves_a_frames_waiting_about_blank_traversal_that_it_does_not_navigate(
    session: _Session,
) -> None:
    # Frame f goes back to its about:blank and frame g to its first data: URL, both waiting for the Session's answer,
    # when a newer traversal, one entry forward from the one that they go to, leaves f where it is and sends g to that
    # URL again. An entry of the top-level document's, which it made and went back from, lets that offset through. As
    # an HTTP traversal that waits, and as Chrome's controller takes the place of g's request alone
    # (FrameTreeNode::TakeNavigationRequest()), g's number is cancelled, while f's goes on: its about:blank commits
    # once the Session answers and moves the history to the entry of f's traversal, before g's commit moves it to the
    # newer one, so going forward from there sends f to its data: URL again, as f's entry there differs from the
    # about:blank that f shows (tests/test_page_history.py).
    session.start()
    _loaded(session)
    script = """
      (async () => {
        const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
        window.f = document.createElement('iframe');
        window.g = document.createElement('iframe');
        document.body.append(f, g);
        f.src = 'data:text/html,f0';
        g.src = 'data:text/html,g0';
        await wait(200);
        f.src = 'about:blank';
        await wait(200);
        f.src = 'data:text/html,f2';
        await wait(200);
        g.src = 'data:text/html,g1';
        await wait(200);
        history.pushState(null, '');
        history.back();
        await wait(200);
        history.go(-2);
        await wait(200);
        return history.length;
      })()
    """
    result, seen = _messages_until(session, 1, script)
    assert result == "5"
    first = dict(_local_traversal_numbers(seen))
    assert list(first) == ["about:blank", "data:text/html,g0"]
    blank_documents = _about_blank_documents(session)

    def g_goes_again(messages: list[tuple[int, bytes]]) -> bool:
        return any(url == "data:text/html,g0" for url, _ in _local_traversal_numbers(messages))

    _, seen = _messages_until(session, 2, "history.go(1); 2", g_goes_again)
    assert (_CANCEL, struct.pack("<Q", first["about:blank"])) not in seen
    assert (_CANCEL, struct.pack("<Q", first["data:text/html,g0"])) in seen
    assert _local_navigation_kinds(seen) == [_LOCAL_ENDED, _LOCAL_TRAVERSAL]
    [(_, again)] = _local_traversal_numbers(seen)

    _end(session, first["about:blank"], 0)
    _end(session, again, 0)
    result, _ = _messages_until(session, 3, "new Promise((resolve) => setTimeout(() => resolve(history.length), 300))")
    assert result == "5"
    assert _about_blank_documents(session) == blank_documents + 1

    _, seen = _messages_until(
        session, 4, "history.forward(); 4", lambda messages: len(_local_traversal_numbers(messages)) >= 2
    )
    assert sorted(url for url, _ in _local_traversal_numbers(seen)) == ["data:text/html,f2", "data:text/html,g1"]


def _next(session: _Session, message_type: int) -> bytes:
    """Return the payload of the next message of `message_type`, passing over others but console messages, which go to
    `reports`."""
    while True:
        received, payload = session.receive()
        if received == message_type and (message_type != _REQUEST or payload[16] == _IFRAME_KIND):
            return payload
        if received == _CONSOLE:
            session.reports.append((received, payload))


def _frames_request_and_result(session: _Session, call: int, script: str) -> int:
    """Evaluate `script` as `call`, which starts a frame's request, and return the request's number, whether it comes
    before the result or after it."""
    session.send(_EVALUATE, struct.pack("<QQ", call, 0) + script.encode())
    number = None
    answered = False
    while number is None or not answered:
        message_type, payload = session.receive()
        if message_type == _REQUEST and payload[16] == _IFRAME_KIND:
            number = struct.unpack_from("<Q", payload, 8)[0]
        elif message_type == _CONSOLE:
            session.reports.append((message_type, payload))
        elif message_type == _EVALUATED:
            assert struct.unpack_from("<QB", payload) == (call, 0), payload
            answered = True
    return number


def test_a_page_names_an_opaque_mixed_page_of_another_process_by_no_url(session: _Session) -> None:
    # Where an http: page's sandboxed frame of HTTPS makes its own frame's navigation mixed content, and that frame is of
    # another site, so of another process, Chrome's browser names the sandboxed frame's document by its origin's URL,
    # which Origin::GetURL() makes empty for an opaque origin. The page asked the browser for that navigation, which
    # the console names a resource.
    session.start()
    _loaded(session)
    middle_request = _frames_request_and_result(
        session,
        1,
        "const f = document.createElement('iframe'); f.sandbox = 'allow-scripts';"
        " f.src = 'https://www.example.test/frame'; document.body.append(f); 1",
    )
    _respond(session, middle_request, "https://www.example.test/frame", "text/html", navigation=True)
    _body(session, middle_request, b"<iframe src='https://elsewhere.test/inner'></iframe>")
    inner_request = struct.unpack_from("<Q", _next(session, _REQUEST), 8)[0]
    _end(session, middle_request)
    _respond(session, inner_request, "https://elsewhere.test/inner", "text/html", navigation=True)
    _body(session, inner_request, b"<p>inner</p>")
    _end(session, inner_request)
    # The inner frame loads first, as its parent's load waits for it.
    (inner,) = struct.unpack("<Q", _next(session, _LOADED))
    (middle,) = struct.unpack("<Q", _next(session, _LOADED))
    navigation = _frames_request_and_result(
        session, 2, "frames[0][0].location.href = 'http://www.example.test/frame'; 2"
    )

    session.send(
        _MIXED_CONTENT_FOUND,
        _mixed_content(inner, navigation, mixed=middle, committed=b"https://www.example.test/frame"),
    )

    assert session.evaluate("'heard'", call=3) == (False, '"heard"')
    assert (
        _CONSOLE,
        b"\x05Mixed Content: The page at '' was loaded over HTTPS, but requested an insecure resource"
        b" 'http://www.example.test/frame'. This request has been blocked; the content must be served over HTTPS.",
    ) in session.reports


def test_a_page_refuses_parts_of_a_storage_event_before_another_message(session: _Session) -> None:
    session.start()

    session.send(_STORAGE_PART, b"part")
    session.send(_COOKIES, struct.pack("<Q", 1) + b"a=b")

    assert session.refusal() == "parts of a storage event before a message that is not one"


def test_a_page_refuses_parts_larger_than_any_storage_event(session: _Session) -> None:
    session.start()

    # 48 MiB, where the largest event that a change to an area makes is about 20 MiB.
    for _ in range(3):
        session.send(_STORAGE_PART, bytes(_MAX_PAYLOAD_SIZE))

    assert session.refusal() == "parts of a storage event larger than any"


@pytest.mark.parametrize(
    "timing",
    [
        pytest.param(_timing(times=(-1,) + (0,) * 9), id="negative-time"),
        pytest.param(_timing(flags=(2, 0, 0, 0, 0, 0)), id="flag-of-two"),
        pytest.param(_timing(received_bytes=-1), id="negative-bytes"),
        pytest.param(_timing(redirect_count=21), id="more-redirects-than-net-follows"),
        pytest.param(_timing(ends=(0, -5, 0)), id="negative-redirect-end"),
        pytest.param(_timing(async_revalidation_requested=2), id="revalidation-flag-of-two"),
    ],
)
def test_a_page_refuses_a_response_whose_timing_net_cannot_give(session: _Session, timing: bytes) -> None:
    session.start()

    _respond(session, 0, _DOCUMENT_URL, "text/html", timing=timing)

    assert session.refusal() == "a response whose timing //net cannot give"


@pytest.mark.parametrize(
    "timing",
    [
        pytest.param(_timing(padding=1), id="of-a-response-that-is-not-opaque"),
        pytest.param(_timing(flags=(0, 0, 0, 0, 0, 1), padding=-1), id="negative"),
        pytest.param(_timing(flags=(0, 0, 0, 0, 0, 1), padding=14431 * 1024), id="past-chromes-range"),
    ],
)
def test_a_page_refuses_a_response_whose_padding_it_cannot_have(session: _Session, timing: bytes) -> None:
    session.start()

    _respond(session, 0, _DOCUMENT_URL, "text/html", timing=timing)

    assert session.refusal() == "a response whose padding it cannot have"


def test_a_page_refuses_a_response_both_cors_and_opaque(session: _Session) -> None:
    session.start()

    _respond(session, 0, _DOCUMENT_URL, "text/html", cors=True, timing=_timing(flags=(0, 0, 0, 0, 0, 1)))

    assert session.refusal() == "a response whose timing //net cannot give"


def test_a_document_whose_last_hop_was_a_post_loads(session: _Session) -> None:
    # No form's POST began the navigation, so its entry keeps no body to send again, and the document loads as any
    # other.
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html", timing=_timing(posted=1))
    _body(session, 0, b"<p>posted</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)

    assert session.receive() == (_LOADED, _DOCUMENT)
    assert session.evaluate("document.body.innerHTML") == (False, '"<p>posted</p>"')


def test_a_page_refuses_a_response_whose_post_flag_is_not_a_flag(session: _Session) -> None:
    session.start()

    _respond(session, 0, _DOCUMENT_URL, "text/html", timing=_timing(posted=2))

    assert session.refusal() == "a response that does not hold what it says"


def test_a_document_of_a_session_runs_in_a_context_of_its_own_and_ends_waiting_calls(session: _Session) -> None:
    session.start()
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"window.before = 1; new Promise(() => {})")
    _respond(session, 0, _DOCUMENT_URL, "text/html")

    # The document's response replaces the context, as a navigation does.
    assert session.evaluated() == (1, True, "Execution context was destroyed.")
    _body(session, 0, b"<p>new</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    assert session.evaluate("[typeof before, document.body.innerHTML]") == (False, '["undefined","<p>new</p>"]')


def test_notification_permission_is_denied_where_the_document_is_not_a_secure_context(session: _Session) -> None:
    # The document's URL is not potentially trustworthy. Chrome 157 gave the same for a page at that URL, which a
    # resolver rule sent to a local server: "denied" without a prompt, and the deprecated callback before the promise.
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, b"<p>insecure</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    script = """(async () => {
        const seen = [isSecureContext, Notification.permission];
        const answer = Notification.requestPermission((permission) => seen.push("callback " + permission));
        seen.push("returned");
        seen.push("resolved " + await answer);
        return seen;
    })()"""

    assert session.evaluate(script) == (False, '[false,"denied","returned","callback denied","resolved denied"]')


def test_permissions_are_denied_where_the_document_is_not_a_secure_context(session: _Session) -> None:
    # Chrome 157 gave the same at that URL: every permission context is restricted to secure origins, but the storage
    # access grant's, which turns "denied" into "prompt". Storage is not exposed, and geolocation fails at once.
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, b"<p>insecure</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    names = [
        "accelerometer",
        "background-fetch",
        "background-sync",
        "camera",
        "captured-surface-control",
        "clipboard-read",
        "clipboard-write",
        "display-capture",
        "geolocation",
        "gyroscope",
        "idle-detection",
        "keyboard-lock",
        "local-fonts",
        "local-network",
        "local-network-access",
        "loopback-network",
        "magnetometer",
        "microphone",
        "midi",
        "notifications",
        "payment-handler",
        "periodic-background-sync",
        "persistent-storage",
        "pointer-lock",
        "screen-wake-lock",
        "storage-access",
        "window-management",
    ]
    script = f"""(async () => {{
        const states = {{}};
        for (const name of {json.dumps(names)}) {{
            const status = await navigator.permissions.query({{name}});
            states[name] = status.state + "/" + status.name;
        }}
        const geolocation = await new Promise((resolve) => navigator.geolocation.getCurrentPosition(
            () => resolve("position"), (error) => resolve(error.code + " " + error.message)));
        return [JSON.stringify(states), await document.hasStorageAccess(), typeof navigator.storage,
            navigator.getGamepads().length, geolocation];
    }})()"""

    assert session.evaluate(script) == (
        False,
        json.dumps(
            [
                '{"accelerometer":"denied/sensors","background-fetch":"denied/background_fetch","background-sync":"denied/background_sync","camera":"denied/video_capture","captured-surface-control":"denied/captured-surface-control","clipboard-read":"denied/clipboard_read","clipboard-write":"denied/clipboard_write","display-capture":"denied/display_capture","geolocation":"denied/geolocation","gyroscope":"denied/sensors","idle-detection":"denied/idle_detection","keyboard-lock":"denied/keyboard-lock","local-fonts":"denied/local_fonts","local-network":"denied/local-network","local-network-access":"denied/local-network-access","loopback-network":"denied/loopback-network","magnetometer":"denied/sensors","microphone":"denied/audio_capture","midi":"denied/midi","notifications":"denied/notifications","payment-handler":"denied/payment_handler","periodic-background-sync":"denied/periodic_background_sync","persistent-storage":"denied/durable_storage","pointer-lock":"denied/pointer-lock","screen-wake-lock":"denied/screen_wake_lock","storage-access":"prompt/storage-access","window-management":"denied/window-management"}',
                False,
                "undefined",
                8,
                "1 Only secure origins are allowed (see: https://goo.gl/Y0ZkNV).",
            ],
            separators=(",", ":"),
        ),
    )


@pytest.mark.parametrize("host", ["127.0.0.1", "www.example.test"])
def test_a_documents_feature_policy_allows_what_chromes_allows(session: _Session, host: str) -> None:
    # Chrome 157 gave the same at http://HOST:8722/, from a new profile, whose seed deprecates nothing yet: a feature
    # whose default allowlist is * is the "*" one's, one whose default is 'self' the document's origin's, an unknown
    # feature nobody's, and a URL that does not parse has an opaque origin, which has none.
    origin = f"http://{host}:8722"
    session.start()
    _respond(session, 0, f"{origin}/", "text/html")
    _body(session, 0, b"<p>policy</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)
    script = """(() => {
        const p = document.featurePolicy;
        return [[p.allowsFeature("camera"), p.allowsFeature("autoplay"), p.allowsFeature("unknown"),
            p.allowsFeature("camera", "https://other.example"), p.allowsFeature("autoplay", "https://other.example"),
            p.allowsFeature("camera", location.origin), p.allowsFeature("unload"), p.allowsFeature("camera", "not a url")],
            ["camera", "autoplay", "unknown", "unload", "fullscreen", "payment"].map((f) => p.getAllowlistForFeature(f))];
    })()"""

    assert session.evaluate(script) == (
        False,
        json.dumps(
            [
                [True, True, False, False, False, True, True, False],
                [[origin], [origin], [], ["*"], [origin], [origin]],
            ],
            separators=(",", ":"),
        ),
    )


def _load_policy_page(session: _Session, url: str) -> None:
    _respond(session, 0, url, "text/html")
    _body(session, 0, b"<p>policy</p>")
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)


_UNLOAD_SCRIPT = """(() => {
    const p = document.featurePolicy;
    return [p.features().includes("unload"), p.allowedFeatures().includes("unload"), p.allowsFeature("unload"),
        p.getAllowlistForFeature("unload")];
})()"""
_UNLOAD_KEPT = json.dumps([True, True, True, ["*"]], separators=(",", ":"))
_UNLOAD_DEPRECATED = json.dumps([True, False, False, []], separators=(",", ":"))


@pytest.mark.parametrize(
    ("unload", "deprecated"),
    [
        ({"enabled": False, "allow_list": None, "by_bucket": None}, False),
        # Neither an allow list nor buckets: every page.
        ({"enabled": True, "allow_list": None, "by_bucket": None}, True),
        ({"enabled": True, "allow_list": ["a.test", "www.example.test"], "by_bucket": None}, True),
        ({"enabled": True, "allow_list": ["a.test"], "by_bucket": None}, False),
        # An empty allow list covers every host.
        ({"enabled": True, "allow_list": [], "by_bucket": None}, True),
        # A host off the allow list is in the buckets' share.
        ({"enabled": True, "allow_list": ["a.test"], "by_bucket": {"percent": 100, "bucket": None}}, True),
        ({"enabled": True, "allow_list": None, "by_bucket": {"percent": 0, "bucket": 1}}, False),
        # IsIncludedInGradualRollout() with base::PersistentHash(): www.example.test is in half of the hosts of bucket 1,
        # and not of bucket 0.
        ({"enabled": True, "allow_list": None, "by_bucket": {"percent": 50, "bucket": 1}}, True),
        ({"enabled": True, "allow_list": None, "by_bucket": {"percent": 50, "bucket": 0}}, False),
        # Without a bucket the Persona is in no share.
        ({"enabled": True, "allow_list": None, "by_bucket": {"percent": 50, "bucket": None}}, False),
    ],
    ids=str,
)
def test_the_seed_takes_unload_out_of_the_policy_of_the_pages_it_covers(
    session: _Session, unload: dict[str, object], deprecated: bool
) -> None:
    # GetPermissionsPolicyFeatureList(): the default allowlist of unload is none for a covered page, so no origin has
    # it, but it is still one of the features.
    session.start(_with_features(deprecated_unload=unload))
    _load_policy_page(session, "http://www.example.test:8722/")

    assert session.evaluate(_UNLOAD_SCRIPT) == (False, _UNLOAD_DEPRECATED if deprecated else _UNLOAD_KEPT)


@pytest.mark.parametrize(
    ("unload", "deprecated"),
    [({"enabled": True, "allow_list": ["www.example.test"], "by_bucket": None}, True), ({"enabled": False}, False)],
    ids=str,
)
def test_the_seed_takes_unload_out_of_the_policy_of_a_covered_pages_frames(
    session: _Session, unload: dict[str, object], deprecated: bool
) -> None:
    session.start(_with_features(deprecated_unload={"allow_list": None, "by_bucket": None, **unload}))
    _load_policy_page(session, "http://www.example.test:8722/")
    # The listeners of the frame's window, of its nodes and of an EventTarget of its, which the page's methods add.
    script = """((allow) => {
      const frame = document.createElement('iframe');
      frame.allow = allow;
      document.documentElement.append(frame);
      const {contentWindow, contentDocument, featurePolicy} = frame;
      const listens = (target) => {
        let ran = false;
        EventTarget.prototype.addEventListener.call(target, 'unload', () => { ran = true; });
        target.dispatchEvent(new Event('unload'));
        return ran;
      };
      contentWindow.onunload = () => {};
      return [featurePolicy.allowsFeature('unload'), contentDocument.featurePolicy.allowsFeature('unload'), contentWindow.onunload !== null,
        listens(new contentWindow.EventTarget()), listens(contentDocument), listens(contentDocument.createElement('p'))];
    })"""

    assert json.loads(session.evaluate(f"{script}('')")[1]) == [not deprecated] * 6
    assert json.loads(session.evaluate(f"{script}(`unload 'none'`)", call=2)[1]) == [False] * 6


@pytest.mark.parametrize(
    ("unload", "deprecated"),
    [
        ({"enabled": True, "allow_list": None, "by_bucket": None}, True),
        # Either list limits it to pages of http and https.
        ({"enabled": True, "allow_list": [], "by_bucket": None}, False),
        ({"enabled": True, "allow_list": None, "by_bucket": {"percent": 100, "bucket": 0}}, False),
    ],
    ids=str,
)
def test_unload_stays_on_a_page_that_is_not_http_where_the_seed_limits_it(
    session: _Session, unload: dict[str, object], deprecated: bool
) -> None:
    session.start(_with_features(deprecated_unload=unload))

    assert session.evaluate(_UNLOAD_SCRIPT) == (False, _UNLOAD_DEPRECATED if deprecated else _UNLOAD_KEPT)


def test_a_page_of_the_engine_releases_persona_lists_the_features_of_its_baselines(session: _Session) -> None:
    # What the Persona's Page turns off, TopicsAPI among them, and its seed, which deprecates unload on every host.
    persona = load_persona(ENGINE_RELEASE_PERSONA)
    session.start({**_DEFAULT_START, "features": persona.page_features.to_option()})
    _load_policy_page(session, "http://www.example.test:8722/")
    page = BASELINES_DIRECTORY / persona.release / "script" / "page.json"
    values = json.loads(page.read_text(encoding="utf-8"))["values"]

    assert session.evaluate("[document.featurePolicy.features(), document.featurePolicy.allowedFeatures()]") == (
        False,
        json.dumps(
            [
                values["document.featurePolicy.features()"]["value"],
                values["document.featurePolicy.allowedFeatures()"]["value"],
            ],
            separators=(",", ":"),
        ),
    )


_FILE_SYSTEM_SCRIPT = """new Promise((resolve) => {
    const order = [];
    webkitRequestFileSystem(TEMPORARY, 1024, (fs) => {
        const root = fs.root;
        resolve([order.concat("callback").join(), fs.name, Object.prototype.toString.call(fs), root === fs.root,
            root.filesystem === fs, root.isDirectory, root.isFile, root.name, root.fullPath, root.toURL()]);
    });
    order.push("returned");
})"""


@pytest.mark.parametrize("host", ["127.0.0.1", "www.example.test"])
def test_webkit_request_file_system_gives_the_file_system_of_the_origin(session: _Session, host: str) -> None:
    # Chrome 157 gave the same name, root and URL at http://HOST:8722/, from a new profile, on a secure page and
    # elsewhere: Chrome's identifier of the origin, and its root URL of a temporary file system.
    session.start()
    _load_policy_page(session, f"http://{host}:8722/")

    assert session.evaluate(_FILE_SYSTEM_SCRIPT) == (
        False,
        json.dumps(
            [
                "returned,callback",
                f"http_{host}_8722:Temporary",
                "[object DOMFileSystem]",
                True,
                True,
                True,
                False,
                "",
                "/",
                f"filesystem:http://{host}:8722/temporary/",
            ],
            separators=(",", ":"),
        ),
    )


def test_webkit_request_file_system_names_a_persistent_one_and_refuses_another_type(session: _Session) -> None:
    # As Chrome 157 gave at http://127.0.0.1:8722/. A port that is the scheme's default is 0 in the name, as
    # storage::GetIdentifierFromOrigin() writes it.
    session.start()
    _load_policy_page(session, "https://www.example.test/")
    script = """Promise.all([
        new Promise((resolve) => webkitRequestFileSystem(PERSISTENT, 0, (fs) => resolve(fs.name))),
        new Promise((resolve) => webkitRequestFileSystem(7, 0, () => resolve("opened"),
            (error) => resolve(error.name + " " + error.message))),
        new Promise((resolve) => webkitRequestFileSystem(0, 0, {handleEvent(fs) { resolve(this.tag + fs.name); },
            tag: "object "})),
    ])"""

    assert session.evaluate(script) == (
        False,
        json.dumps(
            [
                "https_www.example.test_0:Persistent",
                "InvalidModificationError The object can not be modified in this way.",
                "object https_www.example.test_0:Temporary",
            ],
            separators=(",", ":"),
        ),
    )


def test_a_presentation_availability_outlives_its_request_until_its_promise_settles(session: _Session) -> None:
    # Blink's resolver holds what it resolves with, so a page that keeps only the promise still gets the availability.
    session.start(_with_features(v8_flags=["--expose-gc"]))
    _loaded(session, _SECURE_URL)
    script = """new Promise((resolve) => {
        const promise = new PresentationRequest("https://a.test/").getAvailability();
        gc();
        promise.then((availability) => resolve(String(availability) + " " + availability.value));
    })"""

    assert session.evaluate(script) == (False, json.dumps("[object PresentationAvailability] false"))


def test_webkit_request_file_system_refuses_an_opaque_origin(session: _Session) -> None:
    # SecurityOrigin::CanAccessFileSystem(): about:blank, which the Page starts with, has an opaque origin.
    session.start()
    script = """new Promise((resolve) => webkitRequestFileSystem(0, 0, () => resolve("opened"),
        (error) => resolve(error.name + ": " + error.message)))"""

    assert session.evaluate(script) == (
        False,
        json.dumps(
            "SecurityError: It was determined that certain files are unsafe for access within a Web application, or"
            " that too many calls are being made on file resources."
        ),
    )


_CREDENTIALS_CASES = Path(__file__).parent / "credentials_cases.js"
_CREDENTIALS_AS_CHROME = Path(__file__).parent / "data" / "credentials_cases.json"


@pytest.mark.parametrize("host", ["127.0.0.1", "localhost"])
def test_credentials_get_gives_what_chrome_gives(session: _Session, host: str) -> None:
    # tests/credentials_cases.js, in order, on a secure page on an IP address, which WebAuthn refuses, and on a domain,
    # where a WebAuthn request waits in the browser's one slot: what Chrome 157 gave from a new profile.
    session.start()
    _load_policy_page(session, f"http://{host}:8722/")

    threw, value = session.evaluate(_CREDENTIALS_CASES.read_text())

    assert not threw, value
    assert json.loads(json.loads(value)) == json.loads(_CREDENTIALS_AS_CHROME.read_text())[host]


def test_an_abort_cancels_the_webauthn_request_that_the_browser_holds(session: _Session) -> None:
    # AuthenticatorCommonImpl::Cancel() drops whichever request the browser holds: the one that waits rejects with
    # ABORT_ERROR's exception, and the one whose signal aborted, which the browser refused as a second request, with its
    # reason. A FedCM request has a pipe of its own, which its abort goes through.
    session.start()
    _load_policy_page(session, "http://localhost:8722/")
    script = """(async () => {
        const settled = (p) => p.then(String, (e) => String(e));
        const challenge = {challenge: new Uint8Array(1)};
        const held = settled(navigator.credentials.get({publicKey: challenge}));
        const controller = new AbortController();
        const second = settled(navigator.credentials.get({publicKey: challenge, signal: controller.signal}));
        controller.abort("stop");
        const fedcm = new AbortController();
        const identity = settled(navigator.credentials.get({identity: {providers: [
            {configURL: "https://idp.test/config.json", clientId: "x"}]}, signal: fedcm.signal}));
        fedcm.abort("leave");
        return [await held, await second, await identity];
    })()"""

    assert session.evaluate(script) == (
        False,
        json.dumps(["AbortError: Request has been aborted.", "stop", "leave"], separators=(",", ":")),
    )


def test_credential_requests_that_have_their_answer_go(session: _Session) -> None:
    # Blink's ScopedAbortState takes a request's algorithm off its signal once the browser has answered, so a signal
    # that outlives its requests, such as a page's one controller, holds none of them, nor their promises. WebOTP's
    # timer holds none either: a request that a later one cancels, or that an abort ends, goes before it fires.
    session.start(_with_features(v8_flags=["--expose-gc"]))
    _load_policy_page(session, "http://127.0.0.1:8722/")
    script = """(async () => {
        const controller = new AbortController();
        const refused = async () => {
            const promise = navigator.credentials.get({publicKey: {challenge: new Uint8Array(1)},
                signal: controller.signal});
            const ref = new WeakRef(promise);
            await promise.catch(() => {});
            return ref;
        };
        const otp = async () => {
            const cancelled = navigator.credentials.get({otp: {transport: ["sms"]}});
            const otpController = new AbortController();
            const aborted = navigator.credentials.get({otp: {transport: ["sms"]}, signal: otpController.signal});
            otpController.abort();
            const refs = [new WeakRef(cancelled), new WeakRef(aborted)];
            await Promise.allSettled([cancelled, aborted]);
            return refs;
        };
        const refs = [new WeakRef({}), await refused(), await refused(), await refused(), ...await otp()];
        for (let i = 0; i < 2; i++) {
            await new Promise((resolve) => setTimeout(resolve, 0));
            gc();
        }
        return [refs.map((ref) => ref.deref() === undefined), controller.signal.aborted];
    })()"""

    assert session.evaluate(script) == (False, json.dumps([[True] * 6, False], separators=(",", ":")))


# The Cache API's messages, of native/cache_storage_messages.h: a call goes after the document's ID, and an answer alone.
_CACHE_STORAGE = 40
_CACHE_STORAGE_ANSWER = 41
_CACHE_OPEN = 1
_CACHE_BATCH = 9
_CACHE_BODY_PART = 10
_CACHE_OPENED = 1
_CACHE_BATCH_DONE = 6
_CACHE_BODY_WANTED = 7
_CACHE_BODY_RELEASED = 11
_CACHE_ERROR_STORAGE = 2
_CACHE_ERROR_QUOTA_EXCEEDED = 4


def _cache_call(session: _Session, op: int) -> bytes:
    """Return the next Cache API call of the document, which must be of operation `op`, after its operation."""
    message_type, payload = session.receive()
    assert message_type == _CACHE_STORAGE, payload
    assert payload[:9] == _DOCUMENT + bytes([op]), payload[:9]
    return payload[9:]


def _put_body_released(session: _Session, body: int) -> None:
    session.send(_CACHE_STORAGE_ANSWER, struct.pack("<BQ", _CACHE_BODY_RELEASED, body))


def _put_body_wanted(session: _Session, body: int, most: int) -> None:
    session.send(_CACHE_STORAGE_ANSWER, struct.pack("<BQI", _CACHE_BODY_WANTED, body, most))


def _batch_done(session: _Session, question: int, error: int) -> None:
    session.send(_CACHE_STORAGE_ANSWER, struct.pack("<BQB?", _CACHE_BATCH_DONE, question, error, False))


def _open_cache(session: _Session, call: int) -> None:
    """Open cache c of the document, as window.c, which the Session numbers 1."""
    session.send(_EVALUATE, struct.pack("<QQ", call, 0) + b"caches.open('c').then((c) => { window.c = c; return 1; })")
    (question,) = struct.unpack_from("<Q", _cache_call(session, _CACHE_OPEN))
    session.send(_CACHE_STORAGE_ANSWER, struct.pack("<BQBQ", _CACHE_OPENED, question, 0, 1))
    assert session.evaluated() == (call, False, "1")


def _put_batch(session: _Session, size: int) -> tuple[int, int]:
    """Return the question of the document's next batch, of one put, and the number of its body of `size` bytes."""
    batch = _cache_call(session, _CACHE_BATCH)
    (question,) = struct.unpack_from("<Q", batch)
    # The response's body comes last, its size and then its number.
    body_size, body = struct.unpack_from("<QQ", batch, len(batch) - 16)
    assert body_size == size
    return question, body


def test_a_page_keeps_a_put_body_until_the_session_releases_it(session: _Session) -> None:
    # Chrome's batch answers at its first error while its other puts go on, each holding its blob, so the Session
    # releases each put's body as its put ends, and asks for it until then, though the batch has answered.
    session.start()
    _loaded(session, _SECURE_URL)
    _open_cache(session, 1)

    session.send(
        _EVALUATE,
        struct.pack("<QQ", 2, 0)
        + b"c.put('/a', new Response('abcd')).then(() => 'put', (e) => `${e.name}: ${e.message}`)",
    )
    question, body = _put_batch(session, 4)
    # A part of the body, then the batch's answer, then the rest of the body, which the Page still holds.
    _put_body_wanted(session, body, 2)
    assert _cache_call(session, _CACHE_BODY_PART) == struct.pack("<Q", body) + b"ab"
    _batch_done(session, question, _CACHE_ERROR_STORAGE)
    assert session.evaluated() == (
        2,
        False,
        json.dumps("UnknownError: Failed to execute 'put' on 'Cache': Unexpected internal error."),
    )
    _put_body_wanted(session, body, 1024 * 1024)
    assert _cache_call(session, _CACHE_BODY_PART) == struct.pack("<Q", body) + b"cd"

    # Once released, the body has gone: a second release of it, as for other answers that come again, and a request
    # for it go unheard.
    _put_body_released(session, body)
    _put_body_released(session, body)
    _put_body_wanted(session, body, 1)
    assert _nothing_comes(session)
    assert session.evaluate("1 + 1", call=3) == (False, "2")

    # A body may go with no request for it, as when its quota refuses its batch before its put runs.
    session.send(
        _EVALUATE, struct.pack("<QQ", 4, 0) + b"c.put('/b', new Response('ef')).then(() => 'put', (e) => e.name)"
    )
    question, body = _put_batch(session, 2)
    _put_body_released(session, body)
    _batch_done(session, question, _CACHE_ERROR_QUOTA_EXCEEDED)
    assert session.evaluated() == (4, False, '"QuotaExceededError"')
    _put_body_wanted(session, body, 1)
    assert _nothing_comes(session)
    assert session.evaluate("1 + 1", call=5) == (False, "2")

    # A body that the Page never numbered is a refusal.
    _put_body_released(session, body + 1)
    assert session.refusal() == f"a release of Cache put body {body + 1}, which no put holds"


@pytest.mark.parametrize("case", ["never-sent", "document-gone"])
def test_a_release_of_a_body_that_the_page_no_longer_holds_goes_unheard(session: _Session, case: str) -> None:
    # The Page lets a put's body go itself when its call never goes, being too large for a frame, or when its document
    # goes: a release or a request of it that the Session sent goes unheard.
    session.start()
    _loaded(session, _SECURE_URL)
    _open_cache(session, 1)
    if case == "never-sent":
        # Its header lines take the call past a frame, though its body has the Page's first number.
        assert session.evaluate(
            "c.put('/a', new Response('abcd', {headers: {'X-Large': 'x'.repeat(1 << 24)}}))"
            ".then(() => 'put', (e) => e.name)",
            call=2,
        ) == (False, '"AbortError"')
        body = 1
    else:
        session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"c.put('/a', new Response('abcd')); 1")
        batch = None
        evaluated = False
        while batch is None or not evaluated:
            message_type, payload = session.receive()
            if message_type == _CACHE_STORAGE:
                assert payload[:9] == _DOCUMENT + bytes([_CACHE_BATCH]), payload[:9]
                batch = payload[9:]
            elif message_type == _EVALUATED:
                assert struct.unpack("<QB", payload[:9]) == (2, 0), payload
                evaluated = True
        (body,) = struct.unpack_from("<Q", batch, len(batch) - 8)
        # A navigation that replaces the entry, so that the back/forward cache does not keep the document.
        navigation = _run_for_request(session, 3, "location.replace('/next'); 'set'")
        _respond(session, navigation, "https://www.example.test/next", "text/html", navigation=True)
        _body(session, navigation, b"<link rel=icon href='data:,'><title>Next</title>")
        _end(session, navigation)
        while session.receive()[0] != _LOADED:
            pass

    _put_body_released(session, body)
    _put_body_wanted(session, body, 1)
    assert session.evaluate("1 + 1", call=4) == (False, "2")
    # The first body above it is still a refusal.
    _put_body_released(session, body + 1)
    assert session.refusal() == f"a release of Cache put body {body + 1}, which no put holds"


def test_a_page_hears_a_put_body_release_while_the_back_forward_cache_keeps_its_document(session: _Session) -> None:
    # Chrome's browser reads a put's blob and lets it go whatever its frame does, so the Page answers a request for a
    # body of a document that the back/forward cache keeps, and hears its release, before any restore.
    session.start()
    _loaded(session, _SECURE_URL)
    _open_cache(session, 1)
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + b"c.put('/a', new Response('abcd')); 1")
    batch = None
    evaluated = False
    while batch is None or not evaluated:
        message_type, payload = session.receive()
        if message_type == _CACHE_STORAGE:
            assert payload[:9] == _DOCUMENT + bytes([_CACHE_BATCH]), payload[:9]
            batch = payload[9:]
        elif message_type == _EVALUATED:
            assert struct.unpack("<QB", payload[:9]) == (2, 0), payload
            evaluated = True
    (body,) = struct.unpack_from("<Q", batch, len(batch) - 8)
    navigation = _run_for_request(session, 3, "location.href = '/next'; 'set'")
    _respond(session, navigation, "https://www.example.test/next", "text/html", navigation=True)
    _body(session, navigation, b"<link rel=icon href='data:,'><title>Next</title>")
    while (message := session.receive())[0] != _DOCUMENT_STORED:
        pass
    assert message[1] == _DOCUMENT
    _end(session, navigation)
    while session.receive()[0] != _LOADED:
        pass

    _put_body_wanted(session, body, 2)
    assert _cache_call(session, _CACHE_BODY_PART) == struct.pack("<Q", body) + b"ab"
    _put_body_released(session, body)
    _put_body_wanted(session, body, 1)
    assert _nothing_comes(session)
    assert session.evaluate("1 + 1", call=4) == (False, "2")


def test_about_blank_is_no_secure_context_so_it_has_no_credentials(session: _Session) -> None:
    # The Page's first document is a tab's about:blank, whose opaque origin is not potentially trustworthy, so Web IDL's
    # [SecureContext] leaves out navigator.credentials, caches and the rest, as Chrome 157 does for a new tab.
    session.start()

    assert session.evaluate("[isSecureContext, self.origin, typeof navigator.credentials, typeof caches]") == (
        False,
        json.dumps([False, "null", "undefined", "undefined"], separators=(",", ":")),
    )


def test_a_page_decodes_its_document_as_utf8_across_the_pieces_it_comes_in(session: _Session) -> None:
    session.start()
    document = "﻿<p id=text>café 𝄞</p>".encode()
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    # The byte order mark, é and 𝄞 each cut between two pieces.
    pieces = [document[:1], document[1:2], document[2:18], document[18:21], document[21:]]
    for piece in pieces:
        _body(session, 0, piece)
        assert session.receive() == (_CREDIT, struct.pack("<QI", 0, len(piece)))
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)

    assert session.evaluate("document.getElementById('text').textContent") == (False, '"café 𝄞"')
    assert session.evaluate("document.body.firstChild.nodeName") == (False, '"P"')


def test_a_document_starts_a_navigation_that_its_session_makes_and_whose_response_takes_its_place(
    session: _Session,
) -> None:
    session.start()
    _loaded(session)

    # The navigation goes to the Session before the script's result, from the document that started it.
    # A navigation carries where its script set the URL, in the script that the Session evaluates, which has no URL.
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"location.href = '/next'; 'set'")
    assert session.receive() == (
        _REQUEST,
        _request(1, _NAVIGATION_KIND, "http://www.example.test/next", source_location=(1, 15)),
    )
    assert session.evaluated() == (1, False, '"set"')

    document = b"<title>Next</title>"
    _respond(session, 1, "http://www.example.test/next", "text/html", navigation=True)
    _body(session, 1, document)
    # The back/forward cache keeps the document that the next one takes the place of.
    assert session.receive() == (_DOCUMENT_STORED, _DOCUMENT)
    assert session.receive() == (_CREDIT, struct.pack("<QI", 1, len(document)))
    assert session.documents[-1] == struct.pack("<QBBQQ", 3, 1, 0, 0, 1)
    _end(session, 1)
    assert session.receive() == (_LOADED, struct.pack("<Q", 3))
    assert session.evaluate("[document.URL, document.title]", call=2) == (
        False,
        '["http://www.example.test/next","Next"]',
    )
    assert session.close() == 0


@pytest.mark.parametrize(("past", "kept"), [(0, True), (1, False)])
def test_a_navigation_whose_script_name_is_longer_than_a_url_goes_with_no_source_location(
    session: _Session, past: int, kept: bool
) -> None:
    session.start()
    _loaded(session)

    # The script's name, from its sourceURL comment, is as long as a URL may be, 2 MiB, or one byte longer, which the
    # navigation leaves out, with its line and column, so that its request fits in a frame, and the Page goes on.
    size = 2 * 1024 * 1024 + past
    script = f"eval(\"location.href = '/next'; 'set'\\n//# sourceURL=\" + 'a'.repeat({size}))"
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script.encode())
    assert session.receive() == (
        _REQUEST,
        _request(
            1,
            _NAVIGATION_KIND,
            "http://www.example.test/next",
            source_url="a" * size if kept else "",
            source_location=(1, 15) if kept else (0, 0),
        ),
    )
    assert session.evaluated() == (1, False, '"set"')
    assert session.evaluate("document.URL", call=2) == (False, f'"{_DOCUMENT_URL}"')
    assert session.close() == 0


def _types_until_evaluated(session: _Session, call: int) -> list[int]:
    """Return the types of the messages that come before the result of `call`, which this takes too."""
    types: list[int] = []
    while (message := session.receive())[0] != _EVALUATED:
        types.append(message[0])
    assert struct.unpack("<Q", message[1][:8]) == (call,)
    return types


def test_a_navigation_that_the_library_drops_while_the_document_loads_has_it_stop_loading_once(
    session: _Session,
) -> None:
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    _body(session, 0, b"<link rel=icon href='data:,'><p>parsing")
    assert session.receive()[0] == _CREDIT

    # The navigation's start aborts the document, which parses still, so its load event never fires, and the library
    # ends the navigation with ERR_ABORTED, as it does one that a policy refuses: the document has stopped loading.
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"location.href = '/next'; 'set'")
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, '"set"')
    _end(session, 1, _ERR_ABORTED)
    assert session.receive() == (_LOADED, _DOCUMENT)

    # A form's submission that the Page refuses itself, of a blob: URL, goes nowhere, with no second Loaded.
    script = (
        "const m = document.createElement('meta'); m.httpEquiv = 'Content-Security-Policy';"
        " m.content = \"form-action 'self'\"; document.head.append(m);"
        " const f = document.createElement('form'); f.method = 'GET';"
        " f.action = URL.createObjectURL(new Blob(['b'], {type: 'text/html'})); document.body.append(f); f.submit();"
        " new Promise(r => setTimeout(() => r([document.readyState, document.URL]), 200))"
    )
    session.send(_EVALUATE, struct.pack("<QQ", 2, 0) + script.encode())
    assert _LOADED not in _types_until_evaluated(session, 2)
    assert _nothing_comes(session)
    assert session.evaluate("document.querySelector('p').textContent", call=3) == (False, '"parsing"')
    assert session.close() == 0


def test_a_navigation_that_the_library_drops_after_document_open_has_the_document_stop_loading(
    session: _Session,
) -> None:
    session.start()
    _loaded(session)

    # document.open() has the document load anew, and the navigation's start aborts it, so its load event never
    # fires: once the library drops the navigation, the document has stopped loading again.
    script = b"document.open(); document.write('<p>opened'); location.href = '/next'; 'set'"
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    while session.receive()[0] != _REQUEST:
        pass
    assert session.evaluated() == (1, False, '"set"')
    _end(session, 1, _ERR_ABORTED)
    assert session.receive() == (_LOADED, _DOCUMENT)
    assert session.evaluate("[document.readyState, document.querySelector('p').textContent]", call=2) == (
        False,
        '["complete","opened"]',
    )
    assert session.close() == 0


def test_a_navigation_within_the_document_tells_the_session_its_new_url(session: _Session) -> None:
    session.start()
    _loaded(session)

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"location.hash = 'part'; location.href")
    assert session.receive() == (_SAME_DOCUMENT_NAVIGATION, _DOCUMENT + f"{_DOCUMENT_URL}#part".encode())
    assert session.evaluated() == (1, False, f'"{_DOCUMENT_URL}#part"')
    assert session.close() == 0


def test_a_navigation_that_ends_with_no_response_keeps_the_document(session: _Session) -> None:
    session.start()
    _loaded(session)

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + b"window.marker = 'kept'; location.href = '/nothing'")
    assert session.receive()[0] == _REQUEST
    assert session.evaluated() == (1, False, '"/nothing"')
    session.send(_RESPONSE_ENDED, _ended(1, _ERR_ABORTED))
    assert session.evaluate("[window.marker, document.URL]", call=2) == (False, f'["kept","{_DOCUMENT_URL}"]')
    assert session.documents == [struct.pack("<QBBQ", 1, 0, 0, 0), struct.pack("<QBBQQ", 2, 1, 0, 0, 0)]
    assert session.close() == 0


@pytest.mark.parametrize("cases", ["focus_cases", "focus_steps_cases"])
def test_the_focus_cases_give_what_chrome_gives(session: _Session, cases: str) -> None:
    # tests/test_page_focus.py and tests/test_page_focus_steps.py run them with the library, which the sanitizers'
    # builds do not load.
    session.start()
    _loaded(session)

    tests = Path(__file__).parent
    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + (tests / f"{cases}.js").read_bytes())
    # The cases send messages of their own before the result, such as those of their frames, which nothing answers.
    while (message := session.receive())[0] != _EVALUATED:
        pass
    failed, value = message[1][8] == 1, message[1][9:].decode()
    assert not failed, value
    as_chrome = json.loads((tests / "data" / f"{cases}.json").read_text(encoding="utf-8"))
    assert json.loads(json.loads(value)) == as_chrome["cases"]
    assert session.close() == 0


@pytest.mark.parametrize(
    "script",
    [
        pytest.param(
            b"const high = new Image(); high.fetchPriority = 'high'; high.src = lazy.src;", id="another-element"
        ),
        pytest.param(b"lazy.fetchPriority = 'high'; lazy.style.top = 0;", id="its-own-later-hint"),
    ],
)
def test_a_lazy_image_that_waits_goes_with_the_priority_of_what_starts_it(session: _Session, script: bytes) -> None:
    session.start()
    _respond(session, 0, _DOCUMENT_URL, "text/html")
    image = b"<img id=lazy loading=lazy src=image width=9 height=9 style='position: absolute; top: 9000px'>"
    _body(session, 0, b"<!doctype html><link rel=icon href='data:,'><body>" + image)
    assert session.receive()[0] == _CREDIT
    _end(session, 0)
    assert session.receive() == (_LOADED, _DOCUMENT)

    session.send(_EVALUATE, struct.pack("<QQ", 1, 0) + script)
    while (message := session.receive())[0] != _REQUEST:
        assert message[0] == _EVALUATED
    # Chrome's network log has MEDIUM for both, where a lazy image alone has LOWEST. The byte is one more than the
    # net::RequestPriority.
    kind, priority = message[1][16], message[1][21]
    assert (kind, priority) == (_IMAGE_KIND, 5)
    assert session.close() == 0


def test_a_script_s_window_of_an_opaque_origin_has_no_storage(program: Path) -> None:
    # The window of the Page program given a script has no frame, but a context, so its about:blank, of an opaque
    # origin, throws, as a Page's does.
    assert _evaluate(program, "try { localStorage; 'none' } catch (error) { error.name }") == "SecurityError"
