"""Tests of the fonts' numbers in native/fonts/data, and of the table that the Page program holds of them.

`Reader` finds things in the table as the Page does: by the offsets and the sorted lists that make_font_data.py
describes.
"""

import bisect
import re
import struct
from collections.abc import Iterable, Mapping, Sequence
from functools import cache
from pathlib import Path
from typing import Any

import pytest

from native.fonts import make_font_data
from tools.fonts.cases import CLAIMED_FAMILIES
from tools.fonts.compact import characters, unfold_advances
from tools.fonts.names import is_name

DATA = Path(__file__).parents[2] / "native/fonts/data"
VERSIONS = sorted(path.name for path in DATA.iterdir())

type Pair = tuple[int, int] | None
# The glyphs that become one, and that one.
type Ligature = tuple[list[int], int]


class Reader:
    """Reads the version that stands at `place` among the table's."""

    def __init__(self, table: bytes, place: int = 0) -> None:
        self.table = table
        assert struct.unpack_from("<2I", table) == (make_font_data.MAGIC, make_font_data.VERSION)
        self.lists = struct.unpack_from(f"<{make_font_data.LISTS}I", table, 4 * (2 + place * make_font_data.LISTS))

    def rows(self, place: Sequence[int], width: int, form: str = "I") -> list[tuple[int, ...]]:
        """The entries, of `width` numbers each, of the list whose offset and length `place` is."""
        offset, length = place
        size = struct.calcsize(f"<{width}{form}")
        return list(struct.iter_unpack(f"<{width}{form}", self.table[offset : offset + size * length]))

    def numbers(self, offset: int, length: int, form: str = "I") -> tuple[int, ...]:
        return struct.unpack_from(f"<{length}{form}", self.table, offset) if offset else ()

    def text(self, offset: int) -> str | None:
        if not offset:
            return None
        (length,) = self.numbers(offset, 1)
        return self.table[offset + 4 : offset + 4 + length].decode()

    def faces(self) -> list[dict[str, int]]:
        fields = make_font_data.FACE
        return [dict(zip(fields, row, strict=True)) for row in self.rows(self.lists[:2], len(fields), "i")]

    def glyphs(self, found: dict[str, int]) -> dict[int, tuple[int, int]]:
        """Each character's glyph and its advance, and so those of the glyphs that no character has, which are numbered
        as if the characters from `FIRST_DRAWN` on had them."""
        pages = [page for _, page in self.members((found["blocks"], found["blocks_length"]), range(2**32))]
        of_characters = self.members((found["pages"], found["pages_length"]), pages)
        assert [glyph for glyph, _ in of_characters] == list(range(1, found["characters"] + 1))
        first = make_font_data.FIRST_DRAWN
        every = [*(character for _, character in of_characters), *range(first, first + found["glyphs"])]
        advances = [
            advance
            for (offset,) in self.rows((found["advances"], found["advances_length"]), 1)
            for advance in self.numbers(offset, make_font_data.PAGE, "H")
        ][1 : found["glyphs"]]
        glyphs = zip(every, enumerate(advances, 1), strict=False)
        return {character: (glyph, advance) for character, (glyph, advance) in glyphs}

    def members(self, place: Sequence[int], pages: Iterable[int]) -> list[tuple[int, int]]:
        """The numbers that are there, each after its place, of the sets of a list, which are those of `pages`."""
        size = make_font_data.PAGE
        return [
            (first + (bits & ((1 << i) - 1)).bit_count(), page * size + i)
            for page, (low, high, first) in zip(pages, self.rows(place, 3), strict=False)
            for bits in (low | high << 32,)
            for i in range(size)
            if bits >> i & 1
        ]

    def segments(self, rows: list[tuple[int, ...]]) -> dict[int, int]:
        out: dict[int, int] = {}
        for first, count, value in rows:
            if count & make_font_data.EVEN:
                out |= dict.fromkeys(range(first, first + (count ^ make_font_data.EVEN)), value)
            else:
                out |= {first + i: advance for i, advance in enumerate(self.numbers(value, count, "H"))}
        return out

    def ligatures(self, place: Sequence[int]) -> dict[int, list[Ligature]]:
        """A lookup's ligatures by their first glyph."""
        return {
            first: [
                ([first, *self.numbers(rest, count, "H")], glyph) for rest, count, glyph in self.rows((at, length), 3)
            ]
            for first, at, length in self.rows(place, 3)
        }

    def by_script(self, place: Sequence[int]) -> dict[str, dict[str, list[int]]]:
        """The places of the lookups of each feature of each script."""
        return {
            _tag(script): {
                _tag(tag): list(self.numbers(places, length)) for tag, places, length in self.rows((at, count), 3)
            }
            for script, at, count in self.rows(place, 3)
        }


def _tag(number: int) -> str:
    return number.to_bytes(4, "big").decode()


