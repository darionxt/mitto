#!/usr/bin/env python3
"""Packs the fonts' numbers of one Windows version into the table that the Page program holds.

native/fonts/data/<version> has the numbers as text, which tools/fonts writes and docs/persona.md describes. This
script makes one binary table of them, which a Page reads where it lies, with nothing to parse or to copy: every list
that a Page looks something up in is sorted, and a list that two faces share is in the table once.

Every number is little-endian, every offset is in bytes from the table's start and a multiple of 4, and offset 0, where
the table's own head is, stands for nothing. `FACE` and the functions below give the order of the numbers in each
structure. A list is its offset and then its length, side by side.

GN runs this script with the build's own Python. See docs/building.md.
"""

import argparse
import json
import struct
from collections.abc import Iterable, Mapping, Sequence
from pathlib import Path
from typing import Any

MAGIC = 0x4D464E54
VERSION = 2

# A number that STAT does not give, such as the value that a value of an axis is linked to.
NO_NUMBER = -(2**31)
# No index, and a script that takes its kerning from the `kern` table.
NONE = 2**32 - 1
# The glyph that stands for a character that no font has, as stand_in_shaper.cc numbers it.
MISSING_GLYPH = 2**32 - 1
# Beside a segment's length: each of its characters has the one value that stands where the offset of its values would.
EVEN = 2**31
# A pair that a lookup whose pairs skip their second glyph does not have.
NO_PAIR = -(2**15)

# A variation axis's numbers and a face's revision are in 1/65536.
FIXED = 65536

INK = ("other", "open", "middle", "close")

# The build's Python is 3.11, which has no `type` statement.
Json = Mapping[str, Any]


class Table:
    """The bytes so far. A part that is already there is not added again."""

    def __init__(self) -> None:
        self._bytes = bytearray()
        self._found: dict[bytes, int] = {}

    def add(self, part: bytes) -> int:
        """The offset of `part`, which starts at a multiple of 4."""
        offset = self._found.get(part)
        if offset is None:
            offset = len(self._bytes)
            self._found[part] = offset
            self._bytes += part + bytes(-len(part) % 4)
        return offset

    def reserve(self, words: int) -> None:
        self._bytes += bytes(4 * words)

    def numbers(self, values: Iterable[int], form: str = "i") -> int:
        values = list(values)
        return self.add(struct.pack(f"<{len(values)}{form}", *values)) if values else 0

    def list_of(self, values: Iterable[int], width: int = 1, form: str = "I") -> tuple[int, int]:
        """The offset and the length of a list whose entries are `width` numbers each."""
        values = list(values)
        return self.numbers(values, form), len(values) // width

    def text(self, text: str | None) -> int:
        """A name in UTF-8, after its length in bytes."""
        if text is None:
            return 0
        data = text.encode()
        return self.add(struct.pack("<I", len(data)) + data)

    def finish(self, head: Sequence[int]) -> bytes:
        struct.pack_into(f"<{len(head)}I", self._bytes, 0, *head)
        return bytes(self._bytes)


def characters(ranges: Iterable[int | Sequence[int]]) -> Iterable[tuple[int, int]]:
    """First and last of each range of the text form, where one character stands for itself."""
    for entry in ranges:
        if isinstance(entry, int):
            yield entry, entry
        else:
            yield entry[0], entry[1]


def ranges(table: Table, entries: Iterable[int | Sequence[int]]) -> tuple[int, int]:
    """[first, last] each."""
    return table.list_of([number for pair in characters(entries) for number in pair], 2)


def segments(table: Table, rows: Iterable[Sequence[Any]]) -> tuple[int, int]:
    """Values by character: [first, length, offset of 16-bit values] each, or [first, length | EVEN, the one value]."""
    out: list[int] = []
    for first, *rest in rows:
        if len(rest) == 1:
            values: list[int] = rest[0]
            out += (first, len(values), table.numbers(values, "H"))
        else:
            length, value = rest
            out += (first, length | EVEN, value)
    return table.list_of(out, 3)


def classes(table: Table, members: Sequence[Iterable[int | Sequence[int]]]) -> tuple[int, int]:
    """The class of each character: [first, last, class] each, by character."""
    rows = sorted((first, last, index) for index, entries in enumerate(members) for first, last in characters(entries))
    return table.list_of([number for row in rows for number in row], 3)


