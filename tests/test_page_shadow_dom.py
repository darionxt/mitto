"""Tests of shadow trees in the Page program: attachShadow() and its checks, what a shadow root says of itself, its
tree's place in the document, its markup, cloning, selectors in its context, slots and events through shadow trees.

tests/shadow_dom_cases.js attaches shadow roots, moves nodes in and out of their trees and reads what each case gives or
throws. The record of what Chrome 157 gave for the same script is tests/data/shadow_dom_cases.json, taken from headless
Chrome for Testing over HTTP, as tests/data/element_cases.json was; so are the records of
tests/declarative_shadow_dom_cases.js, which parses declarative shadow roots, tests/slot_cases.js, which reads what slots
take and when they signal slotchange, and tests/shadow_event_cases.js, which dispatches events through shadow trees and
slots. These run where MITTO_PAGE_PROGRAM names the Page
program, as tests/test_page_elements.py does, but for one through a Session, which runs a frame in a shadow tree.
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
_CASES = _TESTS / "shadow_dom_cases.js"
_CHROME = _TESTS / "data" / "shadow_dom_cases.json"
# The document the cases run in, as Chrome's case page has it.
_PAGE = "<!DOCTYPE html><html><head><title>t</title></head><body></body></html>"
_DECLARATIVE_CASES = _TESTS / "declarative_shadow_dom_cases.js"
_DECLARATIVE_CHROME = _TESTS / "data" / "declarative_shadow_dom_cases.json"
_SLOT_CASES = _TESTS / "slot_cases.js"
_SLOT_CHROME = _TESTS / "data" / "slot_cases.json"
_EVENT_CASES = _TESTS / "shadow_event_cases.js"
_EVENT_CHROME = _TESTS / "data" / "shadow_event_cases.json"
# The document that the declarative cases read, whose templates the parser attaches or not, as Chrome's case page has
# it.
DECLARATIVE_PAGE = (
    "<!DOCTYPE html><html><head><title>t</title></head><body>"
    "<div id=open><template shadowrootmode=open><p id=inside-open>shadow</p></template><span>light</span></div>"
    "<div id=options><template shadowrootmode=open shadowrootdelegatesfocus shadowrootserializable shadowrootclonable"
    " shadowrootreferencetarget=target shadowrootcustomelementregistry><p>o</p></template></div>"
    "<div id=slotting-manual><template shadowrootmode=open shadowrootslotassignment=manual></template></div>"
    "<div id=slotting-MANUAL><template shadowrootmode=open shadowrootslotassignment=MANUAL></template></div>"
    "<div id=slotting-named><template shadowrootmode=open shadowrootslotassignment=named></template></div>"
    "<div id=slotting-bogus><template shadowrootmode=open shadowrootslotassignment=bogus></template></div>"
    "<div id=upper><template shadowrootmode=OPEN>u</template></div>"
    "<div id=bogus-mode><template shadowrootmode=bogus>b</template></div>"
    "<div id=closed><template shadowrootmode=closed>c</template></div>"
    "<div id=closed-takeover><template shadowrootmode=closed>t</template></div>"
    "<div id=open-takeover><template shadowrootmode=open shadowrootdelegatesfocus shadowrootclonable>t</template></div>"
    "<div id=second><template shadowrootmode=open>first</template><template shadowrootmode=open>second</template></div>"
    "<button id=invalid-host><template shadowrootmode=open>i</template></button>"
    "<div id=nested><template shadowrootmode=open><div id=inner><template shadowrootmode=open><b id=deep>d</b>"
    "</template></div></template></div>"
    "<template id=tmpl><div><template shadowrootmode=open>in content</template></div></template>"
    "<div id=mixed><template shadowrootmode=open>text<!--c--><i>e</i></template></div>"
    "</body></html>"
)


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


@pytest.fixture(scope="module")
def page_cases(program: Path) -> dict[str, str]:
    """Return what each case gave in the Page program."""
    return _run_cases(program, _PAGE, _CASES)


@pytest.fixture(scope="module")
def declarative_page_cases(program: Path) -> dict[str, str]:
    """Return what each declarative case gave in the Page program."""
    return _run_cases(program, DECLARATIVE_PAGE, _DECLARATIVE_CASES)


def _chrome_cases(record_file: Path) -> dict[str, str]:
    record = json.loads(record_file.read_text(encoding="utf-8"))
    cases: dict[str, str] = record["cases"]
    return cases


_CHROME_CASES = _chrome_cases(_CHROME)
_DECLARATIVE_CHROME_CASES = _chrome_cases(_DECLARATIVE_CHROME)
_SLOT_CHROME_CASES = _chrome_cases(_SLOT_CHROME)
_EVENT_CHROME_CASES = _chrome_cases(_EVENT_CHROME)


@pytest.mark.parametrize("name", list(_CHROME_CASES))
def test_a_case_gives_what_chrome_gave(page_cases: dict[str, str], name: str) -> None:
    assert page_cases.get(name) == _CHROME_CASES[name]


def test_the_page_runs_every_case_that_chrome_ran(page_cases: dict[str, str]) -> None:
    assert sorted(page_cases) == sorted(_CHROME_CASES)


@pytest.mark.parametrize("name", list(_DECLARATIVE_CHROME_CASES))
def test_a_declarative_case_gives_what_chrome_gave(declarative_page_cases: dict[str, str], name: str) -> None:
    assert declarative_page_cases.get(name) == _DECLARATIVE_CHROME_CASES[name]


def test_the_page_runs_every_declarative_case_that_chrome_ran(declarative_page_cases: dict[str, str]) -> None:
    assert sorted(declarative_page_cases) == sorted(_DECLARATIVE_CHROME_CASES)


@pytest.fixture(scope="module")
def slot_page_cases(program: Path) -> dict[str, str]:
    """Return what each slot case gave in the Page program."""
    return _run_cases(program, _PAGE, _SLOT_CASES)


@pytest.mark.parametrize("name", list(_SLOT_CHROME_CASES))
def test_a_slot_case_gives_what_chrome_gave(slot_page_cases: dict[str, str], name: str) -> None:
    assert slot_page_cases.get(name) == _SLOT_CHROME_CASES[name]


def test_the_page_runs_every_slot_case_that_chrome_ran(slot_page_cases: dict[str, str]) -> None:
    assert sorted(slot_page_cases) == sorted(_SLOT_CHROME_CASES)


@pytest.fixture(scope="module")
def event_page_cases(program: Path) -> dict[str, str]:
    """Return what each event case gave in the Page program."""
    return _run_cases(program, _PAGE, _EVENT_CASES)


@pytest.mark.parametrize("name", list(_EVENT_CHROME_CASES))
def test_an_event_case_gives_what_chrome_gave(event_page_cases: dict[str, str], name: str) -> None:
    assert event_page_cases.get(name) == _EVENT_CHROME_CASES[name]


def test_the_page_runs_every_event_case_that_chrome_ran(event_page_cases: dict[str, str]) -> None:
    assert sorted(event_page_cases) == sorted(_EVENT_CHROME_CASES)


def test_a_manual_root_writes_no_slot_assignment_without_its_feature(program: Path) -> None:
    # As Chrome for Testing 157.0.8103.79 gave the same script with --disable-blink-features=ShadowRootSlotAssignment:
    # the root keeps its mode, but getHTML() writes no shadowrootslotassignment.
    script = (
        'const e = document.createElement("div");'
        'const r = e.attachShadow({mode: "open", serializable: true, slotAssignment: "manual"});'
        "JSON.stringify([e.getHTML({serializableShadowRoots: true}), r.slotAssignment])"
    )
    result = subprocess.run(
        [program, "--disable-blink-features=ShadowRootSlotAssignment", f"--html={_PAGE}", script],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == [
        '<template shadowrootmode="open" shadowrootserializable=""></template>',
        "manual",
    ]


# A slot goes into an unassigned slot that shows its own children, on a host with text: both signal, the new slot first
# with SendSlotChangeSignalAfterNodeInserted, and its parent first without it, as Chrome for Testing 157.0.8103.79 gave.
_SLOT_ORDER = """(async () => {
  const host = document.createElement("div");
  host.append("t");
  document.body.append(host);
  const root = host.attachShadow({mode: "open"});
  root.innerHTML = '<slot id=outer name=x></slot>';
  await Promise.resolve(); await Promise.resolve();
  const fired = [];
  root.addEventListener("slotchange", (e) => fired.push(e.target.id));
  const inner = document.createElement("slot");
  inner.id = "inner";
  root.firstChild.append(inner);
  await Promise.resolve(); await Promise.resolve();
  return JSON.stringify(fired);
})()"""


@pytest.mark.parametrize(
    ("flags", "expected"),
    [
        ([], ["inner", "outer"]),
        (["--disable-blink-features=SendSlotChangeSignalAfterNodeInserted"], ["outer", "inner"]),
    ],
)
def test_an_inserted_slot_signals_in_the_order_of_its_feature(
    program: Path, flags: list[str], expected: list[str]
) -> None:
    result = subprocess.run(
        [program, *flags, f"--html={_PAGE}", _SLOT_ORDER],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == expected


# A composed event in the shadow tree of a host in no document: its target stays the host after the dispatch with
# ClearTargetOnlyIfInShadowTree, and goes without it, the related target with it, as Chrome for Testing 157.0.8103.79
# gave.
_DETACHED_HOST = """(() => {
  const loose = document.createElement("div");
  loose.id = "loose";
  const root = loose.attachShadow({mode: "open"});
  root.innerHTML = "<p></p>";
  const event = new FocusEvent("focus", {composed: true, relatedTarget: document.body});
  root.firstChild.dispatchEvent(event);
  const label = (node) => node ? (node.id || node.nodeName) : String(node);
  return JSON.stringify([label(event.target), label(event.relatedTarget)]);
})()"""


@pytest.mark.parametrize(
    ("flags", "expected"),
    [
        ([], ["loose", "BODY"]),
        (["--disable-blink-features=ClearTargetOnlyIfInShadowTree"], ["null", "null"]),
    ],
)
def test_a_detached_host_keeps_the_target_as_its_feature_says(
    program: Path, flags: list[str], expected: list[str]
) -> None:
    result = subprocess.run(
        [program, *flags, f"--html={_PAGE}", _DETACHED_HOST],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == expected


# An event at a slotted child: listeners in the shadow tree see no window.event with
# TargetInShadowDeterminedBeforeListener, and see it without, as the target is the child then, as Chrome for Testing
# 157.0.8103.79 gave.
_WINDOW_EVENT = """(() => {
  const host = document.createElement("div");
  host.innerHTML = "<span></span>";
  document.body.append(host);
  const root = host.attachShadow({mode: "open"});
  root.innerHTML = "<slot></slot>";
  const seen = [];
  for (const node of [host.firstChild, root.firstChild, root, host]) {
    node.addEventListener("x", (e) => seen.push(window.event === e));
  }
  host.firstChild.dispatchEvent(new Event("x", {bubbles: true}));
  return JSON.stringify(seen);
})()"""


@pytest.mark.parametrize(
    ("flags", "expected"),
    [
        ([], [True, False, False, True]),
        (["--disable-blink-features=TargetInShadowDeterminedBeforeListener"], [True, True, True, True]),
    ],
)
def test_window_event_in_a_shadow_tree_follows_its_feature(
    program: Path, flags: list[str], expected: list[bool]
) -> None:
    result = subprocess.run(
        [program, *flags, f"--html={_PAGE}", _WINDOW_EVENT],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == expected


def test_has_slotted_matches_a_slot_that_shows_something_with_its_feature(program: Path) -> None:
    # As Chrome for Testing 157.0.8103.79 gave with --enable-blink-features=CSSPseudoHasSlotted for slots whose
    # assignment no recalculation was pending for: fallback text shows, and a slot that shows only an empty slot does
    # not.
    script = (
        'const host = document.createElement("div");'
        "document.body.append(host);"
        'const root = host.attachShadow({mode: "open"});'
        'root.innerHTML = "<slot id=x name=x>fallback</slot><slot id=e name=e></slot>'
        '<slot id=n name=n><slot id=inner></slot></slot>";'
        'JSON.stringify(Array.from(root.querySelectorAll("slot"), (s) => s.matches(":has-slotted")))'
    )
    result = subprocess.run(
        [program, "--enable-blink-features=CSSPseudoHasSlotted", f"--html={_PAGE}", script],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == [True, False, False, False]


def test_a_source_in_another_documents_shadow_tree_reaches_the_listeners(program: Path) -> None:
    # Chrome for Testing 157.0.8103.79 stops answering on this script, as Blink's TreeScope::Retarget() takes the other
    # document's tree for a shadow root's, so no record of Chrome's holds it: the Page dispatches the event, and the
    # listener sees the source as the DOM Standard retargets it, the host of its closed shadow tree.
    script = (
        'const other = document.implementation.createHTMLDocument("");'
        'const host = other.createElement("div");'
        "other.body.append(host);"
        'const root = host.attachShadow({mode: "closed"});'
        'root.innerHTML = "<em></em>";'
        'const target = document.createElement("div");'
        "document.body.append(target);"
        "const seen = [];"
        'target.addEventListener("x", (e) => seen.push(e.source === host));'
        'target.dispatchEvent(new ToggleEvent("x", {bubbles: true, composed: true, source: root.firstChild}));'
        "JSON.stringify(seen)"
    )
    result = subprocess.run(
        [program, f"--html={_PAGE}", script],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )

    assert (result.returncode, result.stderr) == (0, "")
    assert json.loads(result.stdout) == [True]


# Removes a host whose shadow tree holds a frame, whose pagehide listener adds an img to the document while the removal
# walks the shadow tree: the img still takes its name and ID in the document and the window, as it did in Chrome for
# Testing 157.0.8103.79 for the same script.
_REENTRANT_REMOVAL = """(async () => {
  const host = document.createElement("div");
  document.body.append(host);
  const root = host.attachShadow({mode: "open"});
  const frame = document.createElement("iframe");
  frame.srcdoc = "<p>frame</p>";
  const loaded = new Promise((resolve) => { frame.onload = resolve; });
  root.append(frame);
  await loaded;
  const events = [];
  frame.contentWindow.addEventListener("pagehide", () => {
    events.push("pagehide");
    const img = document.createElement("img");
    img.name = "addedduringremoval";
    img.id = "addedbyid";
    document.body.append(img);
  });
  host.remove();
  const img = document.querySelector("img");
  return JSON.stringify([events, window.addedduringremoval === img, document.addedduringremoval === img,
                         window.addedbyid === img]);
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


def test_a_frame_that_a_host_removal_unloads_may_add_named_elements(native_library: Any, page_url: str) -> None:
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with (
        mitto.Session() as session,
        session._open_page(page_url, timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        result = page.evaluate(_REENTRANT_REMOVAL)

    assert json.loads(result) == [["pagehide"], True, True, True]
