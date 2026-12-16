# fontTools has no types, and only the fonts dependency group installs it.
# pyright: basic, reportMissingImports=false, reportMissingModuleSource=false, reportAttributeAccessIssue=false
"""Tests of what the builder reads from a face: numbers, and of the name table only the face's names."""

import json
from pathlib import Path
from typing import Any

import pytest

pytest.importorskip("fontTools", reason="tools/fonts reads fonts with fontTools, which the fonts group installs")

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont, newTable
from fontTools.ttLib.tables._k_e_r_n import KernTable_format_0
from fontTools.ttLib.tables.BitmapGlyphMetrics import SmallGlyphMetrics
from fontTools.ttLib.tables.E_B_D_T_ import ebdt_bitmap_format_1
from fontTools.ttLib.tables.E_B_L_C_ import BitmapSizeTable, SbitLineMetrics, Strike, eblc_index_sub_table_1

from tools.fonts.bitmaps import measures_with_gdi
from tools.fonts.faces import FIRST_DRAWN_GLYPH, TRIM_CHARACTERS, NameGuard, face_numbers, ranges, runs

_ADVANCES = {".notdef": 500, "A": 600, "V": 580, "f": 300, "i": 250, "f_i": 520, "acutecomb": 0}
_CHARACTERS = {0x41: "A", 0x56: "V", 0x66: "f", 0x69: "i", 0x301: "acutecomb"}
# Names that must not leave the machine, by text that the tests look for in what the builder writes.
_PRIVATE = {
    "copyright": "Copyright text that stays",
    "uniqueFontIdentifier": "Unique identifier that stays",
    "trademark": "Trademark text that stays",
    "manufacturer": "Vendor that stays",
    "designer": "Designer that stays",
    "licenseDescription": "Licence text that stays",
}
_FEATURES = """
languagesystem DFLT dflt;
languagesystem latn dflt;
feature kern { pos A V -80; } kern;
feature liga { sub f i by f_i; } liga;
table GDEF { GlyphClassDef [A V f i], [f_i], [acutecomb], ; } GDEF;
"""


def _builder(full_name: str = "Mitto Test Regular") -> FontBuilder:
    builder = FontBuilder(1000, isTTF=True)
    builder.setupGlyphOrder(list(_ADVANCES))
    builder.setupCharacterMap(_CHARACTERS)
    builder.setupGlyf({glyph: TTGlyphPen(None).glyph() for glyph in _ADVANCES})
    builder.setupHorizontalMetrics({glyph: (advance, 0) for glyph, advance in _ADVANCES.items()})
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    builder.setupNameTable(
        {
            "familyName": "Mitto Test",
            "styleName": "Regular",
            "fullName": full_name,
            "psName": "MittoTest-Regular",
            **_PRIVATE,
        }
    )
    builder.setupOS2(sTypoAscender=800, sTypoDescender=-200, usWinAscent=800, usWinDescent=200, sxHeight=500)
    builder.setupPost()
    builder.addOpenTypeFeatures(_FEATURES)
    return builder


def _saved(builder: FontBuilder, path: Path) -> TTFont:
    builder.save(str(path))
    return TTFont(str(path))


@pytest.fixture
def font(tmp_path: Path) -> TTFont:
    return _saved(_builder(), tmp_path / "test.ttf")


@pytest.fixture
def variable_font(tmp_path: Path) -> tuple[TTFont, int]:
    """A face with a weight axis, a named instance and STAT values, and one name of its own that nothing points to."""
    builder = _builder()
    builder.setupFvar(
        axes=[("wght", 100, 400, 900, "Weight")],
        instances=[{"location": {"wght": 700}, "stylename": "Bold", "postscriptfontname": "MittoTest-Bold"}],
    )
    builder.setupStat(
        [
            {
                "tag": "wght",
                "name": "Weight",
                "values": [
                    {"value": 400, "name": "Regular", "flags": 0x2},
                    {"nominalValue": 700, "rangeMinValue": 650, "rangeMaxValue": 750, "name": "Bold"},
                    {"value": 900, "linkedValue": 400, "name": "Black"},
                ],
            }
        ],
    )
    unreferenced = builder.font["name"].addName("Not a name of the face")
    return _saved(builder, tmp_path / "variable.ttf"), unreferenced


