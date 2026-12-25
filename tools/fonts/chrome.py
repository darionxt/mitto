"""Measures text in Chrome on the machine, through its debugging port, for what the font files do not say.

Chrome starts from a new user data directory for each scale, with `--variations-override-country=us` as every recording
of mitto's does, and opens tools/fonts/measure.html from a server on the loopback interface. Each section writes a file
of its own into the output folder and is skipped when that file is there, so that a run that stops can go on.
"""

import contextlib
import functools
import http.server
import itertools
import json
import subprocess
import threading
import time
import urllib.request
from collections.abc import Callable, Generator, Iterator, Sequence
from pathlib import Path
from typing import Any, Self

from websockets.exceptions import ConnectionClosed
from websockets.sync.client import ClientConnection, connect

from tools.fonts.files import write_json

PAGE = "measure.html"
_HERE = Path(__file__).resolve().parent
_LOOPBACK = "127.0.0.1"
_PORT_FILE = "DevToolsActivePort"
_START_SECONDS = 60.0
_SEED_SECONDS = 180.0
_CALL_SECONDS = 900.0
_POLL_SECONDS = 0.1
_STOP_SECONDS = 20.0
_BATCH = 2000


class DevTools:
    """One page's debugging connection."""

    def __init__(self, socket: str) -> None:
        self._connection: ClientConnection = connect(socket, max_size=None, open_timeout=30)
        self._calls: Iterator[int] = itertools.count(1)
        self._styles = False

    def __enter__(self) -> Self:
        return self

    def __exit__(self, *_: object) -> None:
        self._connection.close()

    def call(self, method: str, params: dict[str, Any] | None = None) -> dict[str, Any]:
        number = next(self._calls)
        self._connection.send(json.dumps({"id": number, "method": method, "params": params or {}}))
        while True:
            answer: dict[str, Any] = json.loads(self._connection.recv(timeout=_CALL_SECONDS))
            if answer.get("id") == number:
                if "error" in answer:
                    raise RuntimeError(f"{method}: {answer['error']}")
                result: dict[str, Any] = answer["result"]
                return result

    def run(self, expression: str) -> Any:
        """The value of an expression of the page, after its promise settles."""
        result = self.call("Runtime.evaluate", {"expression": expression, "awaitPromise": True, "returnByValue": True})
        if "exceptionDetails" in result:
            raise RuntimeError(json.dumps(result["exceptionDetails"])[:2000])
        return result["result"].get("value")

    def probe(self, function: str, *arguments: object) -> Any:
        """Calls a function of measure.html's `fontsProbe` with JSON arguments."""
        return self.run(f"fontsProbe.{function}({', '.join(json.dumps(a) for a in arguments)})")

    def platform_fonts(self, count: int) -> list[list[dict[str, Any]]]:
        """The platform fonts that each case of the last `place()` used, as DevTools reports them, in order."""
        if not self._styles:
            self.call("DOM.enable")
            self.call("CSS.enable")
            self._styles = True
        root = self.call("DOM.getDocument", {"depth": 1})["root"]["nodeId"]
        nodes: list[int] = self.call("DOM.querySelectorAll", {"nodeId": root, "selector": "#stage span[id]"})["nodeIds"]
        if len(nodes) != count:
            raise RuntimeError(f"placed {count} cases, found {len(nodes)}")
        return [self.call("CSS.getPlatformFontsForNode", {"nodeId": node})["fonts"] for node in nodes]


class _Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format: str, *args: Any) -> None:  # The base class's name.
        pass


