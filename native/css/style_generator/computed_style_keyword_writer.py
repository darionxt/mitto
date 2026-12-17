# Copyright 2017 The Chromium Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file of Chromium's source tree.

"""What each keyword of a property is in ComputedStyle: the functions that give an enum's value for a keyword."""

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
    "EContinue": "normal collapse -webkit-legacy",
    "EDisplay": (
        "none inline block flow-root list-item inline-block table inline-table table-row-group table-header-group "
        "table-footer-group table-row table-column-group table-column table-cell table-caption -webkit-box "
        "-webkit-inline-box flex inline-flex grid inline-grid contents math ruby ruby-text grid-lanes "
        "inline-grid-lanes"
    ),
    "EMarginTrim": "none block block-start block-end",
    "EVerticalAlign": "top bottom middle baseline text-bottom text-top sub super -webkit-baseline-middle",
    "LineCap": "butt round square",
    "LineJoin": "miter round bevel",
    "PageOrientation": "upright rotate-left rotate-right",
    "ScrollBehavior": "auto smooth",
    "StyleFontDescription::Smoothing": "auto none antialiased subpixel-antialiased",
    "StyleFontDescription::TextRendering": "auto optimizespeed optimizelegibility geometricprecision",
    "StyleFontDescription::TextSpacingTrim": "normal trim-start space-all space-first",
    "TextBoxEdge::Type": "auto text cap ex alphabetic",
    "TextEmphasisFill": "filled open",
    "TextEmphasisMark": "none dot circle double-circle triangle sesame",
    "TextIndentFlags": "each-line hanging",
    "TextJustify": "none auto inter-word inter-character",
    "TextUnderlinePosition": "auto from-font under left right",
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
    "EMarginTrim": {
        "none": "kMarginTrimNone",
        "block": "kMarginTrimBlock",
        "block-start": "kMarginTrimBlockStart",
        "block-end": "kMarginTrimBlockEnd",
    },
    "EVerticalAlign": {"-webkit-baseline-middle": "kBaselineMiddle"},
    "LineCap": {"butt": "kButtCap", "round": "kRoundCap", "square": "kSquareCap"},
    "LineJoin": {"bevel": "kBevelJoin", "miter": "kMiterJoin", "round": "kRoundJoin"},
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
    "EDisplay": {"-webkit-flex": "kFlex", "-webkit-inline-flex": "kInlineFlex", "flow": "kBlock"},
    "ETextAlign": {"-internal-center": "kCenter", "-webkit-auto": "kStart"},
    # What -webkit-text-combine takes.
    "ETextCombine": {"horizontal": "kAll"},
    "ETextOrientation": {"sideways-right": "kSideways", "vertical-right": "kMixed"},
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
    """The enumerator of each keyword, by enum."""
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
    for type_name, aliases in ALIASES.items():
        if type_name not in mappings:
            raise UnhandledError(f"no property has the type {type_name}, which has aliases")
        mappings[type_name] |= aliases
    return dict(sorted(mappings.items()))


def write(model: StyleModel) -> dict[str, str]:
    """The declarations of the functions and their definitions, by file name."""
    enum_keys = {keyword.name: keyword.enum_key for keyword in model.value_keywords}
    declarations: Lines = []
    definitions: Lines = []
    for type_name, mapping in _mappings(model).items():
        signature = f"{type_name} FromKeyword<{type_name}>(CssValueId keyword)"
        declarations += ["template <>", f"{signature};"]
        definitions += ["template <>", f"{signature} {{", "  switch (keyword) {"]
        for keyword, enumerator in mapping.items():
            definitions += [
                f"    case CssValueId::{enum_keys[keyword]}:",
                f"      return {type_name}::{enumerator};",
            ]
        definitions += ["    default:", "      NOTREACHED();", "  }", "}", ""]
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
            *declarations,
        ],
    )
    source = frame_source("mitto/css/computed_style_keywords.h", ['"base/notreached.h"'], definitions[:-1])
    return dict(zip(OUTPUTS, (header, source), strict=True))
