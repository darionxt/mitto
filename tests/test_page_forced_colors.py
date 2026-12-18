"""Test that a Page forces its colors under a contrast theme as Chrome does.

Windows tells Chrome of a contrast theme, and Chrome then shows every page in the theme's colors. tests/data holds what
Chrome gave for the cases in tests/forced_colors_cases.js, with colors of its own in place of a theme's, which it has
for tests: --force-high-contrast. So a color counts as the same here if the same system color stands behind both, or if
it is one that a page chose.
"""

import dataclasses
import json
import re
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from mitto._machine import ContrastTheme
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_TESTS = Path(__file__).resolve().parent
_SCRIPT = (_TESTS / "forced_colors_cases.js").read_text(encoding="utf-8")
_CASES: dict[str, Any] = json.loads((_TESTS / "data" / "forced_colors_cases.json").read_text(encoding="utf-8"))["cases"]
_SYSTEM_COLORS = "system colors"
_COLOR = re.compile(r"rgba?\(([0-9]+, [0-9]+, [0-9]+)(?:, ([0-9.]+))?\)")
# The black of text that no rule colors is also a system color of Chrome's recording. No color that a case names is one.
_CHOSEN = frozenset({"0, 0, 0"})
# One theme with a light background and one with a dark one.
_THEMES = ("high-contrast-white", "dusk")


def _keywords(color: re.Match[str], palette: dict[str, str]) -> set[tuple[str, str | None]]:
    """Return the system colors of `palette` that `color` is, each with the alpha that is not the system color's own."""
    keywords: set[tuple[str, str | None]] = set()
    for keyword, value in palette.items():
        system_color = _COLOR.fullmatch(value)
        assert system_color is not None, value
        if system_color[1] == color[1]:
            keywords.add((keyword, None if system_color[2] == color[2] else color[2]))
    return keywords


def _is_same_color(our: re.Match[str], chrome: re.Match[str], palette: dict[str, str]) -> bool:
    keywords = _keywords(chrome, _CASES[_SYSTEM_COLORS])
    if our[0] == chrome[0] and (not keywords or chrome[1] in _CHOSEN):
        return True
    return bool(keywords & _keywords(our, palette))


def _is_same(ours: object, chromes: object, palette: dict[str, str]) -> bool:
    our_text, chrome_text = json.dumps(ours), json.dumps(chromes)
    return _COLOR.sub("", our_text) == _COLOR.sub("", chrome_text) and all(
        _is_same_color(our, chrome, palette)
        for our, chrome in zip(_COLOR.finditer(our_text), _COLOR.finditer(chrome_text), strict=True)
    )


def _run(machine: mitto.Machine) -> dict[str, Any]:
    library_path = _native.find_library()
    if library_path is None or not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    with RecordingServer() as server, mitto.Session(machine=machine) as session:
        url = server.page("/", "<!doctype html><meta charset=utf-8><body>")
        with session._open_page(url, timeout=TIMEOUT_SECONDS) as page:  # pyright: ignore[reportPrivateUsage]
            record: dict[str, Any] = json.loads(page.evaluate(_SCRIPT, timeout=TIMEOUT_SECONDS))
            return record


@pytest.fixture(scope="module", params=_THEMES)
def cases(request: pytest.FixtureRequest) -> dict[str, Any]:
    """Return what the cases gave on a Machine with one of the contrast themes."""
    return _run(mitto.Machine.draw(seed=3, contrast_theme=request.param))


@pytest.mark.parametrize("name", [name for name in _CASES if name != _SYSTEM_COLORS])
def test_a_case_gives_what_chrome_gives(cases: dict[str, Any], name: str) -> None:
    assert _is_same(cases[name], _CASES[name], cases[_SYSTEM_COLORS]), (cases[name], _CASES[name])


def test_the_cases_are_those_of_the_recording(cases: dict[str, Any]) -> None:
    assert list(cases) == list(_CASES)


@pytest.mark.parametrize(
    ("contrast_theme", "disable", "media"),
    [
        ("none", (), [False, False]),
        ("dusk", ("ForcedColors",), [False, True]),
    ],
)
def test_no_color_is_forced_without_a_contrast_theme_or_the_feature(
    contrast_theme: ContrastTheme, disable: tuple[str, ...], media: list[bool], monkeypatch: pytest.MonkeyPatch
) -> None:
    to_option = _native.PageFeatures.to_option

    def switched(features: _native.PageFeatures) -> dict[str, object]:
        disabled = (*features.disable_blink_features, *disable)
        return to_option(dataclasses.replace(features, disable_blink_features=disabled))

    monkeypatch.setattr(_native.PageFeatures, "to_option", switched)
    cases = _run(mitto.Machine.draw(seed=3, contrast_theme=contrast_theme))
    assert cases["media"] == media
    chosen = next(value for name, value in cases.items() if name.startswith("colors: color: crimson"))
    assert chosen[:3] == ["rgb(220, 20, 60)", "rgba(0, 0, 255, 0.5)", "rgb(0, 255, 0)"]
