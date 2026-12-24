"""Turns what `collect` gathered on a Windows machine into the data that mitto keeps of that Windows version.

Only what this module names goes into the data, whatever else the machine had or the gathered files hold:

- list.json: the Windows and Chrome versions, and the font files with their hashes and their faces.
- faces/<face>.json: a face's numbers, and those of each named instance of a variable one. `vertical` has the advances
  from top to bottom, and the glyphs that `vert` puts in others' place.
- strikes.json: the widths of the faces with bitmaps at the sizes where Chrome takes DirectWrite's GDI widths.
- emoji.json: the emoji sequences whose width does not follow from the emoji face's own ligatures.
- families.json: DirectWrite's families of those faces, by which CSS finds them.
- fallback.json: the faces that DirectWrite gives for the characters that Chrome's lists leave to it.

The data is of the families that the Machine claims, and of nothing that only one machine or one language's Windows has.
Whatever does not fit that stops the writer instead of going in.
"""

import json
from collections.abc import Container, Iterable, Mapping, Sequence, Set
from dataclasses import dataclass
from functools import cached_property
from pathlib import Path
from typing import Any, cast

from tools.fonts.cases import MATCHED_WEIGHTS, claimed_families
from tools.fonts.chrome_fallback import Characters, ChromeFallback, FallbackFamily, Lists
from tools.fonts.compact import dumps, fold_advances, fold_ranges, group_pairs
from tools.fonts.families import families_of
from tools.fonts.names import is_name

__all__ = ["Gathered", "write"]

type Json = dict[str, Any]
# A lookup's ligatures by their first glyph: the glyphs that one joins, its advance and its number.
type _Ligatures = dict[int, list[tuple[list[int], int, int]]]

US_ENGLISH = 1033

# The name table's IDs of a face's names, as DirectWrite knows them.
_NAMES = {
    "family": 1,
    "style": 2,
    "full": 4,
    "postscript": 6,
    "typographic_family": 16,
    "typographic_style": 17,
}

# The IDs of the names that the data has in the font's other languages too.
_OTHER_NAMES = {
    "other_families": 1,
    "other_full_names": 4,
    "other_postscript_names": 6,
    "other_typographic_families": 16,
}

EMOJI_FACE = "SegoeUIEmoji"
# A selector of text or emoji presentation, which HarfBuzz leaves out of a ligature's sequence.
_PRESENTATION_SELECTORS = {0xFE0E, 0xFE0F}
# The letters of flags, two of which make one.
_REGIONAL_INDICATORS = range(0x1F1E6, 0x1F200)

# Faces with a bitmap strike that Chrome measures by their design at every size, as its widths show.
_MEASURED_BY_DESIGN = frozenset({"SimSun-ExtB"})

# What the data holds of a face's `OS/2` and `post` tables.
_OS2 = (
    *("version", "weight", "width", "selection", "typo", "win", "x_height", "cap_height"),
    *("average_width", "strikeout"),
)
_POST = ("underline", "fixed_pitch")
# The features that a font's substitutions go by: those that a page can turn off or on, and the one for the rest.
_FEATURES = ("ccmp", "liga", "clig", "calt", "hwid", "twid", "qwid")
# The feature of upright vertical text, whose substitutions stand beside its advances.
_VERTICAL_FEATURE = "vert"
# The punctuation that Blink looks at together: full stops and commas, and the quotes of either side.
_ALIKE = ((0x3001, 0x3002, 0xFF0C, 0xFF0E), (0x201C, 0x2018), (0x201D, 0x2019))
_AXIS = ("tag", "min", "default", "max", "name")
_INSTANCE = ("coordinates", "subfamily", "postscript")
_AXIS_VALUE = ("format", "flags", "name", "axis", "value", "range", "linked", "values")

# The bit of OS/2's fsSelection that says a face is italic.
_ITALIC = 0x1
# The size at which Chrome's metrics are read, in CSS pixels, and how far from a whole number of units 1/64 of one is.
_METRIC_SIZE = 100.0
_HEIGHT_MARGIN = 0.05

