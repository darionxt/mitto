"""What Chrome made of the fonts, as native/test/fonts_test.cc checks the Page's fonts against it.

Everything here was measured beside the numbers in native/fonts/data, and none of it is in them, but for the fallback
fonts, which this takes from Chrome's lists and the measurements as `write` does, for each character of the fonts.

Every family is measured with each text of `CHECKED_TEXTS`. The others are left out for every family alike: the widths
of scripts that shape beyond pairs, and Han, whose font goes by more than the family.
"""

from collections.abc import Iterable
from pathlib import Path
from typing import Any

from tools.fonts.cases import is_control
from tools.fonts.chrome_fallback import Characters, ChromeFallback, Lists
from tools.fonts.write import (
    Gathered,
    by_character,
    directwrite_fallback,
    english_name,
    fold_fallback,
    regular_faces,
)

CHECKED_TEXTS = (0, 1, 2, 3, 4, 5, 6, 8, 9)
# The weights that metrics are checked at. `faces` has the faces of the others.
CHECKED_WEIGHTS = (400, 700)
# One in this many of Unicode's emoji sequences, which are over 5,000.
EMOJI_STEP = 8
# The IDs of a face's names that the cases go by.
POSTSCRIPT = 6
FAMILY = 1
# The character of a symbol font that stands for the "H" that the faces' cases draw.
DRAWN_SYMBOL = 0xF048
# A LayoutUnit, which Blink rounds widths to, is this part of a pixel.
LAYOUT_UNIT = 64

type Json = dict[str, Any]


def expected(source: Path, chromium: Path, scales: Iterable[float] = (1.0,)) -> Json:
    """The cases of the folder `source` that `collect` wrote: widths at the device scale factors `scales`."""
    gathered = Gathered(source)
    return {
        "widths": widths_of(gathered, scales),
        "metrics": _metrics(gathered.chrome("metrics")),
        "faces": faces_of(gathered.chrome("faces-used"), gathered.faces.values()),
        "emoji": _emoji(gathered.chrome("emoji")),
        "fallback": _fallback(gathered, Lists.read(chromium), Characters.read(chromium)),
    }


def widths_of(gathered: Gathered, scales: Iterable[float]) -> Json:
    """A list of widths, in LayoutUnits, for each family and text, in the order of `cases`."""
    out: Json = {}
    cases: list[list[Any]] = []
    widths: dict[tuple[int, int], list[int]] = {}
    for scale in scales:
        measured = gathered.chrome("check", scale)
        out |= {"families": measured["families"], "texts": [measured["texts"][text] for text in CHECKED_TEXTS]}
        here: list[list[Any]] = []
        for family, size, is_device_size, weight, style, text, width in measured["runs"]:
            if text not in CHECKED_TEXTS:
                continue
            case = [scale, size, is_device_size, weight, style]
            if case not in here:
                here.append(case)
            row = widths.setdefault((family, CHECKED_TEXTS.index(text)), [])
            if len(cases) + here.index(case) != len(row):
                raise ValueError("the runs of two families are not in one order")
            row.append(round(width * LAYOUT_UNIT))
        cases += here
    families, texts = range(len(out["families"])), range(len(CHECKED_TEXTS))
    return {**out, "cases": cases, "widths": [[widths[family, text] for text in texts] for family in families]}


def _metrics(measured: Json) -> list[list[Any]]:
    """Each family's size, weight and style, and Chrome's ex, ch, ic, line's height and baseline in it, in pixels.

    The first three are a hundred of the unit, which measures it to 1/6400 of a pixel.
    """
    names = ("ex", "ch", "ic", "line", "baseline")
    return [
        [family, size, weight, style, *(metrics[name] for name in names)]
        for (family, size, weight, style), metrics in zip(measured["cases"], measured["metrics"], strict=True)
        if weight in CHECKED_WEIGHTS
    ]


def faces_of(measured: Json, faces: Iterable[Json]) -> list[list[Any]]:
    """Each family's weight and style, and the PostScript name of the face that Chrome took.

    Chrome makes a name up for many an instance of a variable font. Those cases are left out: the widths check them. So
    are those of a symbol font without the letter that they draw, since another family's face drew it.
    """
    names: set[str | None] = set()
    without: set[str | None] = set()
    for numbers in faces:
        names.add(english_name(numbers, POSTSCRIPT))
        if numbers["symbol"] and DRAWN_SYMBOL not in by_character(numbers["advances"]):
            without.add(english_name(numbers, FAMILY))
    return [
        [*case, fonts[0][1]]
        for case, fonts in zip(measured["cases"], measured["fonts"], strict=True)
        if fonts[0][1] in names and case[0] not in without
    ]


def _emoji(measured: Json) -> Json:
    """Some of Unicode's emoji sequences, and their widths in the page's default font at the size `size`."""
    return {
        "size": measured["size"],
        "widths": list(zip(measured["sequences"], measured["default"], strict=True))[::EMOJI_STEP],
    }


def _fallback(gathered: Gathered, lists: Lists, characters: Characters) -> list[list[int | str]]:
    """Ranges of the fonts' characters, and the PostScript name of the face that the page's default font's text takes.

    A character whose font the machine could not tell is in no range, and neither is a control character, which the
    cases do not measure.
    """
    chrome = ChromeFallback(lists, characters, regular_faces(gathered.faces.values()))
    answers, _ = directwrite_fallback(gathered, lists, characters)
    covered = {c for numbers in gathered.faces.values() for c in by_character(numbers["advances"])}
    drawn = {c for c in covered if not is_control(c)}
    faces = {c: chrome.face(c) or answers.get(c) for c in drawn}
    return fold_fallback({c: face for c, face in faces.items() if face is not None})
