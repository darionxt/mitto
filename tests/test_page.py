"""Tests of a Page from Python: Session._open_page() and AsyncSession._open_page(), which stay private until M10.

Each test that opens a Page goes through both APIs, and needs a native library with the Page program beside it, as CI's
native job installs it on every Host. The rest need nothing.
"""

import concurrent.futures
import http.server
import json
import os
import shutil
import signal
import subprocess
import sys
import textwrap
import threading
import time
from collections.abc import Iterator
from pathlib import Path
from typing import Any, cast

import pytest

import mitto
from mitto import _native, _page
from mitto._errors import PageEndedError, PageError, PageInputError, PageTimeoutError, ScriptError
from mitto._machine import GpuVendor
from mitto._native import (
    ConsoleMessage,
    KnownGap,
    PageEnded,
    PageErrorCode,
    PageEvaluated,
    PageInputOutcome,
    PageInputPlayed,
    PageLoaded,
    PageNavigated,
    PageNavigationStarted,
    PageUrlChanged,
    PageWindowClosed,
    PageWindowOpened,
    UncaughtError,
)
from mitto._page import KEPT_REPORTS, InputTurns, Page, PageRecord, WindowRecord, outcome_of
from mitto._persona import WINDOWS_PERSONAS, load_persona
from mitto._timeout import to_seconds
from tests.local_server import QuietServer
from tests.page_processes import process_is_gone, wait_until_gone

# A Page that navigates nowhere, so that these tests need no server, but for one that needs a secure context, which
# about:blank is not. tests/test_page_loading.py loads documents.
_URL = "about:blank"
# Long enough for a Page process to answer on a busy runner, and short enough to keep the tests quick.
_SHORT_TIMEOUT = 0.3
# Long enough for a timer or a failing request on a busy runner.
_TIMEOUT = 10
_MAX_SCRIPT_SIZE = 16 * 1024 * 1024 - 16


