"""IntersectionObserver in a Page that a Session opened, as Chrome 157 gives it.

tests/intersection_observer_cases.js runs in a Page at an empty page that a local server gives, and each case's value is
compared with what Chrome for Testing 157 gave for the same script on the same page, headless on macOS, in
tests/data/intersection_observer_cases.json, at each scale of the display that Chrome was started with. docs/runtime.md,
"When boxes and layout are brought up to date", says when a Page computes intersections, and "Geometry" how.
"""

import json
import threading
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import RecordingServer, Route

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 90.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "intersection_observer_cases.js").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_RECORDED: dict[str, Any] = json.loads(
    (_TESTS / "data" / "intersection_observer_cases.json").read_text(encoding="utf-8")
)
_CHROME: dict[float, dict[str, Any]] = {float(scale): cases for scale, cases in _RECORDED["scales"].items()}


@pytest.fixture(scope="module", params=list(_CHROME), ids=lambda scale: f"scale {scale:g}")
def compared(request: pytest.FixtureRequest) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return what each case gave in a Page, and in Chrome, at a scale."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    machine = mitto.Machine.draw(seed=0, scale=request.param)
    never = threading.Event()
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE)
        server.routes["/held.css"] = Route(headers=[("Content-Type", "text/css")], hold=never)
        try:
            with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
                result = json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS))
                assert page.known_gaps == []
                return result, _CHROME[request.param]
        finally:
            never.set()


@pytest.mark.parametrize("name", list(_CHROME[1]))
def test_a_case_gives_what_chrome_gives(compared: tuple[dict[str, Any], dict[str, Any]], name: str) -> None:
    page, chrome = compared
    assert page.get(name) == chrome[name]


@pytest.mark.parametrize(
    ("frame_style", "options", "reports"),
    [
        ("", "{}", False),
        ("offset-path: path('M0 0H5')", "{}", False),
        ("offset-path: ray(0deg)", "{}", True),
        # The rects are those in the frame's viewport, and no box around it has a part in them.
        ("offset-path: ray(0deg)", "{ root: inner.body }", False),
    ],
)
def test_an_entry_reports_the_known_gaps_of_the_frames_around_its_target(
    frame_style: str, options: str, reports: bool
) -> None:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    script = f"""new Promise((resolve) => {{
      const around = document.createElement("div");
      around.style = {json.dumps(frame_style)};
      const iframe = document.createElement("iframe");
      around.append(iframe);
      document.body.append(around);
      const inner = iframe.contentDocument;
      const target = inner.createElement("p");
      inner.body.append(target);
      new IntersectionObserver((entries) => resolve(entries.length), {options}).observe(target);
    }})"""
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"]) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == 1
            assert page.known_gaps == (["IntersectionObserver.prototype.observe"] if reports else [])


@pytest.mark.parametrize(
    ("keyframes", "expected"),
    [("{ opacity: [1, 0] }", "long"), ("{ width: ['10px', '90px'] }", "within a frame")],
)
def test_idle_time_beside_an_animation_of_a_target(keyframes: str, expected: str) -> None:
    """An observer hears of what an animation moves, and yet has no frame come for one that the compositor runs."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    script = f"""(async () => {{
      const target = document.createElement("div");
      target.style = "width: 50px; height: 50px; background: green";
      document.body.append(target);
      const options = {{ trackVisibility: true, delay: 100 }};
      await new Promise((resolve) => new IntersectionObserver(resolve, options).observe(target));
      target.animate({keyframes}, 100000);
      await new Promise((resolve) => setTimeout(resolve, 300));
      let longest = 0;
      for (let i = 0; i < 20; ++i) {{
        longest = Math.max(longest, await new Promise((resolve) =>
          requestIdleCallback((deadline) => resolve(deadline.timeRemaining()))));
        await new Promise((resolve) => setTimeout(resolve, 5));
      }}
      return longest > 17 ? "long" : "within a frame";
    }})()"""
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"]) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            assert page.evaluate(script, timeout=_TIMEOUT_SECONDS) == expected


def test_the_page_runs_every_case_that_chrome_ran(compared: tuple[dict[str, Any], dict[str, Any]]) -> None:
    page, chrome = compared
    assert list(page) == list(chrome)
