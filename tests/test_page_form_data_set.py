"""A form's entry list and its reset in the Page program, as Chrome 157 gives them.

tests/form_data_set_cases.js runs on the markup of tests/data/form_data_set_page.html, and each case's value is compared
with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in
tests/data/form_data_set_cases.json: the entries of each control in `new FormData(form, submitter)`, the submitter's
checks, the formdata event, reset() of each control with its reset event, formResetCallback, and reset buttons. Reset
buttons without CleanUpActivationBehavior, a form of a removed frame in a Page that a Session opened, and the time of
an entry list of many controls under one dir=auto are tested apart. docs/runtime.md, "Forms", says what a Page does.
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
_CASES = _TESTS / "form_data_set_cases.js"
_PAGE = (_TESTS / "data" / "form_data_set_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "form_data_set_cases.json").read_text(encoding="utf-8"))[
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
def test_a_form_data_set_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


def _run_program(script: str, *flags: str) -> str:
    """Return what `script` gave in the Page program on an empty page, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, *flags, "--html=<!DOCTYPE html><body>", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout


# Reset buttons and a submitter inside a reset button, where Blink runs a button's activation as its DOMActivate's
# default handler: what Chrome for Testing 157.0.8103.79 gave for this script with
# --disable-blink-features=CleanUpActivationBehavior, as it gives with the feature on.
_LEGACY_ACTIVATION = """(() => {
  const form = document.createElement("form");
  form.innerHTML = "<input value=d><input type=reset id=ir><button type=reset id=br>b</button>" +
    "<button type=reset id=bd disabled>b</button><button type=reset id=bc commandfor=x>b</button>";
  document.body.appendChild(form);
  const input = form.querySelector("input");
  const results = [];
  for (const id of ["ir", "br", "bd", "bc"]) {
    input.value = "x";
    let events = 0;
    const count = () => ++events;
    form.addEventListener("reset", count);
    form.querySelector("#" + id).click();
    form.removeEventListener("reset", count);
    results.push(id + ":" + input.value + ":" + events);
  }
  const outer = document.createElement("form");
  outer.innerHTML = "<input value=d><button type=reset id=or></button>";
  const inner = document.createElement("form");
  inner.innerHTML = "<input type=submit id=is>";
  outer.querySelector("#or").appendChild(inner);
  document.body.appendChild(outer);
  outer.querySelector("input").value = "x";
  inner.querySelector("#is").click();
  results.push("submit-in-reset:" + outer.querySelector("input").value);
  form.remove();
  outer.remove();
  return JSON.stringify({legacy: results.join(" ")});
})()"""

_LEGACY_ACTIVATION_IN_CHROME = {"legacy": "ir:d:1 br:d:1 bd:x:0 bc:d:1 submit-in-reset:x"}


@pytest.mark.parametrize("flags", [(), ("--disable-blink-features=CleanUpActivationBehavior",)])
def test_reset_buttons_reset_with_and_without_the_clean_up_feature(flags: tuple[str, ...]) -> None:
    assert json.loads(_run_program(_LEGACY_ACTIVATION, *flags)) == _LEGACY_ACTIVATION_IN_CHROME


# Many controls with a dirname attribute under one form of dir=auto, whose directionality the entry list finds once:
# 2,000 took 129 ms when each control looked at the form's text again, and take about 4 ms on an M4.
_DIRNAME_SCRIPT = """(() => {
  const form = document.createElement("form");
  form.dir = "auto";
  let html = "";
  for (let i = 0; i < 20000; ++i) html += `<input name=n${i} dirname=d${i}>`;
  form.innerHTML = html;
  document.body.appendChild(form);
  const start = performance.now();
  const entries = [...new FormData(form)].length;
  const time = performance.now() - start;
  form.remove();
  return JSON.stringify({entries, time});
})()"""

_DIRNAME_BUDGET_MS = 1000

_SANITIZER_ENV_VARS = ("ASAN_OPTIONS", "UBSAN_OPTIONS")


@pytest.mark.alone
def test_an_entry_list_finds_a_shared_direction_once() -> None:
    """On a sanitizer build it skips: the hosted sanitizer runners run five to ten times as slowly."""
    if any(name in os.environ for name in _SANITIZER_ENV_VARS):
        pytest.skip("a sanitizer build, whose clock this budget doesn't fit")
    timing: dict[str, Any] = json.loads(_run_program(_DIRNAME_SCRIPT))
    assert timing["entries"] == 40000
    assert timing["time"] < _DIRNAME_BUDGET_MS


# Resets of radio groups of many checked attributes, which uncheck only the button they checked before each, as Blink's
# group knows its checked button and the one that last had the focus: one reset of a group and as many resets of a group
# that many times smaller as set as many buttons, so a reset that looks at the whole group for each button takes that
# many times as long. The least of a few rounds is what a busy machine disturbs least.
_RADIO_RESET_RATIO = 16
_RADIO_RESET_SCRIPT = f"""(() => {{
  const formOf = (count) => {{
    const form = document.createElement("form");
    form.innerHTML = "<input type=radio name=g>".repeat(count);
    document.body.appendChild(form);
    // Dirty before their checked attribute comes, so that the setup looks at no group.
    for (const radio of form.children) {{
      radio.checked = false;
      radio.defaultChecked = true;
    }}
    form.firstChild.checked = true;
    return form;
  }};
  const timeOf = (form, resets) => {{
    const start = performance.now();
    for (let i = 0; i < resets; ++i) form.reset();
    return performance.now() - start;
  }};
  const small = formOf(1000);
  const large = formOf(1000 * {_RADIO_RESET_RATIO});
  const times = {{small: Infinity, large: Infinity}};
  for (let round = 0; round < 5; ++round) {{
    times.small = Math.min(times.small, timeOf(small, {_RADIO_RESET_RATIO}));
    times.large = Math.min(times.large, timeOf(large, 1));
  }}
  const checked = [...large.elements].filter((radio) => radio.checked);
  return JSON.stringify({{...times, checked: checked.length, last: checked[0] === large.lastChild}});
}})()"""


def test_a_reset_of_many_checked_radio_buttons_runs_in_proportion() -> None:
    timing: dict[str, Any] = json.loads(_run_program(_RADIO_RESET_SCRIPT))
    assert (timing["checked"], timing["last"]) == (1, True)
    # Halfway between in proportion and as the square of the group's size, on the scale of ratios.
    assert timing["large"] < timing["small"] * _RADIO_RESET_RATIO**0.5, timing


# A form of a frame that was removed, which a page kept: what Chrome for Testing 157.0.8103.79 gave for this script.
# Its reset() does nothing, as Blink's needs the document's frame, while its entry list still has its entries.
_REMOVED_FRAME = """(() => {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  frame.contentDocument.body.innerHTML = "<form><input value=d><input name=n value=v></form>";
  const form = frame.contentDocument.querySelector("form");
  const input = form.querySelector("input");
  let events = 0;
  form.addEventListener("reset", () => ++events);
  input.value = "x";
  frame.remove();
  form.reset();
  let entries;
  try {
    entries = [...new FormData(form)].map(([k, v]) => k + "=" + v).join(",");
  } catch (e) {
    entries = e.name;
  }
  return JSON.stringify({lost: [events, input.value, entries].join(" ")});
})()"""

_REMOVED_FRAME_IN_CHROME = {"lost": "0 x n=v"}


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


def test_a_form_of_a_removed_frame_does_not_reset(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_REMOVED_FRAME)

    assert json.loads(result) == _REMOVED_FRAME_IN_CHROME