# DirectWrite's made-up bold widens a glyph that draws something by 1/50 em, and at a size of GDI's widths by a pixel.
_BOLD_UNITS = 50
# dwrite.h's DWRITE_FONT_SIMULATIONS_BOLD.
_MADE_UP_BOLD = 1


@dataclass(frozen=True)
class Gathered:
    """The folder that `collect` wrote."""

    folder: Path

    def _read(self, name: str) -> Any:
        return json.loads((self.folder / name).read_text(encoding="utf-8"))

    @cached_property
    def files(self) -> list[Json]:
        """The font files with the faces that the Machine claims, each with those faces alone."""
        entries: list[Json] = []
        for entry in self._read("inventory.json"):
            if "error" in entry or any("error" in face or "instance_errors" in face for face in entry["faces"]):
                raise ValueError(f"{entry['file']} has a face that `collect` could not read")
            faces = [face for face in entry["faces"] if face.get("claimed", True)]
            if faces:
                entries.append({**entry, "faces": faces})
        return entries

    @cached_property
    def faces(self) -> dict[str, Json]:
        """The numbers of each claimed face, by its key, and of each named instance, by the face's and its number."""
        out: dict[str, Json] = {}
        for entry in self.files:
            for face in entry["faces"]:
                key = face["key"]
                out[key] = self._read(f"faces/{key}.json")
                for number in range(face.get("instances", 0)):
                    out[f"{key}-i{number}"] = self._read(f"faces/{key}-i{number}.json")
        return out

    @cached_property
    def unclaimed_families(self) -> set[str]:
        """The families that the machine has and the Machine does not claim, by every name, in lower case."""
        return {
            name.lower()
            for entry in self._read("inventory.json")
            for face in entry["faces"]
            if not face.get("claimed", True)
            for name_id in ("1", "16")
            for _, name in face["names"].get(name_id, [])
        }

    @property
    def windows(self) -> Json:
        return cast(Json, self._read("system.json")["windows"])

    @property
    def strikes(self) -> dict[str, Json]:
        return cast("dict[str, Json]", self._read("gdi.json"))

    @property
    def families(self) -> list[Json]:
        return cast("list[Json]", self._read("families.json"))

    def chrome(self, name: str, scale: float = 1) -> Json:
        """One of Chrome's sections at a device scale factor."""
        return cast(Json, self._read(f"chrome/{name}-{scale:g}.json"))


def english_name(numbers: Mapping[str, Any], name_id: int) -> str | None:
    found = [name for language, name in numbers["names"].get(str(name_id), []) if language == US_ENGLISH]
    if len(found) > 1 or not all(name.isascii() for name in found):
        raise ValueError(f"name {name_id} of a face is not one plain name in US English")
    return found[0] if found else None


def other_names(numbers: Mapping[str, Any], name_id: int) -> list[str]:
    """A face's names of `name_id` in every other language that its font has, without the languages.

    CSS finds a family by each of them alike, and `local()` a font.
    """
    texts: list[tuple[int, str]] = [(language, text) for language, text in numbers["names"].get(str(name_id), [])]
    if refused := [name_id for _, text in texts if not is_name(text)]:
        raise ValueError(f"a text of name {refused[0]} is no name")
    return sorted({text for _, text in texts} - {text for language, text in texts if language == US_ENGLISH})


def _check_names(measured: Mapping[str, Any]) -> None:
    """Raises unless text is as wide by a name in another language as by the English one, in CSS and in `local()`."""
    if measured["widths"] != measured["english_widths"]:
        raise ValueError("Chrome takes another family by a name in another language")
    if None in measured["local_widths"] or measured["local_widths"] != measured["local_english_widths"]:
        raise ValueError("Chrome finds no font, or another one, by a full or PostScript name in another language")


