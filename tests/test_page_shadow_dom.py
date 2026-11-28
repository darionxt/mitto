"""Tests of shadow trees in the Page program: attachShadow() and its checks, what a shadow root says of itself, its
tree's place in the document, its markup, cloning, and selectors in its context.

tests/shadow_dom_cases.js attaches shadow roots, moves nodes in and out of their trees and reads what each case gives or
throws. The record of what Chrome 157 gave for the same script is tests/data/shadow_dom_cases.json, taken from headless
Chrome for Testing over HTTP, as tests/data/element_cases.json was, and so is that of
tests/declarative_shadow_dom_cases.js, which reads the declarative shadow roots that the parser attached. These run where
MITTO_PAGE_PROGRAM names the Page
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
