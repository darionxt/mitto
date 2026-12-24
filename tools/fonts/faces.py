# Copyright 2023 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.
#
# Copyright © 1998-2004  David Turner and Werner Lemberg
# Copyright © 2006  Behdad Esfahbod
# Copyright © 2007,2008,2009  Red Hat, Inc.
# Copyright © 2012,2013  Google, Inc.
#
#  This is part of HarfBuzz, a text shaping library.
# Copyright © 2009,2010  Red Hat, Inc.
# Copyright © 2010,2011,2012  Google, Inc.
#
# Permission is hereby granted, without written agreement and without
# license or royalty fees, to use, copy, modify, and distribute this
# software and its documentation for any purpose, provided that the
# above copyright notice and the following two paragraphs appear in
# all copies of this software.
#
# IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE TO ANY PARTY FOR
# DIRECT, INDIRECT, SPECIAL, INCIDENTAL, OR CONSEQUENTIAL DAMAGES
# ARISING OUT OF THE USE OF THIS SOFTWARE AND ITS DOCUMENTATION, EVEN
# IF THE COPYRIGHT HOLDER HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH
# DAMAGE.
#
# THE COPYRIGHT HOLDER SPECIFICALLY DISCLAIMS ANY WARRANTIES, INCLUDING,
# BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND
# FITNESS FOR A PARTICULAR PURPOSE.  THE SOFTWARE PROVIDED HEREUNDER IS
# ON AN "AS IS" BASIS, AND THE COPYRIGHT HOLDER HAS NO OBLIGATION TO
# PROVIDE MAINTENANCE, SUPPORT, UPDATES, ENHANCEMENTS, OR MODIFICATIONS.
#
# fontTools has no types; its objects are read here and turned into numbers at once.
# pyright: basic, reportMissingImports=false, reportMissingModuleSource=false, reportAttributeAccessIssue=false
# pyright: reportOptionalSubscript=false
"""Reads the numbers of a face of a font file with fontTools, as D needs them, and nothing else.

What comes out is names, a version, a hash and numbers, keyed by character, never by glyph: the face's names, its
metrics, which characters it covers and their advances, its kerning pairs, its ligatures of characters, its vertical
advances, its bitmap strikes and its gasp ranges. Outlines, hints, bitmaps and any table's bytes stay where they are.
A glyph that no character has and that the shaper puts in characters' place, such as Calibri's "tt", has a number of
mitto's own from `FIRST_DRAWN_GLYPH` up, by which the kerning around it is kept. Those that only `vert` or a feature of
narrower glyphs puts there are numbered after the others, and nothing but these features' own numbers names them.
The name table is read only through `NameGuard`, which refuses every name but the face's names.

Which lookups and pairs count follows HarfBuzz, which shapes in Chrome: kerning from GPOS's `kern` feature for the
scripts that have one, and from the `kern` table for the others; ligatures from the features HarfBuzz turns on by
default.
"""

# Upstream: third_party/blink/renderer/platform/fonts/shaping/han_kerning.cc
# Upstream: third_party/harfbuzz/src/src/hb-ot-layout.cc
# Upstream: third_party/harfbuzz/src/src/hb-ot-shape.cc

import hashlib
import itertools
from collections.abc import Container, Iterable, Mapping
from pathlib import Path
from typing import Any

from fontTools.ttLib import TTCollection, TTFont

from tools.fonts.names import is_name

# The face's names: family, subfamily, full name, PostScript name, typographic family and subfamily. Nothing else of
# the name table leaves the machine: no copyright, trademark, licence, designer, vendor or description. A variable
# face's style names, of IDs from 256 up, leave it too: see `style_name_ids`.
FACE_NAME_IDS = frozenset({1, 2, 4, 6, 16, 17})
_FIRST_FONT_NAME_ID = 256
_WINDOWS_PLATFORM = 3

# GSUB features that HarfBuzz applies by default in horizontal text and that can join two characters into one glyph.
LIGATURE_FEATURES = ("ccmp", "rlig", "liga", "clig")
KERNING_FEATURE = "kern"
# The features whose lookups HarfBuzz applies to horizontal text of every script.
DEFAULT_SUBSTITUTIONS = ("ccmp", "locl", "rlig", "calt", "clig", "liga", "rclt")
# The features of those that a page can turn off, by `font-variant-ligatures` or `letter-spacing`. HarfBuzz keeps `clig`
# on in Khmer. `ccmp` stands for all that stay on.
_CAN_BE_OFF = ("liga", "clig", "calt")
_STAYS_ON = "ccmp"
DEFAULT_POSITIONING = ("abvm", "blwm", "curs", "dist", "kern", "mark", "mkmk")
# The features of narrower glyphs, which only `text-combine-upright` and `font-variant-east-asian` turn on.
WIDTH_FEATURES = ("hwid", "twid", "qwid")
# What HarfBuzz applies to upright vertical text: the first by itself, and of the default features only the others.
VERTICAL_FEATURE = "vert"
_VERTICAL_SUBSTITUTIONS = ("ccmp", "locl", "rlig")