class Pairs:
    """One lookup of the table."""

    def __init__(self, reader: Reader, offset: int) -> None:
        self._reader = reader
        numbers = reader.numbers(offset, 12)
        self.flag, self.size, self._skips = numbers[0], numbers[5:7], numbers[11]
        self._first, self._second = reader.rows(numbers[1:3], 3), reader.rows(numbers[3:5], 3)
        self._values, self._second_values = numbers[7:9], numbers[9:11]

    def pair(self, first: int, second: int) -> Pair:
        row, column = self._class(self._first, first), self._class(self._second, second)
        if row is None:
            return None
        missing = 0
        if self._skips:
            (every,) = self._reader.numbers(self._skips + row, 1, "B")
            missing = 0 if every else make_font_data.NO_PAIR
        value = self._value(self._values, row, column, missing)
        if value == make_font_data.NO_PAIR:
            return None
        return value, self._value(self._second_values, row, column, 0)

    @staticmethod
    def _class(rows: list[tuple[int, ...]], glyph: int) -> int | None:
        place = bisect.bisect_right(rows, (glyph, make_font_data.NONE)) - 1
        return rows[place][2] if place >= 0 and rows[place][0] <= glyph <= rows[place][1] else None

    def _value(self, place: Sequence[int], row: int, column: int | None, missing: int) -> int:
        rows, palette = place
        if not rows or column is None:
            return missing
        offset, length = self._reader.numbers(rows + 8 * row, 2)
        if column >= length:
            return missing
        if not palette:
            return self._reader.numbers(offset + 2 * column, 1, "h")[0]
        (index,) = self._reader.numbers(offset + column, 1, "B")
        return self._reader.numbers(palette + 2 * index, 1, "h")[0]


@cache
def _data(version: str) -> make_font_data.Data:
    return make_font_data.Data(DATA / version)


@cache
def _table() -> bytes:
    return make_font_data.pack([_data(version) for version in VERSIONS])


@cache
def _reader(version: str) -> Reader:
    return Reader(_table(), VERSIONS.index(version))


def _glyphs(
    reader: Reader, found: dict[str, int], substitutions: make_font_data.Substitutions
) -> dict[int, tuple[int, int]]:
    """Each of a face's glyphs and its advance, by the number that stands for it in the text form."""
    glyphs = reader.glyphs(found)
    first = make_font_data.FIRST_DRAWN
    drawn = {row[-1] for lookup in substitutions.lookups for part in lookup[1:] for row in part}
    numbered = {number: glyphs[first + place] for place, number in enumerate(sorted(n for n in drawn if n >= first))}
    return {character: glyph for character, glyph in glyphs.items() if character < first} | numbered


def _claims(version: str, names: dict[str, str]) -> bool:
    return not CLAIMED_FAMILIES[version].isdisjoint((names["family"], names.get("typographic_family")))


@pytest.mark.parametrize("version", VERSIONS)
def test_the_data_is_of_the_families_that_the_machine_claims(version: str) -> None:
    data = _data(version)
    faces = {key: numbers["names"] for key, numbers in data.faces.items() if "names" in numbers}

    assert [key for key, names in faces.items() if not _claims(version, names)] == []
    postscripts = {names["postscript"] for names in faces.values()}
    assert {postscript for _, _, postscript in data.fallback} <= postscripts
    assert data.strikes.keys() <= faces.keys()
    assert {path.stem for path in (DATA / version / "faces").iterdir()} == data.faces.keys()


