// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parts of Blink's CSSParserFastPaths that decide what a value parses to:
// the color fast path, and the properties whose every value but a CSS-wide
// keyword is one keyword, with the keywords that each takes.
//
// The color fast path parses the simplest colors, hex colors and rgb(),
// rgba(), hsl() and hsla() of plain numbers, without tokenizing, in standard
// mode, which has no hashless hex colors. Blink's keyword answer gives the
// same result as a failure to CSSParser::ParseColor() (css_parser.h), which
// takes no keyword but named colors, so it is a failure here.
//
// Blink also parses some lengths and transforms here without tokenizing, to
// the values that its parsers give, only faster.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths.cc

#ifndef MITTO_CSS_CSS_PARSER_FAST_PATHS_H_
#define MITTO_CSS_CSS_PARSER_FAST_PATHS_H_

#include <string_view>

#include "mitto/css/color.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

// CSSParserFastPaths::ParseColor() in standard mode, with `context`'s features:
// whether `string`, of Latin-1 code units alone, is one of the colors that the
// fast path takes, which it gives in `color`.
bool FastPathParseColor(std::u16string_view string,
                        const CssParserContext& context,
                        Color& color);

// Whether IsValidKeywordPropertyAndValue() says all that the property takes.
bool IsHandledByKeywordFastPath(CssPropertyId property_id);

// Whether `property_id`, which IsHandledByKeywordFastPath(), takes the keyword
// in `context`. It takes no kInvalid.
bool IsValidKeywordPropertyAndValue(CssPropertyId property_id,
                                    CssValueId value_id,
                                    const CssParserContext& context);

// A border's or outline's style, but for an outline's `auto`.
bool IsBorderStyleValue(CssValueId value_id);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_FAST_PATHS_H_
