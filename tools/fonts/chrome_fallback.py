# Copyright (C) 2006, 2008 Apple Inc. All rights reserved.
# Copyright (C) 2007 Nicholas Shanks <webkit@nickshanks.com>
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
#
# 1.  Redistributions of source code must retain the above copyright
#     notice, this list of conditions and the following disclaimer.
# 2.  Redistributions in binary form must reproduce the above copyright
#     notice, this list of conditions and the following disclaimer in the
#     documentation and/or other materials provided with the distribution.
# 3.  Neither the name of Apple Computer, Inc. ("Apple") nor the names of
#     its contributors may be used to endorse or promote products derived
#     from this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY APPLE AND ITS CONTRIBUTORS "AS IS" AND ANY
# EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
# WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
# DISCLAIMED. IN NO EVENT SHALL APPLE OR ITS CONTRIBUTORS BE LIABLE FOR ANY
# DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
# (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
# LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
# ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
# THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
# Copyright (C) 2006, 2007 Apple Computer, Inc.
# Copyright (c) 2006, 2007, 2008, 2009, 2012 Google Inc. All rights reserved.
# Copyright (c) 2006, 2007, 2008, 2009, 2010, 2012 Google Inc. All rights
# reserved.
# Copyright (C) 2014 Google Inc. All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions are
# met:
#
#     * Redistributions of source code must retain the above copyright
# notice, this list of conditions and the following disclaimer.
#     * Redistributions in binary form must reproduce the above
# copyright notice, this list of conditions and the following disclaimer
# in the documentation and/or other materials provided with the
# distribution.
#     * Neither the name of Google Inc. nor the names of its
# contributors may be used to endorse or promote products derived from
# this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
# "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
# LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
# A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
# OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
# SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
# LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
# DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
# THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
# OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
#
# Copyright 2016 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""Which font Chrome on Windows takes for a character that a page's own font has not, as far as its lists say.

Blink asks its lists first: a family by the character's emoji kind, its block or its script, and then the families that
cover much. Only for a character that those leave open does it ask DirectWrite. The lists are read from Chromium's
source, and so are the characters' properties, from its ICU. The rest of the rule is ported here.

