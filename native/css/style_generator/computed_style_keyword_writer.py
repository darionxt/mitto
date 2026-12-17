# Copyright 2017 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.
#
# Copyright (C) 2007 Alexey Proskuryakov <ap@nypop.com>.
# Copyright (C) 2008, 2009, 2010, 2011 Apple Inc. All rights reserved.
# Copyright (C) 2009 Torch Mobile Inc. All rights reserved.
# (http://www.torchmobile.com/)
# Copyright (C) 2009 Jeff Schiller <codedread@gmail.com>
# Copyright (C) Research In Motion Limited 2010. All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
#
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
#
# THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
# IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
# OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
# IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
# INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
# NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
# DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
# THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
# (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
# THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

"""What each keyword of a property is in ComputedStyle: the functions that give an enum's value for a keyword, and the
keyword for a value."""

# Upstream: third_party/blink/renderer/build/scripts/core/css/make_css_value_id_mappings.py
# Upstream: third_party/blink/renderer/build/scripts/core/css/templates/css_value_id_mappings_generated.h.tmpl
# Upstream: third_party/blink/renderer/core/css/css_identifier_value_mappings.h
# Upstream: third_party/blink/renderer/core/css/css_value_id_mappings.h

from collections.abc import Mapping

from style_generator.cpp import Lines, frame_header, frame_source
from style_generator.errors import UnhandledError
from style_generator.model import StyleModel

__all__ = ["ALIASES", "OTHER_ENUMS", "OUTPUTS", "write"]

OUTPUTS: tuple[str, ...] = ("computed_style_keywords.h", "computed_style_keywords.cc")

_KEYWORD_TEMPLATES = frozenset({"keyword", "keyword_custom", "multi_keyword", "bitset_keyword"})

# The enums whose keywords Blink's data does not list, as Blink maps them by hand. A keyword has the enumerator of its
# own name, but for those that RENAMED names.
OTHER_ENUMS: Mapping[str, str] = {
    "AppearanceValue": (
        "none auto checkbox radio button listbox -internal-media-control menulist menulist-button meter progress-bar "
        "slider-vertical searchfield textfield textarea base-select base"
    ),
    "Containment": "none strict content size layout style paint inline-size",
    "ContentDistributionType": "space-between space-around space-evenly stretch",
    "ContentPosition": (
        "normal baseline last-baseline center start end flow-start flow-end flex-start flex-end left right"
    ),
    "EContainerType": "normal inline-size size scroll-state anchored",
    "EContinue": "normal collapse -webkit-legacy",
    "EDisplay": (
        "none inline block flow-root list-item inline-block table inline-table table-row-group table-header-group "
        "table-footer-group table-row table-column-group table-column table-cell table-caption -webkit-box "
        "-webkit-inline-box flex inline-flex grid inline-grid contents math ruby ruby-text grid-lanes "
        "inline-grid-lanes"
    ),
    "EMarginTrim": "none block block-start block-end",
    "EVerticalAlign": "top bottom middle baseline text-bottom text-top sub super -webkit-baseline-middle",
    "FlexWrapMode": "nowrap wrap wrap-reverse",
    "ItemPosition": (
        "legacy auto normal stretch baseline last-baseline anchor-center center start end flow-start flow-end "
        "self-start self-end flex-start flex-end left right"
    ),
    "LineCap": "butt round square",
    "LineJoin": "miter round bevel",
    "OverflowAlignment": "unsafe safe",
    "PageOrientation": "upright rotate-left rotate-right",
    "PositionVisibility": "always anchor-valid anchor-visible no-overflow",
    "ScrollBehavior": "auto smooth",
    "ScrollbarGutter": "auto stable both-edges",
    "SnapAlignment": "none start end center",
    "SnapAxis": "both x y block inline pair",
    "SnapStrictness": "proximity mandatory",
    "StyleFontDescription::Smoothing": "auto none antialiased subpixel-antialiased",
    "StyleFontDescription::TextRendering": "auto optimizespeed optimizelegibility geometricprecision",
    "StyleFontDescription::TextSpacingTrim": "normal trim-start space-all space-first",
    "TextBoxEdge::Type": "auto text cap ex alphabetic",
    "TextEmphasisFill": "filled open",
    "TextEmphasisMark": "none dot circle double-circle triangle sesame",
    "TextIndentFlags": "each-line hanging",
    "TextJustify": "none auto inter-word inter-character",
    "TextUnderlinePosition": "auto from-font under left right",
    "TimelineAxis": "block inline x y",
    "TouchAction": "none auto pan-left pan-right pan-x pan-up pan-down pan-y manipulation pinch-zoom",
    "TryTactic": "flip-block flip-inline flip-start flip-x flip-y",
    "WhiteSpaceCollapse": "collapse preserve preserve-breaks break-spaces",
    "WindRule": "nonzero evenodd",
}
_RENAMED: Mapping[str, Mapping[str, str]] = {
    "AppearanceValue": {
        "-internal-media-control": "kMediaControl",
        "searchfield": "kSearchField",
        "textarea": "kTextArea",
        "textfield": "kTextField",
    },
    "Containment": {
        "content": "kContainsContent",
        "inline-size": "kContainsInlineSize",
        "layout": "kContainsLayout",
        "none": "kContainsNone",
        "paint": "kContainsPaint",
        "size": "kContainsSize",
        "strict": "kContainsStrict",
        "style": "kContainsStyle",
    },
    "EContainerType": {
        "anchored": "kContainerTypeAnchored",
        "inline-size": "kContainerTypeInlineSize",
        "normal": "kContainerTypeNormal",
        "scroll-state": "kContainerTypeScrollState",
        "size": "kContainerTypeSize",
    },
    "EMarginTrim": {
        "none": "kMarginTrimNone",
        "block": "kMarginTrimBlock",
        "block-start": "kMarginTrimBlockStart",
        "block-end": "kMarginTrimBlockEnd",
    },
    "EVerticalAlign": {"-webkit-baseline-middle": "kBaselineMiddle"},
    "LineCap": {"butt": "kButtCap", "round": "kRoundCap", "square": "kSquareCap"},
    "LineJoin": {"bevel": "kBevelJoin", "miter": "kMiterJoin", "round": "kRoundJoin"},
    "ScrollbarGutter": {
        "auto": "kScrollbarGutterAuto",
        "both-edges": "kScrollbarGutterBothEdges",
        "stable": "kScrollbarGutterStable",
    },
    "StyleFontDescription::TextRendering": {
        "geometricprecision": "kGeometricPrecision",
        "optimizelegibility": "kOptimizeLegibility",
        "optimizespeed": "kOptimizeSpeed",
    },
    "WindRule": {"evenodd": "kEvenOdd", "nonzero": "kNonZero"},
}