# The scripts whose lookups HarfBuzz takes for a script that the table has not, in order.
_LAST_SCRIPTS = ("DFLT", "dflt", "latn")
# HanKerning's characters, in the order it shapes them: full stops and commas, colons, quotes.
TRIM_CHARACTERS = (0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF1A, 0xFF1B, 0x201C, 0x2018, 0x201D, 0x2019)

# Above the last character.
FIRST_DRAWN_GLYPH = 0x110000

_IGNORE_MARKS = 0x8
_SINGLE_POSITIONING = 1
_PAIR_POSITIONING = 2
_EXTENSION_POSITIONING = 9
_LIGATURE_SUBSTITUTION = 4
# Lookups that the numbers do not hold: those that act by the glyphs around, or by reverse chaining, and those that
# put several glyphs in one's place or choose among alternates.
_UNHELD_POSITIONING = frozenset({7, 8})
_UNHELD_SUBSTITUTION = frozenset({2, 3, 5, 6, 8})
_SINGLE_SUBSTITUTION = 1
_EXTENSION_SUBSTITUTION = 7
_MARK_CLASS = 3
_TRUETYPE_MAXP_VERSION = 0x00010000


class NameGuard:
    """Gives the text of a face's names, and refuses every other name ID.

    Besides `FACE_NAME_IDS`, a face's names are the IDs from 256 up that its fvar's named instances and its STAT table
    point to, from which DirectWrite builds a variable face's families and faces: style names such as "Semibold" or
    "Display", and its instances' PostScript names. A record whose text no name has is refused too, and kept in
    `refused` by its ID and language, for the face's numbers to say.
    """

    def __init__(self, font: TTFont) -> None:
        self._table = font.get("name")
        self.allowed = FACE_NAME_IDS | {i for i in style_name_ids(font) if i >= _FIRST_FONT_NAME_ID}
        self.refused: set[tuple[int, int]] = set()

    def text(self, name_id: int) -> list[list[int | str]]:
        """Each Windows record of `name_id` as [language ID, text], in the table's order, without repeats."""
        if name_id not in self.allowed:
            raise ValueError(f"name ID {name_id} is not a name of the face, and may not leave the machine")
        if self._table is None:
            return []
        out: list[list[int | str]] = []
        for record in self._table.names:
            if record.nameID != name_id or record.platformID != _WINDOWS_PLATFORM:
                continue
            text = record.toUnicode()
            if not is_name(text):
                self.refused.add((name_id, record.langID))
                continue
            entry: list[int | str] = [record.langID, text]
            if entry not in out:
                out.append(entry)
        return out

    def all(self) -> dict[str, list[list[int | str]]]:
        """Every allowed name that the face has, keyed by its ID as a string."""
        out: dict[str, list[list[int | str]]] = {}
        for name_id in sorted(self.allowed):
            records = self.text(name_id)
            if records:
                out[str(name_id)] = records
        return out

    def english(self, name_id: int) -> str | None:
        """The US English text of `name_id`, or the first Windows record's."""
        records = self.text(name_id)
        for language, text in records:
            if language == 0x409:
                return str(text)
        return str(records[0][1]) if records else None


