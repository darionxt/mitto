"""Files and DataTransfer in the Page program, as Chrome 157 gives them.

tests/file_list_cases.js runs on the markup of tests/data/file_list_page.html, and each case's value is compared with what
Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in tests/data/file_list_cases.json: FileList,
an input's files and their value, a copy's files, a structured clone of a FileList, and a DataTransfer that a script
made, with its items, types, data and files. docs/runtime.md, "Forms", says what a Page does.
"""

import http.server
import json
import os
import sqlite3
import subprocess
import threading
from collections.abc import Iterator
from contextlib import closing
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "file_list_cases.js"
_PAGE = (_TESTS / "data" / "file_list_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "file_list_cases.json").read_text(encoding="utf-8"))[
    "cases"
]


@pytest.fixture(scope="module")
def cases() -> dict[str, str]:
    """Return what each case gave in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={_PAGE}", "-"],
        input=_CASES.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    page_cases: dict[str, str] = json.loads(result.stdout)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_file_list_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


# What a page and its about:blank frame hear of DataTransferItem.getAsString()'s callbacks, as headless Chrome for Testing
# 157.0.8103.79 gave it: the frame gives the parent's bound postMessage, which no script frame runs, so the frame is its
# sender, and a function of the parent that the frame gives queues the parent's bound postMessage as a microtask, which
# runs once the callback has returned, when the parent is the incumbent again.
_INCUMBENT_SCRIPT = """
  (async () => {
    const frame = document.createElement("iframe");
    document.body.appendChild(frame);
    const heard = [];
    window.addEventListener("message", (e) =>
      heard.push(`${e.data}:${e.source === window ? "parent" : e.source === frame.contentWindow ? "frame" : "other"}`));
    const transfer = new DataTransfer();
    transfer.items.add("x", "text/plain");
    const item = transfer.items[0];
    frame.contentWindow.Function(
      "item", "target", 'item.getAsString(target.postMessage.bind(target, "direct", "*", []));')(item, window);
    function parentCallback() {
      queueMicrotask(window.postMessage.bind(window, "microtask", "*"));
    }
    frame.contentWindow.Function("item", "callback", "item.getAsString(callback);")(item, parentCallback);
    for (let i = 0; i < 50 && heard.length < 2; i++) await new Promise((resolve) => setTimeout(resolve, 10));
    return heard.sort().join(",");
  })()
"""


@pytest.fixture
def page_url(native_library: Any) -> Iterator[str]:
    """The URL of an empty page on a server on 127.0.0.1, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    body = b'<!DOCTYPE html><meta charset="utf-8"><body>'

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    yield f"http://127.0.0.1:{server.server_address[1]}/page"
    server.shutdown()
    server.server_close()


def test_get_as_string_calls_back_with_the_incumbent_that_gave_the_callback(page_url: str) -> None:
    with mitto.Session() as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(_INCUMBENT_SCRIPT, timeout=_TIMEOUT_SECONDS) == "direct:frame,microtask:parent"


_STORE_FILE_LIST = """
  new Promise((resolve) => {
    const request = indexedDB.open("legacy", 1);
    request.onupgradeneeded = () => request.result.createObjectStore("s");
    request.onsuccess = () => {
      const transaction = request.result.transaction("s", "readwrite");
      transaction.objectStore("s").put({ files: new DataTransfer().files }, 1);
      transaction.oncomplete = () => resolve("stored");
    };
  })
"""
_READ_FILE_LIST = """
  new Promise((resolve) => {
    const request = indexedDB.open("legacy", 1);
    request.onsuccess = () => {
      const get = request.result.transaction("s").objectStore("s").get(1);
      get.onsuccess = () => {
        const files = get.result.files;
        resolve([Object.prototype.toString.call(files), files instanceof FileList, files.length, String(files.item(0)),
          String(files[0])].join(","));
      };
    };
  })
"""


def test_a_file_list_that_a_runtime_without_its_class_stored_reads_back_empty(page_url: str, tmp_path: Path) -> None:
    # A Runtime without FileList's class wrote an empty FileList as its object of no class, the host object '?' with
    # index 0, where it now writes Blink's tag 'l' with a length of 0: both require 'l' in the trailer.
    storage = tmp_path / "storage"
    with mitto.Session(_storage=storage) as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(_STORE_FILE_LIST, timeout=_TIMEOUT_SECONDS) == "stored"
    # The connection's own context commits, and closing() closes it, which Windows needs before the next Session can
    # take the directory.
    with closing(sqlite3.connect(storage / "IndexedDB")) as database, database:
        rows = [
            (rowid, value)
            for rowid, value in database.execute("SELECT rowid, value FROM entries")
            if value.count(b"\\l\x00") == 1
        ]
        assert len(rows) == 1
        rowid, value = rows[0]
        database.execute("UPDATE entries SET value = ? WHERE rowid = ?", (value.replace(b"\\l\x00", b"\\?\x00"), rowid))
    with mitto.Session(_storage=storage) as session, session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
        assert page.evaluate(_READ_FILE_LIST, timeout=_TIMEOUT_SECONDS) == "[object FileList],true,0,null,undefined"