def write(source: Path, out: Path, chromium: Path) -> list[str]:
    """Writes the data of the folder `source` into `out`, with Chrome's lists from the checkout `chromium`.

    Gives a line for each kind of thing that it leaves out or cannot tell, with how many there are.
    """
    gathered = Gathered(source)
    lists, characters = Lists.read(chromium), Characters.read(chromium)
    fallback, unanswered = directwrite_fallback(gathered, lists, characters)
    families, other_fonts = families_of(gathered.families, MATCHED_WEIGHTS, gathered.faces)
    sequences, narrow_sequences = emoji(gathered.chrome("emoji"), gathered.faces)
    documents = {
        "list.json": file_list(gathered),
        "strikes.json": strikes(
            gathered.strikes,
            gathered.faces,
            blank_when_missing(gathered.chrome("missing"), families, gathered.strikes),
        ),
        "emoji.json": sequences,
        "families.json": {"families": families},
        "fallback.json": {"characters": fold_fallback(fallback)},
    }
    _check_names(gathered.chrome("other-names"))
    measured = gathered.chrome("metrics")
    claimed = claimed_families(gathered.windows)
    documents |= {
        f"faces/{key}.json": face(numbers, missing_heights(numbers, measured), claimed)
        for key, numbers in gathered.faces.items()
    }
    (out / "faces").mkdir(parents=True, exist_ok=True)
    for old in (out / "faces").glob("*.json"):
        old.unlink()
    for name, document in documents.items():
        (out / name).write_text(dumps(document), encoding="utf-8", newline="\n")
    left_out = {
        "characters have no fallback, as their font is not one that the Machine claims": unanswered,
        "fonts of the Machine's families are not Windows' own": other_fonts,
        "emoji sequences may be one glyph or several, and are taken for one": narrow_sequences,
    }
    return [f"{len(found)} {what}" for what, found in left_out.items() if found]


def file_list(gathered: Gathered) -> Json:
    return {
        "windows": {"release": gathered.windows["DisplayVersion"], "build": int(gathered.windows["CurrentBuild"])},
        "chrome": gathered.chrome("browser")["product"].removeprefix("Chrome/"),
        "files": [
            {
                "file": entry["file"],
                "size": entry["size"],
                "sha256": entry["sha256"],
                "faces": [face["key"] for face in entry["faces"]],
            }
            for entry in gathered.files
        ],
    }


def missing_heights(numbers: Mapping[str, Any], measured: Mapping[str, Any]) -> Json:
    """The x-height and the cap height of a face whose `OS/2` table does not say them, in the font's units.

    DirectWrite then works them out from the glyphs, and Chrome shows them as `1ex` and `1cap`.
    """
    names = ("x_height", "cap_height")
    os2 = numbers["metrics"]["os2"]
    if os2 is not None and all(os2[name] for name in names):
        return {}
    italic = os2 is not None and os2["selection"] & _ITALIC
    case = [english_name(numbers, _NAMES["family"]), _METRIC_SIZE, 400, "italic" if italic else "normal"]
    if case not in measured["cases"]:
        raise ValueError(f"Chrome did not measure the heights of {case[0]}, whose table has none")
    found = measured["metrics"][measured["cases"].index(case)]
    heights: Json = {}
    for name, unit in zip(names, ("ex", "cap"), strict=True):
        # The page measures a hundred of each.
        height = found[unit] / 100 / _METRIC_SIZE * numbers["metrics"]["units_per_em"]
        if abs(height - round(height)) > _HEIGHT_MARGIN:
            raise ValueError(f"1{unit} of {case[0]} is no whole number of the font's units")
        heights[name] = round(height)
    return heights


def _only(numbers: Mapping[str, Any], names: Iterable[str]) -> Json:
    return {name: numbers[name] for name in names if name in numbers}


def _metrics(numbers: Mapping[str, Any], heights: Mapping[str, Any]) -> Json:
    os2, post = numbers["os2"], numbers["post"]
    return {
        **_only(numbers, ("units_per_em", "box", "mac_style", "hhea")),
        "os2": None if os2 is None else {**_only(os2, _OS2), **heights},
        "post": None if post is None else _only(post, _POST),
    }


