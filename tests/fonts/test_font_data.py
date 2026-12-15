"""Tests of the fonts' numbers in native/fonts/data, and of the table that the Page program holds of them.

`Reader` finds things in the table as the Page does: by the offsets and the sorted lists that make_font_data.py
describes.
"""

import bisect
import json
import re
import struct
from collections.abc import Sequence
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


class Reader:
    def __init__(self, table: bytes) -> None:
        self.table = table
        magic, version, *self.lists = struct.unpack_from("<19I", table)
        assert (magic, version) == (make_font_data.MAGIC, make_font_data.VERSION)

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

    def segments(self, place: Sequence[int]) -> dict[int, int]:
        out: dict[int, int] = {}
        for first, count, value in self.rows(place, 3):
            if count & make_font_data.EVEN:
                out |= dict.fromkeys(range(first, first + (count ^ make_font_data.EVEN)), value)
            else:
                out |= {first + i: advance for i, advance in enumerate(self.numbers(value, count, "H"))}
        return out

    def by_script(self, place: Sequence[int]) -> dict[str, list[int] | None]:
        return {
            tag.to_bytes(4, "big").decode(): None if count == make_font_data.NONE else list(self.numbers(at, count))
            for tag, at, count in self.rows(place, 3)
        }


class Pairs:
    """One lookup of the table."""

    def __init__(self, reader: Reader, offset: int) -> None:
        self._reader = reader
        numbers = reader.numbers(offset, 10)
        self.flag, self._skips = numbers[0], numbers[9]
        self._first, self._second = reader.rows(numbers[1:3], 3), reader.rows(numbers[3:5], 3)
        self._values, self._second_values = numbers[5:7], numbers[7:9]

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
    def _class(rows: list[tuple[int, ...]], character: int) -> int | None:
        place = bisect.bisect_right(rows, (character, make_font_data.NONE)) - 1
        return rows[place][2] if place >= 0 and rows[place][0] <= character <= rows[place][1] else None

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
def _reader(version: str) -> Reader:
    return Reader(make_font_data.pack(_data(version)))


def _claims(names: dict[str, str]) -> bool:
    return not CLAIMED_FAMILIES.isdisjoint((names["family"], names.get("typographic_family")))


@pytest.mark.parametrize("version", VERSIONS)
def test_the_data_is_of_the_families_that_the_machine_claims(version: str) -> None:
    data = _data(version)
    faces = {key: numbers["names"] for key, numbers in data.faces.items() if "names" in numbers}

    assert [key for key, names in faces.items() if not _claims(names)] == []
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
        advances = unfold_advances(numbers["advances"])
        assert reader.segments((found["advances"], found["advances_length"])) == advances, key
        marks = [
            c for first, last in reader.rows((found["marks"], found["marks_length"]), 2) for c in range(first, last + 1)
        ]
        assert marks == characters(numbers.get("marks", [])), key


