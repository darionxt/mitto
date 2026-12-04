"""Form-associated custom elements in the Page program, as Chrome 157 gives them.

tests/form_associated_cases.js runs on the markup of tests/data/form_associated_page.html, whose custom elements upgrade
once the script defines them, and each case's value is compared with what Chrome for Testing 157.0.8103.79 gave for the
same script on the same markup, in tests/data/form_associated_cases.json: the members of ElementInternals that throw for
any other element, form owners with formAssociatedCallback, the disabled state with formDisabledCallback, setValidity()
and what validation reads of it, labels, a form's and a fieldset's lists, and an event handler's scope. In a Page that a
Session opened, a formAssociatedCallback of another frame's realm gets the form in its own realm. docs/runtime.md,
"Forms", says what a Page does.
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
_CASES = _TESTS / "form_associated_cases.js"
_PAGE = (_TESTS / "data" / "form_associated_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "form_associated_cases.json").read_text(encoding="utf-8")
)["cases"]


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
def test_a_form_associated_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


# A formAssociatedCallback of a frame's realm gets a form that had no wrapper in that realm, as Chrome for Testing
# 157.0.8103.79 gave it for the same script: the frame's prototype, and the same object as the window's own.
_CALLBACK_REALM = """(() => {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const other = frame.contentWindow;
  const callback = other.eval("(function (form) { this.seenForm = form; })");
  class RealmControl extends HTMLElement {
    static formAssociated = true;
  }
  RealmControl.prototype.formAssociatedCallback = callback;
  customElements.define("realm-control", RealmControl);
  const div = document.createElement("div");
  div.innerHTML = "<form><realm-control></realm-control></form>";
  const form = div.querySelector("realm-control").seenForm;
  const answer = [
    Object.getPrototypeOf(form) === other.HTMLFormElement.prototype,
    Object.getPrototypeOf(form) === HTMLFormElement.prototype,
    form === div.firstChild,
  ].join(",");
  frame.remove();
  return JSON.stringify({realm: answer});
})()"""

_CALLBACK_REALM_IN_CHROME = {"realm": "true,false,true"}


@pytest.fixture
def page_url() -> Iterator[str]:
    """Serve an empty document at 127.0.0.1, and return its URL."""
    body = b"<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"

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


def test_a_callback_gets_the_form_in_its_own_realm(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_CALLBACK_REALM)

    assert json.loads(result) == _CALLBACK_REALM_IN_CHROME
