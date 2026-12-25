#!/usr/bin/env python3
"""Packs the fonts' numbers of Windows versions into the table that the Page program holds.

native/fonts/data/<version> has the numbers as text, which tools/fonts writes and docs/persona.md describes. This
script makes one binary table of them, which a Page reads where it lies, with nothing to parse or to copy: every list
that a Page looks something up in is sorted, and a list that two faces share, of whichever versions, is in the table
once.

Every number is little-endian, every offset is in bytes from the table's start and a multiple of 4, and offset 0, where
the table's own head is, stands for nothing. `FACE` and the functions below give the order of the numbers in each
structure. A list is its offset and then its length, side by side.

A glyph has a number of 16 bits here, as in OpenType, which the fonts' own numbers have nothing to do with: 0 stands for
a character that the face has no glyph for, each character that it has follows, and then come the glyphs that only a
substitution draws.

GN runs this script with the build's own Python. See docs/building.md.
"""

import argparse
import json
import struct
import unicodedata
from collections.abc import Iterable, Mapping, Sequence
from pathlib import Path
from typing import Any, NamedTuple

MAGIC = 0x4D464E54
VERSION = 6
# The numbers in the head for each version: seven lists and the emoji face.
LISTS = 7 * 2 + 1

# A number that STAT does not give, such as the value that a value of an axis is linked to.
NO_NUMBER = -(2**31)
# No index.
NONE = 2**32 - 1
# The glyph that stands for a character that the face has no glyph for.
MISSING_GLYPH = 0
# From here on, the text form's numbers stand for glyphs that no character has.
FIRST_DRAWN = 0x110000
# So many characters in a row, or pages of them, or advances of glyphs, are one entry of a list.
PAGE = 64
# Beside a segment's length: each of its characters has the one value that stands where the offset of its values would.
EVEN = 2**31
# A pair that a lookup whose pairs skip their second glyph does not have.
NO_PAIR = -(2**15)

# A variation axis's numbers and a face's revision are in 1/65536.
FIXED = 65536

INK = ("other", "open", "middle", "close")

# Selectors of text or emoji presentation, which HarfBuzz passes over in a ligature.
PRESENTATION_SELECTORS = (0xFE0E, 0xFE0F)
# The letters of flags, two of which make one.
REGIONAL_INDICATORS = range(0x1F1E6, 0x1F200)

# The blocks of Arabic's presentation forms, and the features by which HarfBuzz takes the forms of a letter: each the
# kind of decomposition that Unicode gives such a form.
ARABIC_FORMS = (range(0xFB50, 0xFE00), range(0xFE70, 0xFF00))
JOINED = {"<isolated>": "isol", "<final>": "fina", "<medial>": "medi", "<initial>": "init"}
# The one letter that Windows' fonts draw alone in Unicode's isolated form. The others keep their own glyph, though
# Calibri's heh has another width than its isolated form.
HEH_GOAL = 0x06C1
# Arabic writes lam and an alef after it as one glyph in every font: the letters, and the features of the form of lam
# that each kind of that glyph stands for, as a lam that the letter before it joins is a medial one.
LAM, ALEFS = 0x0644, (0x0622, 0x0623, 0x0625, 0x0627)
LAM_OF = {"<isolated>": "init", "<final>": "medi"}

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


def folded_ranges(numbers: Iterable[int]) -> list[tuple[int, int]]:
    """First and last of each run of numbers."""
    out: list[tuple[int, int]] = []
    for number in sorted(numbers):
        if out and out[-1][1] == number - 1:
            out[-1] = (out[-1][0], number)
        else:
            out.append((number, number))
    return out


class Lookup(NamedTuple):
    """A lookup of substitutions, which names the glyphs as the text form does."""

    ignores_marks: bool = False
    # The glyphs that become one, and that one's advance and number. The first that fits is taken.
    ligatures: Sequence[tuple[Sequence[int], int, int]] = ()
    # A glyph, and the advance and the number of the one that takes its place. None is the advance of a glyph of upright
    # text, for which the numbers have only the one from top to bottom.
    swaps: Sequence[tuple[int, int | None, int]] = ()


class Substitutions(NamedTuple):
    """What takes the place of a face's glyphs before their advances count: lookups, and each script's by feature."""

    scripts: Mapping[str, Mapping[str, Sequence[int]]] = {}
    lookups: Sequence[Lookup] = ()


