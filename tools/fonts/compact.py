"""Folds the builder's numbers into the form that the repository keeps: fewer numbers, the same answers.

Nothing here is rounded or left out. Advances keep a stretch of equal ones once, and a lookup's kerning pairs become
one table of classes, whatever subtables the font spread them over, since fonts write thousands of pairs one by one
that fall into a few hundred classes.
"""

import json
from collections.abc import Iterable, Mapping, Sequence
from dataclasses import dataclass, field
from typing import Any, cast

__all__ = [
    "cell",
    "characters",
    "dumps",
    "fold_advances",
    "fold_ranges",
    "group_pairs",
    "unfold_advances",
]

# A stretch of equal advances is kept once from this length on.
_SHORTEST_STRETCH = 4
_LINE = 120

type Ranges = list[int | list[int]]
type AdvanceRow = list[int | list[int]]


def fold_ranges(code_points: Iterable[int]) -> Ranges:
    """Code points in order, a run of them as [first, last]."""
    runs: list[list[int]] = []
    for code_point in sorted(set(code_points)):
        if runs and runs[-1][1] + 1 == code_point:
            runs[-1][1] = code_point
        else:
            runs.append([code_point, code_point])
    return [first if first == last else [first, last] for first, last in runs]


def characters(ranges: Iterable[int | Sequence[int]]) -> list[int]:
    """The code points of `fold_ranges`."""
    out: list[int] = []
    for entry in ranges:
        if isinstance(entry, int):
            out.append(entry)
        else:
            out += range(entry[0], entry[1] + 1)
    return out


def fold_advances(runs: Iterable[tuple[int, Sequence[int]]]) -> list[AdvanceRow]:
    """Rows of [first character, [advances]] for characters in a row, or [first, count, advance] for equal ones."""
    out: list[AdvanceRow] = []
    for first, advances in runs:
        start = 0
        each: list[int] = []
        while start < len(advances):
            end = start
            while end < len(advances) and advances[end] == advances[start]:
                end += 1
            if end - start >= _SHORTEST_STRETCH:
                if each:
                    out.append([first + start - len(each), each])
                    each = []
                out.append([first + start, end - start, advances[start]])
            else:
                each += advances[start:end]
            start = end
        if each:
            out.append([first + len(advances) - len(each), each])
    return out


def unfold_advances(rows: Iterable[AdvanceRow]) -> dict[int, int]:
    out: dict[int, int] = {}
    for row in rows:
        first, second = row[0], row[1]
        assert isinstance(first, int)
        if isinstance(second, list):
            out |= {first + index: advance for index, advance in enumerate(second)}
        else:
            advance = row[2]
            assert isinstance(advance, int)
            out |= dict.fromkeys(range(first, first + second), advance)
    return out


# How far a pair moves its first and its second glyph.
type _Pair = tuple[int, int]
_STILL: _Pair = (0, 0)


@dataclass
class _Row:
    """One first character's pairs in a lookup. `every` says that the lookup has a pair with any other second one too."""

    pairs: dict[int, _Pair] = field(default_factory=dict[int, _Pair])
    every: bool = False


def _rows_of(subtables: Sequence[Mapping[str, Any]]) -> dict[int, _Row]:
    """Each first character's pairs.

    HarfBuzz takes a pair from the first subtable that has it, and a subtable of classes has one with every second
    glyph for each first one that it covers, so that no later subtable gets a say there (`PairPosFormat2_4::apply`).
    """
    rows: dict[int, _Row] = {}
    for subtable in subtables:
        if subtable["format"] == 1:
            done = {first for first, row in rows.items() if row.every}
            for first, second, value, *rest in subtable["pairs"]:
                if first not in done:
                    rows.setdefault(first, _Row()).pairs.setdefault(second, (value, rest[0] if rest else 0))
            continue
        class1 = {c: int(klass) for klass, ranges in subtable["class1"].items() for c in characters(ranges)}
        class2 = {int(klass): characters(ranges) for klass, ranges in subtable["class2"].items()}
        moves: dict[int, dict[int, _Pair]] = {}
        for c1, c2, value, second_value in subtable["values"]:
            if not c2:
                raise ValueError("a lookup moves a pair with every glyph of no class, which the data cannot say")
            for second in class2.get(c2, []):
                moves.setdefault(c1, {})[second] = (value, second_value)
        for first in characters(subtable["coverage"]):
            row = rows.setdefault(first, _Row())
            if not row.every:
                row.pairs = {**moves.get(class1.get(first, 0), {}), **row.pairs}
                row.every = True
    return rows