def pairs(table: Table, lookup: Json | None) -> int:
    """One lookup's pairs: its flag, the first and second characters' classes, its rows, the second glyphs' rows,
    the classes' numbers and which rows skip at every second character."""
    if lookup is None:
        return 0
    skips: Sequence[bool] = lookup.get("skips", ())
    values = [[NO_PAIR if value is None else value for value in row] for row in lookup["values"]]
    return table.numbers(
        [
            lookup.get("flag", 0),
            *classes(table, lookup["first"]),
            *classes(table, lookup["second"]),
            *rows_of(table, values),
            *rows_of(table, lookup.get("second_values", [])),
            table.numbers([int(every) for every in skips], "B"),
        ],
        "I",
    )


def rows_of(table: Table, rows: Sequence[Sequence[int]]) -> tuple[int, int]:
    """[offset of the row's values, their number] each, and the values that they are indices into, or 0.

    The values are bytes, indices into a list of 16-bit values, or 16-bit values themselves if there are too many. What
    a row lacks at its end is 0, or no pair in a row that does not skip at every second character.
    """
    distinct = sorted({value for row in rows for value in row})
    if len(distinct) > 256:
        starts = [(table.numbers(row, "h"), len(row)) for row in rows]
        palette = 0
    else:
        index = {value: place for place, value in enumerate(distinct)}
        starts = [(table.numbers([index[value] for value in row], "B"), len(row)) for row in rows]
        palette = table.numbers(distinct, "h")
    return table.numbers([number for start in starts for number in start], "I"), palette


def tag(text: str) -> int:
    return int.from_bytes(text.encode("ascii"), "big")


def by_script(table: Table, scripts: Json, places: Mapping[str, int]) -> tuple[int, int]:
    """The lookups of each script: [tag, the offset of their places in the list of lookups, their number] each."""
    out: list[int] = []
    for script in sorted(scripts, key=tag):
        lookups = scripts[script]
        found = (0, NONE) if lookups is None else table.list_of([places[str(index)] for index in lookups])
        out += (tag(script), *found)
    return table.list_of(out, 3)


def kerning(table: Table, numbers: Json | None) -> int:
    """GPOS's lookups by script, the offsets of those lookups, and the offsets of the `kern` table's subtables."""
    if numbers is None:
        return 0
    lookups: Json = numbers.get("lookups", {})
    places = {index: place for place, index in enumerate(lookups)}
    return table.numbers(
        [
            *by_script(table, numbers.get("scripts", {}), places),
            *table.list_of([pairs(table, lookup) for lookup in lookups.values()]),
            *table.list_of([pairs(table, lookup) for lookup in numbers.get("table", [])]),
        ],
        "I",
    )


def ligature_lookup(table: Table, lookup: Json) -> tuple[int, int, int]:
    """Whether the lookup ignores marks, and its ligatures by their first character: [character, offset, number] each.

    A character's ligatures stay in the font's order, as the first that fits is taken: [the offset of its other
    characters, their number, the glyph's advance, the glyph's character or its number] each.
    """
    found: dict[int, list[int]] = {}
    for (first, *rest), advance, glyph in lookup["sequences"]:
        found.setdefault(first, []).extend((*table.list_of(rest), advance, glyph))
    rows = [(first, *table.list_of(found[first], 4)) for first in sorted(found)]
    return int(lookup["ignore_marks"]), *table.list_of([number for row in rows for number in row], 3)


def substitutions(table: Table, ligatures: Json | None, swaps: Json | None) -> int:
    """The substitutions by script, in the order in which HarfBuzz applies them, and the lookups themselves.

    A lookup is whether it ignores marks, its ligatures as `ligature_lookup` has them, and its swaps, [character,
    advance, the glyph's character or its number] each.
    """
    if ligatures is None and swaps is None:
        return 0
    nothing: Json = {"scripts": {}, "lookups": {}}
    ligatures, swaps = ligatures or nothing, swaps or nothing
    indices = sorted({int(index) for part in (ligatures, swaps) for index in part["lookups"]})
    lookups: list[int] = []
    for index in indices:
        ligature, swap = ligatures["lookups"].get(str(index)), swaps["lookups"].get(str(index), [])
        lookups += (0, 0, 0) if ligature is None else ligature_lookup(table, ligature)
        lookups += table.list_of([number for row in swap for number in row], 3)
    scripts = {
        script: sorted({*ligatures["scripts"].get(script, ()), *swaps["scripts"].get(script, ())})
        for script in {*ligatures["scripts"], *swaps["scripts"]}
    }
    places = {str(index): place for place, index in enumerate(indices)}
    return table.numbers([*by_script(table, scripts, places), *table.list_of(lookups, 5)], "I")