def character_advances(numbers: Json) -> dict[int, int]:
    """Each character that a face has, with its advance."""
    out: dict[int, int] = {}
    for first, *rest in numbers["advances"]:
        values: Sequence[int] = rest[0] if len(rest) == 1 else [rest[1]] * rest[0]
        out |= zip(range(first, first + len(values)), values, strict=True)
    return out


def font_substitutions(numbers: Json) -> Substitutions:
    """The substitutions that the text form has of the font itself."""
    nothing: Json = {"scripts": {}, "lookups": {}}
    ligatures: Json = numbers.get("ligatures") or nothing
    swaps: Json = numbers.get("swaps") or nothing
    upright: Json = numbers.get("vertical", {}).get("swaps") or nothing
    parts = (ligatures, swaps, upright)
    indices = sorted({int(index) for part in parts for index in part["lookups"]})
    lookups: list[Lookup] = []
    for index in map(str, indices):
        of_ligatures = ligatures["lookups"].get(index, {"ignore_marks": False, "sequences": ()})
        # A lookup of `vert` can be another feature's too, whose rows have the advances from left to right.
        changes = {character: (character, None, glyph) for character, _, glyph in upright["lookups"].get(index, ())}
        changes |= {row[0]: row for row in swaps["lookups"].get(index, ())}
        lookups.append(Lookup(of_ligatures["ignore_marks"], of_ligatures["sequences"], tuple(changes.values())))
    scripts: dict[str, Json] = {}
    for script in {script for part in parts for script in part["scripts"]}:
        used: dict[str, set[int]] = {}
        for part in parts:
            for feature, of_feature in part["scripts"].get(script, {}).items():
                used.setdefault(feature, set()).update(of_feature)
        features = {feature: [indices.index(index) for index in sorted(found)] for feature, found in used.items()}
        # `ccmp` stands for every feature that a page cannot turn off. Most of Arabic's ligatures are of its joined
        # forms, which HarfBuzz takes after `ccmp` and before `rlig`.
        if script == "arab" and "ccmp" in features:
            features["rlig"] = features["ccmp"]
        scripts[script] = features
    return Substitutions(scripts, lookups)


def with_emoji(own: Substitutions, sequences: Iterable[tuple[str, int]]) -> Substitutions:
    """The emoji face's, with a ligature for each of the emoji `sequences`, whose widths Chrome gave.

    Windows 10's face joins an emoji with its skin tone in one lookup, and goes on from that glyph in the next.

    A flag is no such sequence, since the face draws it as two letters, which are two glyphs in upright text.
    """
    first, *later = own.lookups or (Lookup(),)
    rows = [
        ([c for part in text.split() if (c := int(part, 16)) not in PRESENTATION_SELECTORS], advance)
        for text, advance in sequences
    ]
    for text, _ in rows:
        if len(text) == 2 and all(character in REGIONAL_INDICATORS for character in text):
            raise ValueError(f"the flag {text[0]:X} {text[1]:X} is not as wide as its two letters")
    advances = sorted({advance for _, advance in rows})
    # The font's own may all draw a character's glyph.
    drawn = (glyph for lookup in own.lookups for part in (lookup.ligatures, lookup.swaps) for *_, glyph in part)
    number = 1 + max((FIRST_DRAWN - 1, *drawn))
    # A sequence would be taken before a later lookup's ligature that only starts like it.
    starts = {tuple(text) for text, _ in rows}
    longer = [
        ligature
        for lookup in later
        for ligature in lookup.ligatures
        if any(tuple(ligature[0][:length]) in starts for length in range(1, len(ligature[0])))
    ]
    # The first of two ligatures of the same characters holds, so Chrome's widths come before the face's own.
    ligatures = [
        *((text, advance, number + advances.index(advance)) for text, advance in rows),
        *first.ligatures,
        *longer,
    ]
    longest_first = sorted(ligatures, key=lambda ligature: -len(ligature[0]))
    return Substitutions(own.scripts or {"DFLT": {"ccmp": [0]}}, [first._replace(ligatures=longest_first), *later])


