"""Record Chrome's results for web-platform-tests: windowed Chrome of the Engine Release, as a Baseline records it.

Chrome starts from a new user data directory, waits for the variations seed and closes, as `tools/baselines/record.ps1`
does. Each window of a recording is then a Chrome of its own, started from a copy of that directory with the flags of a
case page, so that tests in different windows share no cookies or storage, and each runs its tests one after another, as
wptrunner runs a browser. Each test opens in a new window, as wptrunner gives each test a window, through the browser's
debugging port, with contents of one size, 800 by 600 CSS pixels, as Blink's own runs have them, and the page's focus
emulated, since only one window of the screen has the system's. At that size few windows fit side by side, so they are
cascaded, each with a corner that no other covers: Chrome hides only a window that something covers wholly, and a hidden
page runs its timers late and no animation frames. A window whose Chrome hangs or ends, or whose page a test left
hanging, gets a new Chrome, so that one test does not cost a recording of an hour.

A test that copies or pastes would do so with the machine's own clipboard, so those run apart from the others, in Chromes
without windows, whose clipboard is their own, on a screen like the recording's.

The tests of Khronos' WebGL conformance suite run apart too, in Chromes that draw with Windows' own software renderer,
WARP, rather than with the machine's GPU: what WebGL gives there is the same on every Windows, and says nothing of the
machine.
"""

import contextlib
import ctypes
import itertools
import json
import platform
import queue
import re
import shutil
import subprocess
import sys
import threading
import time
import urllib.request
from collections.abc import Generator, Iterable, Sequence
from concurrent.futures import ThreadPoolExecutor
from dataclasses import asdict, dataclass
from pathlib import Path
from types import TracebackType
from typing import Any, Self, cast

from websockets.exceptions import WebSocketException
from websockets.sync.client import connect

from tools.wpt.debugging import ANSWER_SECONDS, ChromeError, Connection, NoAnswerError, RefusedError
from tools.wpt.display import Display, machine_with
from tools.wpt.driving import Driver
from tools.wpt.driving_chrome import ChromeWindow
from tools.wpt.files import WPT_ROOT
from tools.wpt.parts import KHRONOS
from tools.wpt.recording import Recording, RecordingFile
from tools.wpt.results import TIMEOUT, ResultsError, RunResult, result_from_record
from tools.wpt.server import HOST_RESOLVER_RULES, SPKI, WptServer, ports_in_use
from tools.wpt.tests import driving_tests

__all__ = [
    "CONTENTS",
    "DEBUGGING_PORT",
    "Chrome",
    "ChromeError",
    "Tile",
    "WindowRun",
    "cascade",
    "record",
    "wait_for_seed",
]

DEBUGGING_PORT = 9207
"""The debugging port of the first Chrome, and the next ones count up from it. A fixed one, since port 0 makes
navigator.webdriver true, as baselines.md says."""

_COMMON_FLAGS = ("--no-first-run", "--no-default-browser-check", "--lang=en-US", "--variations-override-country=us")
"""What every start of Chrome for a Baseline has, with its user data directory."""

_RECORDING_FLAGS = (
    f"--ignore-certificate-errors-spki-list={SPKI}",
    f"--host-resolver-rules={HOST_RESOLVER_RULES}",
    "--no-proxy-server",
    "--allow-pre-commit-input",
    "--mute-audio",
)
"""What a start at a test adds: the server's certificate and names, no proxy, input from the page's start, as
ChromeDriver starts Chrome, and no sound in the room. Without the input's, Chrome drops clicks, keys and wheel turns
until it shows a page's first contents, or for half a second if the page has none to show, and tests that send theirs at
once wait for them in vain. The sound's has the audio service hand the device zeros for the page's samples, and leaves
the stream and its clock as they are."""

_SOFTWARE_FLAG = "--use-angle=d3d11-warp"
"""What has the whole of a Chrome draw with WARP. `d3d11-warp-webgl` would leave the extension of timer queries out, which
Chrome has on every GPU."""

_SOFTWARE_RENDERER = "Microsoft Basic Render Driver"
"""What WebGL calls WARP, in the middle of the name that ANGLE gives a renderer."""

_RENDERER_SCRIPT = (
    "(() => { const gl = document.createElement('canvas').getContext('webgl');"
    " const info = gl && gl.getExtension('WEBGL_debug_renderer_info');"
    " return info ? gl.getParameter(info.UNMASKED_RENDERER_WEBGL) : null; })()"
)

_SETTINGS = "chrome://settings/"
_SEND = "(await import('chrome://resources/js/cr.js')).sendWithPromise"
_START_CLEARING = f"(async () => {{ await {_SEND}('initializeClearBrowsingData'); return true; }})()"
_CLEAR_SITE_DATA = (
    f"(async () => {{ await {_SEND}('clearBrowsingData', ['browser.clear_data.cookies'], 4); return true; }})()"
)
"""What the settings page asks of Chrome to delete the cookies and other data of every site, of all time, as its "Delete
browsing data" does. The debugging port clears only one site's data at a time, from Chrome 158 on."""