def _variation(numbers: Mapping[str, Any]) -> Json:
    stat = numbers["stat"]
    return {
        "axes": [_only(axis, _AXIS) for axis in numbers["axes"]],
        "instances": [_only(instance, _INSTANCE) for instance in numbers["instances"]],
        "stat": None
        if stat is None
        else {
            "axes": stat["axes"],
            "values": [_only(value, _AXIS_VALUE) for value in stat["values"]],
            "elided": stat["elided"],
        },
    }


def _substitutions(numbers: Mapping[str, Any]) -> dict[str, Json]:
    """What the data holds of a font's own substitutions."""
    out: dict[str, Json] = {}
    for name in ("ligatures", "swaps"):
        if part := numbers[name]:
            if any(isinstance(features, list) for features in part["scripts"].values()):
                raise ValueError("substitutions without their features: `collect` again, in a new folder")
            scripts = {script: _only(features, _FEATURES) for script, features in part["scripts"].items()}
            out[name] = {"scripts": scripts, "lookups": dict(part["lookups"])}
    if "ligatures" in out:
        lookups = out["ligatures"]["lookups"]
        lookups |= {index: _only(lookup, ("ignore_marks", "sequences")) for index, lookup in lookups.items()}
    return out


def face(numbers: Mapping[str, Any], heights: Mapping[str, Any], claimed: Set[str]) -> Json:
    """A face's numbers, or an instance's, whose names are the face's, with the `heights` that its table lacks.

    Raises ValueError for a face of none of the families `claimed`.
    """
    out: Json = {}
    instance = numbers.get("instance")
    if instance is None:
        names = {name: english_name(numbers, name_id) for name, name_id in _NAMES.items()}
        if claimed.isdisjoint((names["family"], names["typographic_family"])):
            raise ValueError("a face of a family that the Machine does not claim")
        out["names"] = {name: text for name, text in names.items() if text is not None}
        others = {name: other_names(numbers, name_id) for name, name_id in _OTHER_NAMES.items()}
        out["names"] |= {name: texts for name, texts in others.items() if texts}
        out["revision"] = round(numbers["revision"], 3)
        if numbers["variation"] is not None:
            out["variation"] = _variation(numbers["variation"])
    else:
        out["coordinates"] = instance["coordinates"]
    out["metrics"] = _metrics(numbers["metrics"], heights)
    if numbers["symbol"]:
        out["symbol"] = True
    if numbers["bitmaps"] and numbers["bitmaps"]["strikes"]:
        out["bitmaps"] = True
    out["advances"] = fold_advances(numbers["advances"])
    out["missing"] = numbers["missing"]
    if numbers["marks"] is not None:
        out["marks"] = _folded(numbers["marks"])
    sections = {
        "kerning": kerning(numbers["kerning"]),
        **_substitutions(numbers),
        "trim": _trim(numbers["trim"]),
        "vertical_trim": _vertical_trim(numbers["vertical_trim"]),
        "vertical": _vertical(numbers["vertical"]),
    }
    return out | {name: section for name, section in sections.items() if section}


def _folded(ranges: Iterable[Sequence[int]]) -> list[Any]:
    return [first if first == last else [first, last] for first, last in ranges]


def kerning(numbers: Mapping[str, Any] | None) -> Json | None:
    """A face's kerning: GPOS's lookups by script, and `table`, the `kern` table's, for a script that has no lookups."""
    if numbers is None:
        return None
    of_gpos = numbers["source"] == "GPOS"
    lookups: Json = {}
    for index, lookup in numbers["lookups"].items() if of_gpos else ():
        pairs = group_pairs(lookup["subtables"])
        if pairs is not None:
            lookups[index] = {"flag": lookup["flag"], **pairs}
    out: Json = {}
    if of_gpos:
        out["scripts"] = {
            tag: None if used is None else [index for index in used if str(index) in lookups]
            for tag, used in numbers["scripts"].items()
        }
        out["lookups"] = lookups
    tables = numbers.get("kern_table", []) if of_gpos else numbers["subtables"]
    groups = [group_pairs([{"format": 1, "pairs": table["pairs"]}]) for table in tables]
    if any(groups):
        out["table"] = [group for group in groups if group is not None]
    return out if lookups or any(groups) else None