def with_arabic_forms(own: Substitutions, advances: Mapping[int, int]) -> Substitutions:
    """A face's, with the joined forms of Arabic's letters and the ligatures of lam and alef, where the face has
    Unicode's characters for them.

    Without any such feature HarfBuzz makes joined forms of these characters itself, as for a font of the time before
    OpenType, and more ligatures than a font of today has.
    """
    forms: dict[str, dict[int, int]] = {feature: {} for feature in JOINED.values()}
    of_lam: list[tuple[str, int, int]] = []
    for form in (character for block in ARABIC_FORMS for character in block if character in advances):
        kind, *rest = unicodedata.decomposition(chr(form)).split() or [""]
        letters = [int(letter, 16) for letter in rest]
        if len(letters) == 1 and letters[0] in advances:
            if JOINED[kind] != "isol" or letters[0] == HEH_GOAL:
                forms[JOINED[kind]][letters[0]] = form
        elif len(letters) == 2 and letters[0] == LAM and letters[1] in ALEFS:
            of_lam.append((LAM_OF[kind], letters[1], form))
    if not any(forms.values()):
        return own
    lookups, features = [*own.lookups], dict(own.scripts.get("arab", {}))
    for feature, of_letters in forms.items():
        features[feature] = [len(lookups)]
        lookups.append(Lookup(swaps=[(letter, advances[form], form) for letter, form in of_letters.items()]))
    # Calibri has no final form of one alef, which then stays as it is. A glyph as narrow as its alef alone is of no lam:
    # Segoe UI has one such, and Chrome draws the two letters there.
    ligatures = [
        ((forms[feature][LAM], final), advances[form], form)
        for feature, alef, form in of_lam
        if LAM in forms[feature]
        and (final := forms["fina"].get(alef, alef)) in advances
        and advances[form] > advances[final]
    ]
    features["rlig"] = [*features.get("rlig", ()), len(lookups)]
    lookups.append(Lookup(ignores_marks=True, ligatures=ligatures))
    return Substitutions({**own.scripts, "arab": features}, lookups)


class Glyphs:
    """The numbers of a face's glyphs, by the characters and the text form's numbers that stand for them."""

    def __init__(self, advances: Mapping[int, int], substitutions: Substitutions) -> None:
        self.advances = dict(advances)
        self.number = {character: place + 1 for place, character in enumerate(self.advances)}
        if list(self.number) != sorted(self.number):
            raise ValueError("a face's characters are not in order")
        self.characters = len(self.number)
        # A glyph that only a substitution draws. One that none of them draws, which the kerning or another
        # substitution may still name, has no number, as no text shows it.
        lookups = substitutions.lookups
        rows = [row[1:] for lookup in lookups for part in (lookup.ligatures, lookup.swaps) for row in part]
        drawn = {glyph: advance for advance, glyph in rows if advance is not None and glyph not in self.advances}
        # One that only `vert` draws is as wide as what it takes the place of. Upright text has only its place across
        # the line by it, and other text the width that it has without the feature.
        for old, advance, glyph in (row for lookup in lookups for row in lookup.swaps):
            if advance is None and glyph not in self.advances:
                drawn.setdefault(glyph, self.advances.get(old, drawn.get(old, 0)))
        if drawn and min(drawn) < FIRST_DRAWN:
            raise ValueError("a substitution draws a character that the face does not have")
        for glyph in sorted(drawn):
            self.advances[glyph] = drawn[glyph]
            self.number[glyph] = len(self.number) + 1
        # The missing glyph has the number 0.
        self.count = len(self.number) + 1
        if self.count > 0xFFFF:
            raise ValueError("a face has more glyphs than 16 bits can number")

    def of(self, entries: Iterable[int | Sequence[int]]) -> list[int]:
        """The glyphs of the characters of a list of ranges."""
        return [
            self.number[character]
            for first, last in characters(entries)
            for character in range(first, last + 1)
            if character in self.number
        ]


def ranges(table: Table, numbers: Iterable[int]) -> tuple[int, int]:
    """[first, last] each."""
    return table.list_of([number for pair in folded_ranges(numbers) for number in pair], 2)


