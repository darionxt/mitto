"""Selectedcontent, datalist and showPicker() in the Page program, as Chrome 157 gives them.

tests/selected_content_cases.js runs on the markup of tests/data/selected_content_page.html, and each case's value is
compared with what Chrome for Testing 157.0.8103.79 gave for the same script on the same markup, in
tests/data/selected_content_cases.json: what parsing and scripts copy into a select's selectedcontent elements and when,
the ones that copy nothing, a datalist's options, an input's list, showPicker()'s checks, and which options watch their
descendants with a mutation observer of their own, as the order of a page's observer and a microtask shows.
docs/runtime.md, "Forms", says what a Page does.

The order cases, "own observer: ...", gave the same values in Chrome for Testing with --dump-dom and no DevTools protocol
attached, run by the page itself. A recording over the DevTools protocol makes Blink's MayHaveMutationObservers() true in
every document, so whether such an option's observer turns off setTextContent()'s same-text fast path runs on its own in
the Page program, against what --dump-dom gave, as does what an option adopted from a frame that goes does, in a Page
that a Session opened, since the Page program's --html page has no frames.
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

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_TESTS = Path(__file__).resolve().parent
_CASES = _TESTS / "selected_content_cases.js"
_PAGE = (_TESTS / "data" / "selected_content_page.html").read_text(encoding="utf-8")
_CHROME_CASES: dict[str, str] = json.loads(
    (_TESTS / "data" / "selected_content_cases.json").read_text(encoding="utf-8")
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
    assert list(page_cases) == list(_CHROME_CASES)
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_selected_content_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


# Copying an option of 200,000 children into a selectedcontent, and replaceChildren() of 100,000 nodes, each timed by
# the Page program's clock. They take tens of milliseconds where a step compared each node with those before it, as
# Node::ConvertNodeUnionsIntoNodes() once did, would take seconds. Filling that option and clearing it are timed too:
# they would take minutes if the option read its whole text for each child that comes or goes.
_TIMING_SCRIPT = """(() => {
  const holder = document.createElement("div");
  document.body.append(holder);
  holder.innerHTML = "<select><button><selectedcontent></selectedcontent></button><option>a</option><option></option></select>";
  const select = holder.firstChild;
  const fragment = document.createDocumentFragment();
  for (let i = 0; i < 200000; i++) fragment.append(document.createElement("i"));
  let start = performance.now();
  select.options[1].append(fragment);
  const fill = performance.now() - start;
  start = performance.now();
  select.selectedIndex = 1;
  const copy = performance.now() - start;
  const div = document.createElement("div");
  const nodes = Array.from({ length: 100000 }, (_, i) => document.createTextNode(String(i)));
  start = performance.now();
  div.replaceChildren(...nodes);
  const replace = performance.now() - start;
  const copied = select.querySelector("selectedcontent").childNodes.length;
  start = performance.now();
  select.options[1].textContent = "";
  const clear = performance.now() - start;
  return JSON.stringify({ fill, copy, replace, clear, copied });
})()"""
_COPY_BUDGET_MS = 1000
_REPLACE_BUDGET_MS = 500
_FILL_BUDGET_MS = 5000
# The sanitizer jobs set these for their builds, which run five to ten times as slowly, so the budgets don't hold there;
# the cases above copy as many children there all the same.
_SANITIZER_ENV_VARS = ("ASAN_OPTIONS", "UBSAN_OPTIONS")


@pytest.mark.alone
def test_copying_and_replacing_many_children_takes_time_in_proportion() -> None:
    """A selectedcontent copy, replaceChildren() and an option's children do no step that goes over the others each time.

    On a sanitizer build it skips: the hosted sanitizer runners run five to ten times as slowly, so the budgets don't
    fit there. Only the budgets skip; the cases above copy 200,000 children and replace 100,000 nodes there all the same.
    """
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    if any(name in os.environ for name in _SANITIZER_ENV_VARS):
        pytest.skip("a sanitizer build, whose clock these budgets don't fit")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_TIMING_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    timings: dict[str, float] = json.loads(result.stdout)
    assert timings["copied"] == 200000
    assert timings["copy"] < _COPY_BUDGET_MS
    assert timings["replace"] < _REPLACE_BUDGET_MS
    assert timings["fill"] < _FILL_BUDGET_MS
    assert timings["clear"] < _FILL_BUDGET_MS


# A menu list's selected option with an element child has a mutation observer of its own, whose registration makes the
# document one that may have mutation observers, as Blink's AddMutationObserverTypes() records it: from then on, a
# textContent of the same text replaces a sole Text child. An option of text only, or one that is not selected, has none.
# Chrome for Testing 157.0.8103.79 wrote "true|true|true|false" for this script, run by the page itself, with --dump-dom
# and no DevTools protocol attached.
_OWN_OBSERVER_DOCUMENT_SCRIPT = """(() => {
  const same = () => {
    const d = document.createElement("div");
    d.textContent = "same";
    const first = d.firstChild;
    d.textContent = "same";
    return d.firstChild === first;
  };
  const results = [same()];
  const s = document.createElement("select");
  s.innerHTML = "<option>a</option>";
  results.push(same());
  s.innerHTML = "<option>a</option><option><b>b</b></option>";
  results.push(same());
  s.selectedIndex = 1;
  results.push(same());
  return results.join("|");
})()"""


def test_an_option_of_its_own_observer_makes_its_document_one_of_observers() -> None:
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_OWN_OBSERVER_DOCUMENT_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr, result.stdout) == (0, "", "true|true|true|false\n")


# Selecting each of two options with an element child in turn, 200,000 times, and changing the selected one's text, timed
# by the Page program's clock. Each selection gives the option a new observer of its own, which the change activates
# before any delivery: tens of milliseconds where a step compared each with those that wait, as the list of active
# observers once did, would take seconds.
_ALTERNATION_SCRIPT = """(() => {
  const select = document.createElement("select");
  select.innerHTML = "<option><b>a</b></option><option><b>b</b></option>";
  const texts = [select.options[0].firstChild.firstChild, select.options[1].firstChild.firstChild];
  const start = performance.now();
  for (let i = 0; i < 200000; i++) {
    select.selectedIndex = i % 2;
    texts[i % 2].data = String(i);
  }
  return String(performance.now() - start);
})()"""
_ALTERNATION_BUDGET_MS = 1000


@pytest.mark.alone
def test_alternating_options_of_their_own_observers_takes_time_in_proportion() -> None:
    """Activating an option's new observer does no step that compares it with each observer that waits.

    On a sanitizer build it skips, as the test above does.
    """
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    if any(name in os.environ for name in _SANITIZER_ENV_VARS):
        pytest.skip("a sanitizer build, whose clock these budgets don't fit")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_ALTERNATION_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    assert float(result.stdout) < _ALTERNATION_BUDGET_MS


# Once a deselected option has had an observer of its own, 200,000 changes to a Text node 2,000 elements deep in another
# document, which has had no observer, timed by the Page program's clock. That document's changes look for no
# registrations on their ancestors, as Blink asks the target's document: a few milliseconds where a walk up the tree for
# each change, as once came whenever any document had an observer, would take a second or more.
_OTHER_DOCUMENT_SCRIPT = """(() => {
  const select = document.createElement("select");
  select.innerHTML = "<option><b>a</b></option><option>b</option>";
  select.selectedIndex = 1;
  const other = document.implementation.createHTMLDocument("");
  let node = other.body;
  for (let i = 0; i < 2000; i++) node = node.appendChild(other.createElement("div"));
  const text = node.appendChild(other.createTextNode("x"));
  const start = performance.now();
  for (let i = 0; i < 200000; i++) text.data = i & 1 ? "y" : "x";
  return String(performance.now() - start);
})()"""
_OTHER_DOCUMENT_BUDGET_MS = 500


@pytest.mark.alone
def test_a_document_of_no_observer_looks_for_none_after_an_option_s_observer() -> None:
    """Changes in a document that has had no observer walk no ancestors, whatever other documents have had.

    On a sanitizer build it skips, as the tests above do.
    """
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    if any(name in os.environ for name in _SANITIZER_ENV_VARS):
        pytest.skip("a sanitizer build, whose clock these budgets don't fit")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=_OTHER_DOCUMENT_SCRIPT,
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    assert float(result.stdout) < _OTHER_DOCUMENT_BUDGET_MS


# An option adopted from a frame keeps its own observer, whose execution context stays the frame's window: while the
# frame stays, a change to its descendants queues the delivery of observers, and once the frame has gone it queues
# none, as Blink's ActivateObserver() skips an observer whose context has gone; so does a page's observer made in that
# frame, which keeps its record for takeRecords(). Chrome for Testing 157.0.8103.79 wrote
# "observer,micro|micro,observer|micro,observer|1" for this script, run by the page itself, with --dump-dom and no
# DevTools protocol attached. Frames need a Page that a Session opened, since the Page program's --html page has none.
_FRAMES_SCRIPT = """(async () => {
  const microtask = () => new Promise((resolve) => queueMicrotask(resolve));
  const settle = async () => {
    for (let i = 0; i < 4; i++) await microtask();
  };
  const order = async (change) => {
    await settle();
    const log = [];
    const observer = new MutationObserver(() => log.push("observer"));
    observer.observe(document.body, { attributes: true });
    change();
    queueMicrotask(() => log.push("micro"));
    document.body.toggleAttribute("data-own");
    await settle();
    observer.disconnect();
    return log.join(",");
  };
  const frame = () => {
    const element = document.createElement("iframe");
    document.body.append(element);
    return element;
  };
  const adopted = () => {
    const element = frame();
    element.contentDocument.body.innerHTML = "<select><option><span>a</span></option></select>";
    const option = element.contentDocument.querySelector("option");
    document.body.append(option);
    return [element, option];
  };
  const results = [];
  {
    const [element, option] = adopted();
    results.push(await order(() => (option.firstChild.firstChild.data = "b")));
    element.remove();
    option.remove();
  }
  {
    const [element, option] = adopted();
    element.remove();
    results.push(await order(() => (option.firstChild.firstChild.data = "b")));
    option.remove();
  }
  {
    const element = frame();
    const observer = new element.contentWindow.MutationObserver(() => {});
    const target = document.createElement("div");
    observer.observe(target, { attributes: true });
    element.remove();
    results.push(await order(() => target.setAttribute("a", "1")));
    results.push(observer.takeRecords().length);
  }
  return results.join("|");
})()"""
_FRAMES_PAGE = b"<!DOCTYPE html><body>"


class _PageHandler(http.server.BaseHTTPRequestHandler):
    """Serves the empty page at any path."""

    def do_GET(self) -> None:
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(_FRAMES_PAGE)))
        self.end_headers()
        self.wfile.write(_FRAMES_PAGE)

    def log_message(self, format: str, *args: Any) -> None:
        pass


def test_an_observer_whose_frame_has_gone_queues_no_delivery() -> None:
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
            result = page.evaluate(_FRAMES_SCRIPT, timeout=_TIMEOUT_SECONDS)
    finally:
        server.shutdown()
        server.server_close()
    assert result == "observer,micro|micro,observer|micro,observer|1"
