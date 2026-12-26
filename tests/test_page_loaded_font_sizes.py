"""Tests of `font-size-adjust` on fonts that a page loads, whose sizes depend on what the page has asked for before.

Blink keeps the fonts of a face by the key of a style's font, which has the size and the adjustment but not the computed
size, once for a family's faces and once for a face's source. So text can get a font that was made for text of another
size. The widths are what Chrome 157.0.8103.39 on Windows gave twice for tools/fonts/loaded_cases.py, at a scale of 1, and
the test asks for them in the same order.
"""

import base64
import json
from collections.abc import Iterator
from pathlib import Path
from typing import Any

import pytest

import mitto
from mitto import _native
from tests.page_server import TIMEOUT_SECONDS, RecordingServer

_FONTS = Path(__file__).parents[1] / "native/test/loaded_fonts"
# Each family's file and its other descriptors.
_FACES = {
    "plain": ("plain", ""),
    "latin": ("plain", "unicode-range: U+20-7F"),
    "cjk": ("cjk", ""),
    "cff2": ("cff2", ""),
}
_TEXT = "a0\u6c34"
_SIZES = (13.1, 16, 33.3, 100)
# How wide the text is at each size, by the font-family and the font-size-adjust. In cff2 with "ch-width 0.5", 16px takes
# the font of 13.1px, as the style has already resized it to a size with the same key.
_WIDTHS = {
    "plain": {
        "none": (25.4375, 31.0625, 64.640625, 194.109375),
        "0.6": (32.953125, 40.25, 83.765625, 251.515625),
        "ex-height 0.4": (21.953125, 26.828125, 55.828125, 167.6875),
        "cap-height 0.5": (18.953125, 23.140625, 48.15625, 144.625),
        "ch-width 0.5": (20.8125, 25.421875, 52.90625, 158.84375),
        "ic-width 0.9": (22.953125, 28.03125, 58.359375, 175.21875),
        "ic-height 1.1": (24.140625, 30.8125, 62.703125, 190.640625),
        "from-font": (25.4375, 31.0625, 64.640625, 194.109375),
        "cap-height from-font": (25.4375, 31.0625, 64.640625, 194.109375),
        "ch-width from-font": (25.4375, 31.0625, 64.640625, 194.109375),
    },
    "latin, cjk": {
        "none": (25.46875, 31.109375, 64.75, 194.40625),
        "0.6": (33, 40.3125, 83.890625, 251.90625),
        "ex-height 0.4": (22, 26.875, 55.921875, 167.953125),
        "cap-height 0.5": (18.984375, 23.1875, 48.234375, 144.859375),
        "ch-width 0.5": (20.84375, 25.453125, 52.984375, 159.078125),
        "ic-width 0.9": (22.953125, 28.046875, 58.359375, 175.21875),
        "ic-height 1.1": (26.15625, 32.59375, 67.125, 202.71875),
        "from-font": (25.46875, 31.109375, 64.75, 194.40625),
        "cap-height from-font": (25.46875, 31.109375, 64.75, 194.40625),
        "ch-width from-font": (25.46875, 31.109375, 64.75, 194.40625),
    },
    "cff2": {
        "none": (25.421875, 31.0625, 64.640625, 194.109375),
        "0.6": (32.9375, 40.21875, 83.75, 251.515625),
        "ex-height 0.4": (21.9375, 26.8125, 55.8125, 167.65625),
        "cap-height 0.5": (18.9375, 23.125, 48.140625, 144.609375),
        "ch-width 0.5": (20.8125, 20.8125, 52.90625, 158.84375),
        "ic-width 0.9": (22.96875, 28.03125, 58.328125, 175.21875),
        "ic-height 1.1": (24.125, 29, 62.71875, 190.625),
        "from-font": (25.421875, 31.0625, 64.640625, 194.109375),
        "cap-height from-font": (25.421875, 31.0625, 64.640625, 194.109375),
        "ch-width from-font": (25.421875, 31.0625, 64.640625, 194.109375),
    },
}


@pytest.fixture
def session(native_library: Any) -> Iterator[mitto.Session]:
    """Return a Session whose display has a scale of 1, or skip if no Page program lies beside the library."""
    library_path = _native.find_library()
    assert library_path is not None
    if not library_path.with_name(_native.PAGE_PROGRAM_NAME).is_file():
        pytest.skip("no Page program beside the library")
    machine = mitto.Machine.draw(seed=1, display_width=1920, display_height=1080, scale=1.0)
    with mitto.Session(machine=machine) as session:
        yield session


def _face_rule(family: str, file: str, descriptors: str) -> str:
    data = base64.b64encode((_FONTS / f"{file}.ttf").read_bytes()).decode()
    return f"@font-face {{ font-family: {family}; src: url(data:font/ttf;base64,{data}); {descriptors} }}"


def test_fonts_are_resized_in_the_order_of_the_page_as_in_chrome(session: mitto.Session) -> None:
    rules = "".join(_face_rule(family, *face) for family, face in _FACES.items())
    # Each line begins at the page's left edge, as in the page that Chrome was asked with.
    lines = "".join(
        f"<div><span style='font: {size}px {families}; font-size-adjust: {adjust}'>{_TEXT}</span></div>"
        for families, widths in _WIDTHS.items()
        for adjust in widths
        for size in _SIZES
    )
    markup = f"<!doctype html><meta charset=utf-8><style>body {{ margin: 0 }} {rules}</style><body>"
    script = """(async (lines) => {
      const loaded = await Promise.all([...document.fonts].map((face) => face.load().then(() => face.status)));
      document.body.innerHTML = lines;
      return [loaded, [...document.querySelectorAll('span')].map(
        (span) => Math.round(span.getBoundingClientRect().width * 64) / 64)];
    })(%s)"""

    with RecordingServer() as server:
        page: Any = session._open_page(server.page("/page.html", markup), timeout=TIMEOUT_SECONDS)  # pyright: ignore[reportPrivateUsage]
        try:
            statuses, widths = page.evaluate(script % json.dumps(lines), timeout=TIMEOUT_SECONDS)
        finally:
            page.close()

    assert statuses == ["loaded"] * len(_FACES)
    found = iter(widths)
    assert {
        families: {adjust: tuple(next(found) for _ in _SIZES) for adjust in of_family}
        for families, of_family in _WIDTHS.items()
    } == _WIDTHS
    assert next(found, None) is None
