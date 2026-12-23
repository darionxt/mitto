"""The style maps of the CSS Typed OM, as Chrome 157 has them.

tests/style_property_map_cases.js runs in the Page program, and on a Session for its case with a frame, which the
program has none of. What it gives is compared with what Chrome gave for the same script, which
tests/data/style_property_map_cases.json holds.

The recording comes from Chrome for Testing 157.0.8103.79 on macOS, headless, twice with the same result.
docs/runtime.md, "The Typed OM", says what a Page's maps do.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_SCRIPT = (_TESTS / "style_property_map_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads(
    (_TESTS / "data" / "style_property_map_cases.json").read_text(encoding="utf-8"),
)["cases"]
_FRAME_CASES = ["the realms of what they give"]


def _run(script: str) -> str:
    """Return what `script` gives in the Page program, or skip if the environment names none."""
    program = os.environ.get(_PROGRAM_ENV_VAR)
    if not program:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [program, "--html=<!DOCTYPE html><body>", "-"],
        input=script,
        capture_output=True,
        encoding="utf-8",
        timeout=TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    return result.stdout


@pytest.fixture(scope="module")
def cases() -> dict[str, Any]:
    """Return what the cases gave in the Page program, or skip if the environment names none."""
    record: dict[str, Any] = json.loads(_run(_SCRIPT))
    return record


@pytest.mark.parametrize("name", [name for name in _CASES if name not in _FRAME_CASES])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert cases[name] == _CASES[name]


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


def test_the_cases_with_a_frame_give_what_chrome_gives() -> None:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session() as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(page.evaluate(_SCRIPT, timeout=TIMEOUT_SECONDS))
    assert {name: record[name] for name in _FRAME_CASES} == {name: _CASES[name] for name in _FRAME_CASES}


def test_urls_resolve_against_the_url_of_the_context_and_keep_what_they_resolved_to() -> None:
    # Blink's Typed OM parses text in CSSParserContext(const ExecutionContext&), whose URLs resolve against the URL of
    # the realm's document, not against its base URL as a declaration's do. A value that a map gives holds a copy of
    # its URL, as CSSImageValue::Clone() makes one, which adopting the element that it came from does not resolve
    # again. The computed value gives what a URL resolved to.
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    script = """(() => {
        const target = document.body.appendChild(document.createElement('div'));
        const map = target.attributeStyleMap;
        const result = [];
        const computed = () => result.push(getComputedStyle(target).backgroundImage);
        map.set('background-image', CSSStyleValue.parse('background-image', 'url(parsed.png)'));
        computed();
        map.set('background-image', 'url(set.png)');
        map.append('background-image', 'url(appended.png)');
        computed();
        target.style.backgroundImage = 'url(declared.png)';
        computed();
        const moved = document.createElement('div');
        moved.style.backgroundImage = 'url(read.png)';
        const read = moved.attributeStyleMap.get('background-image');
        const other = document.implementation.createHTMLDocument('');
        other.head.innerHTML = '<base href="https://other.test/">';
        other.body.append(other.adoptNode(moved));
        map.set('background-image', read);
        computed();
        return JSON.stringify(result);
    })()"""
    with RecordingServer() as server, mitto.Session() as session:
        url = server.page("/document/", '<!doctype html><meta charset=utf-8><base href="/base/"><body>')
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            result = json.loads(page.evaluate(script, timeout=TIMEOUT_SECONDS))
    base = server.url("/base/")
    assert result == [
        f'url("{url}parsed.png")',
        f'url("{url}set.png"), url("{url}appended.png")',
        f'url("{base}declared.png")',
        f'url("{base}read.png")',
    ]


def test_a_value_that_a_map_gives_keeps_its_url_when_its_element_is_adopted() -> None:
    # The adoption of test_urls_resolve_against_the_url_of_the_context_and_keep_what_they_resolved_to in the Page
    # program alone, which the sanitizers' jobs have: the value holds a copy of its URL, as CSSImageValue::Clone()
    # makes one, which adopting the element that it came from into a document of another base URL does not resolve
    # again.
    script = """(() => {
        const base = document.head.appendChild(document.createElement('base'));
        base.href = 'https://example.test/base/';
        const target = document.body.appendChild(document.createElement('div'));
        const moved = document.createElement('div');
        moved.style.backgroundImage = 'url(read.png)';
        const read = moved.attributeStyleMap.get('background-image');
        const other = document.implementation.createHTMLDocument('');
        other.head.innerHTML = '<base href="https://other.test/">';
        other.body.append(other.adoptNode(moved));
        target.attributeStyleMap.set('background-image', read);
        return getComputedStyle(target).backgroundImage;
    })()"""
    assert _run(script).strip() == 'url("https://example.test/base/read.png")'


def test_a_calculation_set_for_offset_rotate_is_simplified_and_stays_a_sum() -> None:
    # The only property whose calculations Blink simplifies in set(), as csswg-drafts#9451 resolved for the Typed OM.
    # A sum that becomes one value stays in a calc(), so that get() gives a CSSMathSum of it, as Chrome for Testing
    # 157.0.8103.79 gave for this script, headless, twice: the value that
    # css/css-typed-om/the-stylepropertymap/properties/offset-rotate.html takes for "a calc angle".
    script = """(() => {
        const map = document.body.attributeStyleMap;
        map.set('offset-rotate', new CSSMathSum(CSS.rad(0), CSS.deg(0)));
        const read = map.get('offset-rotate');
        return JSON.stringify([
            read.constructor.name, read.values.length, read.values[0].constructor.name, read.values[0].value,
            read.values[0].unit,
        ]);
    })()"""
    assert json.loads(_run(script)) == ["CSSMathSum", 1, "CSSUnitValue", 0, "deg"]


def test_a_sum_nested_as_deep_as_a_page_likes_is_set_for_offset_rotate() -> None:
    # A loop of 100,000 sums, each of the one before it and 1deg, which Chrome for Testing 157.0.8103.79 set and read
    # back as this, headless, twice. The Page makes the tree of the calculation, and releases it, with stacks of its
    # own.
    script = """(() => {
        let sum = CSS.deg(1);
        for (let i = 1; i < 100000; i++) {
            sum = new CSSMathSum(sum, CSS.deg(1));
        }
        const map = document.body.attributeStyleMap;
        map.set('offset-rotate', sum);
        return String(map.get('offset-rotate'));
    })()"""
    assert _run(script).strip() == "calc(100000deg)"