def _trim(numbers: Mapping[str, Any] | None) -> Json | None:
    """What Blink trims of full-width punctuation: where its ink is, and by how much `halt` narrows each character."""
    if numbers is None:
        return None
    if numbers["contextual"]:
        raise ValueError("a face trims punctuation by what is beside it, for which a Page has no rule")
    changes: dict[int, list[int]] = {}
    for character, change in numbers["half_widths"]:
        changes.setdefault(change, []).append(character)
    return {
        "contextual": numbers["contextual"],
        "ink": sorted([character, where] for character, _advance, where in numbers["characters"]),
        "half_widths": [[change, fold_ranges(characters)] for change, characters in sorted(changes.items())],
    }


def _vertical_trim(numbers: Mapping[str, Any] | None) -> Json | None:
    """The same of upright vertical text, by `vhal`, for which Blink looks at the punctuation as one script has it."""
    if numbers is None:
        return None
    if not numbers["alike"]:
        raise ValueError("a face's upright punctuation differs from script to script")
    advances = {character: advance for character, advance, _where in numbers["characters"]}
    if any(len({advances[character] for character in group}) > 1 for group in _ALIKE):
        raise ValueError("a face's upright punctuation of one kind has several advances")
    return _trim(numbers)


def _vertical(numbers: Mapping[str, Any] | None) -> Json | None:
    if numbers is None:
        return None
    out: Json = {
        "ascent": numbers["ascent"],
        "descent": numbers["descent"],
        "line_gap": numbers["line_gap"],
        "advances": fold_advances(numbers["advances"]),
    }
    if swaps := numbers["swaps"]:
        advances = by_character(numbers["advances"])
        for row in (row for rows in swaps["lookups"].values() for row in rows):
            _character, advance, glyph = row
            # A glyph has one advance, whatever it stands for.
            if advances.setdefault(glyph, advance) != advance:
                raise ValueError("a glyph of upright text has two advances")
        scripts = {script: _only(features, (_VERTICAL_FEATURE,)) for script, features in swaps["scripts"].items()}
        out["swaps"] = {"scripts": scripts, "lookups": dict(swaps["lookups"])}
    return out


def by_character(runs: Iterable[tuple[int, Sequence[int]]]) -> dict[int, int]:
    return {first + index: value for first, values in runs for index, value in enumerate(values)}


def _runs(values: Mapping[int, int]) -> list[tuple[int, list[int]]]:
    out: list[tuple[int, list[int]]] = []
    for character in sorted(values):
        if out and out[-1][0] + len(out[-1][1]) == character:
            out[-1][1].append(values[character])
        else:
            out.append((character, [values[character]]))
    return out


def blank_when_missing(
    measured: Mapping[str, Any], families: Iterable[Sequence[Any]], keys: Container[str]
) -> set[str]:
    """The faces of `keys`, which have bitmaps, whose missing glyph a made-up bold leaves as wide as it is in Chrome,
    so that it draws nothing."""
    cases = zip(measured["cases"], measured["widths"], strict=True)
    widths = {(family, weight): width for (family, weight, _), width in cases}
    return {
        key
        for name, fonts in families
        for key, weight, _, _, simulations, *_ in fonts
        if key in keys and simulations == _MADE_UP_BOLD and widths[name, 400] == widths[name, weight]
    }