@pytest.mark.parametrize("version", VERSIONS)
def test_only_the_names_of_families_and_fonts_are_in_other_languages(version: str) -> None:
    """Windows gives a font's names in its own language, so the data has the fonts' own, of every language alike."""
    others = {
        path.stem: path.read_text(encoding="utf-8")
        for path in (DATA / version).rglob("*.json")
        if not path.read_text(encoding="utf-8").isascii()
    }

    for key, text in others.items():
        names = _data(version).faces[key]["names"]
        kept = [texts for name, texts in names.items() if name.startswith("other_")]
        for texts in kept:
            assert texts == sorted(set(texts)), key
            assert all(is_name(name) for name in texts), key
        for name in {name for texts in kept for name in texts}:
            text = text.replace(f'"{name}"', "")
        assert text.isascii(), key


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_families(version: str) -> None:
    data, reader = _data(version), _reader(version)
    keys = list(data.faces)
    fonts = reader.rows(reader.lists[6:8], 6)

    families = [
        [reader.text(name), [[keys[face], *numbers] for face, *numbers, _ in fonts[first : first + count]]]
        for name, first, count in reader.rows(reader.lists[4:6], 3)
    ]
    assert families == [[name, [entry[:5] for entry in entries]] for name, entries in data.families]
    assert {keys.index(entry[0]) for _, entries in data.families for entry in entries} | {
        place for place, key in enumerate(keys) if "variation" in data.faces[key]
    } == set(range(len(keys)))


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_finds_families_and_fonts_by_name(version: str) -> None:
    data, reader = _data(version), _reader(version)
    fonts = reader.rows(reader.lists[6:8], 6)

    of_family = [(reader.text(name) or "", place) for name, place in reader.rows(reader.lists[8:10], 2)]
    of_font = [(reader.text(name) or "", place) for name, place in reader.rows(reader.lists[10:12], 2)]
    for names in (of_family, of_font):
        assert names == sorted(names, key=lambda row: row[0].encode())
        assert all(make_font_data.folded(name) == name for name, _ in names)

    folded = make_font_data.folded
    family_of = {
        data.faces[key].get("names", {}).get("postscript"): place
        for place, (_, entries) in enumerate(data.families)
        for key, *_ in entries
    }
    expected = {folded(name): place for place, (name, _) in enumerate(data.families)}
    local: dict[str, str] = {}
    for key, numbers in data.faces.items():
        if "names" not in numbers or "variation" in numbers:
            continue
        names = numbers["names"]
        typographic = "typographic_" if "typographic_family" in names else ""
        for name in names.get(f"other_{typographic}families", []):
            expected[folded(name)] = family_of[names["postscript"]]
        for name in ("full", "postscript"):
            local |= {folded(text): key for text in (names[name], *names.get(_OTHERS[name], []))}
    assert dict(of_family) == expected
    assert dict(of_family)["\uff4d\uff53 ゴシック"] == dict(of_family)["ms gothic"]

    keys = list(data.faces)
    found = {name: keys[fonts[place][0]] for name, place in of_font}
    # The others are those of variable fonts' instances, which have none in their files.
    assert {name: key for name, key in found.items() if name in local} == local
    assert all("coordinates" in data.faces[key] for name, key in found.items() if name not in local)
    assert found["arial fett"] == "arialbd-0"
    assert data.faces[found["bahnschrift semibold condensed"]]["coordinates"] == {"wght": 600.0, "wdth": 75.0}


# A font's names in other languages, by what the English one is.
_OTHERS = {"full": "other_full_names", "postscript": "other_postscript_names"}


@pytest.mark.parametrize("version", VERSIONS)
def test_the_list_says_nothing_of_the_machine_but_its_windows(version: str) -> None:
    found = _data(version).list

    assert found.keys() == {"windows", "chrome", "files"}
    assert found["windows"].keys() == {"release", "build"}
    assert {tuple(entry) for entry in found["files"]} == {("file", "size", "sha256", "faces")}
    assert all(entry["faces"] for entry in found["files"])


@pytest.mark.parametrize("version", VERSIONS)
def test_every_face_has_its_heights(version: str) -> None:
    """A table of an old version says none, and `1ex` and `1cap` need them."""
    for key, parts in _data(version).faces.items():
        os2 = parts["metrics"]["os2"]
        assert min(os2["x_height"], os2["cap_height"]) > 0, key


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_faces_numbers(version: str) -> None:
    data, reader = _data(version), _reader(version)
    faces = reader.faces()

    assert len(faces) == len(data.faces)
    for (key, numbers), found in zip(data.faces.items(), faces, strict=True):
        of_face = data.faces[list(data.faces)[found["of_face"]]]
        metrics = numbers["metrics"]
        assert reader.text(found["postscript"]) == of_face["names"]["postscript"], key
        assert reader.text(found["typographic_family"]) == of_face["names"].get("typographic_family"), key
        assert (found["ascent"], found["descent"], found["line_gap"]) == tuple(metrics["hhea"]), key
        assert found["units_per_em"] == metrics["units_per_em"], key
        assert bool(found["bitmaps"]) == numbers.get("bitmaps", False), key
        assert found["weight"] == metrics["os2"]["weight"], key
        assert found["x_height"] == metrics["os2"]["x_height"], key
        assert found["cap_height"] == metrics["os2"]["cap_height"], key
        assert found["missing"] == numbers["missing"], key
        glyphs = _glyphs(reader, found, data.substitutions(key))
        # A glyph's number is its place, after the missing glyph's.
        assert [glyph for glyph, _ in glyphs.values()] == list(range(1, found["glyphs"])), key
        drawn = [character for character in glyphs if character >= make_font_data.FIRST_DRAWN]
        assert len(glyphs) == found["characters"] + len(drawn), key
        of_characters = {character: advance for character, (_, advance) in glyphs.items() if character not in drawn}
        assert of_characters == unfold_advances(numbers["advances"]), key
        marks = [
            c for first, last in reader.rows((found["marks"], found["marks_length"]), 2) for c in range(first, last + 1)
        ]
        assert marks == [glyphs[c][0] for c in characters(numbers.get("marks", [])) if c in glyphs], key
        assert bool(found["glyph_classes"]) == ("marks" in numbers), key


