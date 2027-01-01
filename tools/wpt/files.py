"""Where the repository keeps the copies of web-platform-tests and of Khronos' WebGL conformance suite, Chrome's results
and the list of differences."""

from pathlib import Path

__all__ = [
    "CHROME_FILE",
    "DIFFERENCES_FILE",
    "DISPLAY_FILE",
    "KHRONOS_ROOT",
    "TESTS_FILE",
    "WPT_DIRECTORY",
    "WPT_ROOT",
]

WPT_DIRECTORY = Path(__file__).parents[2] / "tests" / "wpt"

WPT_ROOT = WPT_DIRECTORY / "wpt"
"""The copy: a small root of web-platform-tests, with the tools that serve it."""

KHRONOS_ROOT = WPT_DIRECTORY / "khronos"
"""The copy of the chosen tests of Khronos' suite, each file at its own path there, with the suite's licence."""

TESTS_FILE = WPT_DIRECTORY / "tests.json"
"""The tests of both copies, which the copy tool lists."""

CHROME_FILE = WPT_DIRECTORY / "chrome.json"
"""Chrome's results for them, which a recording on the Windows machine writes."""

DISPLAY_FILE = WPT_DIRECTORY / "display.json"
"""What the recording's pages saw of the display, which it writes beside Chrome's results."""

DIFFERENCES_FILE = WPT_DIRECTORY / "differences.json"
"""Where a Page's results differ from Chrome's: the list that a run holds the Page to."""
