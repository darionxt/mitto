// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The color fast path of Blink's CSSParserFastPaths, which parses the
// simplest colors, hex colors and rgb(), rgba(), hsl() and hsla() of plain
// numbers, without tokenizing, in standard mode, which has no hashless hex
// colors. Blink's keyword answer gives the same result as a failure to
// CSSParser::ParseColor() (css_parser.h), which takes no keyword but named
// colors, so it is a failure here. The rest of the fast paths, for other
// properties, comes with M9's style.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser_fast_paths.cc

#ifndef MITTO_CSS_CSS_PARSER_FAST_PATHS_H_
#define MITTO_CSS_CSS_PARSER_FAST_PATHS_H_

#include <string_view>

#include "mitto/css/color.h"

namespace mitto {

// CSSParserFastPaths::ParseColor() in standard mode: whether `string`, of
// Latin-1 code units alone, is one of the colors that the fast path takes,
// which it gives in `color`.
bool FastPathParseColor(std::u16string_view string, Color& color);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_FAST_PATHS_H_
