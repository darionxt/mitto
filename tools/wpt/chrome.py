"""Record Chrome's results for web-platform-tests: windowed Chrome of the Engine Release, as a Baseline records it.

Chrome starts from a new user data directory, waits for the variations seed and closes, as `tools/baselines/record.ps1`
does. Each window of a recording is then a Chrome of its own, started from a copy of that directory with the flags of a
case page, so that tests in different windows share no cookies or storage, and each runs its tests one after another, as
wptrunner runs a browser. Each test opens in a new window, as wptrunner gives each test a window, through the browser's
debugging port, with contents of one size, 800 by 600 CSS pixels, as Blink's own runs have them, and the page's focus
emulated, since only one window of the screen has the system's. At that size few windows fit side by side, so they are
cascaded, each with a corner that no other covers: Chrome hides only a window that something covers wholly, and a hidden
page runs its timers late and no animation frames.
"""

import contextlib
import itertools
import json
import platform
import queue
import shutil
import subprocess
import time
import urllib.request
from collections.abc import Iterable, Iterator, Sequence
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path
from types import TracebackType
from typing import Any, Self, cast

from websockets.sync.client import ClientConnection, connect

from tools.wpt.display import Display
from tools.wpt.results import TIMEOUT, ResultsError, RunResult, result_from_record
from tools.wpt.server import HOST_RESOLVER_RULES, SPKI, WptServer

__all__ = [
    "CONTENTS",
    "DEBUGGING_PORT",
    "Chrome",
    "ChromeError",
    "Recording",
    "Tile",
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
)
"""What a start at a case page adds: the server's certificate and names, and no proxy."""

_NOT_COPIED = shutil.ignore_patterns("Singleton*", "lockfile", "DevToolsActivePort")
"""What a running Chrome leaves in its user data directory that a copy must not take."""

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
_ANSWER_SECONDS = 30.0
_POLL_SECONDS = 0.05
_READ_SECONDS = 5.0
_RESIZE_POLL_SECONDS = 0.25
_PROGRESS_EVERY = 500
_HIDDEN_RETRIES = 2
"""How many times a test that reported from a hidden page runs again, in whichever window is free."""


class ChromeError(Exception):
    """Chrome did not start, did not get its variations seed, or did not answer."""


def wait_for_seed(executable: Path, user_data_directory: Path) -> str:
    """Start Chrome from a new user data directory, wait until it has stored a variations seed, and close it.

    Returns:
        The seed's serial number, as `Local State` holds it, or "" if only the country came.

    Raises:
        ChromeError: No seed arrived within six minutes, or Chrome did not start or stop.
    """
    with Chrome(executable, user_data_directory, recording=False):
        deadline = time.monotonic() + _SEED_SECONDS
        while time.monotonic() < deadline:
            state = _local_state(user_data_directory)
            if "variations_seed_serial_number" in state or "variations_country" in state:
                return str(state.get("variations_seed_serial_number") or "")
            time.sleep(1)
    raise ChromeError(f"no variations seed arrived in {_SEED_SECONDS:g} seconds")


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


