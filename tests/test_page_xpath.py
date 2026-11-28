"""Tests of XPath in a Page against Chrome: document.evaluate(), XPathEvaluator, XPathExpression and XPathResult.

tests/xpath_cases.js runs in the Page program on the markup of _PAGE, which is the page that Chrome 157 ran it on from
a new profile, and each part of its record is compared with Chrome's in tests/data/xpath_cases.json: expressions over
HTML, XML and XHTML documents with HTML's rules for names, every axis and node test, predicates, operators and the
conversions between values, every result type with its iterator and snapshot forms and what invalidates an iterator,
the namespace resolver and what it reports, the interfaces, and the errors and messages of each.

The tests run where MITTO_PAGE_PROGRAM names the Page program, as tests/test_page_document.py does.
"""

import json
import os
import subprocess
from pathlib import Path
from typing import Any, cast

import pytest

_PROGRAM_ENV_VAR = "MITTO_PAGE_PROGRAM"
_TIMEOUT_SECONDS = 60
_CASES = Path(__file__).parent / "xpath_cases.js"
_AS_CHROME = Path(__file__).parent / "data" / "xpath_cases.json"

# The page that Chrome ran the cases on, whose script fetched them and sent back their record. The Page program builds
# the same tree, script element included, and runs the cases itself.
_PAGE = (
    "<!doctype html><html><head><title>q</title></head><body><script>"
    "fetch('/cases.js').then(r => r.text()).then(t => fetch('/result', {method: 'POST', body: (0, eval)(t)}));"
    "</script></body></html>"
)


@pytest.fixture(scope="module")
def record() -> dict[str, Any]:
    """The record of the cases in the Page program, or skip if the environment names none."""
    path = os.environ.get(_PROGRAM_ENV_VAR)
    if not path:
        pytest.skip(f"no Page program; set {_PROGRAM_ENV_VAR} to run this test")
    result = subprocess.run(
        [path, f"--html={_PAGE}", _CASES.read_text(encoding="utf-8")],
        capture_output=True,
        encoding="utf-8",
        timeout=_TIMEOUT_SECONDS,
        check=False,
    )
    assert (result.returncode, result.stderr) == (0, "")
    parsed: dict[str, Any] = json.loads(result.stdout)
    return parsed


def _as_chrome() -> dict[str, Any]:
    cases: dict[str, Any] = json.loads(_AS_CHROME.read_text(encoding="utf-8"))["cases"]
    return cases


@pytest.mark.parametrize("part", list(_as_chrome()))
def test_xpath_gives_what_chrome_gives(record: dict[str, Any], part: str) -> None:
    expected: Any = _as_chrome()[part]
    actual: Any = record[part]
    if isinstance(expected, list) and isinstance(actual, list):
        # Item by item, so that a failure names the first case that differs.
        pairs = zip(cast(list[Any], actual), cast(list[Any], expected), strict=False)
        for index, (got, want) in enumerate(pairs):
            assert (index, got) == (index, want)
    assert actual == expected
