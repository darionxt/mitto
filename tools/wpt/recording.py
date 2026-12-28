"""What one recording of Chrome's results gave, and the file that keeps it as it goes, so that a recording that ended
early, as when the machine restarted, goes on from there."""

import json
import os
import threading
from collections.abc import Sequence
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any, cast

from tools.wpt.display import Display, DisplayError, loads_display
from tools.wpt.results import ResultsError, RunResult, result_from_entry

__all__ = ["Recording", "RecordingFile"]


@dataclass(slots=True)
class Recording:
    """What one recording gave.

    Attributes:
        tests: The tests that it is of, each with how many seconds it has.
        version: Chrome's product and build, such as "Chrome/157.0.8103.39".
        seed: The serial number of its variations seed.
        display: What a test's page saw of the display.
        results: Each test's result, in no order.
        hidden: The tests that reported from a page that was not visible.
        unsupported: What each test asked of the browser that the recorder does not do, for each that did.
    """

    tests: dict[str, float]
    version: str
    seed: str
    display: Display
    results: list[RunResult] = field(default_factory=list[RunResult])
    hidden: list[str] = field(default_factory=list[str])
    unsupported: dict[str, tuple[str, ...]] = field(default_factory=dict[str, tuple[str, ...]])

    def add(self, result: RunResult, *, hidden: bool, unsupported: Sequence[str] = ()) -> None:
        """Add a test's result, and what there is to say of it."""
        self.results.append(result)
        if hidden:
            self.hidden.append(result.test)
        if unsupported:
            self.unsupported[result.test] = tuple(unsupported)


class RecordingFile:
    """A recording on disk: a line of its tests and what its Chrome was, and then a line for each test as its result comes.

    Each line is on the disk before the next test starts, so a machine that stops costs only the tests that it was at.
    Threads may add results at once.
    """

    def __init__(self, path: Path) -> None:
        self._path = path
        self._lock = threading.Lock()

    def load(self) -> Recording | None:
        """Read the recording, or None if there is none, and drop a last line that was cut off.

        Raises:
            ResultsError: The file is not a recording.
        """
        if not self._path.exists():
            return None
        whole, newline, cut = self._path.read_bytes().rpartition(b"\n")
        if not newline:
            return None
        if cut:
            os.truncate(self._path, len(whole) + 1)
        try:
            first, *lines = (cast(dict[str, Any], json.loads(line)) for line in whole.split(b"\n"))
            display = loads_display(json.dumps(first["display"]))
            recording = Recording(dict(first["tests"]), str(first["version"]), str(first["seed"]), display)
            left = set(recording.tests)
            for line in lines:
                result = result_from_entry(line["result"])
                left.remove(result.test)  # A KeyError for a second result, or one of another test.
                recording.add(result, hidden=line["hidden"], unsupported=line["unsupported"])
        except (ValueError, TypeError, KeyError, DisplayError) as error:
            raise ResultsError(f"{self._path} is not a recording: {error!r}") from error
        return recording

    def begin(self, recording: Recording) -> None:
        """Write what the recording is of, before any result."""
        of_tests = ("results", "hidden", "unsupported")
        self._append({name: value for name, value in asdict(recording).items() if name not in of_tests})

    def add(self, result: RunResult, *, hidden: bool, unsupported: Sequence[str] = ()) -> None:
        """Write a test's result, and what there is to say of it."""
        self._append({"result": asdict(result), "hidden": hidden, "unsupported": unsupported})

    def _append(self, line: dict[str, Any]) -> None:
        with self._lock, self._path.open("ab") as file:
            file.write(json.dumps(line).encode() + b"\n")
            file.flush()
            os.fsync(file.fileno())
