"""Tests of Trusted Types' policies and objects in the Page program, with no enforcement: createPolicy() and the default
policy, the callbacks, TrustedHTML, TrustedScript and TrustedScriptURL, emptyHTML and emptyScript, getPropertyType(),
getTypeMapping(), the sinks that take a trusted type's data, and eval() of a TrustedScript.

tests/trusted_types_cases.js makes policies and reads what each case gives or throws. The record of what Chrome 157 gave
for the same script is tests/data/trusted_types_cases.json, taken from headless Chrome for Testing over HTTP, as
tests/data/shadow_dom_cases.json was. These run where MITTO_PAGE_PROGRAM names the Page program, as
tests/test_page_shadow_dom.py does, but for one through a Session, which needs a frame and a worker.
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
_CASES = _TESTS / "trusted_types_cases.js"
_CHROME = _TESTS / "data" / "trusted_types_cases.json"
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


# A removed frame's trustedTypes makes no policy, even one read through another window's getter; a borrowed
# getTypeMapping() makes its object in the caller's realm; a frame's policy with this window's createParserOptions
# callback, called through this window's method, gives the callback its options and their Sanitizer in this window's
# realm; a policy's callback has the realm that gave it as its incumbent, which a bound postMessage() names as the
# source; and a worker's policies evaluate a TrustedScript, with no createParserOptions(), as Chrome for Testing
# 157.0.8103.79 gave for the same script.
_FRAME_AND_WORKER = """(async () => {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const other = frame.contentWindow;
  const getter = Object.getOwnPropertyDescriptor(window, "trustedTypes").get;
  const factory = getter.call(other);
  const before = [factory.createPolicy("a").name, factory === other.trustedTypes].join();
  const borrowed = trustedTypes.getTypeMapping.call(other.trustedTypes);
  const mapping = [Object.getPrototypeOf(borrowed) === Object.prototype,
                   Object.getPrototypeOf(borrowed.script) === Object.prototype].join();
  let parserRealms;
  const parserPolicy = other.trustedTypes.createPolicy("cpo", {createParserOptions: (input) => {
    parserRealms = [Object.getPrototypeOf(input) === Object.prototype, input.sanitizer instanceof Sanitizer,
                    input.sanitizer instanceof other.Sanitizer].join();
  }});
  TrustedTypePolicy.prototype.createParserOptions.call(parserPolicy, {sanitizer: {elements: ["b"]}});
  const policy = other.eval('trustedTypes.createPolicy("inc", {createHTML: parent.postMessage.bind(parent)})');
  const message = new Promise((resolve) => {
    window.onmessage = (e) => resolve(e.source === other ? "iframe" : e.source === window ? "parent" : String(e.source));
  });
  policy.createHTML("hi", "*");
  const incumbent = await message;
  frame.remove();
  let detached;
  try { factory.createPolicy("b"); detached = "no throw"; } catch (e) { detached = e.name + ": " + e.message; }
  const source = `const p = trustedTypes.createPolicy("w", {createScript: (s) => s});
    postMessage([eval(p.createScript("1+1")), String(trustedTypes.emptyScript), trustedTypes.isScript(p.createScript("x")),
                 typeof TrustedHTML, self.trustedTypes === trustedTypes,
                 "createParserOptions" in TrustedTypePolicy.prototype, typeof TrustedHTMLParserOptions]);`;
  const worker = new Worker(URL.createObjectURL(new Blob([source], {type: "text/javascript"})));
  const fromWorker = await new Promise((resolve) => {
    worker.onmessage = (e) => resolve(e.data);
    worker.onerror = (e) => resolve("error " + e.message);
  });
  worker.terminate();
  return JSON.stringify([before, mapping, parserRealms, incumbent, detached, fromWorker]);
})()"""
_FRAME_AND_WORKER_CHROME = [
    "a,true",
    "true,true",
    "true,true,false",
    "iframe",
    "InvalidStateError: Failed to execute 'createPolicy' on 'TrustedTypePolicyFactory': The document is detached.",
    [2, "", True, "function", True, False, "undefined"],
]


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


def test_frames_and_workers_policies(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_FRAME_AND_WORKER)

    assert json.loads(result) == _FRAME_AND_WORKER_CHROME


def test_a_throwing_accessor_reaches_get_type_mapping_s_caller(program: Path) -> None:
    # Blink's PopulateTypeMapping() goes through the objects' prototypes and checks each step, so a page's throwing
    # accessor there ends Chrome's renderer, which no record holds; a Page throws the accessor's error instead.
    script = """(() => {
      Object.defineProperty(Object.prototype, "embed", {get() { throw new RangeError("accessor"); }, configurable: true});
      try {
        trustedTypes.getTypeMapping();
        return "no throw";
      } catch (e) {
        return e.name + ": " + e.message;
      } finally {
        delete Object.prototype.embed;
      }
    })()"""
    result = subprocess.run(
        [program, f"--html={_PAGE}", script],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stdout.strip(), result.stderr) == (0, "RangeError: accessor", "")
