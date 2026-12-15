# Copyright 2014 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""The value keywords: their IDs in Blink's order, and their names."""

# Upstream: third_party/blink/renderer/build/scripts/core/css/make_css_value_keywords.py
# Upstream: third_party/blink/renderer/build/scripts/core/css/templates/css_value_keywords.h.tmpl
# Upstream: third_party/blink/renderer/build/scripts/core/css/templates/css_value_keywords.cc.tmpl

from itertools import pairwise

from style_generator.cpp import Lines, frame_header, frame_source, string_literal
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel, ValueKeyword

__all__ = ["OUTPUTS", "write"]

OUTPUTS: tuple[str, ...] = ("css_value_id.h", "css_value_id.cc")

_INTERNAL_PREFIX = "-internal-"

# The modes of css_value_keywords.json5, and the test of css_parser_mode.h that each one stands for.
_MODES = {
    "UASheet": "IsUaSheetBehavior(mode)",
    "QuirksOrUASheet": "IsUaSheetBehavior(mode) || IsQuirksModeBehavior(mode)",
}


def _mode(keyword: ValueKeyword) -> str | None:
    """The mode of a keyword, where an internal one is the user agent sheets' alone, as Blink's writer has it."""
    internal = keyword.name.startswith(_INTERNAL_PREFIX)
    if internal and keyword.mode:
        raise UnhandledError(f"value keyword {keyword.name}: an internal keyword has the mode {keyword.mode}")
    if internal:
        return "UASheet"
    if keyword.mode == "UASheet" or keyword.mode not in (None, "", *_MODES):
        raise UnhandledError(f"value keyword {keyword.name}: the generator does not handle the mode {keyword.mode}")
    return keyword.mode or None


def _header(keywords: tuple[ValueKeyword, ...]) -> str:
    body: Lines = [
        "// A value keyword, with the value of Blink's CSSValueID, whose order ranges of",
        "// keywords rely on.",
        "enum class CssValueId : uint16_t {",
        "  kInvalid = 0,",
        *(f"  {keyword.enum_key} = {index}," for index, keyword in enumerate(keywords, 1)),
        "};",
        "",
        f"inline constexpr int kCssValueIdCount = {len(keywords) + 1};",
        "",
        "// The keyword that `name` names, in any case, or kInvalid.",
        "CssValueId CssValueIdFromName(std::u16string_view name);",
        "// The name of a keyword other than kInvalid, as Blink writes it.",
        "std::string_view CssValueName(CssValueId id);",
        "// Whether a style sheet or declaration in `mode` may use a keyword.",
        "bool IsValueAllowedInMode(CssValueId id, CssParserMode mode);",
    ]
    return frame_header(
        "MITTO_CSS_CSS_VALUE_ID_H_",
        ["<stdint.h>", "", "<string_view>", "", '"mitto/css/css_parser_mode.h"'],
        body,
    )


def _source(keywords: tuple[ValueKeyword, ...]) -> str:
    lowered = sorted((keyword.name.lower(), keyword.enum_key) for keyword in keywords)
    for (name, _), (following, _) in pairwise(lowered):
        if name == following:
            raise UnhandledError(f"value keyword {name}: two keywords have this name")
    body: Lines = [
        "namespace {",
        "",
        "constexpr std::string_view kNames[] = {",
        '    "",',
        *(f"    {string_literal(keyword.name)}," for keyword in keywords),
        "};",
        "static_assert(std::size(kNames) == kCssValueIdCount);",
        "",
        "struct Entry {",
        "  std::string_view name;",
        "  CssValueId id;",
        "};",
        "",
        "// By name, in lower case.",
        "constexpr Entry kByName[] = {",
        *(f"    {{{string_literal(name)}, CssValueId::{enum_key}}}," for name, enum_key in lowered),
        "};",
        "",
        f"constexpr size_t kLongestName = {max(len(name) for name, _ in lowered)};",
        "",
        "}  // namespace",
        "",
        "CssValueId CssValueIdFromName(std::u16string_view name) {",
        "  const Entry* entry = FindCssName<Entry>(kByName, name, kLongestName);",
        "  return entry ? entry->id : CssValueId::kInvalid;",
        "}",
        "",
        "std::string_view CssValueName(CssValueId id) {",
        "  DCHECK_NE(id, CssValueId::kInvalid);",
        "  return kNames[static_cast<size_t>(id)];",
        "}",
        "",
        "bool IsValueAllowedInMode(CssValueId id, CssParserMode mode) {",
        "  switch (id) {",
    ]
    for mode, test in _MODES.items():
        if of_mode := [keyword for keyword in keywords if _mode(keyword) == mode]:
            body += [f"    case CssValueId::{keyword.enum_key}:" for keyword in of_mode]
            body.append(f"      return {test};")
    body += ["    default:", "      return true;", "  }", "}"]
    return frame_source(
        "mitto/css/css_value_id.h",
        ["<stddef.h>", "", "<iterator>", "", '"base/check_op.h"', '"mitto/css/css_name_lookup.h"'],
        body,
    )


def write(model: StyleModel) -> dict[str, str]:
    """The header of the IDs and the tables of the names, by file name."""
    return {OUTPUTS[0]: _header(model.value_keywords), OUTPUTS[1]: _source(model.value_keywords)}