def _pairs_of(lookup: dict[str, Any]) -> list[tuple[int, int, Pair]]:
    """A pair for each of a lookup's values, with the first character of each class."""
    first = [characters(members)[0] for members in lookup["first"]]
    second = [characters(members)[0] for members in lookup["second"]]
    out: list[tuple[int, int, Pair]] = []
    for row, values in enumerate(lookup["values"]):
        skips: list[bool] | None = lookup.get("skips")
        missing = None if skips and not skips[row] else 0
        second_values: list[int] = lookup["second_values"][row] if "second_values" in lookup else []
        for column, character in enumerate(second):
            value = values[column] if column < len(values) else missing
            other = second_values[column] if column < len(second_values) else 0
            out.append((first[row], character, None if value is None else (value, other)))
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
            script: None if used is None else [int(held[place]) for place in used]
            for script, used in reader.by_script(scripts).items()
        }
        assert places == kerning.get("scripts", {}), key
        offsets = [offset for at in (lookups, table) for (offset,) in reader.rows(at, 1)]
        of_text = [*kerning.get("lookups", {}).values(), *kerning.get("table", [])]
        for offset, lookup in zip(offsets, of_text, strict=True):
            pairs = Pairs(reader, offset)
            assert pairs.flag == lookup.get("flag", 0), key
            expected = _pairs_of(lookup)
            assert [(a, b, pairs.pair(a, b)) for a, b, _ in expected] == expected, key


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_faces_substitutions(version: str) -> None:
    data, reader = _data(version), _reader(version)
    for (key, numbers), found in zip(data.faces.items(), reader.faces(), strict=True):
        parts = {name: numbers.get(name, {"scripts": {}, "lookups": {}}) for name in ("ligatures", "swaps")}
        if not found["substitutions"]:
            assert not any(part["lookups"] for part in parts.values()), key
            continue
        scripts, lookups = reader.rows((found["substitutions"], 2), 2)
        indices = sorted({int(index) for part in parts.values() for index in part["lookups"]})
        for script, used in reader.by_script(scripts).items():
            assert used is not None
            of_text = {index for part in parts.values() for index in part["scripts"].get(script, [])}
            assert [indices[place] for place in used] == sorted(of_text), key
        for index, (ignores, at, length, swaps, swaps_length) in zip(indices, reader.rows(lookups, 5), strict=True):
            lookup = parts["ligatures"]["lookups"].get(str(index), {"ignore_marks": False, "sequences": []})
            assert bool(ignores) == lookup["ignore_marks"], key
            sequences = [
                [[first, *reader.numbers(rest, rest_length)], advance, glyph]
                for first, place, count in reader.rows((at, length), 3)
                for rest, rest_length, advance, glyph in reader.rows((place, count), 4)
            ]
            assert sequences == sorted(lookup["sequences"], key=lambda sequence: sequence[0][0]), key
            of_text = [tuple(row) for row in parts["swaps"]["lookups"].get(str(index), [])]
            assert reader.rows((swaps, swaps_length), 3) == of_text, key


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_rest(version: str) -> None:
    data, reader = _data(version), _reader(version)
    keys = list(data.faces)
    files, fallback = reader.lists[2:4], reader.lists[12:14]
    sequences, emoji_face = reader.lists[14:16], reader.lists[16]
    fonts = reader.rows(reader.lists[6:8], 6)

    by_hash = {
        reader.table[at : at + 32].hex(): (size, [keys[place] for place in reader.numbers(places, count)])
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
    widths = {
        " ".join(f"{c:04X}" for c in reader.numbers(at, length)): advance
        for at, length, advance in reader.rows(sequences, 3)
    }
    assert widths == dict(data.emoji["sequences"])
    assert keys[emoji_face] == data.emoji["face"]


@pytest.mark.parametrize("version", VERSIONS)
def test_the_table_has_the_faces_punctuation_and_vertical_text(version: str) -> None:
    data, reader = _data(version), _reader(version)
    trimmed = 0
    for (key, numbers), found in zip(data.faces.items(), reader.faces(), strict=True):
        trim: dict[str, Any] | None = numbers.get("trim")
        assert (trim is None) == (found["trim"] == 0), key
        if trim is not None:
            trimmed += 1
            contextual, *lists = reader.numbers(found["trim"], 5)
            ink = [(character, make_font_data.INK[where]) for character, where in reader.rows(lists[:2], 2)]
            changes = reader.rows(lists[2:], 3, "i")
            assert bool(contextual) == trim["contextual"], key
            # A Page looks a character up in both.
            assert ink == sorted(ink), key
            assert changes == sorted(changes), key
            assert ink == [tuple(row) for row in trim["ink"]], key
            assert {c: change for first, last, change in changes for c in range(first, last + 1)} == {
                c: change for change, members in trim["half_widths"] for c in characters(members)
            }, key
        vertical: dict[str, Any] | None = numbers.get("vertical")
        assert (vertical is None) == (found["vertical"] == 0), key
        if vertical is not None:
            lines = reader.numbers(found["vertical"], 3, "i")
            assert lines == (vertical["ascent"], vertical["descent"], vertical["line_gap"]), key
            place = reader.numbers(found["vertical"] + 12, 2)
            assert reader.segments(place) == unfold_advances(vertical["advances"]), key
    assert trimmed


def test_a_row_of_many_values_is_held_without_a_palette() -> None:
    table = make_font_data.Table()
    table.reserve(11)
    lookup = {"first": [[65]], "second": [[c] for c in range(1000, 1300)], "values": [list(range(1, 301))]}
    offset = make_font_data.pairs(table, lookup)
    reader = Reader(table.finish([make_font_data.MAGIC, make_font_data.VERSION, *[0] * 9]))

    assert Pairs(reader, offset).pair(65, 1299) == (300, 0)
    assert Pairs(reader, offset).pair(65, 1300) == (0, 0)
    assert Pairs(reader, offset).pair(66, 1000) is None


def test_the_script_writes_the_table(tmp_path: Path, monkeypatch: pytest.MonkeyPatch) -> None:
    output = tmp_path / "fonts.bin"
    monkeypatch.setattr("sys.argv", ["make_font_data.py", str(DATA / VERSIONS[0]), str(output)])

    assert make_font_data.main() == 0

    assert json.loads((DATA / VERSIONS[0] / "list.json").read_text(encoding="utf-8")).keys() >= {"files"}
    assert output.read_bytes() == _reader(VERSIONS[0]).table
