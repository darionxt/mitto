"""Button commands, popover targets and the popover and dialog commands in the Page program, as Chrome 157 gives them.

tests/button_command_cases.js runs on the markup of tests/data/button_command_page.html, and each case's value is
compared with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in
tests/data/button_command_cases.json: command and commandForElement, the CommandEvent at a command's target, the
commands that Chrome does not enable, buttons of forms, shadow trees and reference targets, the popover and dialog
commands, popoverTargetElement and the activation of a button's or an input's popover target. Chrome for Testing gave
the same record with --disable-blink-features=CleanUpActivationBehavior, under which Blink runs these activations as a
DOMActivate's default handlers, so the Page runs the cases in both ways. The composition of a command's events without
ShadowRootReferenceTarget is tested apart, and so are, in a Page that a Session opened, the toggle events that a task
fires, a dialog's close events, and dialog commands in a removed frame. docs/runtime.md, "Forms", says what a Page
does.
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
_CASES = _TESTS / "button_command_cases.js"
_PAGE = (_TESTS / "data" / "button_command_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads((_TESTS / "data" / "button_command_cases.json").read_text(encoding="utf-8"))[
    "cases"
]
_LEGACY_FLAG = "--disable-blink-features=CleanUpActivationBehavior"


@pytest.fixture(scope="module", params=[(), (_LEGACY_FLAG,)], ids=["clean-up", "legacy"])
def cases(request: pytest.FixtureRequest) -> dict[str, str]:
    """Return what each case gave in the Page program, with the flags of the parameter, or skip without a program."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    flags: tuple[str, ...] = request.param
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, *flags, f"--html={_PAGE}", "-"],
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
def test_a_button_command_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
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


# A command inside a shadow tree and the toggle events of the dialog and the popover that commands show there:
# composed with ShadowRootReferenceTarget, as Chrome 157 has it, and not without it. What Chrome for Testing
# 157.0.8103.79 gave for this script, twice with each, the second time with
# --disable-blink-features=ShadowRootReferenceTarget.
_COMPOSED = """(() => {
  document.body.innerHTML = "<div id=host></div>";
  const root = document.getElementById("host").attachShadow({ mode: "open" });
  root.innerHTML = "<button id=b commandfor=t command=--x></button><div id=t></div>" +
    "<button id=s commandfor=d command=show-modal></button><dialog id=d></dialog>" +
    "<button id=p commandfor=q command=toggle-popover></button><div id=q popover></div>";
  const seen = [];
  const outside = (e) => seen.push("document:" + e.type + ":" + e.composed);
  for (const type of ["command", "beforetoggle"]) document.addEventListener(type, outside, { capture: true });
  root.getElementById("t").addEventListener("command", (e) => seen.push("target:" + e.composed));
  root.getElementById("d").addEventListener("beforetoggle", (e) => {
    if (e.source) seen.push("dialog:" + e.composed + ":" + e.source.id);
  });
  root.getElementById("q").addEventListener("beforetoggle", (e) => {
    seen.push("popover:" + e.newState + ":" + e.composed);
  });
  root.getElementById("b").click();
  root.getElementById("s").click();
  root.getElementById("d").close();
  root.getElementById("p").click();
  root.getElementById("p").click();
  for (const type of ["command", "beforetoggle"]) document.removeEventListener(type, outside, { capture: true });
  document.body.textContent = "";
  return JSON.stringify(seen);
})()"""

_COMPOSED_IN_CHROME: dict[tuple[str, ...], list[str]] = {
    (): ["target:true", "dialog:true:s", "popover:open:true", "popover:closed:true"],
    ("--disable-blink-features=ShadowRootReferenceTarget",): [
        "target:false",
        "dialog:false:s",
        "popover:open:false",
        "popover:closed:false",
    ],
}


@pytest.mark.parametrize("flags", list(_COMPOSED_IN_CHROME))
def test_the_events_of_a_command_are_composed_with_reference_targets(flags: tuple[str, ...]) -> None:
    assert json.loads(_run_program(_COMPOSED, *flags)) == _COMPOSED_IN_CHROME[flags]


