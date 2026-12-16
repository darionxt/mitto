# Copyright (C) 2013 Intel Corporation. All rights reserved.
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
# (C) 1999-2003 Lars Knoll (knoll@kde.org)
# Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
# Copyright (C) 2013 Intel Corporation. All rights reserved.
#
# This library is free software; you can redistribute it and/or
# modify it under the terms of the GNU Library General Public
# License as published by the Free Software Foundation; either
# version 2 of the License, or (at your option) any later version.
#
# This library is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
# Library General Public License for more details.
#
# You should have received a copy of the GNU Library General Public License
# along with this library; see the file COPYING.LIB.  If not, write to
# the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
# Boston, MA 02110-1301, USA.

"""The shorthands: the longhands that each one sets, and the shorthands that set each longhand."""

# Upstream: third_party/blink/renderer/build/scripts/core/css/make_style_shorthands.py
# Upstream: third_party/blink/renderer/build/scripts/core/css/templates/style_property_shorthand.cc.tmpl

from typing import Any

from style_generator.cpp import Lines, frame_source, property_id
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

__all__ = ["OUTPUTS", "preferred_order", "write"]

OUTPUTS: tuple[str, ...] = ("style_property_shorthand_table.cc",)

# Each feature that a shorthand's longhands are behind doubles the lists of its longhands.
_MAX_FEATURES = 4


def preferred_order(shorthand: Any) -> tuple[int, int, str]:
    """The key that sorts the shorthands of a longhand into CSSOM's preferred order, as Blink sorts them:
    https://drafts.csswg.org/cssom/#concept-shorthands-preferred-order"""
    name: str = shorthand.ultimate_property.name.original
    if name.startswith("-webkit-"):
        hyphens = 1
    elif name.startswith("-"):
        hyphens = 2
    else:
        hyphens = 0
    return -len(shorthand.longhands), hyphens, name


def _ids(name: str, properties: list[Any]) -> str:
    return f"constexpr CssPropertyId {name}[] = {{{', '.join(property_id(item) for item in properties)}}};"


def write(model: StyleModel) -> dict[str, str]:
    """The tables, by file name."""
    properties = model.properties
    shorthands = sorted(properties.shorthands, key=lambda property_: property_.enum_value)
    lists: Lines = []
    table: Lines = []
    by_longhand: dict[str, list[Any]] = {}
    for index, shorthand in enumerate(shorthands):
        if shorthand.enum_value != shorthands[0].enum_value + index:
            raise UnhandledError(f"shorthand {shorthand.name.original}: its ID {shorthand.enum_value} leaves a gap")
        longhands = [properties.get_property(name) for name in shorthand.longhands]
        flags = sorted({longhand.runtime_flag for longhand in longhands if longhand.runtime_flag})
        if len(flags) > _MAX_FEATURES:
            raise UnhandledError(f"shorthand {shorthand.name.original}: its longhands are behind {len(flags)} features")
        name = shorthand.enum_key
        # One list for each set of the features, whose bits its index holds.
        expansions: list[str] = []
        for enabled in range(1 << len(flags)):
            on = [
                longhand
                for longhand in longhands
                if not longhand.runtime_flag or enabled & (1 << flags.index(longhand.runtime_flag))
            ]
            if on:
                lists.append(_ids(f"{name}Longhands{enabled}", on))
                expansions.append(f"{name}Longhands{enabled}")
            else:
                expansions.append("{}")
        lists.append(f"constexpr base::span<const CssPropertyId> {name}Expansions[] = {{{', '.join(expansions)}}};")
        if flags:
            features = ", ".join(f"RuntimeFeature::k{flag}" for flag in flags)
            lists.append(f"constexpr RuntimeFeature {name}Features[] = {{{features}}};")
        table.append(f"    {{{name}Expansions, {f'{name}Features' if flags else '{}'}}},")
        for longhand in longhands:
            by_longhand.setdefault(longhand.enum_key, []).append(shorthand)
    matching: Lines = []
    for longhand in sorted(properties.longhands, key=lambda property_: property_.enum_value):
        if of_longhand := by_longhand.pop(longhand.enum_key, None):
            lists.append(_ids(f"{longhand.enum_key}Shorthands", sorted(of_longhand, key=preferred_order)))
            matching.append(f"    {longhand.enum_key}Shorthands,")
        else:
            matching.append("    {},")
    if by_longhand:
        raise UnhandledError(f"shorthands set {', '.join(sorted(by_longhand))}, which are not longhands")
    body = [
        "namespace {",
        "",
        "using bindings::RuntimeFeature;",
        "",
        *lists,
        "",
        "// By ID, from the first shorthand.",
        "constexpr StylePropertyShorthandInfo kShorthands[] = {",
        *table,
        "};",
        "",
        "// By ID, from the first property.",
        "constexpr base::span<const CssPropertyId> kShorthandsOfLonghands[] = {",
        *matching,
        "};",
        f"static_assert(kFirstCssPropertyId + std::size(kShorthandsOfLonghands) == {shorthands[0].enum_value});",
        f"static_assert({shorthands[0].enum_value} + std::size(kShorthands) == kLastCssPropertyId + 1);",
        "",
        "}  // namespace",
        "",
        "base::span<const StylePropertyShorthandInfo> StylePropertyShorthandTable() {",
        "  return kShorthands;",
        "}",
        "",
        "base::span<const base::span<const CssPropertyId>> ShorthandsOfLonghands() {",
        "  return kShorthandsOfLonghands;",
        "}",
    ]
    return {OUTPUTS[0]: frame_source("mitto/css/style_property_shorthand.h", ["<iterator>"], body)}