def _pairs_of(lookup: dict[str, Any], glyphs: dict[int, tuple[int, int]]) -> list[tuple[int, int, Pair]]:
    """A pair for each of a lookup's values, with the first glyph of each class that the face has one of."""

    def first_of(classes: list[Any]) -> dict[int, int]:
        found = {place: [c for c in characters(members) if c in glyphs] for place, members in enumerate(classes)}
        return {place: glyphs[members[0]][0] for place, members in found.items() if members}

    second = first_of(lookup["second"])
    out: list[tuple[int, int, Pair]] = []
    for row, glyph in first_of(lookup["first"]).items():
        values: list[int | None] = lookup["values"][row]
        skips: list[bool] | None = lookup.get("skips")
        missing = None if skips and not skips[row] else 0
        second_values: list[int] = lookup["second_values"][row] if "second_values" in lookup else []
        for column, other in second.items():
            value = values[column] if column < len(values) else missing
            other_value = second_values[column] if column < len(second_values) else 0
            out.append((glyph, other, None if value is None else (value, other_value)))
    return out


def test_the_page_reads_a_face_s_numbers_in_the_order_that_the_script_writes_them() -> None:
    header = (DATA.parent / "font_table.h").read_text(encoding="utf-8")
    body = re.search(r"struct FaceNumbers \{(.*?)\n\};", header, re.DOTALL)
    assert body is not None
    fields: list[str] = []
    for kind, name in re.findall(r"^  (\w+) (\w+);$", body[1], re.MULTILINE):
        fields += [name, f"{name}_length"] if kind == "TableList" else [name]
    assert tuple(fields) == make_font_data.FACE


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_faces_kerning(version: str) -> None:
    data, reader = _data(version), _reader(version)
    for (key, numbers), found in zip(data.faces.items(), reader.faces(), strict=True):
        kerning: dict[str, Any] | None = numbers.get("kerning")
        assert bool(found["kerning"]) == (kerning is not None), key
        # Each fifth face and its instances have 800,000 of the 3,700,000 values.
        if kerning is None or found["of_face"] % 5:
            continue
        scripts, lookups, table = reader.rows((found["kerning"], 3), 2)
        held = list(kerning.get("lookups", {}))
        places = {
            script: [int(held[place]) for place in features["kern"]] if features else None
            for script, features in reader.by_script(scripts).items()
        }
        assert places == kerning.get("scripts", {}), key
        glyphs = _glyphs(reader, found, data.substitutions(key))
        offsets = [offset for at in (lookups, table) for (offset,) in reader.rows(at, 1)]
        of_text = [*kerning.get("lookups", {}).values(), *kerning.get("table", [])]
        for offset, lookup in zip(offsets, of_text, strict=True):
            pairs = Pairs(reader, offset)
            assert pairs.flag == lookup.get("flag", 0), key
            assert pairs.size == (len(lookup["first"]), len(lookup["second"])), key
            expected = _pairs_of(lookup, glyphs)
            assert [(a, b, pairs.pair(a, b)) for a, b, _ in expected] == expected, key


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_faces_substitutions(version: str) -> None:
    data, reader = _data(version), _reader(version)
    for key, found in zip(data.faces, reader.faces(), strict=True):
        expected = data.substitutions(key)
        if not found["substitutions"]:
            assert not expected.lookups, key
            continue
        scripts, lookups = reader.rows((found["substitutions"], 2), 2)
        assert reader.by_script(scripts) == {
            script: {feature: list(places) for feature, places in features.items()}
            for script, features in expected.scripts.items()
        }, key
        glyphs = _glyphs(reader, found, expected)
        number_of = {glyph: number for number, (glyph, _) in glyphs.items()}
        rows = reader.rows(lookups, 5)
        for lookup, (ignores, at, length, swaps, swaps_length) in zip(expected.lookups, rows, strict=True):
            assert bool(ignores) == lookup.ignores_marks, key
            assert [
                ([number_of[part] for part in sequence], number_of[glyph])
                for of_first in reader.ligatures((at, length)).values()
                for sequence, glyph in of_first
            ] == [
                (list(sequence), glyph)
                for sequence, _, glyph in sorted(lookup.ligatures, key=lambda row: row[0][0])
                if all(part in glyphs for part in sequence)
            ], key
            assert [
                (number_of[glyph], number_of[drawn]) for glyph, drawn in reader.rows((swaps, swaps_length), 2)
            ] == sorted((character, glyph) for character, _, glyph in lookup.swaps if character in glyphs), key
            for part in (lookup.ligatures, lookup.swaps):
                assert all(advance in (None, glyphs[glyph][1]) for _, advance, glyph in part if glyph in glyphs), key


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_rest(version: str) -> None:
    data, reader = _data(version), _reader(version)
    keys = list(data.faces)
    files, fallback = reader.lists[2:4], reader.lists[12:14]
    emoji_face = reader.lists[14]
    fonts = reader.rows(reader.lists[6:8], 6)

    by_hash = {
        reader.table[at : at + 32].hex(): (
            size,
            [keys[place] for place in reader.numbers(places, count) if place != make_font_data.NONE],
        )
        for at, size, places, count in reader.rows(files, 4)
    }
    assert list(by_hash) == sorted(by_hash)
    assert by_hash == {entry["sha256"]: (entry["size"], entry["faces"]) for entry in data.list["files"]}
    ranges = [
        [first, last, data.faces[keys[fonts[place][0]]]["names"]["postscript"]]
        for first, last, place in reader.rows(fallback, 3)
    ]
    assert ranges == data.fallback
    assert ranges == sorted(ranges)
    assert keys[emoji_face] == data.emoji


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_faces_punctuation_and_vertical_text(version: str) -> None:
    data, reader = _data(version), _reader(version)
    trimmed = dict.fromkeys(("trim", "vertical_trim"), 0)
    for (key, numbers), found in zip(data.faces.items(), reader.faces(), strict=True):
        glyphs = _glyphs(reader, found, data.substitutions(key))
        for name in trimmed:
            trim: dict[str, Any] | None = numbers.get(name)
            assert (trim is None) == (found[name] == 0), key
            if trim is None:
                continue
            trimmed[name] += 1
            contextual, *lists = reader.numbers(found[name], 5)
            ink = [(character, make_font_data.INK[where]) for character, where in reader.rows(lists[:2], 2)]
            changes = reader.rows(lists[2:], 3, "i")
            assert bool(contextual) == trim["contextual"], key
            # A Page looks a character up in both.
            assert ink == sorted(ink), key
            assert changes == sorted(changes), key
            assert ink == [tuple(row) for row in trim["ink"]], key
            assert {c: change for first, last, change in changes for c in range(first, last + 1)} == {
                glyphs[c][0]: change
                for change, members in trim["half_widths"]
                for c in characters(members)
                if c in glyphs
            }, key
        vertical: dict[str, Any] | None = numbers.get("vertical")
        assert (vertical is None) == (found["vertical"] == 0), key
        if vertical is not None:
            lines = reader.numbers(found["vertical"], 3, "i")
            assert lines == (vertical["ascent"], vertical["descent"], vertical["line_gap"]), key
            rows = reader.rows(reader.numbers(found["vertical"] + 12, 2), 3)
            # A Page looks a glyph up in them.
            assert rows == sorted(rows), key
            advances = unfold_advances(vertical["advances"])
            advances |= {glyph: advance for rows in _upright(vertical).values() for _, advance, glyph in rows}
            assert reader.segments(rows) == {glyphs[glyph][0]: advance for glyph, advance in advances.items()}, key
    assert all(trimmed.values())