def trim(table: Table, numbers: Json | None) -> int:
    """Whether the font trims punctuation itself, where the ink of each mark is, and `halt`'s changes of the advances."""
    if numbers is None:
        return 0
    ink = [number for character, where in sorted(numbers["ink"]) for number in (character, INK.index(where))]
    changes = sorted(
        (first, last, change) for change, entries in numbers["half_widths"] for first, last in characters(entries)
    )
    return table.numbers(
        [
            int(numbers["contextual"]),
            *table.list_of(ink, 2),
            *table.list_of([number for row in changes for number in row], 3, "i"),
        ]
    )


def vertical(table: Table, numbers: Json | None) -> int:
    if numbers is None:
        return 0
    return table.numbers(
        [numbers["ascent"], numbers["descent"], numbers["line_gap"], *segments(table, numbers["advances"])]
    )


def strikes(table: Table, numbers: Json | None) -> int:
    """The sizes of GDI's widths, the widths by size, [size, offset, number] each, and what a made-up bold leaves."""
    if numbers is None:
        return 0
    widths = [number for size, rows in numbers["widths"].items() for number in (int(size), *segments(table, rows))]
    blank = [*numbers["blank"], *([MISSING_GLYPH] if numbers.get("blank_missing") else [])]
    return table.numbers([*table.list_of(numbers["sizes"]), *table.list_of(widths, 3), *ranges(table, blank)], "I")


def fixed(value: float) -> int:
    return round(value * FIXED)


def variation(table: Table, numbers: Json | None, first_instance: int) -> int:
    """The axes, the named instances, of which the first has the face `first_instance`, and STAT's names of values."""
    if numbers is None:
        return 0
    tags = [axis["tag"] for axis in numbers["axes"]]
    axes = [
        number
        for axis in numbers["axes"]
        for number in (
            tag(axis["tag"]),
            *(fixed(axis[end]) for end in ("min", "default", "max")),
            table.text(axis["name"]),
        )
    ]
    instances = [
        number
        for instance in numbers["instances"]
        for number in (
            table.numbers(fixed(instance["coordinates"][axis]) for axis in tags),
            table.text(instance["subfamily"]),
            table.text(instance["postscript"]),
        )
    ]
    stat: Json = numbers["stat"] or {"values": [], "elided": None}
    values = [number for value in stat["values"] for number in stat_value(table, value)]
    return table.numbers(
        [
            *table.list_of(axes, 5, "i"),
            *table.list_of(instances, 3),
            first_instance,
            *table.list_of(values, 4),
            table.text(stat["elided"]),
        ],
        "I",
    )


def stat_value(table: Table, value: Json) -> tuple[int, int, int, int]:
    """A name for values of axes: its flags, its name, and the values, [axis, value, low, high, linked] each."""
    if "values" in value:
        axes = [(axis, at, at, at, NO_NUMBER) for axis, at in value["values"].items()]
    else:
        low, high = value.get("range", (value["value"], value["value"]))
        axes = [(value["axis"], value["value"], low, high, value.get("linked", NO_NUMBER))]
    numbers = [
        number
        for axis, *rest in axes
        for number in (tag(axis), *(NO_NUMBER if at == NO_NUMBER else bounded(at) for at in rest))
    ]
    return value["flags"], table.text(value["name"]), *table.list_of(numbers, 5, "i")


def bounded(value: float) -> int:
    """A value in 1/65536, where STAT's ends of an open range, the ends of its 16.16 numbers, stay in 32 bits."""
    return max(NO_NUMBER + 1, min(2**31 - 1, fixed(value)))