The answers are for a page in no particular language, in its default font and style.
"""

# Upstream: third_party/blink/renderer/platform/fonts/font_cache.cc
# Upstream: third_party/blink/renderer/platform/fonts/win/font_cache_skia_win.cc
# Upstream: third_party/blink/renderer/platform/fonts/win/font_fallback_win.cc
# Upstream: third_party/blink/renderer/platform/text/character.cc
# Upstream: third_party/blink/renderer/platform/text/layout_locale.cc
# Upstream: chrome/app/resources/locale_settings_win.grd

import bisect
import re
import unicodedata
from collections.abc import Iterable, Mapping, Set
from dataclasses import dataclass
from pathlib import Path

__all__ = ["DEFAULT_FAMILY", "Characters", "ChromeFallback", "FallbackFamily", "Lists"]

# The default font of a page in no particular language: IDS_STANDARD_FONT_FAMILY in
# chrome/app/resources/locale_settings_win.grd.
DEFAULT_FAMILY = "times new roman"

_FONTS = Path("third_party/blink/renderer/platform/fonts/win")
_CHARACTERS = Path("third_party/icu/source/data/unidata/ppucd.txt")

# GetFontBasedOnUnicodeBlock(), by the blocks' long names in Unicode.
_SYMBOL_BLOCKS = frozenset(
    {
        "Emoticons",
        "Enclosed_Alphanumeric_Supplement",
        "Playing_Cards",
        "Miscellaneous_Symbols",
        "Miscellaneous_Symbols_And_Arrows",
        "Miscellaneous_Symbols_And_Pictographs",
        "Transport_And_Map_Symbols",
        "Alchemical_Symbols",
        "Dingbats",
        "Gothic",
    }
)
_MATH_BLOCKS = frozenset(
    {
        "Arrows",
        "Mathematical_Operators",
        "Miscellaneous_Technical",
        "Geometric_Shapes",
        "Miscellaneous_Mathematical_Symbols_A",
        "Supplemental_Arrows_A",
        "Supplemental_Arrows_B",
        "Miscellaneous_Mathematical_Symbols_B",
        "Supplemental_Mathematical_Operators",
        "Mathematical_Alphanumeric_Symbols",
        "Arabic_Mathematical_Alphabetic_Symbols",
        "Geometric_Shapes_Extended",
    }
)
_EMOJI_FAMILY = "segoe ui emoji"
_SYMBOL_FAMILY = "segoe ui symbol"
_MATH_FAMILY = "cambria math"
_LAST_RESORT = "lucida sans unicode"

# GetScriptBasedOnUnicodeBlock().
_SCRIPT_OF_BLOCK = {
    "CJK_Symbols_And_Punctuation": "HAN",
    "Hiragana": "KATAKANA_OR_HIRAGANA",
    "Katakana": "KATAKANA_OR_HIRAGANA",
    "Arabic": "ARABIC",
    "Thai": "THAI",
    "Greek_And_Coptic": "GREEK",
    "Devanagari": "DEVANAGARI",
    "Armenian": "ARMENIAN",
    "Georgian": "GEORGIAN",
    "Kannada": "KANNADA",
    "Gothic": "GOTHIC",
}

# The script for Han that Blink gives a language that writes none (LayoutLocale::ComputeScriptForHan()).
_DEFAULT_HAN = "SIMPLIFIED_HAN"


class Characters:
    """The properties of Unicode's characters, from ICU's ppucd.txt."""

    def __init__(self, ppucd: str) -> None:
        self._blocks: list[tuple[int, int, dict[str, str]]] = []
        self._ranges: list[tuple[int, int, dict[str, str]]] = []
        self._long: dict[tuple[str, str], str] = {}
        for line in ppucd.splitlines():
            kind, _, rest = line.partition(";")
            if kind == "value":
                name, short, long, *_ = rest.split(";")
                self._long[name, short] = long
            elif kind in ("block", "cp", "unassigned"):
                where, *entries = rest.split(";")
                first, _, last = where.partition("..")
                # What is not assigned has nothing of its block but the block itself.
                values = dict(_property(entry) for entry in entries) | ({"sc": "Zzzz"} if kind == "unassigned" else {})
                found = (int(first, 16), int(last or first, 16), values)
                (self._blocks if kind == "block" else self._ranges).append(found)
        self._starts = {id(table): [first for first, _, _ in table] for table in (self._blocks, self._ranges)}

    @classmethod
    def read(cls, chromium: Path) -> "Characters":
        return cls((chromium / _CHARACTERS).read_text(encoding="utf-8"))

    def value(self, code_point: int, name: str) -> str:
        """The short name of a property's value, "yes" or "" for one that a character has or has not."""
        for table in (self._ranges, self._blocks):
            index = bisect.bisect_right(self._starts[id(table)], code_point) - 1
            if index >= 0 and code_point <= table[index][1] and name in table[index][2]:
                return table[index][2][name]
        return ""

    def has(self, code_point: int, name: str) -> bool:
        return self.value(code_point, name) == "yes"

    def block(self, code_point: int) -> str:
        return self._long.get(("blk", self.value(code_point, "blk")), "")

    def script(self, code_point: int) -> str:
        """The script's name as ICU's USCRIPT_ constants have it."""
        return self._long.get(("sc", self.value(code_point, "sc")), "Unknown").upper()


def _property(entry: str) -> tuple[str, str]:
    name, equals, value = entry.partition("=")
    if equals:
        return name, value
    return (name[1:], "") if name.startswith("-") else (name, "yes")


@dataclass(frozen=True)
class Lists:
    """Chrome's lists of families, in the order it asks them."""

    of_script: Mapping[str, tuple[str, ...]]
    # The families that cover much, for a Han character and for any other.
    wide_han: tuple[str, ...]
    wide: tuple[str, ...]

    @classmethod
    def read(cls, chromium: Path) -> "Lists":
        """The lists in a checkout's `src`."""
        fallback = (chromium / _FONTS / "font_fallback_win.cc").read_text(encoding="utf-8")
        cache = (chromium / _FONTS / "font_cache_skia_win.cc").read_text(encoding="utf-8")
        arrays = _arrays(fallback) | _arrays(cache)
        scripts = dict(re.findall(r"\{USCRIPT_(\w+),\s*(k\w+)\}", fallback))
        if not scripts:
            raise ValueError("font_fallback_win.cc has no list of families by script any more")
        return cls(
            {script: arrays[name] for script, name in scripts.items()}, arrays["kCjkFonts"], arrays["kCommonFonts"]
        )


