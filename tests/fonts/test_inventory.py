"""Tests of the instances that tools/fonts makes of variable faces."""

from pathlib import Path

import pytest

pytest.importorskip("fontTools")

# pyright: basic, reportMissingImports=false, reportMissingModuleSource=false, reportAttributeAccessIssue=false
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

from tools.fonts.cases import CLAIMED_FAMILIES
from tools.fonts.faces import face_numbers
from tools.fonts.inventory import drop_unknown_variations, inventory

CLAIMED = CLAIMED_FAMILIES["windows_11"]


def _kerned_font(path: Path, family: str = "Mitto Test") -> TTFont:
    """A variable face whose pair A V is kerned by -80 at weight 400 and by -120 at 900."""
    builder = FontBuilder(1000, isTTF=True)
    builder.setupGlyphOrder([".notdef", "A", "V"])
    builder.setupCharacterMap({0x41: "A", 0x56: "V"})
    builder.setupGlyf({glyph: TTGlyphPen(None).glyph() for glyph in (".notdef", "A", "V")})
    builder.setupHorizontalMetrics(dict.fromkeys((".notdef", "A", "V"), (600, 0)))
    builder.setupHorizontalHeader(ascent=800, descent=-200)
    builder.setupNameTable({"familyName": family, "styleName": "Regular", "psName": "MittoTest-Regular"})
    builder.setupOS2()
    builder.setupPost()
    builder.setupFvar(axes=[("wght", 400, 400, 900, "Weight")], instances=[])
    builder.addOpenTypeFeatures("feature kern { pos A V (wght=400:-80 wght=900:-120); } kern;")
    builder.save(str(path))
    return TTFont(str(path))


def _kerning_at(font: TTFont, weight: float) -> int:
    instancer.instantiateVariableFont(font, {"wght": weight}, inplace=True, updateFontNames=False)
    (lookup,) = face_numbers(font)["kerning"]["lookups"].values()
    return lookup["subtables"][0]["pairs"][0][2]


def test_an_instance_takes_the_kerning_of_its_place(tmp_path: Path) -> None:
    font = _kerned_font(tmp_path / "kerned.ttf")
    drop_unknown_variations(font)
    assert _kerning_at(font, 900) == -120


def test_a_variation_that_the_font_does_not_have_varies_nothing(tmp_path: Path) -> None:
    font = _kerned_font(tmp_path / "kerned.ttf")
    font["GPOS"].table.remap_device_varidxes({0: 0x22001F})
    with pytest.raises(KeyError):
        _kerning_at(font, 900)
    font = _kerned_font(tmp_path / "kerned.ttf")
    font["GPOS"].table.remap_device_varidxes({0: 0x22001F})
    drop_unknown_variations(font)
    assert _kerning_at(font, 900) == -80


def test_two_font_files_of_one_name_are_refused(tmp_path: Path) -> None:
    """A user's own copy of a font of Windows would take its place in the numbers."""
    windows, user = tmp_path / "Windows", tmp_path / "User"
    for folder, name in ((windows, "segoeui.ttf"), (user, "SegoeUI.TTF")):
        folder.mkdir()
        _kerned_font(folder / name, "Segoe UI")

    with pytest.raises(ValueError, match="more than one font file has the name segoeui"):
        inventory([windows, user], tmp_path / "out", CLAIMED, workers=1)


def test_a_font_of_the_users_own_in_a_claimed_family_is_refused(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch
) -> None:
    user = tmp_path / "User"
    user.mkdir()
    _kerned_font(user / "other.ttf", "Mitto Test")
    monkeypatch.setattr("tools.fonts.inventory.user_font_folder", lambda: user)
    assert [entry["file"] for entry in inventory([user], tmp_path / "out", CLAIMED, workers=1)] == ["other.ttf"]
    _kerned_font(user / "mine.ttf", "Segoe UI")

    with pytest.raises(ValueError, match=r"mine\.ttf is the user's own font"):
        inventory([user], tmp_path / "more", CLAIMED, workers=1)
    assert list((tmp_path / "more" / "faces").iterdir()) == []


def test_a_face_the_machine_does_not_claim_is_listed_and_not_read(tmp_path: Path) -> None:
    fonts, out = tmp_path / "fonts", tmp_path / "out"
    fonts.mkdir()
    _kerned_font(fonts / "claimed.ttf", "Segoe UI")
    _kerned_font(fonts / "other.ttf", "Mitto Test")
    claimed, other = inventory([fonts], out, CLAIMED, workers=1)
    assert "claimed" not in claimed["faces"][0]
    assert other["faces"][0]["claimed"] is False
    assert [path.name for path in (out / "faces").iterdir()] == ["claimed-0.json"]


def test_each_windows_has_its_own_families_read(tmp_path: Path) -> None:
    fonts = tmp_path / "fonts"
    fonts.mkdir()
    _kerned_font(fonts / "cascadia.ttf", "Cascadia Code")
    _kerned_font(fonts / "sitka.ttf", "Sitka Small")
    _kerned_font(fonts / "simsunextg.ttf", "SimSun-ExtG")
    read = {}
    for version, claimed in CLAIMED_FAMILIES.items():
        inventory([fonts], tmp_path / version, claimed, workers=1)
        read[version] = {path.stem for path in (tmp_path / version / "faces").iterdir()}

    assert read == {"windows_10": {"simsunextg-0", "sitka-0"}, "windows_11": {"cascadia-0", "simsunextg-0"}}
