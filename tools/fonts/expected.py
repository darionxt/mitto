"""What Chrome made of the fonts, as native/test/fonts_test.cc checks the Page's fonts against it.

Everything here was measured beside the numbers in native/fonts/data, and none of it is in them, but for the fallback
fonts, which this takes from Chrome's lists and the measurements as `write` does, for each character of the fonts.

`widths` has each family's texts at every size, weight and style, `vertical` those in vertical lines too, `settings`
those with a setting of CSS, such as `letter-spacing`, `features` those with a font's features turned off or on, where
Chrome was asked about them, and `joined` Arabic's letters as they join.

Every family is measured with each text of `CHECKED_TEXTS`. Han alone is left out, for every family alike, since its font
goes by more than the family. `left_out` counts its runs.
"""

from collections.abc import Iterable, Mapping, Sequence
from pathlib import Path
from typing import Any

from tools.fonts.cases import HAN_LANGUAGES, HAN_TEXT, MISSING_CHARACTERS, MISSING_SIZE, TEXTS, is_control, windows_of
from tools.fonts.chrome_fallback import Characters, ChromeFallback, Lists
from tools.fonts.write import (
    Gathered,
    by_character,
    directwrite_fallback,
    english_name,
    fold_fallback,
    regular_faces,
)

CHECKED_TEXTS = tuple(text for text in range(len(TEXTS)) if text != HAN_TEXT)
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
    scales = tuple(scales)
    asked = (source / "chrome" / "features-1.json").exists()
    return {
        "windows": windows_of(gathered.windows),
        "widths": widths_of(gathered, scales),
        "vertical": vertical_of(gathered, scales),
        "settings": settings_of(gathered.chrome("settings"), CHECKED_TEXTS),
        **({"features": settings_of(gathered.chrome("features"))} if asked else {}),
        "joined": joined_of(gathered.chrome("joined")),
        "metrics": _metrics(gathered.chrome("metrics")),
        "faces": faces_of(gathered.chrome("faces-used"), gathered.chrome("matching"), gathered.faces.values()),
        "names": _names(gathered.chrome("other-names"), gathered.faces),
        "missing": _missing(gathered.chrome("missing")),
        "emoji": _emoji(gathered.chrome("emoji")),
        "fallback": _fallback(gathered, Lists.read(chromium), Characters.read(chromium)),
    }


def widths_of(gathered: Gathered, scales: Iterable[float]) -> Json:
    """A list of widths, in LayoutUnits, for each family and text, in the order of `cases`: [scale, size, whether it is
    a device size, weight, style] each."""
    return _lengths_of(gathered, "check", scales, "widths")


def vertical_of(gathered: Gathered, scales: Iterable[float]) -> Json:
    """The same of heights in vertical lines, for the families that have widths, where a case ends with its
    `text-orientation`. Families whose heights are all alike share one list of `heights`: `rows` has each family's place
    in it."""
    vertical = _lengths_of(gathered, "vertical", scales, "heights")
    by_family = dict(zip(vertical["families"], vertical["heights"], strict=True))
    families = gathered.chrome("check")["families"]
    if missing := [family for family in families if family not in by_family]:
        raise ValueError(f"families with widths and no heights: {missing}")
    heights: list[list[list[int]]] = []
    rows: list[int] = []
    for family in families:
        if by_family[family] not in heights:
            heights.append(by_family[family])
        rows.append(heights.index(by_family[family]))
    return {**vertical, "families": families, "rows": rows, "heights": heights}


def _lengths_of(gathered: Gathered, section: str, scales: Iterable[float], name: str) -> Json:
    out: Json = {}
    cases: list[list[Any]] = []
    lengths: dict[tuple[int, int], list[int]] = {}
    for scale in scales:
        measured = gathered.chrome(section, scale)
        out |= {"families": measured["families"], "texts": [measured["texts"][text] for text in CHECKED_TEXTS]}
        here: list[list[Any]] = []
        for family, *style, text, length in measured["runs"]:
            if text not in CHECKED_TEXTS:
                continue
            case = [scale, *style]
            if case not in here:
                here.append(case)
            row = lengths.setdefault((family, CHECKED_TEXTS.index(text)), [])
            if len(cases) + here.index(case) != len(row):
                raise ValueError("the runs of two families are not in one order")
            row.append(round(length * LAYOUT_UNIT))
        cases += here
    families, texts = range(len(out["families"])), range(len(CHECKED_TEXTS))
    return {**out, "cases": cases, name: [[lengths[family, text] for text in texts] for family in families]}


def settings_of(measured: Json, checked: Sequence[int] | None = None) -> Json:
    """A list of widths, in LayoutUnits, for each family and text, in the order of `cases`: [property of CSS, its value,
    size] each. `checked` has the places of the texts that are cases, or is None for all of them."""
    texts = range(len(measured["texts"])) if checked is None else checked
    widths: dict[tuple[int, int], dict[tuple[str, str, float], int]] = {}
    for family, text, setting, size, width in measured["runs"]:
        name, value = measured["settings"][setting]
        widths.setdefault((family, text), {})[name, value, size] = round(width * LAYOUT_UNIT)
    cases = list(widths[0, texts[0]])
    return {
        "families": measured["families"],
        "texts": [measured["texts"][text] for text in texts],
        "cases": [list(case) for case in cases],
        "widths": [
            [[widths[family, text][case] for case in cases] for text in texts]
            for family in range(len(measured["families"]))
        ],
    }