_NOT_COPIED = shutil.ignore_patterns("Singleton*", "lockfile", "DevToolsActivePort")
"""What a running Chrome leaves in its user data directory that a copy must not take."""

_GENERATED = re.compile(r"\.(any|window|worker)(?:\.[a-z-]+)*\.html$")
"""The end of the address of a test that the server makes from a script, such as "a.any.worker.html" from "a.any.js"."""

_ENDPOINTS = re.compile(rb"^\s*(?:reporting-endpoints|report-to)\s*:", re.IGNORECASE | re.MULTILINE)
"""A header that names where a page's reports go, for the Reporting API."""

CONTENTS = (800, 600)
"""The size of each test window's contents, in CSS pixels: Blink's own runs give it, and most tests are written for it."""

_SMALLEST_CORNER = 16
"""How far each window of the cascade is from the next at least, across and down, in CSS pixels, which is the corner of
it that no other window covers."""

_DISPLAY_SCRIPT = (
    "[innerWidth, innerHeight, devicePixelRatio, matchMedia('(prefers-color-scheme: dark)').matches ? 'dark' : 'light',"
    " screen.width, screen.height, screen.availLeft, screen.availTop, screen.availWidth, screen.availHeight]"
)
"""What a page sees of the display, in the order of Display's fields."""

_SEED_SECONDS = 360.0
_START_SECONDS = 60.0
_STOP_SECONDS = 30.0
_REQUEST_SECONDS = 15.0
_POLL_SECONDS = 0.05
_READ_SECONDS = 5.0
_RESIZE_POLL_SECONDS = 0.25
_PROGRESS_EVERY = 500
_HIDDEN_RETRIES = 2
"""How many times a test that reported from a hidden page runs again, in whichever window is free."""


def wait_for_seed(executable: Path, user_data_directory: Path, headless_on: Display | None = None) -> str:
    """Start Chrome from a new user data directory, wait until it has stored a variations seed, and close it. With a
    display it opens no window.

    Returns:
        The seed's serial number, as `Local State` holds it, or "" if only the country came.

    Raises:
        ChromeError: No seed arrived within six minutes, or Chrome did not start or stop.
    """
    with Chrome(executable, user_data_directory, recording=False, headless_on=headless_on):
        deadline = time.monotonic() + _SEED_SECONDS
        while time.monotonic() < deadline:
            state = _local_state(user_data_directory)
            if "variations_seed_serial_number" in state or "variations_country" in state:
                return _seed(state)
            time.sleep(1)
    raise ChromeError(f"no variations seed arrived in {_SEED_SECONDS:g} seconds")


def _seed(local_state: dict[str, Any]) -> str:
    return str(local_state.get("variations_seed_serial_number") or "")


def _local_state(user_data_directory: Path) -> dict[str, Any]:
    try:
        return cast(dict[str, Any], json.loads((user_data_directory / "Local State").read_text(encoding="utf-8")))
    except (OSError, ValueError):
        return {}


@dataclass(frozen=True, slots=True)
class Tile:
    """Where a window goes on the screen, in CSS pixels."""

    left: int
    top: int
    width: int
    height: int


def _save_window_place(user_data_directory: Path, tile: Tile) -> None:
    """Have Chrome open its first window at a tile, as if it had last closed one there."""
    file = user_data_directory / "Default" / "Preferences"
    preferences = cast(dict[str, Any], json.loads(file.read_text(encoding="utf-8"))) if file.exists() else {}
    place = preferences.setdefault("browser", {}).setdefault("window_placement", {})
    place |= {
        "left": tile.left,
        "top": tile.top,
        "right": tile.left + tile.width,
        "bottom": tile.top + tile.height,
        "maximized": False,
    }
    file.parent.mkdir(exist_ok=True)
    file.write_text(json.dumps(preferences), encoding="utf-8")


def _screen_flags(display: Display) -> tuple[str, str]:
    """What starts Chrome without windows, on a screen that its pages see as a display, whose switch is in the screen's
    own pixels."""
    left, top, width, height = display.work_area
    insets = {
        "workAreaLeft": left,
        "workAreaTop": top,
        "workAreaRight": display.screen[0] - left - width,
        "workAreaBottom": display.screen[1] - top - height,
    }
    ratio = display.device_pixel_ratio
    size = "x".join(str(round(side * ratio)) for side in display.screen)
    area = " ".join(f"{name}={round(inset * ratio)}" for name, inset in insets.items())
    return "--headless", f"--screen-info={{{size} devicePixelRatio={ratio:g} {area}}}"


def clipboard_changes() -> int:
    """How many times the machine's clipboard has changed, as Windows counts it, or 0 on another system. It reads nothing
    of what the clipboard holds."""
    if sys.platform != "win32":
        return 0
    return int(ctypes.windll.user32.GetClipboardSequenceNumber())