def sets(numbers: Iterable[int], first: int) -> dict[int, list[int]]:
    """Which numbers there are of each `PAGE` in a row that has any: a bit for each in two numbers, the lower one first,
    and the place of the first of them, where the places of all count from `first`."""
    out: dict[int, list[int]] = {}
    for place, number in enumerate(numbers, first):
        entry = out.setdefault(number // PAGE, [0, 0, place])
        entry[number % PAGE // 32] |= 1 << number % 32
    return out


def characters_of(table: Table, glyphs: Glyphs) -> tuple[int, int, int, int]:
    """Which characters the face has: its blocks from U+0000 on, then its pages that have a character, as `sets` has
    them. A page is `PAGE` characters in a row, whose places are their glyphs, and a block is `PAGE` pages in a row.

    So a character's glyph is found in two steps, however many characters the face has.
    """
    pages = sets((character for character in glyphs.advances if character < FIRST_DRAWN), 1)
    blocks = sets(pages, 0)
    every = [number for block in range(max(blocks, default=-1) + 1) for number in blocks.get(block, (0, 0, 0))]
    return *table.list_of(every, 3), *table.list_of([number for page in pages.values() for number in page], 3)


def advances(table: Table, glyphs: Glyphs) -> tuple[int, int]:
    """The glyphs' advances by the glyphs' numbers: the offset of `PAGE` 16-bit advances each. Fonts have many glyphs of
    one width in a row, whose advances are in the table once. The missing glyph's is among the face's numbers, and 0
    here."""
    values = [0, *glyphs.advances.values()]
    values += [0] * (-len(values) % PAGE)
    return table.list_of(table.numbers(values[at : at + PAGE], "H") for at in range(0, len(values), PAGE))


def segment(table: Table, values: Sequence[int]) -> tuple[int, int]:
    """The length and the offset of the values, or the one value that they all have."""
    if len(set(values)) == 1:
        return len(values) | EVEN, values[0]
    return len(values), table.numbers(values, "H")


def segments(table: Table, rows: Iterable[Sequence[Any]], glyphs: Glyphs) -> tuple[int, int]:
    """Values by glyph: [first, length, offset of 16-bit values] each, or [first, length | EVEN, the one value]."""
    out: list[int] = []
    for first, *rest in rows:
        values: Sequence[int] = rest[0] if len(rest) == 1 else [rest[1]] * rest[0]
        glyph = glyphs.number[first]
        if glyphs.number[first + len(values) - 1] != glyph + len(values) - 1:
            raise ValueError("a run of values has a character that the face does not")
        out += (glyph, *segment(table, values))
    return table.list_of(out, 3)


def classes(table: Table, members: Sequence[Iterable[int | Sequence[int]]], glyphs: Glyphs) -> tuple[int, int]:
    """The class of each glyph: [first, last, class] each, by glyph."""
    rows = sorted(
        (first, last, index)
        for index, entries in enumerate(members)
        for first, last in folded_ranges(glyphs.of(entries))
    )
    return table.list_of([number for row in rows for number in row], 3)


def pairs(table: Table, lookup: Json, glyphs: Glyphs) -> int:
    """One lookup's pairs: its flag, the first and second glyphs' classes, the numbers of these, its rows, the second
    glyphs' rows, and which rows have a pair with every second glyph, if its pairs skip that glyph."""
    skips: Sequence[bool] = lookup.get("skips", ())
    values = [[NO_PAIR if value is None else value for value in row] for row in lookup["values"]]
    return table.numbers(
        [
            lookup.get("flag", 0),
            *classes(table, lookup["first"], glyphs),
            *classes(table, lookup["second"], glyphs),
            len(lookup["first"]),
            len(lookup["second"]),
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


def by_script(table: Table, scripts: Mapping[str, Mapping[str, Sequence[int]]]) -> tuple[int, int]:
    """The features of each script, [tag, offset, number] each, and the lookups of a feature, [tag, the offset of their
    places in the list of lookups, their number] each."""
    out: list[int] = []
    for script in sorted(scripts, key=tag):
        features: list[int] = []
        for feature, lookups in sorted(scripts[script].items()):
            features += (tag(feature), *table.list_of(lookups))
        out += (tag(script), *table.list_of(features, 3))
    return table.list_of(out, 3)


def kerning(table: Table, numbers: Json | None, glyphs: Glyphs) -> int:
    """GPOS's features by script, the offsets of its lookups, and the offsets of the `kern` table's subtables."""
    if numbers is None:
        return 0
    lookups: Json = numbers.get("lookups", {})
    places = {index: place for place, index in enumerate(lookups)}
    # HarfBuzz reads the `kern` table for a script without the feature.
    scripts = {
        script: {} if used is None else {"kern": [places[str(index)] for index in used]}
        for script, used in numbers.get("scripts", {}).items()
    }
    return table.numbers(
        [
            *by_script(table, scripts),
            *table.list_of([pairs(table, lookup, glyphs) for lookup in lookups.values()]),
            *table.list_of([pairs(table, lookup, glyphs) for lookup in numbers.get("table", [])]),
        ],
        "I",
    )


def ligature_lists(table: Table, lookup: Lookup, glyphs: Glyphs) -> tuple[int, int]:
    """A lookup's ligatures by their first glyph: [glyph, offset, number] each.

    A glyph's ligatures stay in the font's order, as the first that fits is taken: [the offset of its other glyphs, of
    16 bits each, their number, the glyph that is drawn] each.
    """
    found: dict[int, list[int]] = {}
    for sequence, _advance, glyph in lookup.ligatures:
        if all(part in glyphs.number for part in sequence):
            first, *rest = (glyphs.number[part] for part in sequence)
            found.setdefault(first, []).extend((*table.list_of(rest, form="H"), glyphs.number[glyph]))
    rows = [(first, *table.list_of(found[first], 3)) for first in sorted(found)]
    return table.list_of([number for row in rows for number in row], 3)


def substitutions(table: Table, of_face: Substitutions, glyphs: Glyphs) -> int:
    """The substitutions by script and feature, and the lookups themselves.

    A lookup is whether it ignores marks, its ligatures as `ligature_lists` has them, and its swaps, [glyph, the glyph
    that is drawn] each.
    """
    if not of_face.lookups:
        return 0
    lookups: list[int] = []
    for lookup in of_face.lookups:
        changes = sorted(
            (glyphs.number[character], glyphs.number[glyph])
            for character, _advance, glyph in lookup.swaps
            if character in glyphs.number
        )
        lookups += (int(lookup.ignores_marks), *ligature_lists(table, lookup, glyphs))
        lookups += table.list_of([number for change in changes for number in change], 2)
    return table.numbers([*by_script(table, of_face.scripts), *table.list_of(lookups, 5)], "I")


def trim(table: Table, numbers: Json | None, glyphs: Glyphs) -> int:
    """Whether the font trims punctuation itself, where the ink of each character's mark is, and `halt`'s changes of the
    glyphs' advances, [first, last, change] each. In upright vertical text it is `vhal` that changes them."""
    if numbers is None:
        return 0
    ink = [number for character, where in sorted(numbers["ink"]) for number in (character, INK.index(where))]
    changes = sorted(
        (first, last, change)
        for change, entries in numbers["half_widths"]
        for first, last in folded_ranges(glyphs.of(entries))
    )
    return table.numbers(
        [
            int(numbers["contextual"]),
            *table.list_of(ink, 2),
            *table.list_of([number for row in changes for number in row], 3, "i"),
        ]
    )


def vertical(table: Table, numbers: Json | None, glyphs: Glyphs) -> int:
    """`vhea`'s numbers of the line, and the glyphs' advances from top to bottom, as `segments` has them: those of the
    characters and then those of the glyphs that `vert` draws."""
    if numbers is None:
        return 0
    swaps: Json = numbers.get("swaps") or {"lookups": {}}
    lookups: Mapping[str, Sequence[tuple[int, int, int]]] = swaps["lookups"]
    drawn = {glyph: advance for rows in lookups.values() for _, advance, glyph in rows if glyph >= FIRST_DRAWN}
    of_drawn = [[first, [drawn[glyph] for glyph in range(first, last + 1)]] for first, last in folded_ranges(drawn)]
    rows = segments(table, [*numbers["advances"], *of_drawn], glyphs)
    return table.numbers([numbers["ascent"], numbers["descent"], numbers["line_gap"], *rows])


def strikes(table: Table, numbers: Json | None, glyphs: Glyphs) -> int:
    """The sizes of GDI's widths, the widths by size, [size, offset, number] each, and what a made-up bold leaves."""
    if numbers is None:
        return 0
    widths = [
        number for size, rows in numbers["widths"].items() for number in (int(size), *segments(table, rows, glyphs))
    ]
    blank = [*glyphs.of(numbers["blank"]), *([MISSING_GLYPH] if numbers.get("blank_missing") else [])]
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
    *("missing", "glyphs", "characters"),
    *("blocks", "blocks_length", "pages", "pages_length", "advances", "advances_length"),
    *("glyph_classes", "marks", "marks_length"),
    *("kerning", "substitutions", "trim", "vertical_trim", "vertical", "strikes", "variation"),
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
    drawn = data.substitutions(key)
    glyphs = Glyphs(character_advances(numbers), drawn)
    out["missing"] = numbers["missing"]
    out["glyphs"], out["characters"] = glyphs.count, glyphs.characters
    out |= zip(("blocks", "blocks_length", "pages", "pages_length"), characters_of(table, glyphs), strict=True)
    out["advances"], out["advances_length"] = advances(table, glyphs)
    # Without the classes of its glyphs a font has marks by Unicode's categories.
    out["glyph_classes"] = int("marks" in numbers)
    out["marks"], out["marks_length"] = ranges(table, glyphs.of(numbers.get("marks", [])))
    out["kerning"] = kerning(table, numbers.get("kerning"), glyphs)
    out["substitutions"] = substitutions(table, drawn, glyphs)
    out["trim"] = trim(table, numbers.get("trim"), glyphs)
    out["vertical_trim"] = trim(table, numbers.get("vertical_trim"), glyphs)
    out["vertical"] = vertical(table, numbers.get("vertical"), glyphs)
    out["strikes"] = strikes(table, data.strikes.get(key), glyphs)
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
        emoji: Json = read("emoji.json")
        self.families: Sequence[tuple[str, Sequence[Sequence[Any]]]] = read("families.json")["families"]
        self.fallback: Sequence[tuple[int, int, str]] = read("fallback.json")["characters"]
        self.faces: dict[str, Json] = {}
        for entry in self.list["files"]:
            for key in entry["faces"]:
                self.faces[key] = read(f"faces/{key}.json")
                variation: Json = self.faces[key].get("variation", {"instances": ()})
                for number in range(len(variation["instances"])):
                    self.faces[f"{key}-i{number}"] = read(f"faces/{key}-i{number}.json")
        self.emoji: str = emoji["face"]
        self.emoji_sequences: Sequence[tuple[str, int]] = emoji["sequences"]
        # The faces' places in the table: each of a file after the other, and a face's instances right after it.
        self.place = {key: place for place, key in enumerate(self.faces)}

    def substitutions(self, key: str) -> Substitutions:
        """A face's substitutions, from wherever they come."""
        own = font_substitutions(self.faces[key])
        if key == self.emoji:
            return with_emoji(own, self.emoji_sequences)
        return with_arabic_forms(own, character_advances(self.faces[key]))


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


def faces_of_file(data: Data, keys: Iterable[str]) -> list[int]:
    """The place of each face of a file, by the face's index there, which its key ends with. `NONE` for a face that the
    Machine doesn't claim."""
    places = {int(key.rpartition("-")[2]): data.place[key] for key in keys}
    return [places.get(index, NONE) for index in range(max(places) + 1)]


def lists_of(table: Table, data: Data) -> list[int]:
    """A version's part of the table's head: the lists of faces, font files, families, fonts, families' names, fonts'
    names and fallback ranges, and the emoji face."""
    faces = [face(table, key, numbers, data) for key, numbers in data.faces.items()]
    head = [*table.list_of([numbers[name] for numbers in faces for name in FACE], len(FACE), "i")]
    # [offset of the SHA-256, size, offset of the faces' places, their number] each, by the SHA-256. A face's place
    # among a file's is its index in the file.
    files = [
        (table.add(bytes.fromhex(entry["sha256"])), entry["size"], *table.list_of(faces_of_file(data, entry["faces"])))
        for entry in sorted(data.list["files"], key=lambda entry: entry["sha256"])
    ]
    head += table.list_of([number for row in files for number in row], 4)
    lists, places = families(table, data)
    head += lists
    # [first, last, the font] each.
    head += table.list_of([n for first, last, name in data.fallback for n in (first, last, places[name])], 3)
    return [*head, data.place[data.emoji]]


def pack(versions: Sequence[Data]) -> bytes:
    """The table. Its head is `MAGIC`, `VERSION`, then `lists_of` each version, one after the other."""
    table = Table()
    table.reserve(2 + len(versions) * LISTS)
    return table.finish([MAGIC, VERSION, *(number for data in versions for number in lists_of(table, data))])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output", type=Path, help="the binary table to write")
    parser.add_argument("data", type=Path, nargs="+", help="the folder of a Windows version's numbers")
    parser.add_argument("--depfile", type=Path, help="a file for the files that were read, which GN needs")
    arguments = parser.parse_args()
    versions = [Data(folder) for folder in arguments.data]
    arguments.output.write_bytes(pack(versions))
    if arguments.depfile is not None:
        read = " ".join(path.as_posix() for data in versions for path in data.files_read)
        arguments.depfile.write_text(f"{arguments.output.as_posix()}: {read}\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