# The numbers of a face, in their order, each of 32 bits.
FACE = (
    *("family", "style", "full", "postscript", "typographic_family", "typographic_style"),
    *("revision", "of_face", "symbol", "bitmaps", "fixed_pitch"),
    *("units_per_em", "box_left", "box_bottom", "box_right", "box_top", "mac_style"),
    *("ascent", "descent", "line_gap"),
    *("typo_ascent", "typo_descent", "typo_line_gap", "win_ascent", "win_descent"),
    *("x_height", "cap_height", "average_width", "weight", "width", "selection"),
    *("strikeout_size", "strikeout_position", "underline_position", "underline_thickness"),
    *("missing", "advances", "advances_length", "marks", "marks_length"),
    *("kerning", "substitutions", "trim", "vertical", "strikes", "variation"),
)


def face(table: Table, key: str, numbers: Json, data: "Data") -> dict[str, int]:
    """A face's numbers by their names in `FACE`. An instance has its own, under its face's names."""
    base = key if "names" in numbers else key.rsplit("-i", 1)[0]
    of_face = data.faces[base]
    metrics: Json = numbers["metrics"]
    os2, post = metrics["os2"], metrics["post"]
    out = {name: table.text(of_face["names"].get(name)) for name in FACE[:6]}
    out |= {
        "revision": fixed(of_face["revision"]),
        "of_face": data.place[base],
        "symbol": int(numbers.get("symbol", False)),
        "bitmaps": int(numbers.get("bitmaps", False)),
        "fixed_pitch": int(post["fixed_pitch"]),
        "units_per_em": metrics["units_per_em"],
        "mac_style": metrics["mac_style"],
        "average_width": os2["average_width"],
        "weight": os2["weight"],
        "width": os2["width"],
        "selection": os2["selection"],
        "x_height": os2["x_height"],
        "cap_height": os2["cap_height"],
    }
    out |= zip(("box_left", "box_bottom", "box_right", "box_top"), metrics["box"], strict=True)
    out |= zip(("ascent", "descent", "line_gap"), metrics["hhea"], strict=True)
    out |= zip(("typo_ascent", "typo_descent", "typo_line_gap"), os2["typo"], strict=True)
    out |= zip(("win_ascent", "win_descent"), os2["win"], strict=True)
    out |= zip(("strikeout_size", "strikeout_position"), os2["strikeout"], strict=True)
    out |= zip(("underline_position", "underline_thickness"), post["underline"], strict=True)
    out["missing"] = numbers["missing"]
    out["advances"], out["advances_length"] = segments(table, numbers["advances"])
    out["marks"], out["marks_length"] = ranges(table, numbers.get("marks", []))
    out["kerning"] = kerning(table, numbers.get("kerning"))
    out["substitutions"] = substitutions(table, numbers.get("ligatures"), numbers.get("swaps"))
    out["trim"] = trim(table, numbers.get("trim"))
    out["vertical"] = vertical(table, numbers.get("vertical"))
    out["strikes"] = strikes(table, data.strikes.get(key))
    out["variation"] = variation(table, numbers.get("variation"), data.place.get(f"{base}-i0", NONE))
    return out


class Data:
    """The text form of a Windows version's numbers."""

    def __init__(self, folder: Path) -> None:
        self.files_read: list[Path] = []

        def read(name: str) -> Any:
            self.files_read.append(folder / name)
            return json.loads((folder / name).read_text(encoding="utf-8"))

        self.list: Json = read("list.json")
        self.strikes: Json = read("strikes.json")
        self.emoji: Json = read("emoji.json")
        self.families: Sequence[tuple[str, Sequence[Sequence[Any]]]] = read("families.json")["families"]
        self.fallback: Sequence[tuple[int, int, str]] = read("fallback.json")["characters"]
        self.faces: dict[str, Json] = {}
        for entry in self.list["files"]:
            for key in entry["faces"]:
                self.faces[key] = read(f"faces/{key}.json")
                variation: Json = self.faces[key].get("variation", {"instances": ()})
                for number in range(len(variation["instances"])):
                    self.faces[f"{key}-i{number}"] = read(f"faces/{key}-i{number}.json")
        # The faces' places in the table: each of a file after the other, and a face's instances right after it.
        self.place = {key: place for place, key in enumerate(self.faces)}