def _arrays(source: str) -> dict[str, tuple[str, ...]]:
    """Each array of family names in C++ source, in lower case, as Blink compares them."""
    plain = re.sub(r"//.*", "", source)
    found = re.findall(r"char\* const (k\w+)\[\] = \{(.*?)\};", plain, re.DOTALL)
    return {name: tuple(text.lower() for text in re.findall(r'"([^"]+)"', body)) for name, body in found}


@dataclass(frozen=True)
class FallbackFamily:
    """A family that a machine has: the PostScript name of its regular face and the characters of it."""

    postscript: str
    characters: Set[int]


class ChromeFallback:
    """Chrome's lists on a machine with `families`, by their names in lower case."""

    def __init__(self, lists: Lists, characters: Characters, families: Mapping[str, FallbackFamily]) -> None:
        self._lists = lists
        self._characters = characters
        self._families = families
        self._default = families[DEFAULT_FAMILY]

    def face(self, code_point: int) -> str | None:
        """The PostScript name of the face that draws a character, or None if Chrome asks DirectWrite."""
        if self._characters.value(code_point, "gc") == "Co" or self._is_hidden(code_point):
            return self._default.postscript
        color = self._is_color_emoji(code_point)
        if not color and self._draws(code_point):
            return self._default.postscript
        family, script = self._family(code_point, color=color)
        wide = self._lists.wide_han if script == "HAN" else self._lists.wide
        return self._first_with(code_point, [family, *wide])

    def _is_hidden(self, code_point: int) -> bool:
        """Whether nothing is drawn for a character, so that any font will do.

        Unicode says which characters to ignore by default. HarfBuzz still draws those of them that are letters, the
        Hangul fillers, and the shorthand format controls.
        """
        characters = self._characters
        return (
            characters.has(code_point, "DI")
            and characters.value(code_point, "gc") != "Lo"
            and characters.block(code_point) != "Shorthand_Format_Controls"
        )

    def _is_color_emoji(self, code_point: int) -> bool:
        """Whether the character alone is an emoji in colour. A regional indicator and a skin tone are not."""
        has = self._characters.has
        return (
            (has(code_point, "EPres") or has(code_point, "EBase"))
            and not has(code_point, "RI")
            and not has(code_point, "EMod")
        )

    def _draws(self, code_point: int) -> bool:
        """Whether the default font has the character, or all that HarfBuzz takes it apart into."""
        parts = unicodedata.normalize("NFD", chr(code_point))
        return code_point in self._default.characters or all(ord(part) in self._default.characters for part in parts)

    def _family(self, code_point: int, *, color: bool) -> tuple[str, str | None]:
        """GetFallbackFamily(): a family, and the script that it is for, if the choice came to that."""
        block = self._characters.block(code_point)
        if color:
            return _EMOJI_FAMILY, None
        # unicode::IsEmoji() leaves out the digits, # and *, which Unicode counts as emoji for their keycaps.
        if (code_point > 0xFF and self._characters.has(code_point, "Emoji")) or block in _SYMBOL_BLOCKS:
            return _SYMBOL_FAMILY, None
        if block in _MATH_BLOCKS:
            return _MATH_FAMILY, None
        script = self._characters.script(code_point)
        if script in ("COMMON", "INHERITED"):
            script = _SCRIPT_OF_BLOCK.get(block, "COMMON")
        if 0xFF00 < code_point < 0xFF5F:
            script = "HAN"
        if code_point <= 0xFFFF:
            names = self._lists.of_script.get(_DEFAULT_HAN if script == "HAN" else script, ())
            present = next((name for name in names if name in self._families), None)
            if present is not None:
                return present, script
        return _family_of_plane(code_point), script

    def _first_with(self, code_point: int, names: Iterable[str]) -> str | None:
        for name in names:
            family = self._families.get(name)
            if family is not None and code_point in family.characters:
                return family.postscript
        return None


def _family_of_plane(code_point: int) -> str:
    """The family for a character whose script names none, or which is beyond the first plane."""
    plane = code_point >> 16
    if plane == 1:
        return "code2001"
    if plane == 2 and not 0x2EBF0 <= code_point <= 0x2EE5F:
        return "simsun-extb"
    if plane in (2, 3):
        return "simsun-extg"
    return _LAST_RESORT
