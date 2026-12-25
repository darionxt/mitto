# fontTools has no types, and only the fonts dependency group installs it.
# pyright: basic, reportMissingImports=false, reportMissingModuleSource=false, reportAttributeAccessIssue=false
"""A font file of our own, for the tests of text that is shaped by a caller's copy of a font.

Windows' fonts can't be in the repository, so this one has what mitto's numbers lack of a font, in small: letters that
change with their neighbours, joined forms that Unicode has no characters for, a letter that English has its own glyph
for, another glyph for a variation sequence, one for upright text, and a weight axis. Every glyph is empty, and as wide,
and in one of the fonts as high, as it takes to tell from a text's length which glyphs drew it. Beside the file go its
numbers in the form of native/fonts/data, taken from it as those are from Windows' fonts, and native/test/fonts_test.cc
has the widths and heights that come of both.

    python -m tools.fonts sample native/test/sample_font
"""

from collections.abc import Mapping
from pathlib import Path
from typing import Any

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTCollection, TTFont
from fontTools.ttLib.tables.TupleVariation import TupleVariation
from fontTools.varLib import instancer
from fontTools.varLib.hvar import add_HVAR

from tools.fonts.compact import dumps
from tools.fonts.faces import face_numbers, sha256_of
from tools.fonts.inventory import drop_unknown_variations
from tools.fonts.write import face

__all__ = ["write_sample"]

FILE = "sample.ttc"

# 1970 in the seconds of a font's `head`, which count from 1904.
_CREATED = 2_082_844_800

# Not in the order of their characters, so that the file's numbers of the glyphs are not those of mitto's table.
_GLYPHS = {
    ".notdef": 500,
    "a.alt": 300,
    "beh.init": 310,
    "beh.medi": 320,
    "beh.fina": 330,
    "intersection.serif": 900,
    "V": 610,
    "A": 600,
    "e": 450,
    "d.english": 360,
    "c": 440,
    "b": 510,
    "d": 520,
    "a": 500,
    "acutecomb": 200,
    "beh": 700,
    "intersection": 800,
    "space": 250,
}
# How far the glyphs of the static font reach from top to bottom, but for those as high as the last one is. The font's
# `vmtx` leaves out the advances of the glyphs at its end, which are all as high as that.
_HEIGHTS = {"d.english": 850, "c": 870, "b": 940, "d": 950, "a": 900, "intersection.serif": 700}
_LAST_HEIGHT = 1010
_CHARACTERS = {
    0x20: "space",
    0x41: "A",
    0x56: "V",
    0x61: "a",
    0x62: "b",
    0x63: "c",
    0x64: "d",
    0x65: "e",
    0x301: "acutecomb",
    # A letter that joins on both sides and has no characters for its joined forms.
    0x750: "beh",
    0x2229: "intersection",
}
_SEQUENCES = [(0x2229, 0xFE00, "intersection.serif")]

# How much wider the glyphs are at the end of the weight axis: one that a rule draws by less than the others.
_BOLD = {glyph: 50 if glyph == "a.alt" else 100 for glyph in _GLYPHS}

_RULES = """
languagesystem DFLT dflt;
languagesystem latn dflt;
languagesystem latn ENG;
languagesystem arab dflt;
table GDEF { GlyphClassDef [V A e d c b a beh intersection space], , [acutecomb], ; } GDEF;
feature calt { lookup before_b { lookupflag IgnoreMarks; sub a' b by a.alt; sub c' b by e; } before_b; } calt;
feature locl { script latn; language ENG; sub d by d.english; } locl;
feature init { sub beh by beh.init; } init;
feature medi { sub beh by beh.medi; } medi;
feature fina { sub beh by beh.fina; } fina;
"""
_UPRIGHT = "feature vert { sub e by c; } vert;"
_KERNING = "feature kern { pos A V -80; } kern;"
_KERNING_BY_WEIGHT = "feature kern { pos A V (wght=400:-80 wght=700:-120); } kern;"

# 12 pixels to the em is a size of GDI's widths: so wide are two of the letters there, which the others' advances round
# to.
_STRIKES = {"sizes": [12], "blank": [32], "widths": {"12": [[0x61, [9]], [0x65, [11]]]}}

# The family's name in the table, and the family that the shaper ends with, which every table has to have.
_FAMILY = "Mitto Sample"
_LAST_FAMILY = "Arial"