# The keywords that compute to what another one does, also where the enum has an enumerator of their own.
ALIASES: Mapping[str, Mapping[str, str]] = {
    # outline-style alone takes auto.
    "EBorderStyle": {"auto": "kDotted"},
    "EBoxOrient": {"block-axis": "kVertical", "inline-axis": "kHorizontal"},
    "ECursor": {
        "-webkit-grab": "kGrab",
        "-webkit-grabbing": "kGrabbing",
        "-webkit-zoom-in": "kZoomIn",
        "-webkit-zoom-out": "kZoomOut",
    },
    "EDisplay": {"-webkit-flex": "kFlex", "-webkit-inline-flex": "kInlineFlex", "flow": "kBlock"},
    "ETextAlign": {"-internal-center": "kCenter", "-webkit-auto": "kStart"},
    # What -webkit-text-combine takes.
    "ETextCombine": {"horizontal": "kAll"},
    "ETextOrientation": {"sideways-right": "kSideways", "vertical-right": "kMixed"},
    "PositionVisibility": {"anchors-visible": "kAnchorVisible"},
    "TextJustify": {"distribute": "kInterCharacter"},
    "UnicodeBidi": {
        "-webkit-isolate": "kIsolate",
        "-webkit-isolate-override": "kIsolateOverride",
        "-webkit-plaintext": "kPlaintext",
    },
    "WritingMode": {
        "lr": "kHorizontalTb",
        "lr-tb": "kHorizontalTb",
        "rl": "kHorizontalTb",
        "rl-tb": "kHorizontalTb",
        "tb": "kVerticalRl",
        "tb-rl": "kVerticalRl",
    },
}


