// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The part of css_parsing_utils.h that parses colors, where Blink has it in
// one file with the rest. The functions that take channels are
// css_color_function_parser.h's.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_CSS_COLOR_PARSING_H_
#define MITTO_CSS_CSS_COLOR_PARSING_H_

#include <optional>

#include "base/functional/function_ref.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/css/color.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

namespace css_parsing_utils {

// Which colors a value may have.
enum class AllowedColors {
  kAll,
  // Those that no element, property or color scheme changes:
  // https://drafts.csswg.org/css-color-5/#absolute-color
  kAbsolute,
};

// Whether a channel or percentage of such a color may be `value`, which is true
// for null.
bool IsAllowedColorValue(const CssValue* value, AllowedColors allowed_colors);

// Consumes a <color> with the whitespace after it: a keyword's
// CssIdentifierValue, or one of css_color_values.h's. Without one it returns
// null and leaves the stream where it was.
// https://drafts.csswg.org/css-color-5/#color-syntax
scoped_refptr<const CssValue> ConsumeColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    AllowedColors allowed_colors = AllowedColors::kAll);

// In quirks mode, also the digits of a hex color without its hash:
// https://quirks.spec.whatwg.org/#the-hashless-hex-color-quirk
scoped_refptr<const CssValue> ConsumeColorMaybeQuirky(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// auto | <color>
scoped_refptr<const CssValue> ConsumeAutoOrColor(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

// light-dark() of two values that `consume_value` consumes, or null for
// another function too: https://www.w3.org/TR/css-color-5/#light-dark
scoped_refptr<const CssValue> ConsumeLightDark(
    CssTokenStream& stream,
    base::FunctionRef<scoped_refptr<const CssValue>()> consume_value);

struct ColorInterpolationSpace {
  // https://drafts.csswg.org/css-color-5/#color-mix-space
  Color::ColorSpace color_space = Color::ColorSpace::kOklab;
  Color::HueInterpolationMethod hue_interpolation =
      Color::HueInterpolationMethod::kShorter;
};

// Consumes what follows the `in` of color-mix() and palette-mix(): a color
// space, with a way around its hue, if it has one.
std::optional<ColorInterpolationSpace> ConsumeColorInterpolationSpace(
    CssTokenStream& stream,
    const CssParserContext& context);

// https://svgwg.org/svg2-draft/painting.html#SpecifyingPaint, under the name
// that Blink's css_properties.json5 has.
scoped_refptr<const CssValue> ConsumeSVGPaint(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context);

}  // namespace css_parsing_utils

}  // namespace mitto

#endif  // MITTO_CSS_CSS_COLOR_PARSING_H_
