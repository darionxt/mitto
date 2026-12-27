"""Where a navigation leaves the viewport of a Page that a Session opened, as Chrome 157 gives it.

tests/navigation_scroll_cases.js runs in a Page at an empty page that a local server gives, and each case's value is
compared with what Chrome 157.0.8103.39 on Windows gave for the same script and the same documents, in
tests/data/navigation_scroll_cases.json, or 157.0.8103.79 on macOS for the cases with scroll anchoring. Each case has a
frame at tests/data/navigation_scroll_page.html. docs/runtime.md, "Scrolling", says what a Page does.
"""

import json
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import HTML, RecordingServer, Route

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_DOCUMENT = (_TESTS / "data" / "navigation_scroll_page.html").read_bytes()
_CASES = (_TESTS / "navigation_scroll_cases.js").read_text(encoding="utf-8")
_RECORDED: dict[str, Any] = json.loads((_TESTS / "data" / "navigation_scroll_cases.json").read_text(encoding="utf-8"))
# What Chrome gave at a scale of 1, and the cases that another scale gives another value.
_CHROME: dict[float, dict[str, Any]] = {1: _RECORDED["cases"]} | {
    float(scale): _RECORDED["cases"] | changed for scale, changed in _RECORDED["scales"].items()
}
# The scripts that hold back a document's load event, each for one navigation of a case, which asks for `/release` with
# the same query to let it go.
_HELD_SCRIPTS = (
    *(f"{case}-navigate" for case in range(1, 9)),
    *(f"{case}-back_forward" for case in (5, 6)),
    *(f"{case}-reload" for case in (7, 8)),
)


def _serve(server: RecordingServer) -> str:
    """Give `server` the documents of the cases, and return the URL of the page that runs them."""
    server.route("/document", _DOCUMENT, HTML)
    for path, location in (("/redirect-to-target", "/document#target"), ("/redirect", "/document")):
        server.routes[path] = Route(status=302, headers=[("Location", location)])
    for script in _HELD_SCRIPTS:
        hold = threading.Event()
        server.routes[f"/held.js?{script}"] = Route(headers=[("Content-Type", "text/javascript")], hold=hold)
        release = f"/release?{script}"
        server.routes[release] = Route()
        threading.Thread(target=_release, args=(server, release, hold), daemon=True).start()
    return server.page("/", _PAGE)


def _release(server: RecordingServer, path: str, hold: threading.Event) -> None:
    server.wait_for_path(path, _TIMEOUT_SECONDS)
    hold.set()


def _need_page_program() -> None:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")