class Chrome:
    """Chrome with a debugging port, which it closes as a person would. Use it in a with statement."""

    def __init__(
        self,
        executable: Path,
        user_data_directory: Path,
        *,
        port: int = DEBUGGING_PORT,
        recording: bool = True,
        headless_on: Display | None = None,
        software: bool = False,
    ) -> None:
        """Make it.

        Args:
            executable: chrome.exe of the Engine Release.
            user_data_directory: Its user data directory.
            port: Its debugging port.
            recording: Whether to start it with the flags of a case page, rather than those of the start that fetches
                the seed.
            headless_on: The display that its pages see, for a Chrome without windows, which has a clipboard of its own.
            software: Whether it draws with WARP. It then does not start with any other renderer.
        """
        self._executable = executable
        self._port = port
        self._recording = recording
        self._has_clipboard = headless_on is not None
        self._software = software
        self._flags = [
            f"--user-data-dir={user_data_directory}",
            *_COMMON_FLAGS,
            *(_RECORDING_FLAGS if recording else ()),
            *(() if headless_on is None else _screen_flags(headless_on)),
            *((_SOFTWARE_FLAG,) if software else ()),
            f"--remote-debugging-port={port}",
        ]
        self._process: subprocess.Popen[bytes] | None = None
        self._browser_socket = ""
        self._first_page = ""
        self.version = ""

    def __enter__(self) -> Self:
        if ports_in_use([self._port]):
            raise ChromeError(f"port {self._port} is in use, such as by a Chrome of a recording that was killed")
        self._process = subprocess.Popen(
            [str(self._executable), *self._flags, "about:blank"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            self._browser_socket = self._wait_for_socket()
            with self._connection() as browser:
                self.version = str(browser.call("Browser.getVersion")["product"])
                self._first_page = _wait_for_page(browser)
                if self._recording:
                    settings = _attach(browser, self._first_page)
                    if self._software:
                        _check_renderer(_value(browser, settings, _RENDERER_SCRIPT))
                    browser.call("Page.navigate", session=settings, url=_SETTINGS)
                    _ask_settings(browser, settings, _START_CLEARING)
        except BaseException:
            self._process.kill()
            self._process.wait()
            self._process = None
            raise
        return self

    def __exit__(
        self, exc_type: type[BaseException] | None, exc: BaseException | None, traceback: TracebackType | None
    ) -> None:
        process, self._process = self._process, None
        if process is None:
            return
        with contextlib.suppress(ChromeError), self._connection() as browser:
            browser.call("Browser.close")
        try:
            process.wait(_STOP_SECONDS)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
            raise ChromeError("Chrome did not close") from None

    def _wait_for_socket(self) -> str:
        """Ask the debugging port for the browser's address, once Chrome answers there."""
        deadline = time.monotonic() + _START_SECONDS
        while time.monotonic() < deadline:
            try:
                with urllib.request.urlopen(f"http://127.0.0.1:{self._port}/json/version", timeout=5) as answer:
                    return str(json.loads(answer.read())["webSocketDebuggerUrl"])
            except (OSError, ValueError, KeyError):
                time.sleep(_POLL_SECONDS)
        raise ChromeError(f"Chrome did not answer on its debugging port in {_START_SECONDS:g} seconds")

    @contextlib.contextmanager
    def _connection(self) -> Generator[Connection]:
        try:
            socket = connect(self._browser_socket, proxy=None, max_size=None, open_timeout=ANSWER_SECONDS)
        except (OSError, WebSocketException) as error:
            raise ChromeError(f"Chrome's debugging port: {error}") from error
        with socket:
            yield Connection(socket)

    def minimize_first_window(self, tile: Tile) -> None:
        """Give the window that Chrome starts with a tile's size, and minimize it.

        Chrome makes a new window at the size of the last one, and gives it its own size a moment later, so a test's
        page would first see the size of the window that Chrome started with. And that window must not cover a test's:
        Windows opens a window of a process in the background behind the windows in front.
        """
        with self._connection() as browser:
            window = browser.call("Browser.getWindowForTarget", targetId=self._first_page)["windowId"]
            # A window that is maximized takes no bounds with the command that restores it.
            for bounds in ({"windowState": "normal"}, asdict(tile), {"windowState": "minimized"}):
                browser.call("Browser.setWindowBounds", windowId=window, bounds=bounds)

    def _forget_tests(self, browser: Connection) -> None:
        """Close the windows that earlier tests left open, and clear the cookies and storage of every site, third
        parties' too, since each test in a Page has a Session of its own. The HTTP cache stays, as tests in Pages share
        one.

        Raises:
            ChromeError: A window did not close within _READ_SECONDS, or Chrome did not clear the data.
        """
        deadline = time.monotonic() + _READ_SECONDS
        closing: set[str] = set()
        while left := set(_pages(browser)) - {self._first_page}:
            if time.monotonic() >= deadline:
                raise ChromeError(f"windows of earlier tests did not close: {len(left)}")
            # Once each: Chrome gives a page's unload handlers their time anew with each request.
            for page in left - closing:
                # Chrome may still list a page that is gone.
                with contextlib.suppress(RefusedError):
                    browser.call("Target.closeTarget", targetId=page)
            closing |= left
            time.sleep(_POLL_SECONDS)
        _ask_settings(browser, _attach(browser, self._first_page), _CLEAR_SITE_DATA)

    def probe(self) -> tuple[Display, tuple[int, int]]:
        """Open a window with a test's contents, and return what its page sees of the display, and the window's size
        with its frame, in CSS pixels.

        Raises:
            ChromeError: Chrome did not open the window or set its size, or the page never took that size.
        """
        with self._connection() as browser:
            target = str(browser.call("Target.createTarget", url="about:blank", newWindow=True)["targetId"])
            try:
                window = _set_contents(browser, target)
                display = _wait_for_display(browser, _attach(browser, target))
                bounds = cast(dict[str, int], browser.call("Browser.getWindowBounds", windowId=window)["bounds"])
            finally:
                browser.call("Target.closeTarget", targetId=target)
        return display, (bounds["width"], bounds["height"])

    def run_in_window(
        self,
        server: WptServer,
        test: str,
        seconds: float,
        tile: Tile,
        *,
        display: Display,
        emulate_focus: bool = True,
    ) -> "WindowRun":
        """Run one test in a new window at a tile, with a test's contents, and return what that gave.

        The window opens at the test, as from the address bar, so that the test is the first page of its history. Its
        request waits until the window has its size and its page's focus is emulated, so that the test sees neither
        change, and the test's time starts as the request goes on. The debugging session that emulates focus stays
        attached until the test has given its results. A test that drives the browser has its actions performed until then.
        With `emulate_focus` false, the window comes to the front
        instead, to have the system's focus, which only one window at a time can have.

        Raises:
            ChromeError: Chrome did not open the window, ask for the test or set the window's size, or the test's page
                saw another display than `display`.
        """
        with self._connection() as browser:
            self._forget_tests(browser)
            browser.call("Fetch.enable", patterns=[{"resourceType": "Document", "requestStage": "Request"}])
            target, request = _open(browser, server.url_for(test), tile)
            try:
                _set_contents(browser, target)
                session = _attach(browser, target)
                if emulate_focus:
                    browser.call("Emulation.setFocusEmulationEnabled", session=session, enabled=True)
                else:
                    browser.call("Page.bringToFront", session=session)
                server.forget(test)
                deadline = time.monotonic() + seconds
                driver, window = None, None
                if test in driving_tests():
                    ignored = frozenset({self._first_page})
                    window = ChromeWindow.of_test(
                        browser, target, session, deadline, ignored=ignored, has_clipboard=self._has_clipboard
                    )
                    driver = Driver(window)
                browser.call("Fetch.continueRequest", requestId=request)
                browser.call("Fetch.disable")
                with contextlib.suppress(NoAnswerError):  # The page did not answer the driver until the deadline.
                    while server.posted(test) is None and time.monotonic() < deadline:
                        if driver is None or not driver.step():
                            time.sleep(_POLL_SECONDS)
                if window is not None:
                    window.check_drags()
                record = server.posted(test)
                if record is None:
                    record = _read_results(browser, session)
                try:
                    seen = _read_display(browser, session, target)
                    hangs = False
                except NoAnswerError:
                    seen, hangs = None, True
                    if record is None:
                        # A Chrome that hangs as a whole does not answer this either, and gave no result of the test.
                        browser.call("Browser.getVersion", seconds=_READ_SECONDS)
                if seen not in (None, display):
                    raise ChromeError(f"{test}'s page saw another display: {seen}, not {display}")
            finally:
                # A test may have closed its window itself.
                with contextlib.suppress(ChromeError):
                    browser.call("Target.closeTarget", targetId=target)
        unsupported = tuple(driver.unsupported) if driver is not None else ()
        if record is None:
            return WindowRun(RunResult(test, TIMEOUT), None, reported=False, hangs=hangs, unsupported=unsupported)
        try:
            result, visibility = result_from_record(test, record), cast(str | None, record.get("visibility"))
        except ResultsError as error:
            result, visibility = RunResult(test, "ERROR", str(error)), None
        return WindowRun(result, visibility, reported=True, hangs=hangs, unsupported=unsupported)


@dataclass(frozen=True, slots=True)
class WindowRun:
    """What running a test in a window gave.

    Attributes:
        result: The test's result.
        visibility: The page's visibility when it reported, which is "visible" unless something hid the window, or None
            if it did not report.
        reported: Whether the page reported, with testharness.js's own timeout too, rather than the test running out of
            the recorder's time.
        hangs: Whether the page no longer answered once the test was over, such as one that loops for ever. Chrome may
            give its process to the next test's page, which then hangs too.
        unsupported: What the test asked of the browser that the recorder does not do, which its result then shows.
    """

    result: RunResult
    visibility: str | None
    reported: bool
    hangs: bool
    unsupported: tuple[str, ...] = ()


class _Window:
    """One of a recording's windows: its Chrome, and the next one once that hangs or ends. Use it in a with statement.

    Each Chrome starts from a copy of its own of the user data directory that has the seed. So one that starts after
    another hung or ended has none of what that left, such as the mark of a crash, after which Chrome may take an older
    seed.
    """

    def __init__(
        self,
        executable: Path,
        directory: Path,
        index: int,
        headless_on: Display | None = None,
        *,
        software: bool = False,
    ) -> None:
        """Make it: the window numbered `index`, from 0 up, of a recording in a directory, or a Chrome without windows
        whose pages see a display. With `software`, its Chromes draw with WARP."""
        self._executable = executable
        self._directory = directory
        self._index = index
        self._headless_on = headless_on
        self._software = software
        self._tile: Tile | None = None
        self._spoiled: str | None = None  # Why the next test needs a new Chrome, if it does.
        self._used = False  # Whether this Chrome has run a test.
        self.chrome = self._next_chrome()

    def __enter__(self) -> Self:
        self.chrome.__enter__()
        return self

    def __exit__(
        self, exc_type: type[BaseException] | None, exc: BaseException | None, traceback: TracebackType | None
    ) -> None:
        # A Chrome that had to be ended has given its tests' results, so that loses nothing.
        with contextlib.suppress(ChromeError):
            self.chrome.__exit__(exc_type, exc, traceback)

    def _next_chrome(self) -> Chrome:
        number = self._index + 1
        copies = (self._directory / (str(number) if n == 1 else f"{number}-{n}") for n in itertools.count(1))
        copy = next(itertools.dropwhile(Path.exists, copies))
        shutil.copytree(self._directory / "seed", copy, ignore=_NOT_COPIED)
        if self._tile is not None:
            # The other windows are at their tests then, so even its first window must leave each of them its corner.
            _save_window_place(copy, self._tile)
        return Chrome(
            self._executable,
            copy,
            port=DEBUGGING_PORT + self._index,
            headless_on=self._headless_on,
            software=self._software,
        )

    def put_at(self, tile: Tile) -> None:
        """Open the tests' windows at a tile from now on."""
        self._tile = tile
        self.chrome.minimize_first_window(tile)

    def run(
        self, server: WptServer, test: str, seconds: float, *, display: Display, emulate_focus: bool = True
    ) -> WindowRun:
        """Run one test, as Chrome.run_in_window does, and once more in a new Chrome if that fails, or if the page hangs
        without having reported, since a Chrome that hangs looks the same. A test that leaves its page hanging also
        gives the next one a new Chrome, which starts only once there is one, and a test that reads the reports that
        Chrome delivers gets one of its own.

        Raises:
            ChromeError: Chrome twice failed the test, or did not start for it.
        """
        run = None
        try:
            run = self._run_once(server, test, seconds, display, emulate_focus)
        except ChromeError as error:
            self._spoiled = f"{test}: {error}"
        if run is None or (run.hangs and not run.reported):
            run = self._run_once(server, test, seconds, display, emulate_focus)
        return run

    def _run_once(
        self, server: WptServer, test: str, seconds: float, display: Display, emulate_focus: bool
    ) -> WindowRun:
        tile = self._tile
        if tile is None:
            raise ValueError("the window has no tile yet")
        if self._used and self._spoiled is None and _reads_reports(test):
            # Chrome delivers one report at once, and then any page's others only a minute later, whatever it clears.
            self._spoiled = f"{test} reads reports, which an earlier page may hold back"
        if self._spoiled is not None:
            print(f"Window {self._index + 1} gets a new Chrome: {self._spoiled}", flush=True)
            self.__exit__(None, None, None)
            self.chrome = self._next_chrome()
            self.chrome.__enter__()
            self.chrome.minimize_first_window(tile)
            self._spoiled = None
        self._used = True
        run = self.chrome.run_in_window(server, test, seconds, tile, display=display, emulate_focus=emulate_focus)
        if run.hangs:
            self._spoiled = f"{test} left its page hanging"
        return run


def record(
    executable: Path,
    directory: Path,
    tests: Iterable[tuple[str, float]],
    windows: int,
    *,
    like: Recording | None = None,
    display: Display | None = None,
    emulate_focus: bool = True,
) -> Recording:
    """Record Chrome's results for tests, each with how many seconds it has, in `windows` Chromes at once.

    `directory` gets the user data directory that fetches the seed, `seed`, and a copy of it for each window, named by
    its number, such as `3`, and one more for each time that the window's Chrome starts again, such as `3-2`. Each result
    goes to `results.jsonl` there as it comes. The directory must be new, or that of a recording of the same tests that
    ended early, which then goes on: it keeps its seed and its results, and only the other tests run.

    `like` is a recording whose build and display this one must have too, which it checks before any test runs.

    `display` is what the pages are to see. If every test drives the browser, all of them run in Chromes without windows,
    and then no window opens to tell the display, so that the recording needs no desktop. Khronos' tests run in windows of
    Chromes that draw with WARP.

    It prints how far it has got, and why a Chrome started again. `emulate_focus` false brings each test's window to the
    front instead of emulating its page's focus, for a check of what emulating it changes, with one window.

    Raises:
        ChromeError: Chrome got no seed or did not start, or a test failed twice, such as when its page saw another
            display than the first window, or the first page saw another than `display`. Or the machine's clipboard
            changed while tests ran, which none of them may do. Or the directory is of another recording, or of one that
            another build, seed or display gave.
        DisplayError: The pages see a display that no Machine has, so no Page could run the tests on it.
        ResultsError: The directory's `results.jsonl` is not a recording.
        ServerError: The server did not start.
    """
    planned = dict(tests)
    seed = directory / "seed"
    file = RecordingFile(directory / "results.jsonl")
    earlier = file.load()
    if earlier is None:
        if seed.exists():
            raise ChromeError(f"{directory} has no results to go on from; delete it, or give a new directory")
        wait_for_seed(executable, seed, headless_on=display if driving_tests().issuperset(planned) else None)
        left = planned
    else:
        if earlier.tests != planned:
            raise ChromeError(f"{directory} has results of other tests or timeouts; give a new directory")
        state = _local_state(seed)
        if not state or _seed(state) != earlier.seed:
            raise ChromeError(f"{directory} has lost the seed of its results, {earlier.seed}; give a new directory")
        _must_match(like, earlier.version, earlier.display)
        done = {result.test for result in earlier.results}
        left = {test: seconds for test, seconds in planned.items() if test not in done}
        print(
            f"Goes on from an earlier start of {directory}: {len(done)} results kept, {len(left)} tests left.",
            flush=True,
        )
        if not left:
            return earlier
    total = len(planned)
    started = time.monotonic()
    driving = {test: seconds for test, seconds in left.items() if test in driving_tests()}
    in_software = {test: seconds for test, seconds in left.items() if test.startswith(KHRONOS)}
    in_windows = {test: seconds for test, seconds in left.items() if test not in driving and test not in in_software}
    with WptServer() as server:
        with contextlib.ExitStack() as stack:
            # One tells the display, even if none of these tests is for a window.
            count = min(windows, max(1, len(in_windows)))
            given = None if in_windows or in_software else display
            open_windows = [stack.enter_context(_Window(executable, directory, index, given)) for index in range(count)]
            version = open_windows[0].chrome.version
            seen, size = open_windows[0].chrome.probe()
            if display is not None and seen != display:
                raise ChromeError(f"the pages see {seen}, not {display}")
            display = seen
            _must_match(earlier or like, version, display)
            # A run in Pages needs a Machine with this display, so find out now and not after two recordings.
            machine_with(display)
            recording = earlier or Recording(planned, version, _seed(_local_state(seed)), display)
            if earlier is None:
                file.begin(recording)
            print(f"{recording.version}, seed {recording.seed}, {total} tests, {windows} windows.", flush=True)
            print(f"{display}, windows of {size[0]}x{size[1]}.", flush=True)
            group = _Group(server, recording, file, started, emulate_focus=emulate_focus)
            area = Tile(*display.work_area)
            group.run(open_windows, cascade(area, *size, count), in_windows)
        if in_software:
            print(f"{len(in_software)} tests are Khronos', and run in Chromes that draw with WARP.", flush=True)
            with contextlib.ExitStack() as stack:
                count = min(windows, len(in_software))
                with_warp = [
                    stack.enter_context(_Window(executable, directory, index, software=True)) for index in range(count)
                ]
                group.run(with_warp, cascade(area, *size, count), in_software)
        if driving:
            print(f"{len(driving)} tests drive the browser, and run in Chromes without windows.", flush=True)
            with contextlib.ExitStack() as stack:
                without_windows = [
                    stack.enter_context(_Window(executable, directory, index, display))
                    for index in range(min(windows, len(driving)))
                ]
                # None of them covers another, so all their tests have the same place.
                group.run(without_windows, cascade(area, *size, 1) * len(without_windows), driving)
    print(f"Recorded {len(recording.results)} tests in {time.monotonic() - started:.0f} seconds.", flush=True)
    return recording


class _Group:
    """What runs the tests of a recording in Chromes that are open, each test in whichever is free."""

    def __init__(
        self, server: WptServer, recording: Recording, file: RecordingFile, started: float, *, emulate_focus: bool
    ) -> None:
        self._server = server
        self._recording = recording
        self._file = file
        self._started = started
        self._emulate_focus = emulate_focus
        self._plan: queue.SimpleQueue[tuple[str, float]] = queue.SimpleQueue()
        self._hidden_runs: dict[str, int] = {}
        self._failed = threading.Event()
        self._clipboard = 0

    def run(self, windows: Sequence[_Window], tiles: Sequence[Tile], tests: dict[str, float]) -> None:
        """Run tests, each with how many seconds it has, in windows that open at a tile each.

        Raises:
            ChromeError: A test failed twice, or the machine's clipboard changed.
        """
        for window, tile in zip(windows, tiles, strict=True):
            window.put_at(tile)
        for test in tests.items():
            self._plan.put(test)
        self._clipboard = clipboard_changes()
        with ThreadPoolExecutor(len(windows)) as pool:
            for future in [pool.submit(self._work, window) for window in windows]:
                future.result()

    def _work(self, window: _Window) -> None:
        try:
            self._run_tests(window)
        except BaseException:
            # The recording ends here, so the other windows stop after the test that each is at.
            self._failed.set()
            raise

    def _run_tests(self, window: _Window) -> None:
        recording = self._recording
        while not self._failed.is_set():
            try:
                test, seconds = self._plan.get_nowait()
            except queue.Empty:
                return
            run = window.run(self._server, test, seconds, display=recording.display, emulate_focus=self._emulate_focus)
            if clipboard_changes() != self._clipboard:
                raise ChromeError(
                    f"the machine's clipboard changed by the end of {test}: a test that ran then did it, or a person"
                )
            hidden = run.visibility not in (None, "visible")
            if hidden:
                self._hidden_runs[test] = self._hidden_runs.get(test, 0) + 1
                if self._hidden_runs[test] <= _HIDDEN_RETRIES:
                    self._plan.put((test, seconds))
                    continue
            recording.add(run.result, hidden=hidden, unsupported=run.unsupported)
            self._file.add(run.result, hidden=hidden, unsupported=run.unsupported)
            if len(recording.results) % _PROGRESS_EVERY == 0:
                print(
                    f"{len(recording.results)} of {len(recording.tests)} tests, "
                    f"{time.monotonic() - self._started:.0f} seconds",
                    flush=True,
                )


def _check_renderer(name: object) -> None:
    """Hold what WebGL calls the renderer of a Chrome, or None where it has no WebGL, to WARP's name.

    Raises:
        ChromeError: It is another. The error does not name it, as it may be the machine's GPU.
    """
    if _SOFTWARE_RENDERER not in str(name):
        raise ChromeError(
            f"Chrome does not draw with WARP as {_SOFTWARE_FLAG} asks, but with another renderer or without WebGL"
        )


def _must_match(other: Recording | None, version: str, display: Display) -> None:
    if other is not None and (version, display) != (other.version, other.display):
        raise ChromeError(
            f"there are results of {other.version} on {other.display}, and this is {version} on {display}; go back to "
            f"that, or give a new directory"
        )


def cascade(area: Tile, width: int, height: int, count: int) -> list[Tile]:
    """Where each of `count` windows of a size goes in an area: a cascade from its top left to its bottom right, each
    window as far across and down from the one before as the area allows. Each keeps the corner at its bottom left, as
    wide and as high as that step, that no other window covers, whichever of them is in front: the ones before it end
    above that corner, and the ones after it start to its right.

    Raises:
        ChromeError: The windows do not fit with a corner of _SMALLEST_CORNER pixels each.
    """
    if count == 1:
        return [Tile(area.left, area.top, width, height)]
    across = (area.width - width) // (count - 1)
    down = (area.height - height) // (count - 1)
    if min(across, down) < _SMALLEST_CORNER:
        raise ChromeError(
            f"{count} windows of {width}x{height} leave no corner of {_SMALLEST_CORNER} pixels uncovered in "
            f"{area.width}x{area.height}"
        )
    return [Tile(area.left + index * across, area.top + index * down, width, height) for index in range(count)]


def _reads_reports(test: str) -> bool:
    """Whether a test's own headers name an endpoint for its reports, which it then reads from the server.

    The headers are those of the files that wptserve's load_headers() reads: one for the directory and one for the test,
    each with ".sub" in its name if there is such a file.
    """
    source = WPT_ROOT / _GENERATED.sub(r".\1.js", re.split("[?#]", test)[0])
    for name in ("__dir__", source.name):
        files = (source.with_name(name + end) for end in (".sub.headers", ".headers"))
        file = next(filter(Path.exists, files), None)
        if file is not None and _ENDPOINTS.search(file.read_bytes()):
            return True
    return False


def _open(browser: Connection, url: str, tile: Tile) -> tuple[str, str]:
    """Open a window at a URL and a tile, and return its target, and the ID of its page's request, which the Fetch domain
    holds.

    Raises:
        ChromeError: Chrome did not open the window, or did not ask for its page.
    """
    target = str(browser.call("Target.createTarget", url=url, newWindow=True, **asdict(tile))["targetId"])
    request = _wait_for_request(browser, target)
    if request is None:
        raise ChromeError(f"Chrome did not ask for {url}")
    return target, request


def _pages(browser: Connection) -> list[str]:
    """The targets of the pages that are open, each test's own and any that it opened."""
    targets = cast(list[dict[str, Any]], browser.call("Target.getTargets")["targetInfos"])
    return [str(target["targetId"]) for target in targets if target.get("type") == "page"]


def _wait_for_page(browser: Connection) -> str:
    """Wait for the page of the window that Chrome starts with, and return its target."""
    deadline = time.monotonic() + _READ_SECONDS
    while not (pages := _pages(browser)):
        if time.monotonic() >= deadline:
            raise ChromeError("Chrome opened no window")
        time.sleep(_POLL_SECONDS)
    return pages[0]


def _ask_settings(browser: Connection, session: str, script: str) -> None:
    """Run a script in the settings page that a Chrome's first window shows, and wait for Chrome's answer.

    Raises:
        ChromeError: The script failed.
    """
    if _value(browser, session, script, awaitPromise=True) is not True:
        raise ChromeError(f"Chrome's settings page did not run {script}")


def _wait_for_request(browser: Connection, target: str) -> str | None:
    """Wait until the Fetch domain holds the request of a target's page, and return the request's ID, or None if the page
    asks for nothing within _REQUEST_SECONDS. The requests of other pages go on."""
    deadline = time.monotonic() + _REQUEST_SECONDS
    while (request := browser.wait_for_event("Fetch.requestPaused", deadline)) is not None:
        if request["frameId"] == target:
            return str(request["requestId"])
        # The page that asked may be gone.
        with contextlib.suppress(ChromeError):
            browser.call("Fetch.continueRequest", requestId=request["requestId"])
    return None


def _set_contents(browser: Connection, target: str) -> int:
    """Give a target's window contents of CONTENTS' size, and return the window's ID."""
    window = int(browser.call("Browser.getWindowForTarget", targetId=target)["windowId"])
    browser.call("Browser.setContentsSize", windowId=window, width=CONTENTS[0], height=CONTENTS[1])
    return window


def _attach(browser: Connection, target: str) -> str:
    return str(browser.call("Target.attachToTarget", targetId=target, flatten=True)["sessionId"])


def _wait_for_display(browser: Connection, session: str) -> Display:
    """Wait until a session's page has a viewport of CONTENTS' size, which it takes a moment after its window does, and
    return what it sees of the display.

    Raises:
        ChromeError: It did not within _READ_SECONDS.
    """
    deadline = time.monotonic() + _READ_SECONDS
    while (display := _display(_value(browser, session, _DISPLAY_SCRIPT))) is None or display.viewport != CONTENTS:
        if time.monotonic() >= deadline:
            raise ChromeError(f"the page saw {display}, not a viewport of {CONTENTS[0]}x{CONTENTS[1]}")
        time.sleep(_RESIZE_POLL_SECONDS)
    return display


def _read_display(browser: Connection, session: str, target: str) -> Display | None:
    """What a test's page sees of the display, read from a world of its own, where nothing that the test replaced
    counts. None if the page cannot say, as after the test closed its window, or if the window is still at the blank page
    before the test's, which keeps the size that the window opened with.

    Raises:
        ChromeError: The page did not answer, as one that loops for ever, which is a NoAnswerError, or Chrome ended.
    """
    try:
        world = browser.call("Page.createIsolatedWorld", session=session, seconds=_READ_SECONDS, frameId=target)
        return _display(
            _value(
                browser,
                session,
                f"location.href === 'about:blank' ? null : {_DISPLAY_SCRIPT}",
                seconds=_READ_SECONDS,
                contextId=world["executionContextId"],
            )
        )
    except RefusedError:
        return None


def _display(seen: object) -> Display | None:
    """The display that _DISPLAY_SCRIPT's value describes, or None if the script gave none."""
    if not isinstance(seen, list):
        return None
    width, height, ratio, color_scheme, screen_width, screen_height, *work_area = cast(list[Any], seen)
    left, top, work_width, work_height = map(int, work_area)
    return Display(
        viewport=(int(width), int(height)),
        device_pixel_ratio=float(ratio),
        color_scheme=str(color_scheme),
        screen=(int(screen_width), int(screen_height)),
        work_area=(left, top, work_width, work_height),
        windows=platform.version(),
    )


def _read_results(browser: Connection, session: str) -> dict[str, Any] | None:
    """Read the results that a page could not post, as the reporter keeps them, through the debugging port, or None if
    it has none, or cannot say."""
    try:
        text = _value(browser, session, "self.__mittoResults ?? null", seconds=_READ_SECONDS)
    except (RefusedError, NoAnswerError):
        return None
    return cast(dict[str, Any], json.loads(text)) if isinstance(text, str) else None


def _value(
    browser: Connection, session: str, expression: str, *, seconds: float = ANSWER_SECONDS, **params: object
) -> object:
    """The value of an expression in a session's page."""
    answer = browser.call(
        "Runtime.evaluate", session=session, seconds=seconds, expression=expression, returnByValue=True, **params
    )
    return cast(dict[str, Any], answer.get("result", {})).get("value")
