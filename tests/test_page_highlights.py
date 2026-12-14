"""The CSS Custom Highlight API's Highlight and CSS.highlights in the Page program, as Chrome 157 has them.

tests/highlight_cases.js runs on tests/data/highlight_page.html, which a local server serves at 127.0.0.1 to a Page
that a Session opened, and each case's value is compared with what Chrome 157 gave for the same script on the same
page, in tests/data/highlight_cases.json: a Highlight's ranges, priority and type, the names of CSS.highlights, their
errors, iterators that see the changes made while they run, and the registry of each window.

The recording comes from the installed Chrome 157.0.8103.39 on Windows, the Persona's platform, headless, and Chrome for
Testing 157.0.8103.79 on macOS gives the same for each case. docs/runtime.md, "Custom highlights", says what a Page does.
"""

import http.server
import json
import os
import subprocess
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

# Longer than any local load and the cases take, even on a busy runner.
_TIMEOUT_SECONDS = 60.0
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "highlight_cases.js").read_text(encoding="utf-8")
_PAGE = (_TESTS / "data" / "highlight_page.html").read_bytes()
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "highlight_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the page at any path, as the recording's server did."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_PAGE)))
        self.end_headers()
        self.wfile.write(_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in a Session's Page, or skip if no Page program lies beside the native library."""
    library_path = _native.find_library()
    if library_path is None:
        pytest.skip(f"no native library; set {_native.LIBRARY_ENV_VAR} to run this test")
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    server = QuietServer(("127.0.0.1", 0), _PageHandler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        url = f"http://127.0.0.1:{server.server_port}/page"
        with mitto.Session() as session, session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)
    finally:
        server.shutdown()
        server.server_close()
    assert isinstance(result, str)
    page_cases: dict[str, str] = json.loads(result)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_highlight_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _evaluate(program: Path, script: str, *options: str) -> str:
    # The outcome of the script as a string, or what it threw, as tests/test_page_known_gaps.py writes one. `options`
    # go to the program before the script.
    wrapped = f"""(async () => {{
        try {{
            const value = await (async () => {{ {script} }})();
            return "value: " + String(value);
        }} catch (error) {{
            return "threw: " + error;
        }}
    }})()"""
    result = subprocess.run(
        [program, *options, "-"],
        input=wrapped,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout.removesuffix("\n")


# After clear(), an iterator that has run out keeps the entry it gave last and no other, as Blink's
# LiveCollectionIterator keeps its last_returned_: Chrome for Testing 157.0.8103.79 with --expose-gc gave the same
# for each script, twice.
_CLEARED = {
    "a Highlight": """const make = () => new StaticRange(
            { startContainer: document, startOffset: 0, endContainer: document, endOffset: 0 });
        const a = make();
        const b = make();
        const collection = new Highlight(a, b);""",
    "CSS.highlights": """const a = new Highlight();
        const b = new Highlight();
        const collection = CSS.highlights;
        collection.set('a', a);
        collection.set('b', b);""",
}


@pytest.mark.parametrize("setup", list(_CLEARED.values()), ids=list(_CLEARED))
def test_an_iterator_that_ran_out_keeps_only_its_last_entry_after_clear(program: Path, setup: str) -> None:
    script = f"""let first;
        let last;
        let control;
        let it;
        (() => {{
            {setup}
            it = collection.values();
            it.next(); it.next(); it.next();
            collection.clear();
            first = new WeakRef(a);
            last = new WeakRef(b);
            control = new WeakRef({{}});
        }})();
        await new Promise((resolve) => setTimeout(resolve));
        gc();
        await new Promise((resolve) => setTimeout(resolve));
        gc();
        return [first.deref() === undefined, last.deref() !== undefined, control.deref() === undefined,
            it.next().done].join();"""

    assert _evaluate(program, script, "--js-flags=--expose-gc") == "value: true,true,true,true"
