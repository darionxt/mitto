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
the Page program, against what --dump-dom gave.
"""

import json
import os
import subprocess
from pathlib import Path

import pytest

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
    return page_cases


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_selected_content_case_gives_what_chrome_gives(cases: dict[str, str], name: str) -> None:
    assert cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(cases: dict[str, str]) -> None:
    assert list(cases) == list(_CHROME_CASES)


# Copying an option of 200,000 children into a selectedcontent, and replaceChildren() of 100,000 nodes, each timed by
# the Page program's clock. They take tens of milliseconds where a step compared each node with those before it, as
# Node::ConvertNodeUnionsIntoNodes() once did, would take seconds.
_TIMING_SCRIPT = """(() => {
  const holder = document.createElement("div");
  document.body.append(holder);
  holder.innerHTML = "<select><button><selectedcontent></selectedcontent></button><option>a</option><option></option></select>";
  const select = holder.firstChild;
  const fragment = document.createDocumentFragment();
  for (let i = 0; i < 200000; i++) fragment.append(document.createElement("i"));
  select.options[1].append(fragment);
  let start = performance.now();
  select.selectedIndex = 1;
  const copy = performance.now() - start;
  const div = document.createElement("div");
  const nodes = Array.from({ length: 100000 }, (_, i) => document.createTextNode(String(i)));
  start = performance.now();
  div.replaceChildren(...nodes);
  const replace = performance.now() - start;
  return JSON.stringify({ copy, replace, copied: select.querySelector("selectedcontent").childNodes.length });
})()"""
_COPY_BUDGET_MS = 1000
_REPLACE_BUDGET_MS = 500
# The sanitizer jobs set these for their builds, which run five to ten times as slowly, so the budgets don't hold there;
# the cases above copy as many children there all the same.
_SANITIZER_ENV_VARS = ("ASAN_OPTIONS", "UBSAN_OPTIONS")


@pytest.mark.alone
def test_copying_and_replacing_many_children_takes_time_in_proportion() -> None:
    """A selectedcontent copy and replaceChildren() do no step that compares each node with those before it.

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
