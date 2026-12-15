"""Tests of tools/fonts/families.py, which keeps DirectWrite's families and the rule by which it takes a font of one."""

from typing import Any

import pytest

from tools.fonts.families import Font, families_of, nearest

WEIGHTS = (300, 400, 700)
UPRIGHT, SLANTED, ITALIC = 0, 1, 2


def _numbers(family: str, postscript: str, *, italic: bool = False, **parts: Any) -> dict[str, Any]:
    names = {"1": [[0x409, family]], "6": [[0x411, "ミット"], [0x409, postscript]]}
    return {"names": names, "metrics": {"os2": {"selection": int(italic)}}, **parts}


def _size(name: str, value: float, low: float, high: float) -> dict[str, Any]:
    return {"axis": "opsz", "name": name, "value": value, "range": [low, high]}


VARIATION: dict[str, Any] = {
    "instances": [{}, {}, {}],
    "stat": {"values": [{"axis": "wght", "name": "Bold", "value": 700.0}, _size("Small", 8.0, 0.0, 9.5)]},
}
FACES = {
    "mitto-0": _numbers("Mitto Sans", "MittoSans"),
    "mittob-0": _numbers("Mitto Sans", "MittoSans-Bold"),
    "vary-0": _numbers("Mitto Vary", "MittoVary", variation=VARIATION),
    "vary-0-i0": _numbers("Mitto Vary", "MittoVary", instance={"coordinates": {"wght": 400.0, "opsz": 8.0}}),
    "vary-0-i1": _numbers("Mitto Vary", "MittoVary", instance={"coordinates": {"wght": 700.0, "opsz": 6.0}}),
    "vary-0-i2": _numbers("Mitto Vary", "MittoVary", instance={"coordinates": {"wght": 400.0, "opsz": 12.0}}),
}


def _listed(name: str, fonts: list[list[Any]]) -> dict[str, Any]:
    """A family as `collect` lists it, with the fonts that the rule takes."""
    found = [Font(*font[3:]) for font in fonts]
    matches = [
        [[nearest(found, Font(weight, stretch, style)) for weight in WEIGHTS] for style in range(3)]
        for stretch in range(1, 10)
    ]
    return {"name": name, "fonts": fonts, "matches": matches}


SANS = _listed(
    "Mitto Sans",
    [
        ["MittoSans", "Mitto Sans", "Regular", 300, 5, UPRIGHT, 0],
        ["MittoSans-Bold", "Mitto Sans Bold", "Bold", 700, 5, UPRIGHT, 0],
        ["MittoSans", "Mitto Sans", "Oblique", 300, 5, SLANTED, 2],
    ],
)


@pytest.mark.parametrize(
    ("wanted", "place"),
    [
        pytest.param(Font(400, 5, UPRIGHT), 0, id="the same"),
        pytest.param(Font(549, 5, UPRIGHT), 0, id="the nearer weight"),
        pytest.param(Font(551, 5, UPRIGHT), 1, id="the nearer weight above"),
        pytest.param(Font(550, 5, UPRIGHT), 1, id="of two as near the one in the weight's direction"),
        pytest.param(Font(400, 3, UPRIGHT), 2, id="a width before a weight"),
        pytest.param(Font(900, 5, ITALIC), 3, id="a slant before a weight"),
    ],
)
def test_the_nearest_font_is_taken(wanted: Font, place: int) -> None:
    fonts = [Font(400, 5, UPRIGHT), Font(700, 5, UPRIGHT), Font(700, 3, UPRIGHT), Font(700, 5, ITALIC)]

    assert nearest(fonts, wanted) == place


def test_a_family_keeps_directwrites_numbers_and_order() -> None:
    """The file of the first says another weight than DirectWrite, which reads it from the name."""
    assert families_of([SANS], WEIGHTS, FACES) == [
        ["Mitto Sans", [["mitto-0", 300, 5, 0, 0], ["mittob-0", 700, 5, 0, 0], ["mitto-0", 300, 5, 1, 2]]]
    ]


def test_a_variable_face_has_a_family_for_each_optical_size() -> None:
    small = _listed(
        "Mitto Vary Small",
        [
            ["MittoVary-Small", "Mitto Vary Small", "Regular", 400, 5, UPRIGHT, 0],
            ["MittoVary-SmallBold", "Mitto Vary Small Bold", "Bold", 700, 5, UPRIGHT, 0],
        ],
    )

    assert families_of([small], WEIGHTS, FACES) == [
        [
            "Mitto Vary Small",
            [
                ["vary-0-i0", 400, 5, 0, 0, "MittoVary-Small", "Mitto Vary Small"],
                ["vary-0-i1", 700, 5, 0, 0, "MittoVary-SmallBold", "Mitto Vary Small Bold"],
            ],
        ]
    ]


def test_a_family_that_the_machine_does_not_claim_is_left_out() -> None:
    other = _listed("Another", [["Another", "Another", "Regular", 400, 5, UPRIGHT, 0]])

    assert families_of([other], WEIGHTS, FACES) == []


def test_a_font_that_is_not_claimed_in_a_claimed_family_stops_the_writer() -> None:
    mixed = _listed("Mitto Sans", [*SANS["fonts"], ["Another", "Another", "Regular", 400, 5, UPRIGHT, 0]])

    with pytest.raises(ValueError, match="does not claim"):
        families_of([mixed], WEIGHTS, FACES)


def test_another_answer_of_directwrite_stops_the_writer() -> None:
    matches = [[list(of_style) for of_style in of_stretch] for of_stretch in SANS["matches"]]
    matches[4][0][1] = 1

    with pytest.raises(ValueError, match="another font of Mitto Sans at 400, 5 and 0"):
        families_of([{**SANS, "matches": matches}], WEIGHTS, FACES)
