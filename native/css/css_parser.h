// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSParser's entry points, which parse CSS from a string: a declaration's
// value, the declarations of a style attribute, the condition of
// CSS.supports(), and a color, as a color input sanitizes its value with
// ParseColor() and ParseSystemColor() (color_input_type.h).
//
// The CSS colors of the Runtime are these with color.h, color_data.cc,
// color_conversions.h, css_color_function_parser.h, css_parser_fast_paths.h
// and style_color.h.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_CSS_PARSER_H_
#define MITTO_CSS_CSS_PARSER_H_

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/color.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_value.h"

namespace mitto {

// Sets `unresolved_property`, which may be an alias but no custom property, to
// the value that `string` is, which `!important` may not end. The declaration's
// mode takes the place of the context's.
MutableCssPropertyValueSet::SetResult ParseCssValue(
    MutableCssPropertyValueSet& declaration,
    CssPropertyId unresolved_property,
    std::u16string_view string,
    bool important,
    const CssParserContext& context);
// As ParseCssValue() for a custom property, whose value in a keyframe is
// `is_animation_tainted`.
MutableCssPropertyValueSet::SetResult ParseCssValueForCustomProperty(
    MutableCssPropertyValueSet& declaration,
    std::u16string_view property_name,
    std::u16string_view value,
    bool important,
    const CssParserContext& context,
    bool is_animation_tainted);

// The value that `string` is for `unresolved_property`, which is no shorthand
// and no custom property, or null. References in it are an error.
scoped_refptr<const CssValue> ParseCssSingleValue(
    CssPropertyId unresolved_property,
    std::u16string_view string,
    const CssParserContext& context);

// The declarations of a style attribute, in the mode of `context`, which is
// the standard one only for an HTML element of a document not in quirks mode.
scoped_refptr<const CssPropertyValueSet> ParseInlineStyleDeclaration(
    std::u16string_view string,
    const CssParserContext& context);

// Whether `condition`, as @supports takes one but that a declaration needs no
// parentheses around it, is true: CSS.supports() with one argument.
bool ParseCssSupportsCondition(std::u16string_view condition,
                               const CssParserContext& context);

// CSSParser::ParseColor() in strict mode: whether `string` is a named color,
// or a value of the color property that parses to an absolute color, which
// it gives in `color`. A keyword such as currentcolor, transparent or a
// system color, a color that Blink resolves only with a style, such as
// color-mix() or a relative color, and anything else, are not. `features` are
// the Page's, as some functions of a color are there only with theirs.
bool ParseColor(Color& color,
                std::u16string_view string,
                const bindings::RuntimeFeatureSet& features);

// CSSParser::ParseSystemColor() in the light color scheme with no color
// provider: whether `string` is a system color keyword, whose color it
// gives in `color` (style_color.h).
bool ParseSystemColor(Color& color, std::u16string_view string);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_H_