def _upright(vertical: dict[str, Any]) -> dict[str, list[tuple[int, int, int]]]:
    """The lookups by which upright text has other glyphs."""
    swaps: dict[str, Any] = vertical.get("swaps", {"lookups": {}})
    return swaps["lookups"]


@pytest.mark.parametrize("version", VERSIONS)
def test_only_the_faces_that_trim_horizontal_text_trim_upright_text(version: str) -> None:
    faces = _data(version).faces
    assert {key for key in faces if "vertical_trim" in faces[key]} <= {key for key in faces if "trim" in faces[key]}


def test_a_fonts_lookups_keep_their_order_and_their_scripts() -> None:
    ligature, swap = [[102, 105], 500, 0x110000], [65, 300, 0x110001]
    numbers: dict[str, Any] = {
        "ligatures": {
            "scripts": {"arab": {"ccmp": [7], "liga": [12]}, "latn": {"liga": [7, 12]}},
            "lookups": {
                "12": {"ignore_marks": True, "sequences": [ligature]},
                "7": {"ignore_marks": False, "sequences": []},
            },
        },
        "swaps": {"scripts": {"latn": {"ccmp": [9], "liga": [9]}}, "lookups": {"9": [swap]}},
    }
    found = make_font_data.font_substitutions(numbers)

    assert found.lookups == [(False, [], ()), (False, (), (swap,)), (True, [ligature], ())]
    assert found.scripts == {
        "arab": {"ccmp": [0], "rlig": [0], "liga": [2]},
        "latn": {"ccmp": [1], "liga": [0, 1, 2]},
    }
    assert make_font_data.font_substitutions({}) == ({}, [])