@pytest.fixture
def page_program(native_library: Any, both_apis: str) -> None:
    """Run a test through each API in turn, or skip it if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")


@pytest.fixture
def session(page_program: None) -> Iterator[mitto.Session]:
    """Return a Session through each API in turn, or skip if no Page program lies beside the library."""
    with mitto.Session() as session:
        yield session


def _open_page(session: mitto.Session, url: str = _URL) -> Page:
    return session._open_page(url)  # pyright: ignore[reportPrivateUsage]


@pytest.fixture
def page(session: mitto.Session) -> Iterator[Page]:
    with _open_page(session) as page:
        yield page


@pytest.mark.parametrize(
    ("script", "result"),
    [
        pytest.param("1 + 1", 2, id="number"),
        pytest.param("'b\\u00fccher'", "bücher", id="string"),
        pytest.param(
            "({a: [1, 'two', null, true], b: {c: 1.5}})", {"a": [1, "two", None, True], "b": {"c": 1.5}}, id="object"
        ),
        pytest.param("null", None, id="null"),
        pytest.param("undefined", None, id="undefined"),
    ],
)
def test_a_page_gives_a_result_as_json_gives_it(page: Page, script: str, result: Any) -> None:
    assert page.evaluate(script) == result


# What a page reads of its time zone and locale: the zone's name, the offset from UTC at the epoch, the name that Date gives
# the zone there, Intl's locale and a number written in it.
_TIME_ZONE_AND_LOCALE = """
    [
      Intl.DateTimeFormat().resolvedOptions().timeZone,
      new Date(0).getTimezoneOffset(),
      new Date(0).toString().replace(/^.*\\(/, "("),
      Intl.DateTimeFormat().resolvedOptions().locale,
      (1234.5).toLocaleString(),
    ]
"""


@pytest.mark.parametrize(
    ("time_zone", "expected"),
    [
        (None, ["America/New_York", 300, "(Eastern Standard Time)", "en-US", "1,234.5"]),
        ("Asia/Tokyo", ["Asia/Tokyo", -540, "(Japan Standard Time)", "en-US", "1,234.5"]),
    ],
    ids=str,
)
def test_a_page_reports_the_time_zone_of_its_machine_and_the_locale_of_its_persona(
    page_program: None, time_zone: str | None, expected: list[Any]
) -> None:
    machine = mitto.Machine.draw(seed=1) if time_zone is None else mitto.Machine.draw(seed=1, time_zone=time_zone)
    with mitto.Session(machine=machine) as session, _open_page(session) as page:
        assert page.evaluate(_TIME_ZONE_AND_LOCALE) == expected


@pytest.fixture
def secure_url() -> Iterator[str]:
    """A blank page of a local server on 127.0.0.1, which is a secure context, for what Web IDL's [SecureContext] puts
    behind one: about:blank's opaque origin is none, as in Chrome."""

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            body = b"<!doctype html><title>secure</title>"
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
    yield f"http://127.0.0.1:{server.server_port}/"
    server.shutdown()
    server.server_close()


@pytest.mark.parametrize(("camera", "kinds"), [(True, ["audioinput", "videoinput", "audiooutput"]), (False, [])])
def test_a_page_lists_the_media_devices_of_its_machine(
    page_program: None, secure_url: str, camera: bool, kinds: list[str]
) -> None:
    machine = mitto.Machine.draw(seed=1, audio_input=camera, video_input=camera, audio_output=camera)
    script = "navigator.mediaDevices.enumerateDevices().then((devices) => devices.map((device) => device.kind))"
    with mitto.Session(machine=machine) as session, _open_page(session, secure_url) as page:
        assert page.evaluate(script) == kinds


_EVERY_VIDEO_FORMAT = ["h264", "hevc-main", "hevc-main-10", "hevc-rext", "vp9-profile-0", "vp9-profile-2", "av1-main"]


@pytest.mark.parametrize(
    ("vendor", "device_id", "name", "uniform_vectors", "video_formats"),
    [
        ("Intel", 0x0166, "Intel(R) HD Graphics 4000", 4096, []),
        ("NVIDIA", 0x2F04, "NVIDIA GeForce RTX 5070", 4095, _EVERY_VIDEO_FORMAT),
    ],
    ids=["no-video-decoder", "every-video-format"],
)
def test_a_page_starts_with_the_gpu_and_the_sound_output_of_its_machine(
    page_program: None,
    monkeypatch: pytest.MonkeyPatch,
    vendor: GpuVendor,
    device_id: int,
    name: str,
    uniform_vectors: int,
    video_formats: list[str],
) -> None:
    starts: list[_native.PageStart] = []
    open_page = _native.Session.open_page

    def opened(native: _native.Session, start: _native.PageStart, **options: Any) -> _native.NativePage:
        starts.append(start)
        return open_page(native, start, **options)

    monkeypatch.setattr(_native.Session, "open_page", opened)
    machine = mitto.Machine.draw(
        seed=1,
        gpu_vendor=vendor,
        gpu_device_id=device_id,
        gpu_name=name,
        audio_output_sample_rate=96000,
        audio_output_period_frames=960,
        audio_output_channels=8,
    )
    with mitto.Session(machine=machine) as session, _open_page(session) as page:
        assert page.evaluate("1") == 1

    (start,) = (one.to_option() for one in starts)
    assert start["gpu"] == {
        "vendor": f"Google Inc. ({vendor})",
        "renderer": f"ANGLE ({vendor}, {name} (0x{device_id:08X}) Direct3D11 vs_5_0 ps_5_0, D3D11)",
        "max_vertex_uniform_vectors": uniform_vectors,
        "max_samples": 8,
        "video_formats": video_formats,
    }
    assert [start[key] for key in start if key.startswith("audio_output")] == [96000, 960, 8]


# Members of interfaces that the Runtime implements behind a runtime-enabled feature that differs between Chrome Releases,
# or that a variations seed switches, by the feature.
_MEMBERS_BEHIND = {
    "NewHTMLSettingMethods": "'afterHTML' in CharacterData.prototype",
    "AttributionReporting": "'attributionSrc' in HTMLScriptElement.prototype",
    "HasUAVisualTransition": "'hasUAVisualTransition' in PopStateEvent.prototype",
}


def _engine_release_has(probe: str) -> bool:
    """Return whether the Page program, with the Engine Release's stable features and nothing turned off, has it."""
    library = _native.find_library()
    assert library is not None
    result = subprocess.run(
        [library.with_name(_native.PAGE_PROGRAM_NAME), probe], capture_output=True, encoding="utf-8", check=True
    )
    return result.stdout.strip() == "true"


@pytest.mark.parametrize("persona", sorted(WINDOWS_PERSONAS.values()))
def test_a_page_has_what_its_personas_chrome_release_shipped_and_its_seed_left_on(
    page_program: None, persona: str
) -> None:
    features = load_persona(persona).page_features
    expected = {
        feature: feature not in features.disable_blink_features
        and (feature in features.enable_blink_features or _engine_release_has(probe))
        for feature, probe in _MEMBERS_BEHIND.items()
    }
    with mitto.Session(persona=persona) as session, _open_page(session) as page:
        found = page.evaluate(f"[{', '.join(_MEMBERS_BEHIND.values())}]")

    assert dict(zip(_MEMBERS_BEHIND, found, strict=True)) == expected


def test_a_page_at_about_blank_keeps_that_url_and_has_a_process_of_its_own(page: Page) -> None:
    assert page.url == _URL
    assert page.process_id > 0
    assert page.process_id != os.getpid()
    assert not process_is_gone(page.process_id)


def test_a_page_at_about_blank_has_its_document_timers_and_a_fetch_that_fails(page: Page) -> None:
    # A Page's window is its global object, with about:blank's document when it navigates nowhere. With no document from
    # its Session, it has no Initiator for a request, so fetch() fails as a network error does.
    script = "[window === globalThis, document.documentElement.outerHTML, typeof setTimeout, typeof fetch]"

    assert page.evaluate(script) == [True, "<html><head></head><body></body></html>", "function", "function"]
    assert page.evaluate("new Promise(resolve => setTimeout(resolve, 1, 'later'))", timeout=_TIMEOUT) == "later"
    with pytest.raises(ScriptError, match=r"^Uncaught \(in promise\) TypeError: Failed to fetch$"):
        page.evaluate("fetch('http://127.0.0.1:1/')", timeout=_TIMEOUT)


@pytest.mark.parametrize(
    ("script", "result"),
    [
        pytest.param("Promise.resolve(41).then(n => n + 1)", 42, id="fulfilled"),
        pytest.param("Promise.resolve()", None, id="undefined"),
    ],
)
def test_evaluate_waits_for_a_promise_to_settle(page: Page, script: str, result: Any) -> None:
    assert page.evaluate(script) == result


def test_evaluate_waits_for_a_promise_that_another_call_settles(page: Page) -> None:
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as executor:
        waiting = executor.submit(page.evaluate, "new Promise(resolve => globalThis.settle = resolve)")
        deadline = time.monotonic() + 10
        while page.evaluate("typeof settle") != "function":
            assert time.monotonic() < deadline
            time.sleep(0.01)
        assert not waiting.done()

        assert page.evaluate("settle({done: true}); 'settled'") == "settled"
        assert waiting.result(timeout=10) == {"done": True}


def test_a_promise_that_a_timer_settles_gives_its_result_while_the_page_runs_other_calls(page: Page) -> None:
    page.evaluate("window.later = new Promise(resolve => setTimeout(resolve, 50, 'from a timer'))")

    assert page.evaluate("1 + 1") == 2
    assert page.evaluate("later", timeout=_TIMEOUT) == "from a timer"


@pytest.mark.parametrize(
    ("script", "message"),
    [
        pytest.param("throw new TypeError('no ' + 'good')", "Uncaught TypeError: no good", id="throws"),
        pytest.param("let = ;", "Uncaught SyntaxError: ", id="does-not-compile"),
        pytest.param("Promise.reject(new RangeError('no'))", "Uncaught (in promise) RangeError: no", id="rejected"),
        pytest.param("10n", "Uncaught TypeError: Do not know how to serialize a BigInt", id="bigint"),
    ],
)
def test_a_script_that_fails_raises_a_script_error_and_the_page_goes_on(page: Page, script: str, message: str) -> None:
    with pytest.raises(ScriptError) as raised:
        page.evaluate(script)

    assert raised.value.message.startswith(message)
    assert str(raised.value) == raised.value.message
    assert page.evaluate("2 + 2") == 4


def test_a_timeout_raises_a_page_timeout_error_and_the_page_goes_on(page: Page) -> None:
    start = time.perf_counter()
    with pytest.raises(PageTimeoutError) as raised:
        page.evaluate("new Promise(resolve => globalThis.late = resolve)", timeout=_SHORT_TIMEOUT)

    assert time.perf_counter() - start >= _SHORT_TIMEOUT * 0.9
    assert isinstance(raised.value, TimeoutError)
    assert raised.value.timeout == _SHORT_TIMEOUT
    assert str(raised.value) == f"the result of the script did not arrive within {_SHORT_TIMEOUT} seconds"
    # Its result, which nothing waits for, goes when it comes.
    assert page.evaluate("late('too late'); 1 + 1") == 2
    assert page.evaluate("3") == 3


def test_a_script_that_never_ends_keeps_the_page_busy_until_it_closes(session: mitto.Session) -> None:
    page = _open_page(session)
    with pytest.raises(PageTimeoutError):
        page.evaluate("while (true) {}", timeout=_SHORT_TIMEOUT)
    with pytest.raises(PageTimeoutError):
        page.evaluate("1", timeout=_SHORT_TIMEOUT)

    page.close()

    assert process_is_gone(page.process_id)


def test_a_page_whose_process_is_killed_raises_page_ended_error_for_each_call(page: Page) -> None:
    assert page.evaluate("1") == 1

    os.kill(page.process_id, signal.SIGTERM if sys.platform == "win32" else signal.SIGKILL)

    with pytest.raises(PageEndedError) as raised:
        page.evaluate("2")
    assert raised.value.message.startswith("the Page process ")
    with pytest.raises(PageEndedError) as again:
        page.evaluate("3")
    assert again.value.message == raised.value.message


def test_closing_a_page_ends_its_process_and_refuses_later_calls(session: mitto.Session) -> None:
    with _open_page(session) as page:
        assert page.evaluate("1") == 1

    assert process_is_gone(page.process_id)
    with pytest.raises(ValueError, match="this Page has been closed"):
        page.evaluate("1")
    page.close()


def test_closing_a_page_ends_a_call_that_waits(session: mitto.Session) -> None:
    page = _open_page(session)
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as executor:
        waiting = executor.submit(page.evaluate, "new Promise(resolve => {})")
        time.sleep(_SHORT_TIMEOUT)
        assert not waiting.done()

        page.close()

        with pytest.raises(ValueError, match="this Page has been closed"):
            waiting.result(timeout=10)
    wait_until_gone(page.process_id)


def test_closing_the_session_ends_its_pages(session: mitto.Session) -> None:
    page = _open_page(session)
    assert page.evaluate("1") == 1

    session.close()

    with pytest.raises(PageEndedError, match="the Session was destroyed"):
        page.evaluate("2")
    wait_until_gone(page.process_id)
    page.close()


def test_a_closed_session_opens_no_page(session: mitto.Session) -> None:
    session.close()

    with pytest.raises(ValueError, match="has been closed"):
        _open_page(session)


def test_several_threads_can_evaluate_on_one_page_at_once(page: Page) -> None:
    def evaluate_many(number: int) -> list[Any]:
        return [page.evaluate(f"[{number}, {each}]") for each in range(20)]

    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as executor:
        results = list(executor.map(evaluate_many, range(8)))

    assert results == [[[number, each] for each in range(20)] for number in range(8)]


def test_large_scripts_and_results_that_wait_in_the_channel_come_whole(page: Page) -> None:
    # Each is many times what the system takes of the channel at once, so it goes in parts, behind those before it.
    texts = [f"{letter}{letter.upper() * (6 << 20)}{letter}" for letter in "abcd"]

    def echo(text: str) -> Any:
        return page.evaluate(json.dumps(text))

    with concurrent.futures.ThreadPoolExecutor(max_workers=len(texts)) as executor:
        assert list(executor.map(echo, texts)) == texts


def test_a_page_keeps_what_its_scripts_write_to_the_console(page: Page) -> None:
    page.evaluate("""
        console.log('a', 1, [2, 3], {b: 4}); console.debug('d'); console.info('i'); console.warn('w');
        console.error('e', '\\u00e9');
    """)

    assert page.console_messages == [
        ConsoleMessage("log", "a 1 2,3 [object Object]"),
        ConsoleMessage("debug", "d"),
        ConsoleMessage("info", "i"),
        ConsoleMessage("warning", "w"),
        ConsoleMessage("error", "e é"),
    ]
    assert page.uncaught_errors == []


def test_console_messages_and_errors_keep_a_nul_character(page: Page) -> None:
    page.evaluate("console.log('a\\0b')")
    with pytest.raises(ScriptError) as raised:
        page.evaluate("throw 'c\\0d'")

    assert page.console_messages == [ConsoleMessage("log", "a\0b")]
    assert raised.value.message == "Uncaught c\0d"


def test_a_page_keeps_the_last_of_many_console_messages(page: Page) -> None:
    page.evaluate(f"for (let i = 0; i < {KEPT_REPORTS + 500}; i++) console.log(i)")

    # However many the native core dropped while they waited, a Page keeps the last ones that came.
    assert len(page.console_messages) == KEPT_REPORTS


def test_a_page_keeps_the_errors_that_its_scripts_leave_uncaught(page: Page) -> None:
    assert page.evaluate("Promise.reject(new Error('lost')); Promise.reject(1).catch(() => {}); 'done'") == "done"

    assert page.uncaught_errors == ["Uncaught (in promise) Error: lost"]
    assert page.console_messages == []


def test_a_page_names_each_known_gap_that_its_document_reaches_once(page: Page) -> None:
    script = "const r = new SpeechRecognition(); r.maxAlternatives = 3; [r.maxAlternatives, new SpeechRecognition().maxAlternatives]"
    assert page.evaluate(script) == [3, 0]

    assert page.known_gaps == ["new SpeechRecognition", "SpeechRecognition.prototype.maxAlternatives"]


@pytest.mark.parametrize(
    ("expression", "timeout", "error", "message"),
    [
        pytest.param(b"1", None, TypeError, "expression has to be text", id="bytes"),
        pytest.param("1", 0, ValueError, "timeout has to be more than 0", id="timeout-zero"),
        pytest.param("'\ud800'", None, ValueError, "the script holds a lone surrogate", id="lone-surrogate"),
        pytest.param(" " * (_MAX_SCRIPT_SIZE + 1), None, ValueError, "a Page takes at most", id="too-long"),
    ],
)
def test_evaluate_refuses_arguments_that_it_cannot_take(
    page: Page, expression: Any, timeout: Any, error: type[Exception], message: str
) -> None:
    with pytest.raises(error, match=message):
        page.evaluate(expression, timeout=timeout)

    assert page.evaluate("1") == 1


@pytest.mark.parametrize(
    ("url", "error"),
    [pytest.param(b"https://example.com/", TypeError, id="bytes"), pytest.param("https://a\0b/", ValueError, id="nul")],
)
def test_open_page_refuses_a_url_that_it_cannot_take(session: mitto.Session, url: Any, error: type[Exception]) -> None:
    with pytest.raises(error, match="url"):
        _open_page(session, url)


_WITHOUT_THE_RUNTIME = textwrap.dedent(
    """
    import asyncio
    import mitto

    for kind in ("sync", "asyncio"):
        try:
            if kind == "sync":
                with mitto.Session() as session:
                    session._open_page("https://example.com/")
            else:
                async def main():
                    async with mitto.AsyncSession() as session:
                        await session._open_page("https://example.com/")

                asyncio.run(main())
        except mitto.NativeLibraryError as error:
            print(kind, error)
    """
)


def test_a_build_without_the_runtime_says_so(native_library: Any, tmp_path: Path) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    alone = Path(shutil.copy2(library_path, tmp_path))

    result = subprocess.run(
        [sys.executable, "-c", _WITHOUT_THE_RUNTIME],
        env={**os.environ, _native.LIBRARY_ENV_VAR: str(alone)},
        capture_output=True,
        text=True,
        timeout=60,
        check=False,
    )

    assert result.returncode == 0, result.stderr
    why = f"the Runtime is not in this build of mitto: no {_native.PAGE_PROGRAM_NAME} lies beside the native library"
    assert result.stdout == f"sync {why}\nasyncio {why}\n"


def test_the_errors_of_a_page_are_mitto_errors_sorted_by_what_a_caller_does_next() -> None:
    for error_type in (ScriptError, PageEndedError, PageTimeoutError):
        assert issubclass(error_type, PageError)
        assert issubclass(error_type, mitto.MittoError)
    assert issubclass(PageTimeoutError, TimeoutError)
    for name in (
        "PageError",
        "ScriptError",
        "PageEndedError",
        "PageInputError",
        "PageTimeoutError",
        "ConsoleMessage",
        "Page",
        "Keyboard",
    ):
        assert name not in mitto.__all__
    assert not hasattr(mitto.Session, "open_page")
    assert not hasattr(mitto.AsyncSession, "open_page")


def test_page_errors_survive_a_pickle() -> None:
    import pickle

    for error in (
        ScriptError("Uncaught 1"),
        PageEndedError("gone"),
        PageInputError("no element"),
        PageTimeoutError(1.5),
        PageTimeoutError(1.5, "the end of the input"),
    ):
        copy = pickle.loads(pickle.dumps(error))
        assert type(copy) is type(error)
        assert str(copy) == str(error)


@pytest.mark.parametrize(
    ("evaluated", "outcome"),
    [
        pytest.param(PageEvaluated(1, PageErrorCode.NONE, '{"a":1}'), {"a": 1}, id="result"),
        pytest.param(PageEvaluated(1, PageErrorCode.NONE, ""), None, id="nothing"),
        pytest.param(PageEvaluated(1, PageErrorCode.NONE, "{not json"), ScriptError, id="not-json"),
        pytest.param(
            PageEvaluated(1, PageErrorCode.NONE, "[" * 1_000_000 + "]" * 1_000_000),
            ScriptError,
            id="deeper-than-python-reads",
        ),
        pytest.param(PageEvaluated(1, PageErrorCode.SCRIPT, "", "Uncaught 1"), ScriptError, id="script"),
        pytest.param(PageEvaluated(1, PageErrorCode.PROCESS_ENDED, "", "gone"), PageEndedError, id="process-ended"),
        pytest.param(PageInputPlayed(1, PageErrorCode.NONE), None, id="played"),
        pytest.param(
            PageInputPlayed(1, PageErrorCode.NONE, PageInputOutcome.NO_ELEMENT), PageInputError, id="no-element"
        ),
        pytest.param(
            PageInputPlayed(1, PageErrorCode.NONE, PageInputOutcome.BAD_SELECTOR), ValueError, id="bad-selector"
        ),
        pytest.param(
            PageInputPlayed(1, PageErrorCode.NONE, PageInputOutcome.NEEDS_POINTER), PageInputError, id="needs-pointer"
        ),
        pytest.param(
            PageInputPlayed(1, PageErrorCode.NONE, PageInputOutcome.WINDOW_CLOSED), PageError, id="window-closed"
        ),
        pytest.param(PageInputPlayed(1, PageErrorCode.SESSION_DESTROYED), PageEndedError, id="page-ended"),
    ],
)
def test_outcome_of_sorts_a_result_by_what_a_caller_does_next(
    evaluated: PageEvaluated | PageInputPlayed, outcome: Any
) -> None:
    if isinstance(outcome, type) and issubclass(outcome, Exception):
        with pytest.raises(outcome):
            outcome_of(evaluated)
    else:
        assert outcome_of(evaluated) == outcome


def test_calls_of_one_step_share_the_mouse_and_one_of_several_has_it_alone() -> None:
    turns = InputTurns()
    calls = [turns.enter(alone=alone) for alone in (False, False, True, False, True)]

    def begun() -> list[int]:
        return [index for index, call in enumerate(calls) if turns.has_come(call)]

    # The second may not overtake the first on the way to the Page.
    assert begun() == [0]
    assert turns.send(calls[0], lambda: 7) == 7
    assert begun() == [0, 1]
    turns.send(calls[1], lambda: 8)
    assert begun() == [0, 1]
    turns.leave(calls[1])
    assert begun() == [0]
    turns.leave(calls[0])
    assert begun() == [2]
    # One that waits no longer, and then the one that all wait for.
    turns.leave(calls[4])
    turns.leave(calls[2])
    assert begun() == [3]
    turns.leave(calls[3])
    assert begun() == []


def test_a_page_record_keeps_only_the_results_that_a_call_waits_for() -> None:
    record = PageRecord()
    record.expect(2)

    record.add(PageInputPlayed(1, PageErrorCode.NONE))
    record.add(PageEvaluated(2, PageErrorCode.NONE, "2"))

    assert record.take(1) is None
    assert record.take(2) == PageEvaluated(2, PageErrorCode.NONE, "2")
    record.forget(2)
    assert record.take(2) is None
    record.add(PageEvaluated(2, PageErrorCode.NONE, "late"))
    assert record.take(2) is None


def test_a_page_record_fails_a_call_with_no_result_once_the_page_has_ended() -> None:
    record = PageRecord()
    record.expect(1)
    record.expect(2)
    record.add(PageEvaluated(1, PageErrorCode.NONE, "1"))

    record.add(PageEnded(PageErrorCode.SESSION_DESTROYED, "the Session was destroyed"))

    assert record.take(1) == PageEvaluated(1, PageErrorCode.NONE, "1")
    assert record.take(2) == PageEvaluated(2, PageErrorCode.SESSION_DESTROYED, "", "the Session was destroyed")


def test_a_page_record_sorts_the_events_of_each_window() -> None:
    record = PageRecord()

    record.add(PageWindowOpened(1, "about:blank"))
    record.add(PageWindowOpened(2, "about:blank"))
    record.add(PageNavigationStarted("http://a.test/1", window=1))
    record.add(PageNavigated("http://a.test/1", 200, 0, window=1))
    record.add(PageUrlChanged("http://a.test/own#x"))

    first, second = record.popups
    assert (first.number, second.number) == (1, 2)
    assert (first.document_url, second.document_url) == ("http://a.test/1", "about:blank")
    assert record.document_url == "http://a.test/own#x"
    assert record.popup_load_outcome(first) is None
    assert record.popup_load_outcome(second) == PageLoaded(window=2)
    record.add(PageLoaded(window=1))
    assert record.popup_load_outcome(first) == PageNavigated("http://a.test/1", 200, 0, window=1)
    assert record.load_outcome() is None


def test_a_page_record_waits_for_the_document_of_a_popups_first_navigation_after_an_earlier_one_loaded() -> None:
    record = PageRecord()
    record.add(PageWindowOpened(1, "about:blank"))
    (popup,) = record.popups
    # A javascript: URL gave the Popup a document that loaded before its opener navigated it.
    record.add(PageLoaded(window=1))
    record.add(PageNavigationStarted("http://a.test/1", window=1))
    record.add(PageNavigated("http://a.test/1", 200, 0, window=1))

    assert record.popup_load_outcome(popup) is None
    record.add(PageLoaded(window=1))
    assert record.popup_load_outcome(popup) == PageNavigated("http://a.test/1", 200, 0, window=1)


def test_a_page_record_gives_each_popup_once_and_forgets_one_that_closed() -> None:
    record = PageRecord()
    record.add(PageWindowOpened(1, "about:blank"))
    record.add(PageWindowOpened(2, "about:blank"))

    record.add(PageWindowClosed(1))
    record.add(PageUrlChanged("about:blank#late", window=1))

    first = record.take_popup()
    assert isinstance(first, WindowRecord)
    assert first.closed == PageWindowClosed(1)
    assert first.document_url == "about:blank"
    assert record.take_navigation(first) == PageWindowClosed(1)
    assert [popup.number for popup in record.popups] == [2]
    second = record.take_popup()
    assert isinstance(second, WindowRecord)
    assert second.number == 2
    assert record.take_popup() is None
    record.add(PageEnded(PageErrorCode.PROCESS_ENDED, "gone"))
    assert record.take_popup() == PageEnded(PageErrorCode.PROCESS_ENDED, "gone")
    # A Page that has ended has no Popup open.
    assert record.popups == []


def test_a_page_record_lets_the_oldest_untaken_popups_that_closed_go_behind_one_that_stays_open(
    monkeypatch: pytest.MonkeyPatch,
) -> None:
    monkeypatch.setattr(_page, "KEPT_REPORTS", 2)
    record = PageRecord()
    record.add(PageWindowOpened(1, "about:blank"))
    for number in range(2, 6):
        record.add(PageWindowOpened(number, "about:blank"))
        record.add(PageWindowClosed(number))

    taken = [record.take_popup() for _ in range(3)]

    assert [popup.number for popup in taken if isinstance(popup, WindowRecord)] == [1, 5]
    assert taken[2] is None


def test_a_page_record_says_that_a_blank_popup_closed_or_its_page_ended() -> None:
    record = PageRecord()
    record.add(PageWindowOpened(1, "about:blank"))
    record.add(PageWindowOpened(2, "about:blank"))
    first, second = record.popups

    assert record.popup_load_outcome(first) == PageLoaded(window=1)
    record.add(PageWindowClosed(1))
    assert record.popup_load_outcome(first) == PageWindowClosed(1)
    record.add(PageEnded(PageErrorCode.PROCESS_ENDED, "gone"))
    assert record.popup_load_outcome(second) == PageEnded(PageErrorCode.PROCESS_ENDED, "gone")


def test_a_page_record_keeps_the_last_reports() -> None:
    record = PageRecord()
    for number in range(KEPT_REPORTS + 1):
        record.add(ConsoleMessage("log", str(number)))
        record.add(UncaughtError(str(number)))
        record.add(KnownGap(str(number)))

    assert len(record.console_messages) == KEPT_REPORTS
    assert next(iter(record.console_messages)) == ConsoleMessage("log", "1")
    assert len(record.uncaught_errors) == KEPT_REPORTS
    assert next(iter(record.uncaught_errors)) == "1"
    assert len(record.known_gaps) == KEPT_REPORTS


def test_a_page_record_keeps_the_last_reports_within_a_limit_on_their_text(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setattr(_page, "KEPT_REPORT_TEXT", 10)
    record = PageRecord()

    for text in ("aaaa", "bbbb", "cccc"):
        record.add(ConsoleMessage("log", text))
    assert [message.text for message in record.console_messages] == ["bbbb", "cccc"]

    record.add(ConsoleMessage("log", "a" * 11))
    assert [message.text for message in record.console_messages] == ["a" * 11]


@pytest.mark.parametrize(
    ("timeout", "error"),
    [
        pytest.param(True, TypeError, id="bool"),
        pytest.param(-1, ValueError, id="negative"),
        pytest.param(float("nan"), ValueError, id="nan"),
        pytest.param(2_000_001, ValueError, id="too-long"),
    ],
)
def test_to_seconds_refuses_what_is_no_timeout(timeout: Any, error: type[Exception]) -> None:
    with pytest.raises(error):
        to_seconds(cast(float, timeout))


def test_pages_close_from_other_threads(session: mitto.Session) -> None:
    pages = [_open_page(session) for _ in range(3)]
    closers = [threading.Thread(target=page.close) for page in pages]
    for closer in closers:
        closer.start()
    for closer in closers:
        closer.join(timeout=30)

    for page in pages:
        assert process_is_gone(page.process_id)
