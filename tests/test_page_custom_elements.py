"""Tests of custom elements in the Page program: define() and its checks, get(), getName(), whenDefined(), the upgrades
that define(), an insertion and upgrade() start, createElement() and new for a defined name, :defined, the callbacks that
changes of the DOM queue, the parser's construction of defined elements, attachInternals() with ElementInternals, and
scoped registries.

tests/custom_element_cases.js defines custom elements, makes and moves elements of their names and reads what each case
gives or throws, and what the window's error events report; tests/custom_element_reaction_cases.js does the same for the
connected, disconnected, adopted, attribute changed and connected move callbacks, and tests/element_internals_cases.js
for attachInternals(), ElementInternals, CustomStateSet, :state() and a fragment's customized built-in elements, and
tests/scoped_registry_cases.js for new CustomElementRegistry(), initialize() and the registries that elements keep. The
records of what Chrome 157 gave for the same scripts are beside them in tests/data, taken from headless Chrome for
Testing over HTTP, as tests/data/element_cases.json was. These run where MITTO_PAGE_PROGRAM names the Page program, as
tests/test_page_elements.py does. What needs a frame or a page's own scripts, such as
tests/data/custom_element_parser_page.html, runs in a Page that a Session opened, where MITTO_NATIVE_LIBRARY names the
library, with the Page program beside it.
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
_CASES = _TESTS / "custom_element_cases.js"
_CHROME = _TESTS / "data" / "custom_element_cases.json"
_REACTION_CASES = _TESTS / "custom_element_reaction_cases.js"
_REACTION_CHROME = _TESTS / "data" / "custom_element_reaction_cases.json"
_INTERNALS_CASES = _TESTS / "element_internals_cases.js"
_INTERNALS_CHROME = _TESTS / "data" / "element_internals_cases.json"
_SCOPED_CASES = _TESTS / "scoped_registry_cases.js"
_SCOPED_CHROME = _TESTS / "data" / "scoped_registry_cases.json"
_PARSER_CASES = _TESTS / "custom_element_parser_cases.js"
_PARSER_PAGE = _TESTS / "data" / "custom_element_parser_page.html"
_PARSER_CHROME = _TESTS / "data" / "custom_element_parser_cases.json"
# Each page that a document's parser builds, with the script that reads what it did and the record of what Chrome gave.
_PARSER_PAGES = {
    "constructs": (_PARSER_PAGE, _PARSER_CASES, _PARSER_CHROME),
    "opened again": (
        _TESTS / "data" / "custom_element_parser_open_page.html",
        _TESTS / "custom_element_parser_open_cases.js",
        _TESTS / "data" / "custom_element_parser_open_cases.json",
    ),
    "XHTML": (
        _TESTS / "data" / "custom_element_xml_parser_page.xhtml",
        _TESTS / "custom_element_xml_parser_cases.js",
        _TESTS / "data" / "custom_element_xml_parser_cases.json",
    ),
}
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"


@pytest.fixture(scope="module")
def program() -> Path:
    """Return the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    return Path(path)