def test_the_glyphs_of_upright_text_have_their_place_among_the_fonts_lookups() -> None:
    numbers: dict[str, Any] = {
        "swaps": {
            "scripts": {"latn": {"ccmp": [4], "hwid": [9]}},
            "lookups": {"4": [[65, 300, 0x110000]], "9": [[66, 250, 0x110002]]},
        },
        "vertical": {
            "swaps": {
                "scripts": {"kana": {"vert": [4, 7]}, "latn": {"vert": [4, 7]}},
                "lookups": {"4": [[65, 900, 0x110000]], "7": [[66, 950, 0x110001], [67, 1000, 65]]},
            }
        },
    }
    found = make_font_data.font_substitutions(numbers)

    # The width of the glyph that `ccmp` draws too is known. One that only upright text draws takes the old glyph's.
    assert [lookup.swaps for lookup in found.lookups] == [
        ([65, 300, 0x110000],),
        ((66, None, 0x110001), (67, None, 65)),
        ([66, 250, 0x110002],),
    ]
    assert found.scripts == {"kana": {"vert": [0, 1]}, "latn": {"ccmp": [0], "hwid": [2], "vert": [0, 1]}}
    glyphs = make_font_data.Glyphs({65: 500, 66: 510, 67: 520}, found)
    assert {glyph: advance for glyph, advance in glyphs.advances.items() if glyph >= make_font_data.FIRST_DRAWN} == {
        0x110000: 300,
        0x110001: 510,
        0x110002: 250,
    }


def test_the_table_has_the_advances_of_the_glyphs_that_upright_text_draws() -> None:
    vertical: dict[str, Any] = {
        **{"ascent": 500, "descent": -500, "line_gap": 0, "advances": [[65, [1000, 900]]]},
        "swaps": {
            "scripts": {"DFLT": {"vert": [0]}},
            "lookups": {"0": [[65, 950, 0x110000], [66, 960, 0x110003], [67, 970, 0x110001], [68, 1000, 65]]},
        },
    }
    advances = dict.fromkeys(range(65, 69), 500)
    # A glyph that only another feature draws stands between them, and has no advance from top to bottom.
    swaps = {"scripts": {"DFLT": {"hwid": [1]}}, "lookups": {"1": [[65, 250, 0x110002]]}}
    glyphs = make_font_data.Glyphs(advances, make_font_data.font_substitutions({"vertical": vertical, "swaps": swaps}))
    table = make_font_data.Table()
    table.reserve(17)
    offset = make_font_data.vertical(table, vertical, glyphs)
    reader = Reader(table.finish([make_font_data.MAGIC, make_font_data.VERSION, *[0] * 15]))

    rows = reader.rows(reader.numbers(offset + 12, 2), 3)
    assert reader.segments(rows) == {1: 1000, 2: 900, 5: 950, 6: 970, 8: 960}


def test_a_character_is_found_by_its_page_and_an_advance_by_its_glyph() -> None:
    # At the edges of pages and of blocks, with pages and a block that have none.
    advances = dict.fromkeys((0, 63, 64, 4095, 4096, 0x4E00, 0x1FFFF, 0x20000), 500)
    advances |= dict.fromkeys(range(0x21000, 0x21100), 1000)
    numbers = make_font_data.Substitutions({}, [make_font_data.Lookup(swaps=[(0, 700, 0x110005)])])
    glyphs = make_font_data.Glyphs(advances, numbers)
    table = make_font_data.Table()
    table.reserve(17)
    fields = ("blocks", "blocks_length", "pages", "pages_length", "advances", "advances_length")
    places = [*make_font_data.characters_of(table, glyphs), *make_font_data.advances(table, glyphs)]
    reader = Reader(table.finish([make_font_data.MAGIC, make_font_data.VERSION, *[0] * 15]))
    found = dict(zip(fields, places, strict=True)) | {"characters": glyphs.characters, "glyphs": glyphs.count}

    read = reader.glyphs(found)
    assert read == {c: (i + 1, advance) for i, (c, advance) in enumerate(advances.items())} | {0x110000: (265, 700)}
    # Only what has a character has a page, and pages of equal advances are held once.
    assert (found["blocks_length"], found["pages_length"]) == (0x22, 7 + 4)
    offsets = [offset for (offset,) in reader.rows((found["advances"], found["advances_length"]), 1)]
    assert (len(offsets), len(set(offsets))) == (5, 3)


def _join(lookups: Iterable[Mapping[int, Sequence[Ligature]]], text: Iterable[int]) -> list[int]:
    """The glyphs that ligatures leave of a text's, one lookup after the other, each with its ligatures by their first
    glyph."""
    glyphs = list(text)
    for by_first in lookups:
        at = 0
        while at < len(glyphs):
            for sequence, glyph in by_first.get(glyphs[at], []):
                if glyphs[at : at + len(sequence)] == sequence:
                    glyphs[at : at + len(sequence)] = [glyph]
                    break
            at += 1
    return glyphs


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_joins_the_emoji_that_windows_draws_as_one(version: str) -> None:
    data, reader = _data(version), _reader(version)
    found = reader.faces()[data.place[data.emoji]]
    glyphs = reader.glyphs(found)
    advances = dict(glyphs.values())
    _, places = reader.rows((found["substitutions"], 2), 2)
    lookups = [reader.ligatures((at, length)) for _, at, length, *_ in reader.rows(places, 5)]

    assert data.emoji_sequences
    for text, advance in data.emoji_sequences:
        # HarfBuzz passes over the selectors of a presentation.
        drawn = [c for c in (int(part, 16) for part in text.split()) if c not in (0xFE0E, 0xFE0F)]
        assert [advances[glyph] for glyph in _join(lookups, [glyphs[c][0] for c in drawn])] == [advance], text