def joined_of(measured: Json) -> Json:
    """Arabic's letters as they join, and for each face that has them its family, weight and style and the widths of the
    texts in pixels at `size`, or None for a text with a letter that the face lacks."""
    faces: list[Json] = list(measured["faces"].values())
    texts = list(dict.fromkeys(text for face in faces for text in face["texts"]))
    rows: list[list[Any]] = []
    for face in faces:
        widths = dict(zip(face["texts"], face["widths"], strict=True))
        font = face["font"]
        rows.append([font["family"], font["weight"], font["style"], [widths.get(text) for text in texts]])
    return {"size": measured["size"], "texts": texts, "faces": rows}


def left_out(source: Path, scales: Iterable[float] = (1.0,)) -> int:
    """How many of the widths that `collect` measured are no cases."""
    gathered = Gathered(source)
    return sum(run[5] not in CHECKED_TEXTS for scale in scales for run in gathered.chrome("check", scale)["runs"])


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


def faces_of(used: Json, matched: Json, faces: Iterable[Json]) -> Json:
    """The place in `names` of the face that Chrome took for each family, in the order of `cases`, or None for no case.

    A case is [what stands after the family's name, weight, style, stretch]: `used` has those of every family, and
    `matched` those that only the Machine's fonts have an answer to.

    Chrome makes a name up for many an instance of a variable font. Those are no cases: the widths check them. Nor are
    those of a symbol font without the letter that they draw, since another family's face drew it.
    """
    names: set[str | None] = set()
    without: set[str | None] = set()
    for numbers in faces:
        names.add(english_name(numbers, POSTSCRIPT))
        if numbers["symbol"] and DRAWN_SYMBOL not in by_character(numbers["advances"]):
            without.add(english_name(numbers, FAMILY))
    found: dict[str | None, dict[tuple[Any, ...], str]] = {}
    for (family, weight, style), fonts in zip(used["cases"], used["fonts"], strict=True):
        found.setdefault(family, {})["", weight, style, 100] = fonts[0][1]
    for (family, font), fonts in zip(matched["cases"], matched["fonts"], strict=True):
        case = (font["family"].removeprefix(family), font["weight"], font["style"], font.get("stretch", 100))
        found.setdefault(family, {})[case] = fonts[0][1]
    cases = list(dict.fromkeys(case for rows in found.values() for case in rows))
    taken = sorted({face for rows in found.values() for face in rows.values() if face in names})
    places = {face: place for place, face in enumerate(taken)}
    return {
        "names": taken,
        "cases": [list(case) for case in cases],
        "families": list(found),
        "faces": [
            [None if family in without else places.get(rows.get(case, "")) for case in cases]
            for family, rows in found.items()
        ],
    }


def _names(measured: Json, faces: Mapping[str, Json]) -> Json:
    """The faces that Chrome took by names in other languages: in CSS by a family's, at a weight, and in `local()`."""
    return {
        "families": [
            [name, weight, fonts[0][1]]
            for (name, _, _, weight), fonts in zip(measured["families"], measured["fonts"], strict=True)
        ],
        "local": [[name, english_name(faces[key], POSTSCRIPT)] for name, key in measured["local"]],
    }


def _missing(measured: Json) -> Json:
    """Each family's weight, and how wide the characters that no font has are in it at the size `size`, in pixels."""
    widths: dict[tuple[str | None, int], list[float]] = {}
    for (family, weight, _), width in zip(measured["cases"], measured["widths"], strict=True):
        widths.setdefault((family, weight), []).append(width)
    return {
        "size": MISSING_SIZE,
        "characters": list(MISSING_CHARACTERS),
        "widths": [[*case, *found] for case, found in widths.items()],
    }


def _emoji(measured: Json) -> Json:
    """Some of Unicode's emoji sequences, and their widths in the page's default font at the size `size`."""
    return {
        "size": measured["size"],
        "widths": list(zip(measured["sequences"], measured["default"], strict=True))[::EMOJI_STEP],
    }


def _fallback(gathered: Gathered, lists: Lists, characters: Characters) -> list[list[Any]]:
    """Each language, None for no language, with ranges of characters and the PostScript name of the face that the page's
    default font's text takes: of all the fonts' characters for None, and of the compatibility ideographs for others.

    A character without an answer is in no range, and neither is a control character, which no case measures.
    """
    chrome = ChromeFallback(lists, characters, regular_faces(gathered.faces.values()))
    answers, _ = directwrite_fallback(gathered, lists, characters)
    covered = {c for numbers in gathered.faces.values() for c in by_character(numbers["advances"])}
    drawn = {c for c in covered if not is_control(c)}
    faces = {c: chrome.face(c) or answers.get(c) for c in drawn}
    out: list[list[Any]] = [[None, fold_fallback({c: face for c, face in faces.items() if face is not None})]]
    names = {english_name(numbers, POSTSCRIPT) for numbers in gathered.faces.values()}
    measured: Json = gathered.chrome("compatibility")
    for language in HAN_LANGUAGES:
        rows = zip(measured["cases"], measured["fonts"], strict=True)
        used: dict[int, str] = {c: fonts[0][1] for (c, lang), fonts in rows if lang == language}
        out.append([language, fold_fallback({c: face for c, face in used.items() if face in names})])
    return out