def _builder(style: str) -> FontBuilder:
    builder = FontBuilder(1000, isTTF=True)
    builder.setupGlyphOrder(list(_GLYPHS))
    builder.setupCharacterMap(_CHARACTERS, uvs=_SEQUENCES)
    builder.setupGlyf({glyph: TTGlyphPen(None).glyph() for glyph in _GLYPHS})
    builder.setupHorizontalMetrics({glyph: (advance, 0) for glyph, advance in _GLYPHS.items()})
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    name = f"{_FAMILY} {style}"
    builder.setupNameTable(
        {"familyName": name, "styleName": "Regular", "fullName": name, "psName": name.replace(" ", "")}
    )
    builder.setupOS2(
        sTypoAscender=800, sTypoDescender=-200, usWinAscent=800, usWinDescent=200, sxHeight=500, sCapHeight=700
    )
    builder.setupPost()
    # The file is the same whenever it is made.
    builder.updateHead(created=_CREATED, modified=_CREATED)
    builder.font.recalcTimestamp = False
    return builder


def _static_font() -> TTFont:
    builder = _builder("Static")
    builder.addOpenTypeFeatures(_RULES + _UPRIGHT + _KERNING)
    builder.setupVerticalMetrics({glyph: (_HEIGHTS.get(glyph, _LAST_HEIGHT), 0) for glyph in _GLYPHS})
    builder.setupVerticalHeader(ascent=500, descent=-500)
    return builder.font


def _variable_font(style: str, *, has_advances: bool) -> TTFont:
    """A font from weight 400 to 700, with the table that says how its advances vary or without it."""
    builder = _builder(style)
    builder.setupFvar(
        axes=[("wght", 400, 400, 700, "Weight")],
        instances=[
            {"location": {"wght": weight}, "stylename": name, "postscriptfontname": f"MittoSample{style}-{name}"}
            for weight, name in ((400, "Regular"), (700, "Bold"))
        ],
    )
    # An empty glyph has only the four points by which its metrics vary. The second is where its advance ends.
    builder.setupGvar(
        {
            glyph: [TupleVariation({"wght": (0.0, 1.0, 1.0)}, [(0, 0), (wider, 0), (0, 0), (0, 0)])]
            for glyph, wider in _BOLD.items()
        }
    )
    builder.addOpenTypeFeatures(_RULES + _KERNING_BY_WEIGHT)
    if has_advances:
        add_HVAR(builder.font)
    return builder.font


def _face(numbers: Mapping[str, Any], name: str) -> dict[str, Any]:
    """A face's numbers as the data has them, under the family name `name`."""
    postscript = name.replace(" ", "")
    names = {"1": [[1033, name]], "2": [[1033, "Regular"]], "4": [[1033, name]], "6": [[1033, postscript]]}
    return face({**numbers, "names": names}, {}, {name})


def write_sample(out: Path) -> None:
    """Writes the font file into the folder `out`, and its numbers as make_font_data.py reads them."""
    (out / "faces").mkdir(parents=True, exist_ok=True)
    collection = TTCollection()
    collection.fonts = [
        _static_font(),
        _variable_font("Variable", has_advances=True),
        _variable_font("Plain", has_advances=False),
    ]
    path = out / FILE
    collection.save(str(path), shareTables=False)

    def write(name: str, value: object) -> None:
        (out / name).write_text(dumps(value), encoding="utf-8", newline="\n")

    families = []
    for index, style in enumerate(("Static", "Variable", "Plain")):
        key, name = f"sample-{index}", f"{_FAMILY} {style}"
        numbers = face_numbers(TTFont(str(path), fontNumber=index))
        of_face = _face(numbers, name)
        if index == 0:
            of_face["names"]["other_families"] = [_LAST_FAMILY]
            # The file itself has none, as nothing of a copy depends on them.
            of_face["bitmaps"] = True
            # DirectWrite's bold of a face is in its family too, as it makes one up of a face without.
            fonts = [[key, 400, 5, 0, 0], [key, 700, 5, 0, 1]]
        else:
            fonts = []
            for number, instance in enumerate(numbers["variation"]["instances"]):
                font = TTFont(str(path), fontNumber=index)
                drop_unknown_variations(font)
                instancer.instantiateVariableFont(font, instance["coordinates"], inplace=True, updateFontNames=False)
                of_instance = {"number": number, "coordinates": instance["coordinates"]}
                write(f"faces/{key}-i{number}.json", _face({**face_numbers(font), "instance": of_instance}, name))
                weight = round(instance["coordinates"]["wght"])
                fonts.append([f"{key}-i{number}", weight, 5, 0, 0, instance["postscript"], f"{name} {weight}"])
        write(f"faces/{key}.json", of_face)
        families.append([name, fonts])

    entry = {"file": FILE, "size": path.stat().st_size, "sha256": sha256_of(path)}
    write("list.json", {"files": [{**entry, "faces": [f"sample-{index}" for index in range(len(families))]}]})
    write("families.json", {"families": families})
    write("strikes.json", {"sample-0": _STRIKES})
    write("fallback.json", {"characters": []})
    # Every table has a face that draws emoji, and no font of the test is of this one.
    write("emoji.json", {"face": "sample-2", "sequences": []})