def strikes(
    measured: Mapping[str, Mapping[str, Any]], faces: Mapping[str, Json], blank_missing: Container[str] = ()
) -> Json:
    """By face, the sizes at which Chrome takes GDI's widths, and the widths there that rounding does not give.

    A character that `widths` does not hold at a size is its design advance at that size wide, rounded to whole pixels.
    `blank` are the characters that a made-up bold leaves as wide as they are away from those sizes, where it makes any
    other 1/50 em wider in these faces, and in no others. `blank_missing` says that of the missing glyph.
    """
    out: Json = {}
    for key, strike in measured.items():
        numbers = faces[key]
        by_design = english_name(numbers, _NAMES["postscript"]) in _MEASURED_BY_DESIGN
        units_per_em: int = numbers["metrics"]["units_per_em"]
        advances = by_character(numbers["advances"])
        if strike["uneven"]:
            raise ValueError(f"{key}: DirectWrite gave a width that is no whole number of pixels")
        widths: Json = {}
        for size, runs in strike["widths"].items():
            found = by_character(runs)
            bold = by_character(strike["bold_widths"][size])
            if bold != {c: width + (1 if advances[c] else 0) for c, width in found.items()}:
                raise ValueError(f"{key} at {size}: a made-up bold is not a pixel wider")
            plain = {c: (2 * advances[c] * int(size) + units_per_em) // (2 * units_per_em) for c in found}
            unlike = {c: width for c, width in found.items() if width != plain[c]}
            if unlike and not by_design:
                widths[size] = fold_advances(_runs(unlike))
        wider = round(units_per_em / _BOLD_UNITS)
        if not strike["bold_design"].keys() <= {"0", str(wider)}:
            raise ValueError(f"{key}: a made-up bold is not 1/{_BOLD_UNITS} em wider")
        out[key] = {
            "sizes": [] if by_design else strike["sizes"],
            "blank": _folded(strike["bold_design"].get("0", [])),
            "widths": widths,
        }
        if key in blank_missing:
            out[key]["blank_missing"] = True
    return out


def _by_first_glyph(sequences: Iterable[tuple[list[int], int, int]]) -> _Ligatures:
    out: _Ligatures = {}
    for glyphs, advance, number in sequences:
        out.setdefault(glyphs[0], []).append((glyphs, advance, number))
    return out


def _widths_with(lookups: Iterable[_Ligatures], text: Iterable[int], advances: Mapping[int, int]) -> list[int]:
    """How wide each glyph of a text is after each lookup's ligatures, of which the first that fits is taken. Glyphs
    without a width are left out."""
    glyphs = list(text)
    widths = [advances[character] for character in glyphs]
    for ligatures in lookups:
        at = 0
        while at < len(glyphs):
            for joined, advance, number in ligatures.get(glyphs[at], ()):
                end = at + len(joined)
                if glyphs[at:end] == joined:
                    glyphs[at:end], widths[at:end] = [number], [advance]
                    break
            at += 1
    return [width for width in widths if width]


def emoji(measured: Mapping[str, Any], faces: Mapping[str, Json]) -> tuple[Json, list[str]]:
    """The emoji sequences that the emoji face draws otherwise than by its own ligatures, with Chrome's widths of them.

    The face puts most of these together in steps, by glyphs that no character and no ligature of its own stands for.
    A sequence that it draws as several of its glyphs, such as a flag as two letters, is none of them. Only widths tell:
    one that is as wide as several glyphs is those glyphs if it is wider than any single one, or a flag. Any other may
    be one glyph that is as wide by chance, so it keeps its width, and the list has it.
    """
    key = next(key for key, numbers in faces.items() if english_name(numbers, _NAMES["postscript"]) == EMOJI_FACE)
    numbers = faces[key]
    if measured["size"] != numbers["metrics"]["units_per_em"]:
        raise ValueError("Chrome measured the emoji at another size than one em")
    advances = by_character(numbers["advances"])
    lookups: list[Json] = list(_substitutions(numbers).get("ligatures", {"lookups": {}})["lookups"].values())
    ligatures = [_by_first_glyph(lookup["sequences"]) for lookup in lookups]
    widest = max(*advances.values(), *(advance for lookup in lookups for _, advance, _ in lookup["sequences"]))
    sequences: list[list[str | int]] = []
    unclear: list[str] = []
    for text, width, used in zip(measured["sequences"], measured["emoji"], measured["fonts"], strict=True):
        if [postscript for _, postscript, _ in used] != [EMOJI_FACE]:
            continue
        drawn = [ord(c) for c in text if ord(c) not in _PRESENTATION_SELECTORS]
        if not advances.keys() >= set(drawn):
            # No ligature is of a character that the face lacks, such as the tags of a flag, which then show nothing.
            if sum(advances.get(character, 0) for character in drawn) != width:
                raise ValueError(f"the emoji {text!a} has a character that the face lacks, and another width")
            continue
        widths = _widths_with(ligatures, drawn, advances)
        is_flag = len(drawn) == 2 and all(character in _REGIONAL_INDICATORS for character in drawn)
        is_unclear = sum(widths) == width and len(widths) > 1 and width <= widest and not is_flag
        if is_unclear:
            unclear.append(text)
        if is_unclear or sum(widths) != width:
            sequences.append([" ".join(f"{ord(c):04X}" for c in text), width])
    return {"face": key, "sequences": sequences}, unclear


def directwrite_fallback(gathered: Gathered, lists: Lists, characters: Characters) -> tuple[dict[int, str], list[int]]:
    """The characters that Chrome's lists leave to DirectWrite, with the PostScript name of its face, and those without
    an answer, since DirectWrite gave a face that the Machine does not claim.

    Stops where Chrome took another face than its lists say, as the rule in chrome_fallback.py has to be right then
    before a Page can follow it.
    """
    families, known = regular_faces(gathered.faces.values()), _postscript_names(gathered.faces.values())
    claimed = ChromeFallback(lists, characters, families)
    # The machine's other families can only come before one that the Machine claims.
    others = {name: FallbackFamily("", frozenset[int]()) for name in gathered.unclaimed_families}
    here = ChromeFallback(lists, characters, others | families)
    measured = gathered.chrome("fallback")
    covered = {family.postscript: family.characters for family in families.values()}
    answers: dict[int, str] = {}
    unanswered: list[int] = []
    for code_point, used in zip(measured["code_points"], measured["fonts"], strict=True):
        postscript: str = used[0][1]
        if claimed.face(code_point) is not None:
            if postscript in known and here.face(code_point) != postscript:
                raise ValueError(f"Chrome draws U+{code_point:04X} in {postscript}, against its lists")
        elif postscript not in known:
            unanswered.append(code_point)
        elif code_point in covered[postscript]:  # Chrome names its default font for a character that no font has.
            answers[code_point] = postscript
    return answers, unanswered


def fold_fallback(faces: Mapping[int, str]) -> list[list[int | str]]:
    """Characters and their faces as [first, last, face], for a run of characters that one face draws."""
    rows: list[tuple[int, int, str]] = []
    for code_point in sorted(faces):
        if rows and rows[-1][1:] == (code_point - 1, faces[code_point]):
            rows[-1] = (rows[-1][0], code_point, faces[code_point])
        else:
            rows.append((code_point, code_point, faces[code_point]))
    return [[*row] for row in rows]


def _postscript_names(faces: Iterable[Json]) -> set[str]:
    return {name for numbers in faces if (name := english_name(numbers, _NAMES["postscript"])) is not None}


def regular_faces(faces: Iterable[Json]) -> dict[str, FallbackFamily]:
    """Each family's face of the weight nearest to 400, upright, by the family's names in lower case."""
    out: dict[str, FallbackFamily] = {}
    nearest: dict[str, int] = {}
    for numbers in faces:
        os2 = numbers["metrics"]["os2"]
        if "instance" in numbers or os2["selection"] & 1:
            continue
        postscript = english_name(numbers, _NAMES["postscript"])
        assert postscript is not None
        distance = abs(os2["weight"] - 400)
        for name_id in (_NAMES["family"], _NAMES["typographic_family"]):
            name = (english_name(numbers, name_id) or "").lower()
            if name and distance < nearest.get(name, 1000):
                nearest[name] = distance
                out[name] = FallbackFamily(postscript, by_character(numbers["advances"]).keys())
    return out
