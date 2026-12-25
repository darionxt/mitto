# fontTools has no types, and only the fonts dependency group installs it.
# pyright: basic, reportMissingImports=false, reportMissingModuleSource=false, reportAttributeAccessIssue=false
"""Tests of the fonts of our own that a page loads, and of the cases that Chrome measures them by."""

import io
from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest

pytest.importorskip("fontTools", reason="the tool makes the fonts with fontTools, which the fonts group installs")

from fontTools.ttLib import TTFont

from tools.fonts import loaded_cases
from tools.fonts.loaded import AXES, FONTS, write_fonts, write_seeds

LOADED = Path(__file__).parents[2] / "native/test/loaded_fonts"
SEEDS = LOADED.with_name("loaded_font_corpus")
# The functions of measure.html whose cases are a font, a font and a text, or two of the latter.
OF_FONTS = {"metrics", "fields", "shifts"}
OF_TEXTS = {"widths", "heights", "inks"}


def font(name: str) -> Any:
    out = io.BytesIO()
    FONTS[name]().save(out)
    return TTFont(io.BytesIO(out.getvalue()))


def fonts_of(section: loaded_cases.Section) -> list[dict[str, Any]]:
    function, cases = section
    if function in OF_FONTS:
        return cases
    if function in OF_TEXTS:
        return [font for font, _ in cases]
    assert function == "same"
    return [font for pair in cases for font, _ in pair]


@pytest.mark.parametrize(("write", "folder"), [(write_fonts, LOADED), (write_seeds, SEEDS)])
def test_the_tool_writes_what_the_repository_has(tmp_path: Path, write: Callable[[Path], None], folder: Path) -> None:
    write(tmp_path)

    written = {path.name: path.read_bytes() for path in tmp_path.iterdir()}
    assert written == {path.name: path.read_bytes() for path in folder.iterdir()}


def test_each_seed_of_a_broken_table_differs_from_its_font_there_alone() -> None:
    for path in SEEDS.iterdir():
        name, *place = path.name.rsplit("-", 2)
        if not place or not place[-1].isdigit():
            # Chrome was not asked about the font with a `VORG`, which is a seed alone.
            assert path.name == "vorg" or path.read_bytes()[1:] == (LOADED / f"{path.name}.ttf").read_bytes()
            continue
        broken, whole = path.read_bytes()[1:], (SEEDS / name).read_bytes()[1:]
        reader: Any = TTFont(io.BytesIO(whole)).reader
        start = reader.tables[place[0]].offset + int(place[1])
        assert broken[start : start + 2] == b"\xff\xff" != whole[start : start + 2]
        assert (broken[:start], broken[start + 2 :]) == (whole[:start], whole[start + 2 :])


def test_the_seed_with_vorg_adds_only_that_to_the_font_for_han_text() -> None:
    seed: Any = TTFont(io.BytesIO((SEEDS / "vorg").read_bytes()[1:]))
    plain: Any = TTFont(LOADED / "cjk.ttf")

    assert set(seed.keys()) - set(plain.keys()) == {"VORG"}
    assert (seed["VORG"].defaultVertOriginY, seed["VORG"].numVertOriginYMetrics) == (880, 2)
    assert seed.reader["vmtx"] == plain.reader["vmtx"]


@pytest.mark.parametrize("name", FONTS)
def test_every_table_reads_back(name: str) -> None:
    of_name = font(name)

    for tag in of_name.keys():  # noqa: SIM118 (not a dict)
        assert of_name[tag] is not None


@pytest.mark.parametrize("name", [name for name in FONTS if name not in ("cbdt", "cjk")])
def test_a_letter_has_one_height_that_its_font_says_and_two_that_its_box_has(name: str) -> None:
    of_name = font(name)
    glyphs, os2 = of_name.getGlyphSet(), of_name["OS/2"]
    says = {value for value in (getattr(os2, "sxHeight", 0), getattr(os2, "sCapHeight", 0)) if value}

    boxes = set[float]()
    for letter in "Hx":
        from fontTools.pens.boundsPen import BoundsPen

        pen: Any = BoundsPen(glyphs)
        glyphs[of_name.getBestCmap()[ord(letter)]].draw(pen)
        _, bottom, _, top = pen.bounds
        boxes |= {top, top - bottom}

    assert len(boxes) == 4
    assert not says & boxes


@pytest.mark.parametrize("name", ["variable", "avar2", "cff2"])
def test_letters_halfway_to_a_weight_are_a_half_unit_wider(name: str) -> None:
    of_name = font(name)
    halfway = {axis: default for axis, (_, default, _) in AXES.items()} | {"wght": 550}
    glyphs, names = of_name.getGlyphSet(location=halfway), of_name.getBestCmap()

    widths = [glyphs[names[ord(letter)]].width for letter in "HxOo0 "]

    assert widths == [726.5, 529.5, 707.5, 530.5, 611.5, 250.5]


def test_each_case_is_of_a_face_of_the_rules_or_only_compared() -> None:
    families = {loaded_cases.family(name) for name in loaded_cases.FACES}

    for name, section in loaded_cases.sections().items():
        used = {family for font in fonts_of(section) for family in font["family"]}
        if section[0] == "same":
            assert used - families, name
        else:
            assert used <= families, name


def characters_of(family: str) -> set[int]:
    """The characters that a page finds in a face of the rules."""
    [(file, descriptors)] = [each for name, each in loaded_cases.FACES.items() if loaded_cases.family(name) == family]
    of_file: Any = TTFont(LOADED / f"{file}.ttf")
    characters = set[int](of_file.getBestCmap())
    if "unicode-range" not in descriptors:
        return characters
    first, last = descriptors["unicode-range"].removeprefix("U+").split("-")
    return characters & set(range(int(first, 16), int(last, 16) + 1))


def texts_of(section: loaded_cases.Section) -> list[tuple[dict[str, Any], str]]:
    """The section's fonts, and the text that the page draws with each."""
    function, cases = section
    if function in OF_TEXTS:
        return [(font, text) for font, text in cases]
    # The page has the text of `shifts` itself, and draws none in a field.
    return [(font, {"metrics": font.get("text", "Hxg"), "shifts": "x", "fields": ""}[function]) for font in cases]


def test_no_font_of_the_machine_comes_into_a_length() -> None:
    known = {loaded_cases.family(name): characters_of(loaded_cases.family(name)) for name in loaded_cases.FACES}

    for name, section in loaded_cases.sections().items():
        if section[0] == "same":
            continue
        for font, text in texts_of(section):
            has = set[int]().union(*(known[family] for family in font["family"]))
            # The first font with a space gives the units and the empty line.
            assert {ord(each) for each in f"{text} "} <= has, (name, font, text)


def test_the_cases_ask_every_face() -> None:
    used = {family for each in loaded_cases.sections().values() for font in fonts_of(each) for family in font["family"]}

    assert {loaded_cases.family(name) for name in loaded_cases.FACES} <= used
    assert {file for file, _ in loaded_cases.FACES.values()} == set(FONTS)


def test_the_rules_hold_the_files() -> None:
    rules = loaded_cases.face_rules(LOADED)

    assert rules.count("@font-face") == len(loaded_cases.FACES)
    assert 'font-family: "mitto plain-sized"; src: url("data:font/ttf;base64,AAEAAA' in rules
    assert " size-adjust: 87.7%;" in rules