def folded(name: str) -> str:
    """A name as Blink compares family names: each character by Unicode's simple case folding."""
    return "".join(fold if len(fold := character.casefold()) == 1 else character for character in name)


def named(table: Table, names: Mapping[str, int]) -> tuple[int, int]:
    """[the folded name, what it stands for] each, by the names' bytes in UTF-8."""
    rows = sorted(names.items(), key=lambda row: row[0].encode())
    return table.list_of([number for name, place in rows for number in (table.text(name), place)], 2)


def families(table: Table, data: Data) -> tuple[list[int], dict[str, int]]:
    """The lists of families, of their fonts, of the families' names and of the fonts' own, and the place of each
    static face's font by its PostScript name.

    A family is [its name, its first font, their number], and a font is [its face, weight, stretch, style and
    simulations, and its family]. CSS finds a family by its name in any language, and `local()` finds a font so, by its
    PostScript name or else by its full name.
    """
    rows: list[int] = []
    fonts: list[int] = []
    of_name: dict[str, int] = {}
    postscripts: dict[str, int] = {}
    full_names: dict[str, int] = {}
    places: dict[str, int] = {}
    for family, (name, entries) in enumerate(data.families):
        rows += (table.text(name), len(fonts) // 6, len(entries))
        of_name[folded(name)] = family
        for key, weight, stretch, style, simulations, *own_names in entries:
            place = len(fonts) // 6
            fonts += (data.place[key], weight, stretch, style, simulations, family)
            if simulations:
                continue
            names: Json = data.faces[key].get("names", {})
            others = names.get("other_typographic_families" if "typographic_family" in names else "other_families", ())
            of_name |= {folded(other): family for other in others}
            postscript, full = own_names or (names["postscript"], names["full"])
            for name in (postscript, *names.get("other_postscript_names", ())):
                postscripts.setdefault(folded(name), place)
            for name in (full, *names.get("other_full_names", ())):
                full_names.setdefault(folded(name), place)
            places[postscript] = place
    lists = (
        table.list_of(rows, 3),
        table.list_of(fonts, 6),
        named(table, of_name),
        named(table, full_names | postscripts),
    )
    return [number for entry in lists for number in entry], places


def pack(data: Data) -> bytes:
    """The table. Its head is `MAGIC`, `VERSION`, then the lists of faces, font files, families, fonts, families' names,
    fonts' names, fallback ranges and emoji, and the emoji face."""
    table = Table()
    head = [MAGIC, VERSION]
    table.reserve(len(head) + 8 * 2 + 1)
    faces = [face(table, key, numbers, data) for key, numbers in data.faces.items()]
    head += table.list_of([numbers[name] for numbers in faces for name in FACE], len(FACE), "i")
    # [offset of the SHA-256, size, offset of the faces' places, their number] each, by the SHA-256.
    files = [
        (
            table.add(bytes.fromhex(entry["sha256"])),
            entry["size"],
            *table.list_of([data.place[k] for k in entry["faces"]]),
        )
        for entry in sorted(data.list["files"], key=lambda entry: entry["sha256"])
    ]
    head += table.list_of([number for row in files for number in row], 4)
    lists, places = families(table, data)
    head += lists
    # [first, last, the font] each.
    head += table.list_of([n for first, last, name in data.fallback for n in (first, last, places[name])], 3)
    # [offset of the characters, their number, advance] each, by the characters; and the emoji face.
    sequences = sorted(([int(c, 16) for c in text.split()], advance) for text, advance in data.emoji["sequences"])
    head += table.list_of([n for text, advance in sequences for n in (*table.list_of(text), advance)], 3)
    return table.finish([*head, data.place[data.emoji["face"]]])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("data", type=Path, help="the folder of a Windows version's numbers")
    parser.add_argument("output", type=Path, help="the binary table to write")
    parser.add_argument("--depfile", type=Path, help="a file for the files that were read, which GN needs")
    arguments = parser.parse_args()
    data = Data(arguments.data)
    arguments.output.write_bytes(pack(data))
    if arguments.depfile is not None:
        read = " ".join(path.as_posix() for path in data.files_read)
        arguments.depfile.write_text(f"{arguments.output.as_posix()}: {read}\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