@pytest.mark.parametrize("name_id", [0, 3, 5, 7, 8, 9, 13, 14, 18, 25, 256])
def test_name_guard_refuses_every_name_but_the_faces(font: TTFont, name_id: int) -> None:
    with pytest.raises(ValueError, match="may not leave the machine"):
        NameGuard(font).text(name_id)


def test_numbers_hold_the_faces_names_and_no_other(font: TTFont) -> None:
    numbers = face_numbers(font)
    assert set(numbers["names"]) == {"1", "2", "4", "6"}
    assert numbers["names"]["1"] == [[0x409, "Mitto Test"]]
    written = json.dumps(numbers, ensure_ascii=False)
    for text in _PRIVATE.values():
        assert text not in written


def test_numbers_key_advances_marks_kerning_and_ligatures_by_character(font: TTFont) -> None:
    numbers: dict[str, Any] = face_numbers(font)
    assert numbers["advances"] == [[0x41, [600]], [0x56, [580]], [0x66, [300]], [0x69, [250]], [0x301, [0]]]
    assert numbers["missing"] == 500
    assert numbers["marks"] == [[0x301, 0x301]]
    kerning = numbers["kerning"]
    assert kerning["source"] == "GPOS"
    (lookup,) = kerning["lookups"].values()
    assert lookup["subtables"][0]["pairs"] == [[0x41, 0x56, -80, 0]]
    (ligature,) = numbers["ligatures"]["lookups"].values()
    assert ligature["sequences"] == [[[0x66, 0x69], 520, FIRST_DRAWN_GLYPH]]
    assert numbers["swaps"] is None
    assert numbers["unheld"] == {"GSUB": {}, "GPOS": {}}
    assert numbers["trim"] is None
    assert numbers["metrics"]["units_per_em"] == 1000
    assert numbers["metrics"]["os2"]["x_height"] == 500
    assert numbers["bitmaps"]["strikes"] == []
    assert numbers["variation"] is None


def test_runs_group_consecutive_code_points() -> None:
    assert runs({0x41: 1, 0x42: 2, 0x44: 4}) == [[0x41, [1, 2]], [0x44, [4]]]


def test_ranges_join_consecutive_code_points() -> None:
    assert ranges([0x44, 0x41, 0x42, 0x42]) == [[0x41, 0x42], [0x44, 0x44]]


def test_a_name_with_a_notice_in_it_is_refused_by_id(tmp_path: Path) -> None:
    numbers = face_numbers(_saved(_builder(full_name="Mitto Test \u00a9 Someone"), tmp_path / "notice.ttf"))
    assert "4" not in numbers["names"]
    assert numbers["refused_names"] == [[4, 0x409]]
    assert "Someone" not in json.dumps(numbers, ensure_ascii=False)


def test_a_name_longer_than_a_postscript_name_is_refused(tmp_path: Path) -> None:
    numbers = face_numbers(_saved(_builder(full_name="M" * 64), tmp_path / "long.ttf"))
    assert "4" not in numbers["names"]
    assert numbers["refused_names"] == [[4, 0x409]]


def test_a_variable_faces_style_names_leave_and_no_other_name_of_its_own(variable_font: tuple[TTFont, int]) -> None:
    font, unreferenced = variable_font
    guard = NameGuard(font)
    assert unreferenced >= 256
    assert unreferenced not in guard.allowed
    with pytest.raises(ValueError, match="may not leave the machine"):
        guard.text(unreferenced)
    numbers = face_numbers(font)
    written = json.dumps(numbers, ensure_ascii=False)
    assert "Not a name of the face" not in written
    assert numbers["variation"]["instances"] == [
        {"coordinates": {"wght": 700.0}, "subfamily": "Bold", "postscript": "MittoTest-Bold"}
    ]
    assert numbers["variation"]["axes"][0]["name"] == "Weight"
    values = numbers["variation"]["stat"]["values"]
    assert [value["name"] for value in values] == ["Regular", "Bold", "Black"]
    assert [value["value"] for value in values] == [400, 700, 900]
    assert values[1]["range"] == [650, 750]
    assert values[2]["linked"] == 400


