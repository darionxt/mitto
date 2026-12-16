"""Tests of how tools/fonts folds its numbers: the same answers from fewer of them."""

import json
from typing import Any

import pytest

from tools.fonts.compact import (
    cell,
    characters,
    dumps,
    fold_advances,
    fold_ranges,
    group_pairs,
    unfold_advances,
)


def _by_pair(pairs: list[list[int]], *, second_value: bool = False) -> dict[str, Any]:
    return {"format": 1, "pairs": pairs, "second_value": second_value}


def _by_class(
    class1: dict[str, list[list[int]]],
    class2: dict[str, list[list[int]]],
    values: list[list[int]],
    coverage: list[list[int]],
    *,
    second_value: bool = False,
) -> dict[str, Any]:
    return {
        "format": 2,
        "coverage": coverage,
        "class1": class1,
        "class2": class2,
        "values": values,
        "second_value": second_value,
    }


def test_ranges_hold_single_characters_as_themselves() -> None:
    folded = fold_ranges([5, 3, 4, 9, 4])

    assert folded == [[3, 5], 9]
    assert characters(folded) == [3, 4, 5, 9]


def test_equal_advances_in_a_row_are_held_once() -> None:
    advances = [700, 600, 600, 600, 600, 600, 500, 500]

    rows = fold_advances([(65, advances), (200, [300])])

    assert rows == [[65, [700]], [66, 5, 600], [71, [500, 500]], [200, [300]]]
    assert unfold_advances(rows) == {**{65 + i: a for i, a in enumerate(advances)}, 200: 300}


def test_pairs_with_the_same_values_become_one_class() -> None:
    group = group_pairs([_by_pair([[65, 86, -80, 0], [65, 87, -80, 0], [66, 86, -80, 0], [66, 87, -80, 0]])])

    assert group == {"first": [[[65, 66]]], "second": [[[86, 87]]], "values": [[-80]]}


def test_the_first_subtable_with_a_pair_decides_it() -> None:
    group = group_pairs([_by_pair([[65, 86, 0, 0]]), _by_pair([[65, 86, -80, 0], [65, 87, -70, 0]])])

    assert group is not None
    assert cell(group, 65, 86) == (0, 0)
    assert cell(group, 65, 87) == (-70, 0)


def test_a_subtable_of_classes_ends_the_lookup_for_the_first_characters_it_covers() -> None:
    classes = _by_class({"1": [[65, 65]]}, {"1": [[86, 86]]}, [[1, 1, -80, 0]], coverage=[[65, 66]])
    group = group_pairs([_by_pair([[65, 88, -10, 0]]), classes, _by_pair([[65, 87, -70, 0], [67, 87, -60, 0]])])

    assert group is not None
    assert cell(group, 65, 88) == (-10, 0)
    assert cell(group, 65, 86) == (-80, 0)
    assert cell(group, 65, 87) == (0, 0)
    assert cell(group, 67, 87) == (-60, 0)


def test_class_0_of_the_first_characters_has_values_of_its_own() -> None:
    classes = _by_class({}, {"1": [[86, 86]]}, [[0, 1, -80, 0]], coverage=[[65, 65]])
    group = group_pairs([classes])

    assert group is not None
    assert cell(group, 65, 86) == (-80, 0)
    assert cell(group, 65, 87) == (0, 0)


def test_a_lookup_with_second_values_keeps_the_pairs_that_move_nothing() -> None:
    """HarfBuzz starts no pair at the second glyph of such a pair, whatever its values are."""
    group = group_pairs([_by_pair([[65, 86, 0, 0], [66, 86, -80, -20]], second_value=True)])

    assert group is not None
    assert group["skips"] == [False, False]
    assert cell(group, 65, 86) == (0, 0)
    assert cell(group, 65, 87) is None
    assert cell(group, 66, 86) == (-80, -20)


def test_a_subtable_of_classes_with_second_values_has_a_pair_with_every_character() -> None:
    classes = _by_class({}, {"1": [[86, 86]]}, [[0, 1, -80, 5]], coverage=[[65, 65]], second_value=True)
    group = group_pairs([_by_pair([[66, 86, -1, 0]], second_value=True), classes])

    assert group is not None
    assert cell(group, 65, 86) == (-80, 5)
    assert cell(group, 65, 87) == (0, 0)
    assert cell(group, 66, 87) is None
    assert cell(group, 67, 86) is None


def test_a_lookup_that_moves_nothing_is_left_out() -> None:
    assert group_pairs([_by_pair([[65, 86, 0, 0]])]) is None


def test_a_lookup_with_both_kinds_of_subtable_is_refused() -> None:
    with pytest.raises(ValueError, match="mixes subtables"):
        group_pairs([_by_pair([[65, 86, -1, 0]]), _by_pair([[65, 87, -1, 0]], second_value=True)])


def test_a_lookup_that_moves_a_pair_with_every_glyph_of_no_class_is_refused() -> None:
    with pytest.raises(ValueError, match="every glyph of no class"):
        group_pairs([_by_class({}, {"1": [[86, 86]]}, [[0, 0, -80, 0]], coverage=[[65, 65]])])


def test_json_has_a_line_for_each_row() -> None:
    value: dict[str, Any] = {
        "rows": [[number, number * 1000] for number in range(20)],
        "short": [[1, 2], [3, 4]],
        "none": {},
    }

    text = dumps(value)

    assert json.loads(text) == value
    assert "\n  [19, 19000]\n" in text
    assert '"short": [[1, 2], [3, 4]]' in text
    assert text.endswith("}\n")