def test_emoji_need_no_ligature_of_the_fonts_own() -> None:
    found = make_font_data.with_emoji(
        make_font_data.Substitutions(), [("1F468 FE0F", 1300), ("1F468 200D 1F469", 1400)]
    )

    assert found.scripts == {"DFLT": {"ccmp": [0]}}
    assert found.lookups == [(False, [([0x1F468, 0x200D, 0x1F469], 1400, 0x110001), ([0x1F468], 1300, 0x110000)], ())]


def test_a_flag_that_is_not_as_wide_as_its_letters_is_refused() -> None:
    """The writer lists it only then, and the table would draw it as one glyph."""
    with pytest.raises(ValueError, match="1F1FA 1F1F8 is not as wide"):
        make_font_data.with_emoji(make_font_data.Substitutions(), [("1F1FA 1F1F8", 2000)])


def test_an_emoji_that_starts_another_leaves_it_to_a_later_lookup() -> None:
    """Windows 10's face joins an emoji and its skin tone in one lookup, and the rest of the sequence in the next."""
    toned = ([0x1F468, 0x1F3FB], 1200, 0x110000)
    whole = ([0x1F468, 0x200D, 0x1F469], 1300, 0x110001)
    of_toned = ([0x110000, 0x200D, 0x1F469], 1400, 0x110002)
    own = make_font_data.Substitutions(
        {"DFLT": {"ccmp": [0, 1]}},
        [make_font_data.Lookup(ligatures=[toned]), make_font_data.Lookup(ligatures=[whole, of_toned])],
    )

    found = make_font_data.with_emoji(own, [("1F468 FE0F", 1100)])

    assert found.scripts == own.scripts
    assert found.lookups[0].ligatures == [whole, toned, ([0x1F468], 1100, 0x110003)]
    assert found.lookups[1:] == own.lookups[1:]


def test_chromes_width_of_an_emoji_comes_before_the_fonts_own() -> None:
    sequence = [0x1F468, 0x200D, 0x1F469]
    own = make_font_data.Substitutions(
        {"DFLT": {"ccmp": [0]}}, [make_font_data.Lookup(ligatures=[(sequence, 1200, 0x110000)])]
    )
    (lookup,) = make_font_data.with_emoji(own, [("1F468 200D 1F469", 1400)]).lookups

    assert lookup.ligatures[0] == (sequence, 1400, 0x110001)


def test_an_emojis_glyph_is_none_that_another_lookup_draws() -> None:
    own = make_font_data.Substitutions(
        {"DFLT": {"ccmp": [0], "vert": [1]}},
        [make_font_data.Lookup(), make_font_data.Lookup(swaps=[(0x1F468, None, 0x110004)])],
    )
    lookup, _ = make_font_data.with_emoji(own, [("1F468 200D 1F469", 1400)]).lookups

    assert lookup.ligatures == [([0x1F468, 0x200D, 0x1F469], 1400, 0x110005)]


def test_an_emojis_glyph_is_no_characters() -> None:
    own = make_font_data.Substitutions(
        {"DFLT": {"ccmp": [0]}}, [make_font_data.Lookup(ligatures=[([0x1F468, 0x1F469], 1200, 0x1F46B)])]
    )
    (lookup,) = make_font_data.with_emoji(own, [("1F468 200D 1F469", 1400)]).lookups

    assert lookup.ligatures[0] == ([0x1F468, 0x200D, 0x1F469], 1400, 0x110000)


def test_arabic_takes_its_joined_forms_from_unicode() -> None:
    own = make_font_data.Substitutions(
        {"arab": {"ccmp": [0], "rlig": [0]}, "latn": {"ccmp": [0]}}, [make_font_data.Lookup()]
    )
    # Alef and its final form, lam and its initial one, lam with meem, and lam with alef.
    advances = {0x0627: 400, 0x0644: 500, 0xFC42: 700, 0xFE8E: 410, 0xFEDF: 300, 0xFEFB: 600, 0xFEFC: 650}
    found = make_font_data.with_arabic_forms(own, advances)
    (_, *lookups), features = found.lookups, found.scripts["arab"]

    assert found.scripts["latn"] == {"ccmp": [0]}
    assert {feature: [lookups[place - 1].swaps for place in features[feature]] for feature in ("init", "fina")} == {
        "init": [[(0x0644, 300, 0xFEDF)]],
        "fina": [[(0x0627, 410, 0xFE8E)]],
    }
    # A lam that the letter before it joins has no form here, so its ligature has none either.
    assert features["rlig"] == [0, len(lookups)]
    assert lookups[-1] == (True, [((0xFEDF, 0xFE8E), 600, 0xFEFB)], ())