def _strike(ppem: int, glyphs: list[str]) -> tuple[Strike, dict[str, ebdt_bitmap_format_1]]:
    """A bi-level strike of one-pixel bitmaps."""
    line = SbitLineMetrics()
    for name in [
        "ascender",
        "descender",
        "widthMax",
        "caretSlopeNumerator",
        "caretSlopeDenominator",
        "caretOffset",
        "minOriginSB",
        "minAdvanceSB",
        "maxBeforeBL",
        "minAfterBL",
        "pad1",
        "pad2",
    ]:
        setattr(line, name, 0)
    strike = Strike()
    strike.bitmapSizeTable = BitmapSizeTable()
    size = {"colorRef": 0, "hori": line, "vert": line, "ppemX": ppem, "ppemY": ppem, "bitDepth": 1, "flags": 1}
    for name, value in size.items():
        setattr(strike.bitmapSizeTable, name, value)
    index = eblc_index_sub_table_1(b"", None)
    index.names, index.indexFormat, index.imageFormat = glyphs, 1, 1
    strike.indexSubTables = [index]
    bitmaps: dict[str, ebdt_bitmap_format_1] = {}
    for glyph in glyphs:
        bitmap = ebdt_bitmap_format_1(b"", None)
        bitmap.metrics = SmallGlyphMetrics()
        for name in ("height", "width", "BearingX", "BearingY", "Advance"):
            setattr(bitmap.metrics, name, 1)
        bitmap.imageData = b"\x80"
        bitmaps[glyph] = bitmap
    return strike, bitmaps


def test_a_bitmap_strike_read_from_a_font_measures_with_gdi(tmp_path: Path) -> None:
    builder = _builder()
    strike, bitmaps = _strike(12, builder.font.getGlyphOrder()[1:6])
    sizes, data = newTable("EBLC"), newTable("EBDT")
    sizes.version, sizes.strikes = 2.0, [strike]
    data.version, data.strikeData = 2.0, [bitmaps]
    builder.font["EBLC"], builder.font["EBDT"] = sizes, data
    numbers = face_numbers(_saved(builder, tmp_path / "strike.ttf"))["bitmaps"]
    assert numbers["strikes"] == [[12, 12, 1, 5, 1]]
    assert measures_with_gdi(numbers, 12.0)
    assert not measures_with_gdi(numbers, 13.0)


def _font_with(tmp_path: Path, features: str, kern: dict[tuple[str, str], int] | None = None) -> TTFont:
    """The test font with other layout features, and a `kern` table if asked."""
    builder = _builder()
    builder.addOpenTypeFeatures(features)
    if kern is not None:
        table = newTable("kern")
        table.version = 0
        subtable = KernTable_format_0(apple=False)
        subtable.coverage, subtable.kernTable = 1, kern
        table.kernTables = [subtable]
        builder.font["kern"] = table
    path = tmp_path / "features.ttf"
    builder.save(str(path))
    return TTFont(str(path))


def test_a_script_without_gpos_kerning_takes_the_kern_table(tmp_path: Path) -> None:
    features = """
        languagesystem DFLT dflt;
        languagesystem latn dflt;
        feature kern { script DFLT; pos A V -80; } kern;
        feature mark { script latn; pos A 5; } mark;
    """
    kerning = face_numbers(_font_with(tmp_path, features, {("A", "V"): -30}))["kerning"]
    assert kerning["source"] == "GPOS"
    assert kerning["scripts"]["latn"] is None
    assert kerning["scripts"]["DFLT"]
    assert [subtable["pairs"] for subtable in kerning["kern_table"]] == [[[0x41, 0x56, -30]]]


def test_gpos_kerning_of_every_script_leaves_the_kern_table_out(tmp_path: Path) -> None:
    kerning = face_numbers(_font_with(tmp_path, _FEATURES, {("A", "V"): -30}))["kerning"]
    assert "kern_table" not in kerning


def test_ligatures_keep_every_length_and_the_fonts_order(tmp_path: Path) -> None:
    features = "feature liga { sub f i by f_i; sub f f i by V; } liga;"
    (ligature,) = face_numbers(_font_with(tmp_path, features))["ligatures"]["lookups"].values()
    assert ligature["sequences"] == [[[0x66, 0x66, 0x69], 580, 0x56], [[0x66, 0x69], 520, FIRST_DRAWN_GLYPH]]