class Chrome:
    """Windowed Chrome with a debugging port, which it closes as a person would. Use it in a with statement."""

    def __init__(
        self, executable: Path, user_data_directory: Path, *, port: int = DEBUGGING_PORT, recording: bool = True
    ) -> None:
        """Make it.

        Args:
            executable: chrome.exe of the Engine Release.
            user_data_directory: Its user data directory.
            port: Its debugging port.
            recording: Whether to start it with the flags of a case page, rather than those of the start that fetches
                the seed.
        """
        self._executable = executable
        self._port = port
        self._flags = [
            f"--user-data-dir={user_data_directory}",
            *_COMMON_FLAGS,
            *(_RECORDING_FLAGS if recording else ()),
            f"--remote-debugging-port={port}",
        ]
        self._process: subprocess.Popen[bytes] | None = None
        self._browser_socket = ""
        self.version = ""

    def __enter__(self) -> Self:
        self._process = subprocess.Popen(
            [str(self._executable), *self._flags, "about:blank"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        try:
            self._browser_socket = self._wait_for_socket()
            with self._connection() as browser:
                self.version = str(_call(browser, itertools.count(1), "Browser.getVersion")["product"])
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
        with contextlib.suppress(OSError, ChromeError), self._connection() as browser:
            _call(browser, itertools.count(1), "Browser.close")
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

    def _connection(self) -> ClientConnection:
        return connect(self._browser_socket, proxy=None, max_size=None, open_timeout=_ANSWER_SECONDS)

    def minimize_windows(self) -> None:
        """Minimize the windows that Chrome has open, such as the one that it starts with, so that none covers a test's
        window: Windows opens a window of a process in the background behind the windows in front."""
        with self._connection() as browser:
            calls = itertools.count(1)
            targets = cast(list[dict[str, Any]], _call(browser, calls, "Target.getTargets")["targetInfos"])
            for target in targets:
                if target.get("type") == "page":
                    window = _call(browser, calls, "Browser.getWindowForTarget", targetId=target["targetId"])[
                        "windowId"
                    ]
                    _call(
                        browser, calls, "Browser.setWindowBounds", windowId=window, bounds={"windowState": "minimized"}
                    )

    def probe(self) -> tuple[Display, tuple[int, int]]:
        """Open a window with a test's contents, and return what its page sees of the display, and the window's size
        with its frame, in CSS pixels.

        Raises:
            ChromeError: Chrome did not open the window or set its size, or the page never took that size.
        """
        with self._connection() as browser:
            calls = itertools.count(1)
            target = str(_call(browser, calls, "Target.createTarget", url="about:blank", newWindow=True)["targetId"])
            try:
                window = _set_contents(browser, calls, target)
                display = _wait_for_display(browser, calls, _attach(browser, calls, target))
                bounds = cast(
                    dict[str, int], _call(browser, calls, "Browser.getWindowBounds", windowId=window)["bounds"]
                )
            finally:
                _call(browser, calls, "Target.closeTarget", targetId=target)
        return display, (bounds["width"], bounds["height"])

    def run_in_window(
        self,
        server: WptServer,
        test: str,
        seconds: float,
        tile: Tile,
        *,
        display: Display | None = None,
        emulate_focus: bool = True,
    ) -> tuple[RunResult, str | None]:
        """Run one test in a new window at a tile, with a test's contents, and return its result, with the page's
        visibility when it reported, which is "visible" unless something hid the window.

        The window opens blank, takes its size and has its page's focus emulated before it goes to the test, so that
        the test sees neither change. The debugging session that emulates focus stays attached until the test has given
        its results. With `emulate_focus` false, the window comes to the front instead, to have the system's focus,
        which only one window at a time can have. The test's time starts as it goes to the test.

        Raises:
            ChromeError: Chrome did not open the window or set its size, or its page saw another display than
                `display`.
        """
        server.forget(test)
        with self._connection() as browser:
            calls = itertools.count(1)
            target = str(
                _call(
                    browser,
                    calls,
                    "Target.createTarget",
                    url="about:blank",
                    newWindow=True,
                    left=tile.left,
                    top=tile.top,
                    width=tile.width,
                    height=tile.height,
                )["targetId"]
            )
            try:
                _set_contents(browser, calls, target)
                session = _attach(browser, calls, target)
                seen = _wait_for_display(browser, calls, session)
                if display is not None and seen != display:
                    raise ChromeError(f"the display changed during the recording: {seen}, not {display}")
                if emulate_focus:
                    _call(browser, calls, "Emulation.setFocusEmulationEnabled", session=session, enabled=True)
                else:
                    _call(browser, calls, "Page.bringToFront", session=session)
                deadline = time.monotonic() + seconds
                try:
                    _call(
                        browser,
                        calls,
                        "Page.navigate",
                        session=session,
                        seconds=max(deadline - time.monotonic(), _POLL_SECONDS),
                        url=server.url_for(test),
                    )
                except ChromeError:
                    # A navigation that has not committed by the test's deadline is the test's timeout.
                    if time.monotonic() < deadline:
                        raise
                while (record := server.posted(test)) is None and time.monotonic() < deadline:
                    time.sleep(_POLL_SECONDS)
                if record is None:
                    record = _read_results(browser, calls, target)
            finally:
                # A test may have closed its window itself.
                with contextlib.suppress(ChromeError):
                    _call(browser, calls, "Target.closeTarget", targetId=target)
        if record is None:
            return RunResult(test, TIMEOUT), None
        try:
            return result_from_record(test, record), cast(str | None, record.get("visibility"))
        except ResultsError as error:
            return RunResult(test, "ERROR", str(error)), None


@dataclass(slots=True)
class Recording:
    """What one recording gave.

    Attributes:
        version: Chrome's product and build, such as "Chrome/157.0.8103.39".
        seed: The serial number of its variations seed.
        display: What a test's page saw of the display.
        results: Each test's result, in no order.
        hidden: The tests that reported from a page that was not visible.
    """

    version: str = ""
    seed: str = ""
    display: Display | None = None
    results: list[RunResult] = field(default_factory=list[RunResult])
    hidden: list[str] = field(default_factory=list[str])


def record(
    executable: Path,
    directory: Path,
    tests: Iterable[tuple[str, float]],
    windows: int,
    *,
    emulate_focus: bool = True,
) -> Recording:
    """Record Chrome's results for tests, each with how many seconds it has, in `windows` Chromes at once.

    `directory` must be new: it gets the user data directory that fetches the seed, `seed`, and a copy of it for each
    window, named by its number. It prints how far it has got. `emulate_focus` false brings each test's window to the
    front instead of emulating its page's focus, for a check of what emulating it changes, with one window.

    Raises:
        ChromeError: Chrome got no seed, did not start, or did not open a window.
        ServerError: The server did not start.
    """
    recording = Recording()
    recording.seed = wait_for_seed(executable, directory / "seed")
    copies = [directory / str(number) for number in range(1, windows + 1)]
    for copy in copies:
        shutil.copytree(directory / "seed", copy, ignore=_NOT_COPIED)
    plan: queue.SimpleQueue[tuple[str, float]] = queue.SimpleQueue()
    for test in tests:
        plan.put(test)
    total = plan.qsize()
    started = time.monotonic()
    with WptServer() as server, contextlib.ExitStack() as stack:
        chromes = [
            stack.enter_context(Chrome(executable, copy, port=DEBUGGING_PORT + index))
            for index, copy in enumerate(copies)
        ]
        for chrome in chromes:
            chrome.minimize_windows()
        recording.version = chromes[0].version
        recording.display, (width, height) = chromes[0].probe()
        print(f"{recording.version}, seed {recording.seed}, {total} tests, {windows} windows.", flush=True)
        print(f"{recording.display}, windows of {width}x{height}.", flush=True)
        tiles = cascade(Tile(*recording.display.work_area), width, height, windows)

        hidden_runs: dict[str, int] = {}

        def work(chrome: Chrome, tile: Tile) -> None:
            while True:
                try:
                    test, seconds = plan.get_nowait()
                except queue.Empty:
                    return
                result, visibility = chrome.run_in_window(
                    server, test, seconds, tile, display=recording.display, emulate_focus=emulate_focus
                )
                if visibility not in (None, "visible"):
                    hidden_runs[test] = hidden_runs.get(test, 0) + 1
                    if hidden_runs[test] <= _HIDDEN_RETRIES:
                        plan.put((test, seconds))
                        continue
                    recording.hidden.append(test)
                recording.results.append(result)
                if len(recording.results) % _PROGRESS_EVERY == 0:
                    print(
                        f"{len(recording.results)} of {total} tests, {time.monotonic() - started:.0f} seconds",
                        flush=True,
                    )

        with ThreadPoolExecutor(windows) as pool:
            for future in [pool.submit(work, chrome, tile) for chrome, tile in zip(chromes, tiles, strict=True)]:
                future.result()
    print(f"Recorded {len(recording.results)} tests in {time.monotonic() - started:.0f} seconds.", flush=True)
    return recording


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


def _set_contents(browser: ClientConnection, calls: Iterator[int], target: str) -> int:
    """Give a target's window contents of CONTENTS' size, and return the window's ID."""
    window = int(_call(browser, calls, "Browser.getWindowForTarget", targetId=target)["windowId"])
    _call(browser, calls, "Browser.setContentsSize", windowId=window, width=CONTENTS[0], height=CONTENTS[1])
    return window


def _attach(browser: ClientConnection, calls: Iterator[int], target: str) -> str:
    return str(_call(browser, calls, "Target.attachToTarget", targetId=target, flatten=True)["sessionId"])


def _wait_for_display(browser: ClientConnection, calls: Iterator[int], session: str) -> Display:
    """Wait until a session's page has a viewport of CONTENTS' size, which it takes a moment after its window does, and
    return what it sees of the display.

    Raises:
        ChromeError: It did not within _READ_SECONDS.
    """
    deadline = time.monotonic() + _READ_SECONDS
    while (seen := cast(Sequence[Any], _value(browser, calls, session, _DISPLAY_SCRIPT)))[:2] != list(CONTENTS):
        if time.monotonic() >= deadline:
            raise ChromeError(f"the page's viewport stayed {seen[:2]}, not {CONTENTS[0]}x{CONTENTS[1]}")
        time.sleep(_RESIZE_POLL_SECONDS)
    return Display(
        viewport=(int(seen[0]), int(seen[1])),
        device_pixel_ratio=float(seen[2]),
        color_scheme=str(seen[3]),
        screen=(int(seen[4]), int(seen[5])),
        work_area=(int(seen[6]), int(seen[7]), int(seen[8]), int(seen[9])),
        windows=platform.version(),
    )


def _value(browser: ClientConnection, calls: Iterator[int], session: str, expression: str) -> object:
    """The value of an expression in a session's page."""
    answer = _call(browser, calls, "Runtime.evaluate", session=session, expression=expression, returnByValue=True)
    return cast(dict[str, Any], answer.get("result", {})).get("value")


def _read_results(browser: ClientConnection, calls: Iterator[int], target: str) -> dict[str, Any] | None:
    """Read the results that a page could not post, as the reporter keeps them, through the debugging port."""
    try:
        text = _evaluate(browser, calls, target, "self.__mittoResults ?? null", seconds=_READ_SECONDS)
    except ChromeError:
        return None
    return cast(dict[str, Any], json.loads(text)) if isinstance(text, str) else None


def _evaluate(
    browser: ClientConnection, calls: Iterator[int], target: str, expression: str, seconds: float = _ANSWER_SECONDS
) -> object:
    session = _attach(browser, calls, target)
    answer = _call(
        browser, calls, "Runtime.evaluate", session=session, seconds=seconds, expression=expression, returnByValue=True
    )
    return cast(dict[str, Any], answer.get("result", {})).get("value")


def _call(
    browser: ClientConnection,
    calls: Iterator[int],
    method: str,
    *,
    session: str | None = None,
    seconds: float = _ANSWER_SECONDS,
    **params: object,
) -> dict[str, Any]:
    call = next(calls)
    command: dict[str, object] = {"id": call, "method": method, "params": params}
    if session is not None:
        command["sessionId"] = session
    browser.send(json.dumps(command))
    deadline = time.monotonic() + seconds
    while (remaining := deadline - time.monotonic()) > 0:
        try:
            answer = cast(dict[str, Any], json.loads(browser.recv(remaining)))
        except TimeoutError:
            break
        if answer.get("id") == call:
            if "error" in answer:
                raise ChromeError(f"{method}: {answer['error']}")
            return cast(dict[str, Any], answer.get("result", {}))
    raise ChromeError(f"{method}: no answer in {seconds:g} seconds")
