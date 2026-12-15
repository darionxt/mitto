"""The Machine's font families as DirectWrite has them, and which font of a family it takes.

Chrome asks DirectWrite for a family by name and for the font of it that fits a weight, a stretch and a style best.
DirectWrite's families are its own: see directwrite.py. `collect` lists them with the fonts that DirectWrite takes for
many weights, stretches and styles, and the writer keeps the list only if `nearest`, the rule that a Page follows,
gives the same fonts.
"""

from collections.abc import Iterable, Mapping, Sequence
from dataclasses import dataclass
from typing import Any

__all__ = ["Font", "families_of", "nearest"]

type Json = Mapping[str, Any]

# dwrite.h's DWRITE_FONT_STYLE and the DWRITE_FONT_STRETCH that `wdth`'s numbers stand for.
_ITALIC = 2
_NORMAL_STRETCH = 5
_STRETCH_OF_WIDTH = {50.0: 1, 62.5: 2, 75.0: 3, 87.5: 4, 100.0: 5, 112.5: 6, 125.0: 7, 150.0: 8, 200.0: 9}

# The bit of OS/2's fsSelection that says a face is italic.
_IS_ITALIC = 0x1


@dataclass(frozen=True)
class Font:
    """A font of a family: its numbers as DirectWrite has them, which are not always those of its file."""

    weight: int
    stretch: int
    style: int
    # dwrite.h's DWRITE_FONT_SIMULATIONS: 1 for a made-up bold and 2 for a made-up slant.
    simulations: int = 0

    def _place(self) -> tuple[float, int, int]:
        """Where the font stands among others, as the fonts' distance to each other weighs the three numbers."""
        return (self.weight - 400) / 100 * 5, (self.stretch - _NORMAL_STRETCH) * 11, self.style * 7

    def distance(self, other: "Font") -> tuple[float, float]:
        """How far `other` is, and of two that are as far, how little it lies in the same direction from Regular."""
        here, there = self._place(), other._place()
        return (
            sum((a - b) ** 2 for a, b in zip(here, there, strict=True)),
            -sum(a * b for a, b in zip(here, there, strict=True)),
        )


def nearest(fonts: Sequence[Font], wanted: Font) -> int:
    """The place of the font that DirectWrite takes for `wanted`: the nearest, and the first of two that are as near."""
    return min(range(len(fonts)), key=lambda place: wanted.distance(fonts[place]))


def families_of(listed: Iterable[Json], weights: Sequence[int], faces: Mapping[str, Json]) -> list[list[Any]]:
    """The families of `listed`, DirectWrite's, that have a claimed face, by their names.

    Each is [name, fonts], and a font is [face, weight, stretch, style, simulations], with its PostScript name and its
    full name after them if it is a variable face's, which has no such names in its file.
    """
    static = {_name(numbers, 6): key for key, numbers in faces.items() if "instance" not in numbers}
    variable = {key: numbers for key, numbers in faces.items() if numbers.get("variation")}
    out: list[list[Any]] = []
    for family in listed:
        name: str = family["name"]
        rows: list[list[Any]] = []
        for postscript, full, _, *numbers in family["fonts"]:
            font = Font(*numbers)
            key = _instance_of(name, font, faces, variable)
            if key is not None:
                rows.append([key, *numbers, postscript, full])
            elif postscript in static:
                rows.append([static[postscript], *numbers])
        if not rows:
            continue
        if len(rows) != len(family["fonts"]):
            raise ValueError(f"{name} has a font that the Machine does not claim")
        _check(name, [Font(*row[1:5]) for row in rows], family["matches"], weights)
        out.append([name, rows])
    return sorted(out)


def _check(name: str, fonts: Sequence[Font], matches: Sequence[Any], weights: Sequence[int]) -> None:
    """Raises unless `nearest` gives DirectWrite's own answers, which are by stretch from 1, style and weight."""
    for stretch, of_stretch in enumerate(matches, 1):
        for style, of_style in enumerate(of_stretch):
            for weight, place in zip(weights, of_style, strict=True):
                if place != nearest(fonts, Font(weight, stretch, style)):
                    raise ValueError(f"DirectWrite takes another font of {name} at {weight}, {stretch} and {style}")


def _instance_of(family: str, font: Font, faces: Mapping[str, Json], variable: Mapping[str, Json]) -> str | None:
    """The named instance that a font of a variable face is: `family` is its face's, with its optical size's name."""
    for key, numbers in variable.items():
        whole = _name(numbers, 16) or _name(numbers, 1)
        italic = bool(numbers["metrics"]["os2"]["selection"] & _IS_ITALIC)
        if whole is None or not family.startswith(whole) or italic != (font.style == _ITALIC):
            continue
        for number in range(len(numbers["variation"]["instances"])):
            instance = f"{key}-i{number}"
            at: Json = faces[instance]["instance"]["coordinates"]
            if (
                family == whole + _name_of_size(numbers["variation"], at)
                and font.weight == at.get("wght", font.weight)
                and font.stretch == _STRETCH_OF_WIDTH[at.get("wdth", 100.0)]
            ):
                return instance
    return None


def _name_of_size(variation: Json, at: Json) -> str:
    """What DirectWrite puts after a family's name for an optical size: the name that STAT gives it."""
    if "opsz" not in at:
        return ""
    for value in variation["stat"]["values"]:
        if value.get("axis") == "opsz":
            low, high = value.get("range", (value["value"], value["value"]))
            if value["value"] == at["opsz"] or low <= at["opsz"] < high:
                return f" {value['name']}"
    return ""


def _name(numbers: Json, name_id: int) -> str | None:
    return next((text for language, text in numbers["names"].get(str(name_id), []) if language == 0x409), None)