def test_lam_joins_an_alef_without_a_final_form_but_not_by_a_glyph_as_narrow_as_the_alef() -> None:
    # Lam's initial and medial forms, two alefs of which only the first has a final form, and their ligatures.
    advances = {0x0622: 630, 0x0625: 400, 0x0644: 500, 0xFE88: 513, 0xFEDF: 461, 0xFEE0: 684}
    advances |= {0xFEF5: 1082, 0xFEF9: 1197, 0xFEFA: 513}
    found = make_font_data.with_arabic_forms(make_font_data.Substitutions({}, []), advances)

    (of_lam,) = found.scripts["arab"]["rlig"]
    assert found.lookups[of_lam].ligatures == [((0xFEDF, 0x0622), 1082, 0xFEF5), ((0xFEDF, 0xFE88), 1197, 0xFEF9)]


def test_only_arabics_heh_goal_has_a_form_of_its_own_when_it_stands_alone() -> None:
    """Calibri's heh is wider than Unicode's isolated form of it, and Chrome draws the heh."""
    advances = {0x0647: 1316, 0x06C1: 926, 0xFBA6: 720, 0xFBA7: 730, 0xFEE9: 710, 0xFEEA: 740}
    found = make_font_data.with_arabic_forms(make_font_data.Substitutions({}, []), advances)

    (isolated,) = found.scripts["arab"]["isol"]
    assert found.lookups[isolated].swaps == [(0x06C1, 720, 0xFBA6)]


def test_a_face_without_arabics_forms_keeps_its_own_substitutions() -> None:
    own = make_font_data.Substitutions({"latn": {"ccmp": [0]}}, [make_font_data.Lookup()])

    assert make_font_data.with_arabic_forms(own, {0x41: 500, 0x0628: 600, 0xFDFD: 900}) is own


def test_a_row_of_many_values_is_held_without_a_palette() -> None:
    table = make_font_data.Table()
    table.reserve(17)
    glyphs = make_font_data.Glyphs(dict.fromkeys([65, *range(1000, 1300)], 500), make_font_data.Substitutions())
    lookup = {"first": [[65]], "second": [[c] for c in range(1000, 1300)], "values": [list(range(1, 301))]}
    offset = make_font_data.pairs(table, lookup, glyphs)
    reader = Reader(table.finish([make_font_data.MAGIC, make_font_data.VERSION, *[0] * 15]))

    assert Pairs(reader, offset).pair(glyphs.number[65], glyphs.number[1299]) == (300, 0)
    assert Pairs(reader, offset).pair(glyphs.number[65], len(glyphs.number) + 1) == (0, 0)
    assert Pairs(reader, offset).pair(glyphs.number[1000], glyphs.number[1000]) is None


def test_a_glyph_that_no_substitution_draws_has_no_number() -> None:
    advances = {65: 500, 66: 500}
    lookup = make_font_data.Lookup(swaps=[(65, 300, 0x110001), (66, 500, 65)])
    glyphs = make_font_data.Glyphs(advances, make_font_data.Substitutions(lookups=[lookup]))

    assert glyphs.number == {65: 1, 66: 2, 0x110001: 3}
    assert glyphs.of([65, [0x110000, 0x110001]]) == [1, 3]
    unknown = make_font_data.Lookup(swaps=[(65, 300, 67)])
    with pytest.raises(ValueError, match="does not have"):
        make_font_data.Glyphs(advances, make_font_data.Substitutions(lookups=[unknown]))


def test_the_script_writes_the_table(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    output, depfile = tmp_path / "fonts.bin", tmp_path / "fonts.bin.d"
    folders = [str(DATA / version) for version in VERSIONS]
    monkeypatch.setattr("sys.argv", ["make_font_data.py", "--depfile", str(depfile), str(output), *folders])

    assert make_font_data.main() == 0

    assert output.read_bytes() == _table()
    for version in VERSIONS:
        assert (DATA / version / "list.json").as_posix() in depfile.read_text(encoding="utf-8")


def test_what_two_windows_have_alike_is_in_the_table_once() -> None:
    """Their folders are each whole, as either may get another file."""
    data, other = _data(VERSIONS[0]), make_font_data.Data(DATA / VERSIONS[0])
    # Another Windows has the same face at another place.
    other.faces = {
        key: numbers
        for entry in reversed(data.list["files"])
        for base in entry["faces"]
        for key, numbers in data.faces.items()
        if key == base or key.startswith(f"{base}-i")
    }
    other.place = {key: place for place, key in enumerate(other.faces)}

    table = make_font_data.pack([data, other])

    ours, others = (dict(zip(of.faces, Reader(table, at).faces(), strict=True)) for at, of in enumerate((data, other)))
    assert ours.keys() == others.keys()
    assert list(ours) != list(others)
    for key, found in ours.items():
        # These say where a face and its instances stand.
        assert {name for name in found if found[name] != others[key][name]} <= {"of_face", "variation"}, key