def _serve() -> tuple[http.server.ThreadingHTTPServer, str]:
    handler = functools.partial(_Quiet, directory=str(_HERE))
    server = http.server.ThreadingHTTPServer((_LOOPBACK, 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, f"http://{_LOOPBACK}:{server.server_address[1]}/{PAGE}"


def _debugging_port(profile: Path) -> int | None:
    """The port that Chrome chose, or None until it has written the file."""
    try:
        lines = (profile / _PORT_FILE).read_text(encoding="utf-8").split()
    except OSError:
        # Not there yet, or Windows still holds it for Chrome.
        return None
    return int(lines[0]) if lines else None


def _page_socket(profile: Path, url: str) -> str:
    deadline = time.monotonic() + _START_SECONDS
    while time.monotonic() < deadline:
        port = _debugging_port(profile)
        if port is not None:
            with urllib.request.urlopen(f"http://{_LOOPBACK}:{port}/json") as answer:
                targets: list[dict[str, Any]] = json.load(answer)
            for target in targets:
                if target["type"] == "page" and target["url"] == url:
                    return str(target["webSocketDebuggerUrl"])
        time.sleep(_POLL_SECONDS)
    raise RuntimeError("Chrome did not open the page")


# The switches that tools/baselines/record.ps1 starts Chrome with, and a debugging port.
BASE_SWITCHES = (
    "--remote-debugging-port=0",
    "--variations-override-country=us",
    "--no-first-run",
    "--no-default-browser-check",
    "--lang=en-US",
)
_BLANK = "about:blank"


def measuring_switches(scale: float, extra: Sequence[str] = ()) -> list[str]:
    """How a run starts Chrome, besides its user data directory: headless, at a scale."""
    return [
        *BASE_SWITCHES,
        "--headless=new",
        "--window-size=1920,1040",
        f"--force-device-scale-factor={scale:g}",
        *extra,
    ]


@contextlib.contextmanager
def _started(executable: Path, profile: Path, switches: Sequence[str], url: str) -> Generator[DevTools]:
    command = [str(executable), f"--user-data-dir={profile}", *switches, url]
    chrome = subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with DevTools(_page_socket(profile, url)) as page:
            yield page
            # Chrome closes the connection as it goes, at times before it answers.
            with contextlib.suppress(ConnectionClosed):
                page.call("Browser.close")
        with contextlib.suppress(subprocess.TimeoutExpired):
            chrome.wait(_STOP_SECONDS)
    finally:
        if chrome.poll() is None:
            chrome.kill()
            chrome.wait()


def _has_seed(profile: Path) -> bool:
    """Whether Chrome has stored a variations seed, by the sign that record.ps1 goes by."""
    try:
        state = json.loads((profile / "Local State").read_text(encoding="utf-8"))
    except (OSError, ValueError):
        # Not written yet, or Chrome is replacing it.
        return False
    return bool(state.get("variations_seed_serial_number") or state.get("variations_country"))


def seed_profile(executable: Path, profile: Path) -> None:
    """Starts Chrome once and waits for its variations seed, so that its next start has the field trials of a Baseline.

    Raises RuntimeError if no seed comes. A build without Google's branding never fetches one.
    """
    with _started(executable, profile, BASE_SWITCHES, _BLANK):
        deadline = time.monotonic() + _SEED_SECONDS
        while not _has_seed(profile):
            if time.monotonic() > deadline:
                raise RuntimeError("no variations seed came")
            time.sleep(_POLL_SECONDS)
    # The next start's port is read from a file that this start wrote.
    (profile / _PORT_FILE).unlink(missing_ok=True)


def with_page(executable: Path, profile: Path, switches: Sequence[str], work: Callable[[DevTools], None]) -> None:
    """Runs `work` with the page open in a Chrome of its own."""
    server, url = _serve()
    try:
        _work_at(executable, profile, switches, url, work)
    finally:
        server.shutdown()


def with_page_file(executable: Path, profile: Path, switches: Sequence[str], work: Callable[[DevTools], None]) -> None:
    """Runs `work` as `with_page` does, but opens the page from its file, with no server."""
    _work_at(executable, profile, switches, (_HERE / PAGE).as_uri(), work)


def _work_at(
    executable: Path, profile: Path, switches: Sequence[str], url: str, work: Callable[[DevTools], None]
) -> None:
    with _started(executable, profile, switches, url) as page:
        deadline = time.monotonic() + _START_SECONDS
        while not page.run("document.readyState === 'complete' && !!window.fontsProbe"):
            if time.monotonic() > deadline:
                raise RuntimeError("measure.html did not load")
            time.sleep(_POLL_SECONDS)
        work(page)


def batches[T](items: Sequence[T], size: int = _BATCH) -> Iterator[Sequence[T]]:
    for start in range(0, len(items), size):
        yield items[start : start + size]


def platform_fonts_of(page: DevTools, cases: Sequence[dict[str, Any]]) -> list[list[list[Any]]]:
    """For each case of {font, text}, the platform fonts it used, as [family, PostScript name, glyphs]."""
    out: list[list[list[Any]]] = []
    for batch in batches(cases):
        count = page.probe("place", list(batch))
        for fonts in page.platform_fonts(count):
            out.append([[f["familyName"], f.get("postScriptName", ""), f["glyphCount"]] for f in fonts])
    page.probe("clear")
    return out


def widths_of(page: DevTools, runs: Sequence[tuple[dict[str, Any], str]]) -> list[float]:
    return _lengths_of(page, "widths", runs)


def heights_of(page: DevTools, runs: Sequence[tuple[dict[str, Any], str]]) -> list[float]:
    """The heights of runs in vertical lines, whose fonts each have an `orientation`."""
    return _lengths_of(page, "heights", runs)


def answers_of(page: DevTools, function: str, cases: Sequence[Any]) -> list[Any]:
    """What a function of the page that takes a list and gives one for each of its items says of `cases`."""
    out: list[Any] = []
    for batch in batches(cases, 500):
        out += page.probe(function, list(batch))
    return out


def _lengths_of(page: DevTools, function: str, runs: Sequence[tuple[dict[str, Any], str]]) -> list[float]:
    out: list[float] = []
    for batch in batches(runs):
        out += page.probe(function, [[font, text] for font, text in batch])
    return out


def metrics_of(page: DevTools, fonts: Sequence[dict[str, Any]]) -> list[dict[str, float]]:
    return answers_of(page, "metrics", fonts)


def write_section(folder: Path, name: str, make: Callable[[], object]) -> None:
    """Writes `make()`'s value as `name`.json into `folder`, unless an earlier run wrote it."""
    path = folder / f"{name}.json"
    if path.exists():
        return
    started = time.monotonic()
    value = make()
    write_json(path, value)
    print(f"{name}: {time.monotonic() - started:.1f} s", flush=True)