def test_a_lookup_goes_by_the_feature_that_turns_it_off(tmp_path: Path) -> None:
    features = """
        languagesystem DFLT dflt;
        languagesystem latn dflt;
        lookup FI { sub f i by f_i; } FI;
        lookup AV { sub A V by f_i; } AV;
        lookup SWAP { sub A by V; } SWAP;
        feature liga { lookup FI; } liga;
        feature clig { lookup AV; } clig;
        feature calt { lookup SWAP; } calt;
        feature rlig { script latn; lookup FI; } rlig;
    """
    numbers = face_numbers(_font_with(tmp_path, features))
    assert numbers["ligatures"]["scripts"] == {
        "DFLT": {"clig": [1], "liga": [0]},
        "latn": {"ccmp": [0], "clig": [1], "liga": [0]},
    }
    assert numbers["swaps"]["scripts"] == {"DFLT": {"calt": [2]}, "latn": {"calt": [2]}}


def test_a_font_without_classes_of_glyphs_has_no_list_of_marks(tmp_path: Path) -> None:
    font = _font_with(tmp_path, "table GDEF { GlyphClassDef [A], , , ; } GDEF;")
    assert face_numbers(font)["marks"] == []
    del font["GDEF"]
    assert face_numbers(font)["marks"] is None


def test_kerning_holds_the_glyph_of_a_ligature_and_of_a_swap(tmp_path: Path) -> None:
    features = """
        languagesystem latn dflt;
        feature liga { sub f i by f_i; } liga;
        feature ccmp { sub A by f_i; } ccmp;
        feature kern { pos V f_i -70; } kern;
    """
    numbers = face_numbers(_font_with(tmp_path, features))
    (swapped,) = numbers["swaps"]["lookups"].values()
    assert swapped == [[0x41, 520, FIRST_DRAWN_GLYPH]]
    (lookup,) = numbers["kerning"]["lookups"].values()
    (subtable,) = lookup["subtables"]
    assert [pair[:3] for pair in subtable["pairs"]] == [[0x56, FIRST_DRAWN_GLYPH, -70]]


def test_lookups_that_the_numbers_do_not_hold_are_named_by_script(tmp_path: Path) -> None:
    features = "languagesystem latn dflt; feature calt { sub A V' by A; } calt; feature liga { sub f i by f_i; } liga;"
    unheld = face_numbers(_font_with(tmp_path, features))["unheld"]
    assert list(unheld["GSUB"]) == ["latn"]
    assert len(unheld["GSUB"]["latn"]) == 1


@pytest.mark.parametrize(
    ("left", "right", "expected"), [(50, 450, "close"), (550, 950, "open"), (300, 700, "middle"), (100, 900, "other")]
)
def test_punctuation_is_sorted_by_the_half_its_ink_is_in(tmp_path: Path, left: int, right: int, expected: str) -> None:
    pen = TTGlyphPen(None)
    pen.moveTo((left, 0))
    pen.lineTo((left, 400))
    pen.lineTo((right, 400))
    pen.closePath()
    builder = FontBuilder(1000, isTTF=True)
    builder.setupGlyphOrder([".notdef", "dot"])
    builder.setupCharacterMap(dict.fromkeys(TRIM_CHARACTERS, "dot"))
    builder.setupGlyf({".notdef": TTGlyphPen(None).glyph(), "dot": pen.glyph()})
    builder.setupHorizontalMetrics({".notdef": (1000, 0), "dot": (1000, left)})
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    builder.setupNameTable({"familyName": "Mitto Test", "styleName": "Regular"})
    builder.setupOS2()
    builder.setupPost()
    builder.addOpenTypeFeatures("feature halt { pos dot <-250 0 -500 0>; } halt;")
    builder.save(str(tmp_path / "trim.ttf"))
    trim = face_numbers(TTFont(str(tmp_path / "trim.ttf")))["trim"]
    assert trim == {
        "contextual": False,
        "characters": [[c, 1000, expected] for c in TRIM_CHARACTERS],
        "half_widths": [[c, -250, -500] for c in sorted(TRIM_CHARACTERS)],
    }