def _classes[T](members: Mapping[int, T]) -> list[tuple[T, list[int]]]:
    """The characters that share a value, each class with its value, by its first character."""
    found: dict[T, list[int]] = {}
    for character in sorted(members):
        found.setdefault(members[character], []).append(character)
    return list(found.items())


def group_pairs(subtables: Sequence[Mapping[str, Any]]) -> dict[str, Any] | None:
    """One lookup's pairs as classes: the `first` and the `second` characters' classes, and a row of values per first one.

    A value is the change of the first glyph's advance, in the order of the second classes, and what a row leaves out
    at its end is 0. In a lookup whose pairs have values for the second glyph too, HarfBuzz starts no pair at a second
    glyph, even where the values are 0. Such a lookup has `skips`, which says for each row whether that holds at every
    second character; in the other rows None stands where there is no pair, and is what a row leaves out. It has
    `second_values` if any of them is not 0. None for a lookup that does nothing.
    """
    rows = _rows_of(subtables)
    skipping = {bool(subtable.get("second_value")) for subtable in subtables}
    if len(skipping) > 1:
        raise ValueError("a lookup mixes subtables with and without values for the second glyph")
    skips = skipping == {True}
    firsts = _classes(
        {
            first: (
                skips and row.every,
                tuple(sorted(x for x in row.pairs.items() if x[1] != _STILL or _tells(row, skips))),
            )
            for first, row in rows.items()
        }
    )
    firsts = [(key, members) for key, members in firsts if any(key)]
    columns: dict[int, list[tuple[int, _Pair]]] = {}
    for index, ((_, pairs), _) in enumerate(firsts):
        for second, pair in pairs:
            columns.setdefault(second, []).append((index, pair))
    seconds = _classes({second: tuple(column) for second, column in columns.items()})
    if not firsts:
        return None
    empty = [None if skips and not every else 0 for (every, _), _ in firsts]
    values: list[list[int | None]] = [[nothing] * len(seconds) for nothing in empty]
    second_values = [[0] * len(seconds) for _ in firsts]
    for place, (column, _) in enumerate(seconds):
        for index, (value, second_value) in column:
            values[index][place] = value
            second_values[index][place] = second_value
    out: dict[str, Any] = {
        "first": [fold_ranges(members) for _, members in firsts],
        "second": [fold_ranges(members) for _, members in seconds],
        "values": [_without_tail(row, nothing) for row, nothing in zip(values, empty, strict=True)],
    }
    if skips:
        out["skips"] = [every for (every, _), _ in firsts]
    if any(value for row in second_values for value in row):
        out["second_values"] = [_without_tail(row, 0) for row in second_values]
    return out


def _tells(row: _Row, skips: bool) -> bool:
    """Whether a pair that moves nothing still says something: that HarfBuzz starts no pair at its second glyph."""
    return skips and not row.every


def _without_tail[T](row: list[T], empty: T) -> list[T]:
    end = len(row)
    while end and row[end - 1] == empty:
        end -= 1
    return row[:end]


def cell(group: Mapping[str, Any], first: int, second: int) -> tuple[int, int] | None:
    """What a pair of characters moves its two glyphs by, or None where no pair is."""
    row = next((i for i, members in enumerate(group["first"]) if first in characters(members)), None)
    if row is None:
        return None
    column = next(
        (i for i, members in enumerate(group["second"]) if second in characters(members)), len(group["second"])
    )
    values: list[int | None] = group["values"][row]
    skips: list[bool] | None = group.get("skips")
    value = values[column] if column < len(values) else None if skips is not None and not skips[row] else 0
    if value is None:
        return None
    second_values: list[int] = group["second_values"][row] if "second_values" in group else []
    return value, second_values[column] if column < len(second_values) else 0


def dumps(value: object) -> str:
    """JSON with one line for each row: a refresh's diff then shows the rows that changed."""
    return _lines(value, 0) + "\n"


def _lines(value: object, depth: int) -> str:
    line = json.dumps(value, ensure_ascii=False)
    inner = " " * (depth + 1)
    if isinstance(value, dict):
        entries = cast("dict[str, object]", value)
        nested = bool(entries)
        parts = [f"{json.dumps(key)}: {_lines(entry, depth + 1)}" for key, entry in entries.items()]
    elif isinstance(value, list):
        items = cast("list[object]", value)
        nested = any(isinstance(item, (dict, list)) for item in items)
        parts = [_lines(item, depth + 1) for item in items] if nested else []
    else:
        return line
    if not nested or len(line) + depth <= _LINE:
        return line
    return f"{line[0]}\n{inner}" + f",\n{inner}".join(parts) + f"\n{' ' * depth}{line[-1]}"