def style_name_ids(font: TTFont) -> set[int]:
    """The name IDs that fvar's named instances and STAT's design axes, axis values and elided name point to."""
    ids: set[int] = set()
    if "fvar" in font:
        for instance in font["fvar"].instances:
            ids.add(instance.subfamilyNameID)
            if instance.postscriptNameID not in (None, 0xFFFF):
                ids.add(instance.postscriptNameID)
    if "STAT" in font:
        table = font["STAT"].table
        if table.DesignAxisRecord:
            for axis in table.DesignAxisRecord.Axis:
                ids.add(axis.AxisNameID)
        if table.AxisValueArray:
            for value in table.AxisValueArray.AxisValue:
                ids.add(value.ValueNameID)
        if getattr(table, "ElidedFallbackNameID", None) is not None:
            ids.add(table.ElidedFallbackNameID)
    return ids


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as file:
        for block in iter(lambda: file.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def open_faces(path: Path) -> list[TTFont]:
    """Each face of a font file or collection, read lazily."""
    if path.suffix.lower() in (".ttc", ".otc"):
        return list(TTCollection(str(path), lazy=True).fonts)
    return [TTFont(str(path), lazy=True)]


def runs(values: Mapping[int, int]) -> list[list[Any]]:
    """Values of code points as [first code point, [value, ...]] for each run of consecutive code points."""
    out: list[list[Any]] = []
    for code_point in sorted(values):
        if out and out[-1][0] + len(out[-1][1]) == code_point:
            out[-1][1].append(values[code_point])
        else:
            out.append([code_point, [values[code_point]]])
    return out


def ranges(code_points: Iterable[int]) -> list[list[int]]:
    """Code points as [first, last] ranges."""
    out: list[list[int]] = []
    for code_point in sorted(set(code_points)):
        if out and out[-1][1] + 1 == code_point:
            out[-1][1] = code_point
        else:
            out.append([code_point, code_point])
    return out


def characters_and_glyphs(path: Path, index: int) -> tuple[list[int], list[int]]:
    """A face's characters, and the index of each one's glyph, by which GDI measures."""
    font = open_faces(path)[index]
    face = Face(font)
    characters = sorted(face.cmap)
    return characters, [font.getGlyphID(face.cmap[c]) for c in characters]


class Face:
    """One face, with its characters mapped to its glyphs, from which every number below is read by character."""

    def __init__(self, font: TTFont) -> None:
        self.font = font
        self.symbol = False
        cmap = font.getBestCmap()
        if not cmap and "cmap" in font:
            # A symbol font's only map is Windows' symbol encoding, at U+F020 to U+F0FF. HarfBuzz also maps U+0020 to
            # U+00FF there, which a Page does from `symbol`.
            subtable = font["cmap"].getcmap(_WINDOWS_PLATFORM, 0)
            if subtable is not None:
                cmap = dict(subtable.cmap)
                self.symbol = True
        self.cmap: dict[int, str] = dict(cmap or {})
        self.characters_of: dict[str, list[int]] = {}
        for code_point, glyph in sorted(self.cmap.items()):
            self.characters_of.setdefault(glyph, []).append(code_point)
        drawn = {glyph for glyph in _drawn_in_place(font) if glyph not in self.characters_of}
        for number, glyph in enumerate(sorted(drawn, key=font.getGlyphID), FIRST_DRAWN_GLYPH):
            self.characters_of[glyph] = [number]
        # The glyphs that only `vert` or a feature of narrower glyphs draws.
        later = _drawn_when_asked(font) - self.characters_of.keys()
        self._drawn_later = {
            glyph: number
            for number, glyph in enumerate(sorted(later, key=font.getGlyphID), FIRST_DRAWN_GLYPH + len(drawn))
        }
        metrics = font["hmtx"].metrics
        self.glyph_advance: dict[str, int] = {glyph: metrics[glyph][0] for glyph in metrics}

    def advances(self) -> dict[int, int]:
        return {code_point: self.glyph_advance.get(glyph, 0) for code_point, glyph in self.cmap.items()}

    def characters(self, glyphs: Iterable[str]) -> list[int]:
        out: list[int] = []
        for glyph in glyphs:
            out += self.characters_of.get(glyph, [])
        return out

    def numbers_of(self, glyph: str) -> list[int]:
        """The characters of a glyph, or its number if it has none, also of a glyph that only `vert` or a feature of
        narrower glyphs draws."""
        later = self._drawn_later.get(glyph)
        return self.characters_of.get(glyph, []) if later is None else [later]

    def marks(self) -> list[int] | None:
        """The characters whose glyph GDEF calls a mark, whose advance HarfBuzz zeroes.

        None if the face has no classes of glyphs: HarfBuzz then goes by Unicode's categories.
        """
        class_def = self.font["GDEF"].table.GlyphClassDef if "GDEF" in self.font else None
        if class_def is None:
            return None
        return sorted(self.characters(g for g, c in class_def.classDefs.items() if c == _MARK_CLASS))

    def vertical(self) -> dict[str, Any] | None:
        if "vhea" not in self.font or "vmtx" not in self.font:
            return None
        vhea = self.font["vhea"]
        metrics = self.font["vmtx"].metrics
        advances = {cp: metrics[glyph][0] for cp, glyph in self.cmap.items() if glyph in metrics}
        return {
            "ascent": vhea.ascent,
            "descent": vhea.descent,
            "line_gap": vhea.lineGap,
            "advances": runs(advances),
            "swaps": self._upright_swaps(),
        }

    def _upright_swaps(self) -> dict[str, Any] | None:
        """The glyphs that `vert` puts in one glyph's place, as `swaps` has those of the other features, but with the
        new glyph's advance from top to bottom."""
        if "GSUB" not in self.font:
            return None
        table, metrics = self.font["GSUB"].table, self.font["vmtx"].metrics
        scripts = _vertical_scripts(table)
        lookups: dict[str, list[list[int]]] = {}
        for index in _used(scripts):
            found = {
                character: [character, metrics[new][0], self.numbers_of(new)[0]]
                for old, new in _single_substitution(table, index).items()
                for character in self.numbers_of(old)
            }
            if found:
                lookups[str(index)] = [found[character] for character in sorted(found)]
        return {"scripts": _held(scripts, lookups), "lookups": lookups} if lookups else None


def _x_advance(value: Any) -> int:
    return int(getattr(value, "XAdvance", 0) or 0) if value is not None else 0


def _subtables(lookup: Any, extension_type: int) -> list[tuple[int, Any]]:
    """Each subtable of a lookup with its type, through extension lookups."""
    out: list[tuple[int, Any]] = []
    for subtable in lookup.SubTable:
        if lookup.LookupType == extension_type:
            out.append((subtable.ExtensionLookupType, subtable.ExtSubTable))
        else:
            out.append((lookup.LookupType, subtable))
    return out


def _script_lookups(table: Any, features: tuple[str, ...]) -> dict[str, list[int]]:
    """For each script, the lookups of `features` in its default language system, in the order HarfBuzz applies them.

    Language systems of their own are left out: a Page shapes with each script's default.
    """
    out: dict[str, list[int]] = {}
    if table.ScriptList is None or table.FeatureList is None:
        return out
    records = table.FeatureList.FeatureRecord
    for script in table.ScriptList.ScriptRecord:
        language_system = script.Script.DefaultLangSys
        if language_system is None:
            continue
        indices = list(language_system.FeatureIndex)
        if language_system.ReqFeatureIndex != 0xFFFF:
            indices.append(language_system.ReqFeatureIndex)
        lookups = sorted(
            {i for f in indices if records[f].FeatureTag in features for i in records[f].Feature.LookupListIndex}
        )
        out[script.ScriptTag] = lookups
    return out


def _script_substitutions(table: Any, features: tuple[str, ...]) -> dict[str, dict[str, list[int]]]:
    """For each script, the lookups of `features` that a page can turn off or on by their feature, and the rest."""
    kinds: dict[str, tuple[str, ...]] = {}
    for feature in features:
        kind = feature if feature in (*_CAN_BE_OFF, *WIDTH_FEATURES) else _STAYS_ON
        kinds[kind] = (*kinds.get(kind, ()), feature)
    out: dict[str, dict[str, list[int]]] = {}
    for kind, of_kind in kinds.items():
        for script, lookups in _script_lookups(table, of_kind).items():
            out.setdefault(script, {})[kind] = lookups
    return out


def _vertical_scripts(table: Any) -> dict[str, dict[str, list[int]]]:
    """For each script, the lookups of `vert`.

    HarfBuzz takes the table's first `vert` for a script without one, and for a text of no script that the table has.
    """
    if table.FeatureList is None or table.LookupList is None:
        return {}
    every = [record.Feature for record in table.FeatureList.FeatureRecord if record.FeatureTag == VERTICAL_FEATURE]
    if not every:
        return {}
    first = sorted(set(every[0].LookupListIndex))
    own = _script_lookups(table, (VERTICAL_FEATURE,))
    if own.keys().isdisjoint(_LAST_SCRIPTS):
        own[_LAST_SCRIPTS[0]] = first
    return {script: {VERTICAL_FEATURE: lookups or first} for script, lookups in own.items()}


def _used(scripts: Mapping[str, Mapping[str, Iterable[int]]]) -> list[int]:
    """The lookups of the scripts' features, in the order HarfBuzz applies them."""
    return sorted({index for features in scripts.values() for used in features.values() for index in used})


def _single_substitution(table: Any, index: int) -> dict[str, str]:
    """The glyphs that a lookup puts in one glyph's place whatever is around it. The first subtable that has it holds."""
    out: dict[str, str] = {}
    for kind, subtable in _subtables(table.LookupList.Lookup[index], _EXTENSION_SUBSTITUTION):
        if kind == _SINGLE_SUBSTITUTION:
            out = {**subtable.mapping, **out}
    return out


def _held(scripts: dict[str, dict[str, list[int]]], lookups: Container[str]) -> dict[str, dict[str, list[int]]]:
    """The scripts and their features with those of their lookups that are among `lookups`."""
    out: dict[str, dict[str, list[int]]] = {}
    for script, features in scripts.items():
        for feature, used in features.items():
            if held := [index for index in used if str(index) in lookups]:
                out.setdefault(script, {})[feature] = held
    return out


def _drawn_in_place(font: TTFont) -> set[str]:
    """The glyphs that the default features' ligatures and plain swaps put in other glyphs' place."""
    if "GSUB" not in font or font["GSUB"].table.LookupList is None:
        return set()
    table = font["GSUB"].table
    out: set[str] = set()
    for index in {i for used in _script_lookups(table, DEFAULT_SUBSTITUTIONS).values() for i in used}:
        for kind, subtable in _subtables(table.LookupList.Lookup[index], _EXTENSION_SUBSTITUTION):
            if kind == _LIGATURE_SUBSTITUTION:
                out |= {ligature.LigGlyph for found in subtable.ligatures.values() for ligature in found}
            elif kind == _SINGLE_SUBSTITUTION:
                out |= set(subtable.mapping.values())
    return out


def _drawn_when_asked(font: TTFont) -> set[str]:
    """The glyphs that `vert`, in a face with advances from top to bottom, and the features of narrower glyphs put in
    another glyph's place."""
    if "GSUB" not in font or font["GSUB"].table.LookupList is None:
        return set()
    table = font["GSUB"].table
    indices = {i for used in _script_lookups(table, WIDTH_FEATURES).values() for i in used}
    if "vhea" in font and "vmtx" in font:
        indices |= set(_used(_vertical_scripts(table)))
    drawn = {glyph for index in indices for glyph in _single_substitution(table, index).values()}
    # MingLiU-ExtB's `vert` has a glyph that the font does not, in its own place, to which no character leads.
    return drawn.intersection(font.getGlyphOrder())


def _script_features(table: Any, feature: str) -> dict[str, bool]:
    """Whether each script's default language system has `feature`, whatever its lookups."""
    if table.ScriptList is None or table.FeatureList is None:
        return {}
    records = table.FeatureList.FeatureRecord
    return {
        script.ScriptTag: any(records[i].FeatureTag == feature for i in script.Script.DefaultLangSys.FeatureIndex)
        for script in table.ScriptList.ScriptRecord
        if script.Script.DefaultLangSys is not None
    }


def _bounds_class(start: int, end: int, advance: int) -> str:
    """Where a glyph's ink, from `start` to `end`, is in its advance, as HanKerning's `CharTypeFromBounds()` sorts
    glyphs."""
    half = advance / 2
    if end <= half:
        return "close"
    if start >= half:
        return "open"
    return "middle" if end - start <= half and start >= half / 2 else "other"


def _half_widths(face: Face, lookups: Iterable[int], advance: str) -> dict[int, int]:
    """How the lookups of `halt`, or of `vhal`, change each character's `advance`, in design units."""
    table = face.font["GPOS"].table
    found: dict[int, int] = {}
    for index in lookups:
        for kind, subtable in _subtables(table.LookupList.Lookup[index], _EXTENSION_POSITIONING):
            if kind != _SINGLE_POSITIONING:
                continue
            for place, glyph in enumerate(subtable.Coverage.glyphs):
                value = subtable.Value if subtable.Format == 1 else subtable.Value[place]
                for character in face.numbers_of(glyph):
                    found.setdefault(character, int(getattr(value, advance, 0) or 0))
    return found


def _of_every_script(face: Face, feature: str, advance: str) -> list[list[int]]:
    """How `feature` changes each character's `advance`, in the scripts' default language."""
    lookups = sorted({i for used in _script_lookups(face.font["GPOS"].table, (feature,)).values() for i in used})
    return [list(row) for row in sorted(_half_widths(face, lookups, advance).items())]


def punctuation_trim(face: Face) -> dict[str, Any] | None:
    """What Blink's HanKerning asks of a face with the `halt` feature to trim full-width punctuation.

    For each character that it looks at first, the advance and which half of it the ink is in; whether the face has
    `chws` too; and what `halt` does to each character. None for a face that Chrome never trims: one without `halt` or
    without one of those characters.
    """
    font = face.font
    if "GPOS" not in font or "glyf" not in font or font["GPOS"].table.FeatureList is None:
        return None
    features = {record.FeatureTag for record in font["GPOS"].table.FeatureList.FeatureRecord}
    if "halt" not in features or not all(character in face.cmap for character in TRIM_CHARACTERS):
        return None
    rows: list[list[Any]] = []
    for character in TRIM_CHARACTERS:
        glyph, advance = font["glyf"][face.cmap[character]], face.glyph_advance[face.cmap[character]]
        ink = _bounds_class(getattr(glyph, "xMin", 0), getattr(glyph, "xMax", 0), advance)
        rows.append([character, advance, ink])
    return {
        "contextual": "chws" in features,
        "characters": rows,
        "half_widths": _of_every_script(face, "halt", "XAdvance"),
    }


def vertical_trim(face: Face) -> dict[str, Any] | None:
    """The same of upright vertical text, for which HanKerning asks for `vhal` and `vchw`, and looks at the glyphs that
    `vert` puts in the characters' place, from top to bottom.

    `alike` says whether the glyphs of every script are sorted alike, and none is changed in two ways. None for a face
    without `trim`'s numbers too.
    """
    font = face.font
    if punctuation_trim(face) is None or "vhea" not in font or "vmtx" not in font:
        return None
    features = {record.FeatureTag for record in font["GPOS"].table.FeatureList.FeatureRecord}
    if "vhal" not in features:
        return None
    sorted_by_script: list[list[list[Any]]] = []
    for upright in _upright_glyphs(font):
        rows: list[list[Any]] = []
        for character in TRIM_CHARACTERS:
            name = upright.get(face.cmap[character], face.cmap[character])
            # A glyph's origin is above its ink by its top side bearing. Only outlines of the other kind have a `VORG`.
            glyph, (advance, top) = font["glyf"][name], font["vmtx"].metrics[name]
            height = getattr(glyph, "yMax", 0) - getattr(glyph, "yMin", 0)
            rows.append([character, advance, _bounds_class(top, top + height, advance)])
        sorted_by_script.append(rows)
    half_widths = _of_every_script(face, "vhal", "YAdvance")
    lookups_by_script = _script_lookups(font["GPOS"].table, ("vhal",)).values()
    changes = {change for used in lookups_by_script for change in _half_widths(face, used, "YAdvance").items()}
    return {
        "contextual": "vchw" in features,
        "alike": all(rows == sorted_by_script[0] for rows in sorted_by_script) and len(changes) == len(half_widths),
        "characters": sorted_by_script[0],
        "half_widths": half_widths,
    }


def _upright_glyphs(font: TTFont) -> list[dict[str, str]]:
    """For each script, the glyphs that upright vertical text has in others' place."""
    if "GSUB" not in font:
        return [{}]
    table = font["GSUB"].table
    common, vertical = _script_lookups(table, _VERTICAL_SUBSTITUTIONS), _vertical_scripts(table)
    out: list[dict[str, str]] = []
    for script in {**common, **vertical}:
        glyphs: dict[str, str] = {}
        for index in sorted({*common.get(script, ()), *_used({script: vertical.get(script, {})})}):
            of_lookup = _single_substitution(table, index)
            glyphs = {**of_lookup, **{old: of_lookup.get(new, new) for old, new in glyphs.items()}}
        out.append(glyphs)
    return out or [{}]


def unheld_lookups(font: TTFont) -> dict[str, dict[str, list[int]]]:
    """By table and script, the default features' lookups that D does not hold, most of which act by the glyphs around,
    and so those of `vert` and of the features of narrower glyphs.

    A text of such a script may measure otherwise in Chrome.
    """
    out: dict[str, dict[str, list[int]]] = {}
    for name, tag, features, extension, kinds in (
        ("GSUB", "GSUB", DEFAULT_SUBSTITUTIONS, _EXTENSION_SUBSTITUTION, _UNHELD_SUBSTITUTION),
        ("GPOS", "GPOS", DEFAULT_POSITIONING, _EXTENSION_POSITIONING, _UNHELD_POSITIONING),
        ("vertical", "GSUB", (VERTICAL_FEATURE,), _EXTENSION_SUBSTITUTION, _UNHELD_SUBSTITUTION),
        ("widths", "GSUB", WIDTH_FEATURES, _EXTENSION_SUBSTITUTION, _UNHELD_SUBSTITUTION),
    ):
        if tag not in font or font[tag].table.LookupList is None:
            continue
        lookups = font[tag].table.LookupList.Lookup
        unheld = {
            index
            for index, lookup in enumerate(lookups)
            if any(kind in kinds for kind, _ in _subtables(lookup, extension))
        }
        scripts = _script_lookups(font[tag].table, features)
        found = {script: [i for i in used if i in unheld] for script, used in scripts.items()}
        out[name] = {script: used for script, used in found.items() if used}
    return out


class Kerning:
    """The pair adjustments of a face, by character, in a form a Page applies as HarfBuzz does."""

    def __init__(self, face: Face) -> None:
        self.face = face

    def numbers(self) -> dict[str, Any] | None:
        """GPOS's pairs, the `kern` table's, or both.

        HarfBuzz reads the `kern` table for a script in which GPOS has no `kern` feature (`hb_ot_shape_planner_t` in
        hb-ot-shape.cc), such as Tahoma's Latin. Such a script's lookups are None.
        """
        font = self.face.font
        scripts = _script_features(font["GPOS"].table, KERNING_FEATURE) if "GPOS" in font else {}
        gpos = self._gpos() if any(scripts.values()) else None
        if gpos is not None:
            gpos["scripts"] = {tag: gpos["scripts"][tag] if has else None for tag, has in scripts.items()}
        covers_every_script = all(scripts.values()) and not scripts.keys().isdisjoint(_LAST_SCRIPTS)
        if "kern" not in font or (gpos is not None and covers_every_script):
            return gpos
        if gpos is None:
            return {"source": "kern", "subtables": self._kern_table()}
        return {**gpos, "kern_table": self._kern_table()}

    def _gpos(self) -> dict[str, Any]:
        table = self.face.font["GPOS"].table
        scripts = _script_lookups(table, (KERNING_FEATURE,))
        used = sorted({i for lookups in scripts.values() for i in lookups})
        lookups: dict[str, Any] = {}
        for index in used:
            lookup = table.LookupList.Lookup[index]
            subtables: list[dict[str, Any]] = []
            others: list[int] = []
            for kind, subtable in _subtables(lookup, _EXTENSION_POSITIONING):
                if kind != _PAIR_POSITIONING:
                    others.append(kind)
                elif subtable.Format == 1:
                    subtables.append(self._pairs(subtable))
                else:
                    subtables.append(self._classes(subtable))
            lookups[str(index)] = {
                "ignore_marks": bool(lookup.LookupFlag & _IGNORE_MARKS),
                "flag": lookup.LookupFlag,
                "subtables": subtables,
                "other_types": sorted(set(others)),
            }
        return {"source": "GPOS", "scripts": scripts, "lookups": lookups}

    def _pairs(self, subtable: Any) -> dict[str, Any]:
        pairs: list[list[int]] = []
        for first, pair_set in zip(subtable.Coverage.glyphs, subtable.PairSet, strict=True):
            for record in pair_set.PairValueRecord:
                v1, v2 = _x_advance(record.Value1), _x_advance(record.Value2)
                for a in self.face.characters_of.get(first, []):
                    for b in self.face.characters_of.get(record.SecondGlyph, []):
                        pairs.append([a, b, v1, v2])
        return {"format": 1, "pairs": sorted(pairs), "second_value": subtable.ValueFormat2 != 0}

    def _classes(self, subtable: Any) -> dict[str, Any]:
        covered = set(subtable.Coverage.glyphs)
        class1: dict[int, list[int]] = {}
        for glyph, klass in subtable.ClassDef1.classDefs.items():
            if glyph in covered and klass:
                class1.setdefault(klass, []).extend(self.face.characters_of.get(glyph, []))
        class2: dict[int, list[int]] = {}
        for glyph, klass in subtable.ClassDef2.classDefs.items():
            if klass:
                class2.setdefault(klass, []).extend(self.face.characters_of.get(glyph, []))
        values: list[list[int]] = []
        for c1, record in enumerate(subtable.Class1Record):
            for c2, pair in enumerate(record.Class2Record):
                v1, v2 = _x_advance(pair.Value1), _x_advance(pair.Value2)
                if v1 or v2:
                    values.append([c1, c2, v1, v2])
        return {
            "format": 2,
            "coverage": ranges(self.face.characters(covered)),
            "class1": {str(k): ranges(v) for k, v in sorted(class1.items()) if v},
            "class2": {str(k): ranges(v) for k, v in sorted(class2.items()) if v},
            "class1_count": subtable.Class1Count,
            "class2_count": subtable.Class2Count,
            "values": values,
            "second_value": subtable.ValueFormat2 != 0,
        }

    def _kern_table(self) -> list[dict[str, Any]]:
        subtables: list[dict[str, Any]] = []
        for table in self.face.font["kern"].kernTables:
            pairs: list[list[int]] = []
            for (left, right), value in getattr(table, "kernTable", {}).items():
                for a in self.face.characters_of.get(left, []):
                    for b in self.face.characters_of.get(right, []):
                        pairs.append([a, b, value])
            subtables.append(
                {
                    "format": getattr(table, "format", None),
                    "coverage": getattr(table, "coverage", None),
                    "pairs": sorted(pairs),
                }
            )
        return subtables


def ligatures(face: Face) -> dict[str, Any] | None:
    """The default features' ligatures, by script and `_script_substitutions`' features.

    Each is its characters, its glyph's advance and its glyph's number.

    The number is the glyph's first character, or one from `FIRST_DRAWN_GLYPH` up. They keep the font's order, in which the shaper takes the first one that fits: "ffi" stands before "ff".
    """
    font = face.font
    if "GSUB" not in font:
        return None
    table = font["GSUB"].table
    scripts = _script_substitutions(table, LIGATURE_FEATURES)
    lookups: dict[str, Any] = {}
    for index in _used(scripts):
        lookup = table.LookupList.Lookup[index]
        sequences: list[list[Any]] = []
        for kind, subtable in _subtables(lookup, _EXTENSION_SUBSTITUTION):
            if kind != _LIGATURE_SUBSTITUTION:
                continue
            for first, candidates in subtable.ligatures.items():
                for ligature in candidates:
                    parts = [face.characters_of.get(glyph, []) for glyph in (first, *ligature.Component)]
                    advance = face.glyph_advance.get(ligature.LigGlyph, 0)
                    number = face.characters_of[ligature.LigGlyph][0]
                    sequences += [[list(characters), advance, number] for characters in itertools.product(*parts)]
        if sequences:
            lookups[str(index)] = {
                "ignore_marks": bool(lookup.LookupFlag & _IGNORE_MARKS),
                "sequences": sequences,
            }
    return {"scripts": _held(scripts, lookups), "lookups": lookups} if lookups else None


def swaps(face: Face) -> dict[str, Any] | None:
    """The glyphs that the default features and those of narrower glyphs put in one glyph's place whatever is around it,
    by script and `_script_substitutions`' features.

    Each is the character, the new glyph's advance and the new glyph's number, as in `ligatures`.
    """
    font = face.font
    if "GSUB" not in font or font["GSUB"].table.LookupList is None:
        return None
    table = font["GSUB"].table
    scripts = _script_substitutions(table, (*DEFAULT_SUBSTITUTIONS, *WIDTH_FEATURES))
    lookups: dict[str, list[list[int]]] = {}
    for index in _used(scripts):
        found: dict[int, list[int]] = {}
        for old, new in _single_substitution(table, index).items():
            number, advance = face.numbers_of(new)[0], face.glyph_advance.get(new, 0)
            # The glyph may be one that another of these lookups draws.
            for character in face.numbers_of(old):
                found[character] = [character, advance, number]
        if found:
            lookups[str(index)] = [found[character] for character in sorted(found)]
    return {"scripts": _held(scripts, lookups), "lookups": lookups} if lookups else None


def bitmap_numbers(font: TTFont) -> dict[str, Any]:
    """What Skia's DirectWrite scaler reads to choose GDI's measuring: gasp, EBLC's strikes, EBSC and hints."""
    out: dict[str, Any] = {"gasp": None, "strikes": [], "eblc_version": None, "scaled_strikes": [], "hinted": False}
    if "gasp" in font:
        gasp = font["gasp"]
        out["gasp"] = {"version": gasp.version, "ranges": [[k, v] for k, v in sorted(gasp.gaspRange.items())]}
    if "EBLC" in font:
        eblc = font["EBLC"]
        # fontTools gives the 16.16 number 0x00020000 as 2.0.
        out["eblc_version"] = round(eblc.version * 0x10000)
        out["strikes"] = sorted(
            [
                s.bitmapSizeTable.ppemX,
                s.bitmapSizeTable.ppemY,
                s.bitmapSizeTable.startGlyphIndex,
                s.bitmapSizeTable.endGlyphIndex,
                s.bitmapSizeTable.bitDepth,
            ]
            for s in eblc.strikes
        )
    if "EBSC" in font:
        out["scaled_strikes"] = _ebsc_sizes(font)
    maxp = font["maxp"]
    out["hinted"] = maxp.tableVersion == _TRUETYPE_MAXP_VERSION and getattr(maxp, "maxSizeOfInstructions", 0) > 0
    return out


def _ebsc_sizes(font: TTFont) -> list[list[int]]:
    """EBSC's sizes, [ppemX, ppemY, substitute ppemX, substitute ppemY] each, read as numbers."""
    data = font.reader["EBSC"]
    count = int.from_bytes(data[4:8], "big")
    out: list[list[int]] = []
    for i in range(count):
        record = data[8 + 28 * i : 8 + 28 * (i + 1)]
        if len(record) == 28:
            out.append(list(record[24:28]))
    return out


def metrics(font: TTFont) -> dict[str, Any]:
    head, hhea = font["head"], font["hhea"]
    out: dict[str, Any] = {
        "units_per_em": head.unitsPerEm,
        "box": [head.xMin, head.yMin, head.xMax, head.yMax],
        "mac_style": head.macStyle,
        "hhea": [hhea.ascent, hhea.descent, hhea.lineGap],
        "os2": None,
        "post": None,
    }
    if "OS/2" in font:
        os2 = font["OS/2"]
        out["os2"] = {
            "version": os2.version,
            "weight": os2.usWeightClass,
            "width": os2.usWidthClass,
            "selection": os2.fsSelection,
            "typo": [os2.sTypoAscender, os2.sTypoDescender, os2.sTypoLineGap],
            "win": [os2.usWinAscent, os2.usWinDescent],
            "x_height": getattr(os2, "sxHeight", None),
            "cap_height": getattr(os2, "sCapHeight", None),
            "average_width": os2.xAvgCharWidth,
            "strikeout": [os2.yStrikeoutSize, os2.yStrikeoutPosition],
        }
    if "post" in font:
        post = font["post"]
        out["post"] = {
            "underline": [post.underlinePosition, post.underlineThickness],
            "fixed_pitch": bool(post.isFixedPitch),
        }
    return out


def variation(font: TTFont, names: NameGuard) -> dict[str, Any] | None:
    """A variable face's axes, named instances and STAT values, as numbers and the style names they point to."""
    if "fvar" not in font:
        return None
    fvar = font["fvar"]

    def name(name_id: int | None) -> str | None:
        if name_id is None or name_id == 0xFFFF or name_id not in names.allowed:
            return None
        return names.english(name_id)

    out: dict[str, Any] = {
        "axes": [
            {
                "tag": a.axisTag,
                "min": a.minValue,
                "default": a.defaultValue,
                "max": a.maxValue,
                "name": name(a.axisNameID),
            }
            for a in fvar.axes
        ],
        "instances": [
            {
                "coordinates": dict(i.coordinates),
                "subfamily": name(i.subfamilyNameID),
                "postscript": name(i.postscriptNameID),
            }
            for i in fvar.instances
        ],
        "stat": None,
    }
    if "STAT" in font:
        table = font["STAT"].table
        axes = [a.AxisTag for a in table.DesignAxisRecord.Axis] if table.DesignAxisRecord else []
        values: list[dict[str, Any]] = []
        for value in table.AxisValueArray.AxisValue if table.AxisValueArray else []:
            entry: dict[str, Any] = {"format": value.Format, "flags": value.Flags, "name": name(value.ValueNameID)}
            if value.Format == 4:
                entry["values"] = {axes[r.AxisIndex]: r.Value for r in value.AxisValueRecord}
            else:
                entry["axis"] = axes[value.AxisIndex]
                if value.Format == 2:
                    entry["value"] = value.NominalValue
                    entry["range"] = [value.RangeMinValue, value.RangeMaxValue]
                else:
                    entry["value"] = value.Value
                if value.Format == 3:
                    entry["linked"] = value.LinkedValue
            values.append(entry)
        out["stat"] = {"axes": axes, "values": values, "elided": name(getattr(table, "ElidedFallbackNameID", None))}
    return out


def face_numbers(font: TTFont) -> dict[str, Any]:
    """Every number of a face that D keeps, from a font that is static or a variable font's instance."""
    guard = NameGuard(font)
    face = Face(font)
    names = guard.all()
    return {
        "names": names,
        "refused_names": sorted([name_id, language] for name_id, language in guard.refused),
        "revision": round(float(font["head"].fontRevision), 5),
        "metrics": metrics(font),
        "bitmaps": bitmap_numbers(font),
        "symbol": face.symbol,
        "advances": runs(face.advances()),
        # The first glyph stands for every character that the face has no glyph for.
        "missing": face.glyph_advance[font.getGlyphOrder()[0]],
        "marks": None if (marks := face.marks()) is None else ranges(marks),
        "kerning": Kerning(face).numbers(),
        "ligatures": ligatures(face),
        "swaps": swaps(face),
        "unheld": unheld_lookups(font),
        "trim": punctuation_trim(face),
        "vertical_trim": vertical_trim(face),
        "vertical": face.vertical(),
        "color": [tag for tag in ("COLR", "CPAL", "CBDT", "sbix", "SVG ") if tag in font],
        "variation": variation(font, guard),
    }