def _run_cases(program: Path, cases: Path) -> dict[str, str]:
    # The script goes in on standard input, since Windows limits a command line to 32,767 characters.
    result = subprocess.run(
        [program, f"--html={_PAGE}", "-"],
        input=cases.read_text(encoding="utf-8"),
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    gave: dict[str, str] = json.loads(result.stdout)
    return gave


@pytest.fixture(scope="module")
def page_cases(program: Path) -> dict[str, str]:
    """Return what each case gave in the Page program."""
    return _run_cases(program, _CASES)


@pytest.fixture(scope="module")
def page_internals_cases(program: Path) -> dict[str, str]:
    """Return what each case of attachInternals(), ElementInternals and :state() gave in the Page program."""
    return _run_cases(program, _INTERNALS_CASES)


@pytest.fixture(scope="module")
def page_scoped_cases(program: Path) -> dict[str, str]:
    """Return what each case of scoped custom element registries gave in the Page program."""
    return _run_cases(program, _SCOPED_CASES)


@pytest.fixture(scope="module")
def page_reaction_cases(program: Path) -> dict[str, str]:
    """Return what each case of the callbacks that changes of the DOM queue gave in the Page program."""
    return _run_cases(program, _REACTION_CASES)


def _chrome_cases(record_path: Path = _CHROME) -> dict[str, str]:
    record = json.loads(record_path.read_text(encoding="utf-8"))
    cases: dict[str, str] = record["cases"]
    return cases


_CHROME_CASES = _chrome_cases()
_REACTION_CHROME_CASES = _chrome_cases(_REACTION_CHROME)
_INTERNALS_CHROME_CASES = _chrome_cases(_INTERNALS_CHROME)
_SCOPED_CHROME_CASES = _chrome_cases(_SCOPED_CHROME)


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_case_gives_what_chrome_gave(page_cases: dict[str, str], name: str) -> None:
    assert page_cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(page_cases: dict[str, str]) -> None:
    assert sorted(page_cases) == sorted(_CHROME_CASES)


@pytest.mark.parametrize("name", list(_REACTION_CHROME_CASES))
def test_a_reaction_case_gives_what_chrome_gave(page_reaction_cases: dict[str, str], name: str) -> None:
    assert page_reaction_cases.get(name) == _REACTION_CHROME_CASES[name]


def test_the_page_runs_every_reaction_case_that_chrome_ran(page_reaction_cases: dict[str, str]) -> None:
    assert sorted(page_reaction_cases) == sorted(_REACTION_CHROME_CASES)


@pytest.mark.parametrize("name", list(_INTERNALS_CHROME_CASES))
def test_an_internals_case_gives_what_chrome_gave(page_internals_cases: dict[str, str], name: str) -> None:
    assert page_internals_cases.get(name) == _INTERNALS_CHROME_CASES[name]


def test_the_page_runs_every_internals_case_that_chrome_ran(page_internals_cases: dict[str, str]) -> None:
    assert sorted(page_internals_cases) == sorted(_INTERNALS_CHROME_CASES)


@pytest.mark.parametrize("name", list(_SCOPED_CHROME_CASES))
def test_a_scoped_registry_case_gives_what_chrome_gave(page_scoped_cases: dict[str, str], name: str) -> None:
    assert page_scoped_cases.get(name) == _SCOPED_CHROME_CASES[name]


def test_the_page_runs_every_scoped_registry_case_that_chrome_ran(page_scoped_cases: dict[str, str]) -> None:
    assert sorted(page_scoped_cases) == sorted(_SCOPED_CHROME_CASES)


# A frame's methods called on the page's registry and the page's on the frame's elements: whenDefined()'s promise is of the
# registry's realm, what goes wrong in an upgrade is reported at the definition's window but for what the constructor
# throws, which goes to the constructor's, and a definition that a frame's define() made for the page's registry outlives
# the frame. Chrome for Testing 157.0.8103.79 gave the same for the same script.
_ACROSS_REALMS = """(async () => {
  const frame = document.createElement("iframe");
  frame.srcdoc = "";
  await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });
  const w = frame.contentWindow;
  const out = {};
  let top = [], inFrame = [];
  addEventListener("error", (e) => { top.push(e.message); e.preventDefault(); });
  w.addEventListener("error", (e) => { inFrame.push(e.message); e.preventDefault(); });
  const where = () => { const s = "top: " + top.join(" / ") + " | frame: " + inFrame.join(" / "); top = []; inFrame = []; return s; };
  const borrowedWhenDefined = w.CustomElementRegistry.prototype.whenDefined;
  const pending = borrowedWhenDefined.call(customElements, "x-pending");
  out.whenDefinedPending = (pending instanceof Promise) + " " + (pending instanceof w.Promise) + " " + (pending === customElements.whenDefined("x-pending"));
  customElements.define("x-done", class extends HTMLElement {});
  const done = borrowedWhenDefined.call(customElements, "x-done");
  out.whenDefinedDone = (done instanceof Promise) + " " + (done instanceof w.Promise);
  const bad = w.document.createElement("x-bad");
  w.eval(`customElements.define("x-bad", class extends HTMLElement { constructor() { super(); return document.createElement("div"); } });`);
  Node.prototype.appendChild.call(w.document.body, bad);
  out.upgradeResult = (bad.matches(":defined")) + " " + where();
  const shadowed = w.document.createElement("x-noshadow");
  shadowed.attachShadow({mode: "open"});
  w.eval(`customElements.define("x-noshadow", class extends HTMLElement { static disabledFeatures = ["shadow"]; });`);
  Node.prototype.appendChild.call(w.document.body, shadowed);
  out.upgradeShadow = (shadowed.matches(":defined")) + " " + where();
  const throwing = w.document.createElement("x-throw");
  w.eval(`customElements.define("x-throw", class extends HTMLElement { constructor() { super(); throw new Error("boom"); } });`);
  Node.prototype.appendChild.call(w.document.body, throwing);
  out.upgradeThrow = (throwing.matches(":defined")) + " " + where();
  class Parentish extends HTMLElement { constructor() { super(); this.made = true; } }
  w.CustomElementRegistry.prototype.define.call(customElements, "x-borrowed", Parentish);
  frame.remove();
  const made = document.createElement("x-borrowed");
  out.borrowedDefineAfterRemoval = made.constructor.name + " " + !!made.made + " " + where();
  const parsed = document.createElement("div");
  parsed.innerHTML = "<x-borrowed></x-borrowed>";
  document.body.append(parsed);
  out.borrowedUpgradeAfterRemoval = String(!!parsed.firstChild.made) + " " + where();
  return JSON.stringify(out);
})()"""

_ACROSS_REALMS_IN_CHROME = {
    "whenDefinedPending": "true false true",
    "whenDefinedDone": "true false",
    "upgradeResult": "false top:  | frame: Uncaught TypeError: custom element constructors must call super() first and "
    "must not return a different object",
    "upgradeShadow": "false top:  | frame: Uncaught ",
    "upgradeThrow": "false top:  | frame: Uncaught Error: boom",
    "borrowedDefineAfterRemoval": "Parentish true top:  | frame: ",
    "borrowedUpgradeAfterRemoval": "true top:  | frame: ",
}


# A definition whose define() a frame's script called, or whose constructor a frame made, once the frame has gone: its
# constructor no longer runs for createElement(), which reports so, nor for an upgrade, which fails with nothing
# reported, while new still works; and new.target's prototype that falls back to the gone frame's throws. Chrome for
# Testing 157.0.8103.79 gave the same for the same script.
_GONE_REALMS = """(async () => {
  const makeFrame = async () => {
    const frame = document.createElement("iframe");
    frame.srcdoc = "";
    await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });
    return frame;
  };
  const out = {};
  let top = [];
  addEventListener("error", (e) => { top.push((e.error && e.error.name ? e.error.name + ": " : "") + e.message); e.preventDefault(); });
  const where = () => { const s = top.join(" / "); top = []; return s; };
  const log = [];
  window.ParentClass = class extends HTMLElement {
    constructor() { super(); log.push("constructed"); }
    connectedCallback() { log.push("connected"); }
  };
  window.ParentClass2 = class extends HTMLElement { constructor() { super(); log.push("constructed2"); } };
  const pending = document.createElement("x-up");
  let frame = await makeFrame();
  frame.contentWindow.eval(`parent.customElements.define("x-inc", parent.ParentClass); parent.customElements.define("x-up", parent.ParentClass2);`);
  const early = new ParentClass();
  frame.remove();
  const made = document.createElement("x-inc");
  out.createAfterIncumbentGone = made.constructor.name + " [" + log.join(",") + "] " + where();
  log.length = 0;
  document.body.append(pending);
  out.upgradeAfterIncumbentGone = pending.matches(":defined") + " [" + log.join(",") + "] " + where();
  log.length = 0;
  const viaNew = new ParentClass();
  out.newAfterIncumbentGone = viaNew.constructor.name + " [" + log.join(",") + "] " + where();
  log.length = 0;
  document.body.append(early);
  out.callbackAfterIncumbentGone = "[" + log.join(",") + "] " + where();
  log.length = 0;
  frame = await makeFrame();
  const w = frame.contentWindow;
  w.eval(`self.FrameFn = function () {}; FrameFn.prototype = Object.create(parent.HTMLElement.prototype);`);
  const FrameFn = w.FrameFn;
  customElements.define("x-frame", FrameFn);
  frame.remove();
  try {
    const e = document.createElement("x-frame");
    out.createWithGoneRelevant = e.constructor.name + " " + where();
  } catch (e) { out.createWithGoneRelevant = "threw " + e.name + ": " + e.message; }
  FrameFn.prototype = 1;
  try {
    const e = Reflect.construct(HTMLElement, [], FrameFn);
    out.fallbackPrototype = Object.prototype.toString.call(e) + " " + where();
  } catch (e) { out.fallbackPrototype = "threw " + e.name + ": " + e.message; }
  return JSON.stringify(out);
})()"""

_GONE_REALMS_IN_CHROME = {
    "createAfterIncumbentGone": "HTMLUnknownElement [constructed] Error: Uncaught Error: "
    "Failed to execute 'createElement' on 'Document': The provided callback is no longer runnable.",
    "upgradeAfterIncumbentGone": "false [] ",
    "newAfterIncumbentGone": " [constructed] ",
    "callbackAfterIncumbentGone": "[] ",
    "createWithGoneRelevant": "HTMLUnknownElement Error: Uncaught Error: "
    "Failed to execute 'createElement' on 'Document': The provided callback is no longer runnable.",
    "fallbackPrototype": "threw Error: Failed to construct 'HTMLElement': The context has been destroyed",
}


# A frame's script defines elements for the page's registry, whose upgrades the page's script then starts: the frame is the
# incumbent realm of the constructor and of a callback that is a native function, so that the window whose
# postMessage() they call sees the frame as the message's source. Chrome for Testing 157.0.8103.79 gave the same for the
# same script.
_INCUMBENT = """(async () => {
  const frame = document.createElement("iframe");
  frame.srcdoc = "";
  await new Promise((resolve) => { frame.onload = resolve; document.body.append(frame); });
  const w = frame.contentWindow;
  const sources = [];
  addEventListener("message", (e) => sources.push(e.data + ":" + (e.source === w ? "frame" : e.source === window ? "top" : String(e.source))));
  const pending = document.createElement("x-msg");
  const pendingCtor = document.createElement("x-msg-ctor");
  w.eval(`
    const C = class extends parent.HTMLElement {};
    C.prototype.connectedCallback = parent.postMessage.bind(parent, "callback", "*");
    parent.customElements.define("x-msg", C);
  `);
  document.body.append(pending);
  w.eval(`
    parent.customElements.define("x-msg-ctor", class extends parent.HTMLElement {
      constructor() { super(); parent.postMessage("constructor", "*"); }
    });
  `);
  document.body.append(pendingCtor);
  await new Promise((resolve) => setTimeout(resolve, 50));
  return JSON.stringify({sources: sources.join(", ")});
})()"""

_INCUMBENT_IN_CHROME = {"sources": "callback:frame, constructor:frame"}


@pytest.fixture
def page_url() -> Iterator[str]:
    """Serve the cases' document at 127.0.0.1, and return its URL."""
    body = _PAGE.encode()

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


def test_definitions_keep_the_realm_of_their_registry(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_ACROSS_REALMS)

    assert json.loads(result) == _ACROSS_REALMS_IN_CHROME


def test_a_definition_stops_once_its_realms_go(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_GONE_REALMS)

    assert json.loads(result) == _GONE_REALMS_IN_CHROME


def test_a_definition_runs_with_the_incumbent_realm_of_its_define(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_INCUMBENT)

    assert json.loads(result) == _INCUMBENT_IN_CHROME


@pytest.fixture(params=list(_PARSER_PAGES))
def parser_page(request: pytest.FixtureRequest) -> Iterator[tuple[str, Path, Path]]:
    """Serve one of the parser's pages at 127.0.0.1, as XHTML for an .xhtml page, and return its URL, its script and
    its record."""
    page, script, record = _PARSER_PAGES[request.param]
    body = page.read_bytes()
    content_type = "application/xhtml+xml" if page.suffix == ".xhtml" else "text/html"

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_GET(self) -> None:
            self.send_response(200)
            self.send_header("Content-Type", f"{content_type}; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, format: str, *args: Any) -> None:
            pass

    server = QuietServer(("127.0.0.1", 0), Handler)
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{server.server_port}/", script, record
    finally:
        server.shutdown()
        server.server_close()


def test_the_parser_constructs_defined_elements_as_chrome_does(
    native_library: Any, parser_page: tuple[str, Path, Path]
) -> None:
    """The document's parser, HTML's or XML's, runs a defined element's constructor as it makes the element, then sets
    its attributes and runs its callbacks before it goes on, as Chrome for Testing did for the same page: a page that the
    Page program alone loads runs no script, so this one goes through a Session. A parser that a callback's
    document.open() stopped makes nothing more of its markup."""
    url, script, record = parser_page
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(script.read_text(encoding="utf-8"))

    assert json.loads(result) == _chrome_cases(record)


# Sets and reads each of the ARIA attributes of ElementInternals that take elements, which Chrome 157 has.
_INTERNALS_ARIA_ELEMENTS = """(() => {
  customElements.define("x-aria-elements", class extends HTMLElement {});
  const element = document.createElement("x-aria-elements");
  const internals = element.attachInternals();
  const names = ["ariaActionsElements", "ariaControlsElements", "ariaDescribedByElements", "ariaDetailsElements",
                 "ariaErrorMessageElements", "ariaFlowToElements", "ariaLabelledByElements"];
  internals.ariaActiveDescendantElement = element;
  for (const name of names) {
    internals[name] = [element];
  }
  return [internals.ariaActiveDescendantElement === element,
          ...names.map((name) => internals[name].length === 1 && internals[name][0] === element)].join(",");
})()"""


def test_the_internals_aria_attributes_of_elements_are_no_known_gaps(native_library: Any, page_url: str) -> None:
    """ElementInternals keeps the elements of its ARIA attributes, as Chrome does, so a page that uses them reaches no
    Known Gap, whose getter would have given back what its setter stored all the same."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_INTERNALS_ARIA_ELEMENTS)
        known_gaps = page.known_gaps

    assert result == ",".join(["true"] * 8)
    assert [name for name in known_gaps if name.startswith("ElementInternals.")] == []


# Reads a frozen array of ARIA elements first through a frame's getter, of ElementInternals and of Element, as Chrome for
# Testing 157.0.8103.79 gave them for the same script: of the receiver's realm, and the same array through the window's
# own getter.
_BORROWED_ARIA_GETTERS = """(() => {
  const frame = document.createElement("iframe");
  document.body.append(frame);
  const other = frame.contentWindow;
  const read = (prototype, object, name) => {
    const first = Object.getOwnPropertyDescriptor(prototype, name).get.call(object);
    return [first === object[name], Object.getPrototypeOf(first) === Array.prototype,
            Object.getPrototypeOf(first) === other.Array.prototype].join(",");
  };
  customElements.define("x-aria-realm", class extends HTMLElement {});
  const internals = document.createElement("x-aria-realm").attachInternals();
  internals.ariaControlsElements = [document.createElement("span")];
  const element = document.createElement("div");
  const described = document.createElement("span");
  document.body.append(element, described);
  element.ariaDescribedByElements = [described];
  const answer = JSON.stringify({
    internals: read(other.ElementInternals.prototype, internals, "ariaControlsElements"),
    element: read(other.Element.prototype, element, "ariaDescribedByElements"),
  });
  frame.remove();
  element.remove();
  described.remove();
  return answer;
})()"""

_BORROWED_ARIA_GETTERS_IN_CHROME = {"internals": "true,true,false", "element": "true,true,false"}


def test_the_aria_arrays_are_of_the_receivers_realm(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_BORROWED_ARIA_GETTERS)

    assert json.loads(result) == _BORROWED_ARIA_GETTERS_IN_CHROME