def _evaluate(server: RecordingServer, script: str) -> Any:
    """Return the value of `script`, a promise, in a Page at the empty page of `server`."""
    _need_page_program()
    with (
        mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=mitto.Machine.draw(seed=0, scale=1)) as session,
        session._open_page(server.page("/", _PAGE), timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        return page.evaluate(script, timeout=_TIMEOUT_SECONDS)


@pytest.fixture(scope="module", params=list(_CHROME), ids=lambda scale: f"scale {scale:g}")
def compared(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what each case gives in a Page, and what it gave in Chrome, at a scale."""
    _need_page_program()
    machine = mitto.Machine.draw(seed=0, scale=request.param)
    with (
        RecordingServer() as server,
        mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session,
        session._open_page(_serve(server), timeout=_TIMEOUT_SECONDS) as page,  # pyright: ignore[reportPrivateUsage]
    ):
        return json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS)), _CHROME[request.param]


@pytest.mark.parametrize("name", list(_CHROME[1]))
def test_a_navigation_scrolls_as_in_chrome(compared: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared
    assert page.get(name) == chrome[name]


def test_the_page_runs_every_case_that_chrome_ran(compared: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared
    assert list(page) == list(chrome)


def test_a_srcdoc_that_reloads_comes_back_to_its_offset() -> None:
    # As Chrome 157 gives it: a reload's entry takes the old one's scroll state.
    script = """
      (async () => {
        const values = [];
        const frames = async (count) => {
          for (let i = 0; i < count; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
        };
        for (const restoration of ["auto", "manual"]) {
          const frame = document.createElement("iframe");
          frame.style.cssText = "border: 0; width: 300px; height: 150px";
          frame.srcdoc = "<!doctype html><body style='margin: 0; height: 3000px'>";
          const loaded = () => new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
          let load = loaded();
          document.body.append(frame);
          await load;
          frame.contentWindow.history.scrollRestoration = restoration;
          frame.contentWindow.scrollTo(0, 500);
          await frames(3);
          load = loaded();
          frame.contentWindow.location.reload();
          await load;
          await frames(3);
          values.push([frame.contentWindow.scrollY, frame.contentWindow.history.scrollRestoration]);
          frame.remove();
        }
        return values;
      })()
    """
    with RecordingServer() as server:
        assert _evaluate(server, script) == [[500, "auto"], [0, "manual"]]


def test_a_fragment_that_goes_during_the_parse_leaves_no_target() -> None:
    # As Chrome 157 gives it: the end of the parse looks for the fragment of the URL once more, and without one the
    # document itself is the indicated part.
    document = b"""<!doctype html><body style="margin: 0"><div style="height: 1000px"></div><p id=t>t</p>
      <div style="height: 3000px"></div>
      <script>
        const target = () => document.querySelector(":target")?.id ?? null;
        location.hash = "t";
        const values = [target()];
        history.replaceState(null, "", location.pathname);
        values.push(target());
      </script>"""
    script = """
      (async () => {
        const frame = document.createElement("iframe");
        frame.style.cssText = "border: 0; width: 300px; height: 150px";
        frame.src = "/cleared";
        const load = new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
        document.body.append(frame);
        await load;
        for (let i = 0; i < 3; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
        return frame.contentWindow.eval("[...values, target(), scrollY]");
      })()
    """
    with RecordingServer() as server:
        server.route("/cleared", document, HTML)
        assert _evaluate(server, script) == ["t", "t", None, 0]


# A frame at the document of the cases, once its first frames have ended.
_OPEN_FRAME = """
        const frames = async (count) => {
          for (let i = 0; i < count; ++i) await new Promise((resolve) => requestAnimationFrame(resolve));
        };
        const frame = document.createElement("iframe");
        frame.style.cssText = "border: 0; width: 300px; height: 150px";
        frame.src = "/document";
        const load = new Promise((resolve) => frame.addEventListener("load", resolve, { once: true }));
        document.body.append(frame);
        await load;
        await frames(5);
        const w = frame.contentWindow;
"""


def test_a_fragment_leaves_the_content_of_its_target_where_it_is() -> None:
    # As Chrome 157 gives it: what contains the target scrolls, not the target.
    script = f"""
      (async () => {{{_OPEN_FRAME}
        const box = w.document.createElement("div");
        box.id = "box";
        box.style.cssText = "overflow: hidden; height: 50px; border: 10px solid";
        box.append(w.document.createElement("div"));
        box.firstChild.style.height = "500px";
        w.document.getElementById("target").before(box);
        box.scrollTop = 100;
        w.location.hash = "box";
        await frames(3);
        return [box.scrollTop, w.scrollY];
      }})()
    """
    with RecordingServer() as server:
        server.route("/document", _DOCUMENT, HTML)
        assert _evaluate(server, script) == [100, 1000]


@pytest.mark.parametrize(
    ("fragment", "tabindex", "offset"), [("target", None, 1000), ("target", 0, 1000), ("top", None, 300)]
)
def test_a_fragment_wins_over_a_traversal_that_has_not_scrolled_yet_but_for_the_top(
    fragment: str, tabindex: int | None, offset: int
) -> None:
    # As Chrome 157 gives it: the entry's offset still waits for a layout as a listener goes to a fragment. A target
    # that may take the focus has the document laid out first, so its scroll is the last. The top has not.
    script = f"""
      (async () => {{{_OPEN_FRAME}
        if ({json.dumps(tabindex)} !== null) w.document.getElementById("target").tabIndex = 0;
        w.scrollTo(0, 300);
        await frames(2);
        w.location.hash = "named";
        await frames(3);
        const values = [w.scrollY];
        const changed = new Promise((resolve) => w.addEventListener("hashchange", () => {{
          w.location.hash = "{fragment}";
          resolve();
        }}, {{ once: true }}));
        w.history.back();
        await changed;
        await frames(4);
        return [...values, w.location.hash, w.scrollY];
      }})()
    """
    with RecordingServer() as server:
        server.route("/document", _DOCUMENT, HTML)
        assert _evaluate(server, script) == [1050, f"#{fragment}", offset]
