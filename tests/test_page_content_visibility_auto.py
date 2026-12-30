"""When `content-visibility: auto` skips an element's contents, in a Page that a Session opened, as Chrome 157.

tests/content_visibility_auto_cases.js runs in a Page at an empty page that a local server gives, and each case's value is
compared with what Chrome for Testing 157 gave for the same script on the same page, headless on macOS, in
tests/data/content_visibility_auto_cases.json, at two scales of the display. docs/runtime.md, "Geometry", says how a Page
decides what an element skips.

What an element near the viewport tells while its page loads is asked in pages of their own. For each of them, Chrome told the
same in each of 20 loads.
"""

import json
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._persona import WINDOWS_PERSONAS
from tests.page_server import RecordingServer

# Longer than any local load and the cases' frames take, even on a busy runner.
_TIMEOUT_SECONDS = 120.0
_TESTS = Path(__file__).resolve().parent
_CASES = (_TESTS / "content_visibility_auto_cases.js").read_text(encoding="utf-8")
_PAGE = "<!doctype html><meta charset=utf-8><title>t</title><body style='margin: 0'>"
_CHROME: dict[str, dict[str, Any]] = json.loads(
    (_TESTS / "data" / "content_visibility_auto_cases.json").read_text(encoding="utf-8")
)["scales"]

_LOADING_PAGE = """<!doctype html><meta charset=utf-8><title>t</title><style>.auto { content-visibility: auto }</style>
<body><script>
const heard = [];
const told = new Promise((resolve) => {
  document.addEventListener("contentvisibilityautostatechange", (event) => {
    heard.push(event.skipped ? "skipped" : "shown");
    if (!event.skipped) requestAnimationFrame(() => setTimeout(() => resolve(heard.join()), 20));
  }, true);
});
</script>%s"""
_SET = "box.className = 'auto'"
# An element skips its contents from its first style on, which the end of the parsing and that of the load event bring, and
# otherwise the frame that then finds it near.
LOADING_PAGES = {
    "parsed": ("<div id=box class=auto>text</div>", "skipped,shown"),
    "in a script": (f"<div id=box>text</div><script>{_SET}</script>", "skipped,shown"),
    "at load": (
        f"<div id=box>text</div><script>addEventListener('load', () => {{ {_SET} }})</script>",
        "skipped,shown",
    ),
    "after load": (
        f"<div id=box>text</div><script>addEventListener('load', () => setTimeout(() => {{ {_SET} }}, 50))</script>",
        "shown",
    ),
}


def loading_page(name: str) -> str:
    """Return the page of LOADING_PAGES by that name."""
    return _LOADING_PAGE % LOADING_PAGES[name][0]


@pytest.fixture(scope="module")
def of_a_page() -> dict[str, dict[str, Any]]:
    """Return what the cases gave in a Page, by the scale, once a test has asked for it."""
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no native library with a Page program beside it")
    return {}


def _run(scale: str) -> dict[str, Any]:
    machine = mitto.Machine.draw(seed=0, scale=float(scale))
    with RecordingServer() as server, mitto.Session(persona=WINDOWS_PERSONAS["157"], machine=machine) as session:
        url = server.page("/", _PAGE)
        with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(_CASES, timeout=_TIMEOUT_SECONDS))
            return result | {"known_gaps": page.known_gaps}


def _given(of_a_page: dict[str, dict[str, Any]], scale: str) -> dict[str, Any]:
    if scale not in of_a_page:
        of_a_page[scale] = _run(scale)
    return of_a_page[scale]


@pytest.mark.parametrize(("scale", "part"), [(scale, part) for scale, parts in _CHROME.items() for part in parts])
def test_the_cases_give_what_chrome_gives(of_a_page: dict[str, dict[str, Any]], scale: str, part: str) -> None:
    assert _given(of_a_page, scale)[part] == _CHROME[scale][part]


@pytest.mark.parametrize("scale", _CHROME)
def test_nothing_of_it_counts_as_a_known_gap(of_a_page: dict[str, dict[str, Any]], scale: str) -> None:
    assert _given(of_a_page, scale)["known_gaps"] == []


@pytest.mark.usefixtures("of_a_page")
@pytest.mark.parametrize("name", LOADING_PAGES)
def test_a_page_that_loads_tells_what_chrome_tells(name: str) -> None:
    """Chrome told this in each of 29 loads in new tabs. In a tab that had no frame for 100 milliseconds or more before,
    the first frame may come before the page hears that the contents are skipped, and it tells `shown` alone. So it may in
    a Page that takes that long to start, and one load of many with Chrome's events is enough here. The rule itself is
    native/test/page/begin_frame_source_test.cc's."""
    expected = LOADING_PAGES[name][1]
    given: list[str] = []
    with RecordingServer() as server, mitto.Session(machine=mitto.Machine.draw(seed=0, scale=1)) as session:
        url = server.page("/", loading_page(name))
        while expected not in given and len(given) < 20:
            with session._open_page(url, timeout=_TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
                given.append(page.evaluate("told", timeout=_TIMEOUT_SECONDS))
    assert given[-1] == expected
    assert set(given[:-1]) <= {"shown"}
