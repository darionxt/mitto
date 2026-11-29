"""Tests of the Sanitizer API's Sanitizer in the Page program: its constructor, get(), the checks of a configuration, the
order of what get() lists, and each modifier.

tests/sanitizer_cases.js makes Sanitizers and reads what each case gives or throws. The record of what Chrome 157 gave for
the same script is tests/data/sanitizer_cases.json, taken from headless Chrome for Testing over HTTP, as
tests/data/shadow_dom_cases.json was. These run where MITTO_PAGE_PROGRAM names the Page program, as
tests/test_page_shadow_dom.py does, but for one through a Session, which borrows get() across a frame.
"""

import http.server
import json
import os
import subprocess
import threading
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.local_server import QuietServer

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "sanitizer_cases.js"
_CHROME = _TESTS / "data" / "sanitizer_cases.json"
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _run_cases(program: Path, page: str, cases_file: Path) -> dict[str, str]:
    """Return what each case of `cases_file` gave in the Page program on the markup of `page`."""
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={page}", "-"],
        input=cases_file.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    cases: dict[str, str] = json.loads(result.stdout)
    return cases


def _chrome_cases(record_file: Path) -> dict[str, str]:
    record = json.loads(record_file.read_text(encoding="utf-8"))
    cases: dict[str, str] = record["cases"]
    return cases


_CHROME_CASES = _chrome_cases(_CHROME)


@pytest.fixture(scope="module")
def page_cases(program: Path) -> dict[str, str]:
    """Return what each case gave in the Page program."""
    return _run_cases(program, _PAGE, _CASES)


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_case_gives_what_chrome_gave(page_cases: dict[str, str], name: str) -> None:
    assert page_cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(page_cases: dict[str, str]) -> None:
    assert sorted(page_cases) == sorted(_CHROME_CASES)


# get() of another frame's Sanitizer, borrowed from this one's prototype, and the other way round: Chrome for Testing
# 157.0.8103.79 makes the objects in the receiver's realm, true for each.
_BORROWED_GET = """(() => {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const other = frame.contentWindow;
  const config = Sanitizer.prototype.get.call(new other.Sanitizer({elements: ["b"]}));
  const own = other.Sanitizer.prototype.get.call(new Sanitizer({}));
  return JSON.stringify([Object.getPrototypeOf(config) === other.Object.prototype,
                         Object.getPrototypeOf(config.elements) === other.Array.prototype,
                         Object.getPrototypeOf(config.elements[0]) === other.Object.prototype,
                         Object.getPrototypeOf(config.elements[0].removeAttributes) === other.Array.prototype,
                         Object.getPrototypeOf(own) === Object.prototype,
                         Object.getPrototypeOf(own.removeElements) === Array.prototype]);
})()"""


@pytest.fixture
def page_url() -> Iterator[str]:
    """Serve an empty HTML document at 127.0.0.1, and return its URL."""
    body = b"<!DOCTYPE html><body></body>"

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}/"
    finally:
        server.shutdown()
        server.server_close()


def test_get_makes_its_objects_in_the_receivers_realm(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_BORROWED_GET)

    assert json.loads(result) == [True] * 6
