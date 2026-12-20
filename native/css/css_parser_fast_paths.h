// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The parts of Blink's CSSParserFastPaths that decide what a value parses to:
// the colors and lengths that parse without a tokenizer where they stand alone,
// and the properties whose every value but a CSS-wide keyword is one keyword,
// with the keywords that each takes.
//
// The color fast path parses the simplest colors: hex colors and rgb(), rgba(),
// hsl() and hsla() of plain numbers. Blink's keyword answer gives the same
// result as a failure to CSSParser::ParseColor() (css_parser.h), which takes no
// keyword but named colors, so it is a failure here.
//
// Blink also parses a property's keywords here, to the values that its parsers
// give, only faster.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths.h
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths.cc

#ifndef MITTO_CSS_CSS_PARSER_FAST_PATHS_H_
#define MITTO_CSS_CSS_PARSER_FAST_PATHS_H_

#include <string_view>

#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/color.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssValue;

// CSSParserFastPaths::ParseColor(): whether `string`, of Latin-1 code units
// alone, is one of the colors that the fast path takes, which it gives in
// `color`.
bool FastPathParseColor(std::u16string_view string,
                        const bindings::RuntimeFeatureSet& features,
                        CssParserMode mode,
                        Color& color);

// CSSParserFastPaths::MaybeParseValue(), for what it gives otherwise than the
// parser does: the length, percentage or color that `string` alone is as the
// value of a longhand, or null. It leaves out the decimals of a number past the
// seventh, reads any three or six hexadecimal digits as a color in quirks mode,
// and gives the one color of a gap's rule without the list around it.
scoped_refptr<const CssValue> FastPathParseValue(
    CssPropertyId property_id,
    std::u16string_view string,
    const CssParserContext& context);

// Whether MaybeParseValue() takes `string`, which is one keyword alone, if the
// property does: a CSS-wide keyword, or any of a property whose value is a
// color or that IsHandledByKeywordFastPath(). As the fast path does not ask
// what holds a declaration, script can set such a property in an @font-face
// rule.
bool FastPathTakesKeyword(CssPropertyId property_id,
                          std::u16string_view string,
                          const bindings::RuntimeFeatureSet& features);

// Whether IsValidKeywordPropertyAndValue() says all that the property takes.
bool IsHandledByKeywordFastPath(CssPropertyId property_id);

// Whether `property_id`, which IsHandledByKeywordFastPath(), takes the keyword
// in `context`. It takes no kInvalid.
bool IsValidKeywordPropertyAndValue(CssPropertyId property_id,
                                    CssValueId value_id,
                                    const CssParserContext& context);

// A border's or outline's style, but for an outline's `auto`.
bool IsBorderStyleValue(CssValueId value_id);

// One of the system's fonts that `font` takes.
bool IsValidSystemFont(CssValueId value_id);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_FAST_PATHS_H_