def _mappings(model: StyleModel) -> dict[str, dict[str, str]]:
    """The enumerator of each keyword, by enum, but for what ALIASES says of one."""
    enum_keys = {keyword.name: keyword.enum_key for keyword in model.value_keywords}

    def enumerator(type_name: str, keyword: str) -> str:
        if keyword not in enum_keys:
            raise UnhandledError(f"{type_name} has the keyword {keyword}, which css_value_keywords.json5 does not")
        return _RENAMED.get(type_name, {}).get(keyword, enum_keys[keyword])

    mappings: dict[str, dict[str, str]] = {}
    for property_ in model.properties.longhands:
        if property_.field_template in _KEYWORD_TEMPLATES:
            mappings.setdefault(str(property_.type_name), {}).update(
                {keyword: enumerator(property_.type_name, keyword) for keyword in property_.keywords}
            )
    for type_name, keywords in OTHER_ENUMS.items():
        if type_name in mappings:
            raise UnhandledError(f"Blink's data lists the keywords of {type_name} too")
        mappings[type_name] = {keyword: enumerator(type_name, keyword) for keyword in keywords.split()}
    for type_name in ALIASES:
        if type_name not in mappings:
            raise UnhandledError(f"no property has the type {type_name}, which has aliases")
    return dict(sorted(mappings.items()))


def _from_keyword(type_name: str, mapping: Mapping[str, str], enum_keys: Mapping[str, str]) -> Lines:
    lines = [
        "template <>",
        f"{type_name} FromKeyword<{type_name}>(CssValueId keyword) {{",
        "  switch (keyword) {",
    ]
    for keyword, enumerator in {**mapping, **ALIASES.get(type_name, {})}.items():
        lines += [f"    case CssValueId::{enum_keys[keyword]}:", f"      return {type_name}::{enumerator};"]
    return [*lines, "    default:", "      NOTREACHED();", "  }", "}", ""]


def _to_keyword(type_name: str, mapping: Mapping[str, str], enum_keys: Mapping[str, str]) -> Lines:
    aliases = ALIASES.get(type_name, {})
    keywords: dict[str, str] = {}
    for keyword, enumerator in mapping.items():
        if keyword in aliases:
            continue
        if enumerator in keywords:
            raise UnhandledError(
                f"{keywords[enumerator]} and {keyword} both compute to {type_name}::{enumerator}; add the one that "
                "Chrome does not show to ALIASES in native/css/style_generator/computed_style_keyword_writer.py"
            )
        keywords[enumerator] = keyword
    lines = [f"CssValueId ToKeyword({type_name} value) {{", "  switch (value) {"]
    for enumerator, keyword in keywords.items():
        lines += [f"    case {type_name}::{enumerator}:", f"      return CssValueId::{enum_keys[keyword]};"]
    return [*lines, "    default:", "      NOTREACHED();", "  }", "}", ""]


def write(model: StyleModel) -> dict[str, str]:
    """The declarations of the functions and their definitions, by file name."""
    enum_keys = {keyword.name: keyword.enum_key for keyword in model.value_keywords}
    from_keywords: Lines = []
    to_keywords: Lines = []
    definitions: Lines = []
    for type_name, mapping in _mappings(model).items():
        from_keywords += ["template <>", f"{type_name} FromKeyword<{type_name}>(CssValueId keyword);"]
        to_keywords.append(f"CssValueId ToKeyword({type_name} value);")
        definitions += _from_keyword(type_name, mapping, enum_keys) + _to_keyword(type_name, mapping, enum_keys)
    header = frame_header(
        "MITTO_CSS_COMPUTED_STYLE_KEYWORDS_H_",
        (
            '"mitto/css/computed_style_base_constants.h"',
            '"mitto/css/css_value_id.h"',
            '"mitto/style/computed_style_constants.h"',
            '"mitto/style/style_font.h"',
            '"mitto/style/style_text_types.h"',
        ),
        [
            "// What a keyword computes to, among those that a property with such values takes.",
            "template <typename T>",
            "T FromKeyword(CssValueId keyword);",
            "",
            *from_keywords,
            "",
            "// The keyword that a property with the value computes to, which must be one that a",
            "// keyword alone gives.",
            *to_keywords,
        ],
    )
    source = frame_source("mitto/css/computed_style_keywords.h", ['"base/notreached.h"'], definitions[:-1])
    return dict(zip(OUTPUTS, (header, source), strict=True))