# The toggle events of a popover command, a popover target and the dialog commands, which a task fires, and a dialog's
# close events, which the next animation frame fires, apart, as their order is the event loop's: what Chrome for
# Testing 157.0.8103.79 gave for this script, twice. Their source is the invoker, and two commands before the task fold
# into one event, whose source is the last.
_TOGGLE_EVENTS = """(async () => {
  const tick = () => new Promise((resolve) => setTimeout(resolve, 30));
  const frame = () => new Promise((resolve) => requestAnimationFrame(() => setTimeout(resolve, 0)));
  const named = (node) => (node === null ? "null" : node.id || node.nodeName);
  const log = (events) => (e) =>
    events.push(e.type + "(" + [e.oldState, e.newState, named(e.source), e.composed].join(",") + ")");
  document.body.innerHTML = "<button id=b commandfor=p command=toggle-popover></button><div id=p popover></div>" +
    "<button id=t popovertarget=q></button><div id=q popover></div>" +
    "<button id=s commandfor=d command=show-modal></button><button id=c commandfor=d command=close value=v></button>" +
    "<button id=r commandfor=d command=request-close value=w></button><dialog id=d></dialog>";
  const $ = (id) => document.getElementById(id);
  const results = {};
  let events = [];
  $("p").addEventListener("toggle", log(events));
  $("b").click();
  await tick();
  $("b").click();
  await tick();
  $("b").click();
  $("b").click();
  await tick();
  results.command = events.join(" ");
  events = [];
  $("q").addEventListener("toggle", log(events));
  $("t").click();
  await tick();
  $("t").click();
  await tick();
  results.target = events.join(" ");
  events = [];
  const closes = [];
  $("d").addEventListener("toggle", log(events));
  $("d").addEventListener("close", () => closes.push($("d").returnValue));
  $("s").click();
  await tick();
  $("c").click();
  await frame();
  await tick();
  $("s").click();
  await tick();
  $("r").click();
  await frame();
  await tick();
  results.dialog = events.join(" ");
  results.close = closes.join(" ");
  document.body.textContent = "";
  return JSON.stringify(results);
})()"""

_TOGGLE_EVENTS_IN_CHROME = {
    "command": "toggle(closed,open,b,true) toggle(open,closed,b,true) toggle(closed,closed,b,true)",
    "target": "toggle(closed,open,t,true) toggle(open,closed,t,true)",
    "dialog": (
        "toggle(closed,open,s,true) toggle(open,closed,c,true) toggle(closed,open,s,true) toggle(open,closed,r,true)"
    ),
    "close": "v w",
}


# Dialog commands whose command listener removed the dialog's frame, and a script's calls on a dialog of a removed
# frame: what Chrome for Testing 157.0.8103.79 gave for this script, twice. close and request-close find the dialog in
# a document that is not active, and leave it open, and so does a request to close whose cancel listener removes the
# frame; show-modal opens nothing; showModal() throws; close() closes it.
_REMOVED_FRAME = """(() => {
  const made = (markup) => {
    const frame = document.createElement("iframe");
    document.body.append(frame);
    const doc = frame.contentDocument;
    doc.body.innerHTML = markup;
    return [frame, (id) => doc.getElementById(id)];
  };
  const markup = "<button id=s commandfor=d command=show-modal></button>" +
    "<button id=c commandfor=d command=close value=v></button>" +
    "<button id=r commandfor=d command=request-close value=w></button><dialog id=d></dialog>";
  const results = {};
  for (const [name, id, opened] of [["close", "c", true], ["request-close", "r", true], ["show-modal", "s", false]]) {
    const [frame, $] = made(markup);
    if (opened) $("d").showModal();
    const events = [];
    for (const type of ["beforetoggle", "cancel"]) $("d").addEventListener(type, () => events.push(type));
    $("d").addEventListener("command", () => frame.remove(), { once: true });
    $(id).click();
    results[name] = [$("d").open, JSON.stringify($("d").returnValue), events.join(" ")].join(",");
  }
  for (const [name, call] of [["request-close in cancel", (d) => d.requestClose("x")],
    ["request-close command in cancel", (d, $) => $("r").click()]]) {
    const [frame, $] = made(markup);
    $("d").showModal();
    $("d").addEventListener("cancel", () => frame.remove(), { once: true });
    call($("d"), $);
    results[name] = [$("d").open, JSON.stringify($("d").returnValue)].join(",");
  }
  const [frame, $] = made("<dialog id=d></dialog><dialog id=e></dialog><dialog id=f></dialog>");
  $("e").show();
  $("f").show();
  frame.remove();
  let thrown = "none";
  try {
    $("d").showModal();
  } catch (e) {
    thrown = e.name + ": " + e.message;
  }
  $("e").requestClose("x");
  $("f").close("y");
  results.scripts = [thrown, $("d").open, $("e").open, $("f").open, $("f").returnValue].join(",");
  document.body.textContent = "";
  return JSON.stringify(results);
})()"""

_REMOVED_FRAME_IN_CHROME = {
    "close": 'true,"",',
    "request-close": 'true,"",',
    "show-modal": 'false,"",',
    "request-close in cancel": 'true,""',
    "request-close command in cancel": 'true,""',
    "scripts": (
        "InvalidStateError: Failed to execute 'showModal' on 'HTMLDialogElement': Invalid for dialogs within documents "
        "that are not fully active.,false,true,false,y"
    ),
}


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


def test_the_toggle_events_of_commands_name_their_invokers(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_TOGGLE_EVENTS, timeout=_TIMEOUT_SECONDS)

    assert json.loads(result) == _TOGGLE_EVENTS_IN_CHROME


def test_dialog_commands_in_a_removed_frame_do_nothing(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_REMOVED_FRAME, timeout=_TIMEOUT_SECONDS)

    assert json.loads(result) == _REMOVED_FRAME_IN_CHROME
