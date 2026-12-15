"""Run web-platform-tests in Pages: each test in a Page of its own, on a Session of its own, several at once, each of
them with an HTTP cache that the tests it runs share in turn, as each window of Chrome's recording keeps its profile's."""

import functools
import json
import math
import queue
import tempfile
import time
from collections.abc import Callable, Iterable, Iterator
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

from mitto import Machine, MittoError, RequestError, Session
from mitto._errors import PageEndedError, PageTimeoutError, ScriptError
from tools.wpt.display import Display, loads_display
from tools.wpt.files import DISPLAY_FILE
from tools.wpt.results import CRASH, TIMEOUT, ResultsError, RunResult, result_from_record
from tools.wpt.server import WptServer

__all__ = ["READ_SECONDS", "machine_with", "run_in_page", "run_in_pages"]

_POLL_SECONDS = 0.02

READ_SECONDS = 2.0
"""How long the runner waits at a test's deadline for the Page to give the results that its page could not post."""


def machine_with(display: Display) -> Machine:
    """A Machine whose pages see a display, with the rest drawn from a fixed seed.

    A page's screen takes the next whole CSS pixel up, so the Machine's display in device pixels takes the next one down.
    """
    width, height = display.screen
    left, top, available_width, available_height = display.work_area
    return Machine.draw(
        seed=0,
        display_width=math.floor(width * display.device_pixel_ratio),
        display_height=math.floor(height * display.device_pixel_ratio),
        scale=display.device_pixel_ratio,
        work_area_x=left,
        work_area_y=top,
        work_area_width=available_width,
        work_area_height=available_height,
        viewport_width=display.viewport[0],
        viewport_height=display.viewport[1],
        color_scheme="dark" if display.color_scheme == "dark" else "light",
    )


@functools.cache
def _machine(file: Path) -> Machine:
    """The Machine of every test's Session, which shows its pages the display that Chrome's results were recorded on, as
    `file` has it, so that what a test reads of it, such as the window's height in a message, is Chrome's in every run
    and on every Host.
    """
    return machine_with(loads_display(file.read_text(encoding="utf-8")))


def run_in_page(server: WptServer, test: str, seconds: float, cache: Path | None = None) -> RunResult:
    """Run one test in a new Page on a new Session, and return its result, as _run_in_page() does, or a crash with what
    went wrong if the Page or its Session failed in another way, such as a process that could not start.

    Raises:
        OSError: The file with the display of Chrome's recording cannot be read, so no test can run.
        DisplayError: That file holds no display.
    """
    machine = _machine(DISPLAY_FILE)
    try:
        return _run_in_page(server, machine, test, seconds, cache)
    except (MittoError, OSError) as error:
        return RunResult(test, CRASH, f"the runner: {type(error).__name__}: {error}")


def _run_in_page(server: WptServer, machine: Machine, test: str, seconds: float, cache: Path | None) -> RunResult:
    """Run one test in a new Page on a new Session, and return its result.

    The Page loads the test's URL, as a caller's Page loads a page, and the test posts its results to the server once it
    completes. At the deadline, the runner reads them through evaluate() instead, for a page whose Content Security
    Policy refused the post. A test that has given nothing by then ran out of time, as wptrunner has it.

    Args:
        server: The server, which is running.
        machine: The Machine of the Session.
        test: The test's address from the root of web-platform-tests.
        seconds: How long the test has, from the start of its Page.
        cache: The directory of the Session's HTTP cache, or None for no cache.
    """
    server.forget(test)
    deadline = time.monotonic() + seconds
    with Session(machine=machine, cache=cache, _settings=server.settings) as session:
        try:
            page = session._open_page(server.url_for(test), timeout=seconds)  # pyright: ignore[reportPrivateUsage]
        except PageTimeoutError:
            return RunResult(test, TIMEOUT)
        except PageEndedError as error:
            return RunResult(test, CRASH, str(error))
        except RequestError as error:
            return RunResult(test, "ERROR", f"the navigation failed: {error}")
        with page:
            while (record := server.posted(test)) is None and time.monotonic() < deadline:
                time.sleep(_POLL_SECONDS)
            if record is None:
                try:
                    text = page.evaluate("self.__mittoResults ?? null", timeout=READ_SECONDS)
                except PageEndedError as error:
                    return RunResult(test, CRASH, str(error))
                except (PageTimeoutError, ScriptError):
                    text = None
                if not isinstance(text, str):
                    return RunResult(test, TIMEOUT)
                record = json.loads(text)
    try:
        return result_from_record(test, record)
    except ResultsError as error:
        return RunResult(test, "ERROR", str(error))


def run_in_pages(
    server: WptServer,
    tests: Iterable[tuple[str, float]],
    jobs: int,
    runner: Callable[[WptServer, str, float, Path | None], RunResult] = run_in_page,
) -> Iterator[RunResult]:
    """Run tests, each with how many seconds it has, `jobs` at once, and yield each result as it comes, in no order.

    There are `jobs` HTTP caches, each in a directory of its own, and each test takes one that no other test has then,
    so the tests share each cache in turn, as the tests of one Chrome of the recording share its profile's: Chrome
    always has an HTTP cache, which tests such as fetch()'s cache modes need.
    """
    with tempfile.TemporaryDirectory(prefix="mitto-wpt-caches-") as root, ThreadPoolExecutor(jobs) as pool:
        caches: queue.SimpleQueue[Path] = queue.SimpleQueue()
        for number in range(jobs):
            cache = Path(root) / str(number)
            cache.mkdir()
            caches.put(cache)

        def run(test: str, seconds: float) -> RunResult:
            cache = caches.get()
            try:
                return runner(server, test, seconds, cache)
            finally:
                caches.put(cache)

        futures = [pool.submit(run, test, seconds) for test, seconds in tests]
        for future in as_completed(futures):
            yield future.result()
