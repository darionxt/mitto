// Copyright 2014 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSSParser's entry points that read a CSS value from a string alone: for
// now ParseColor() and ParseSystemColor(), as a color input sanitizes its
// value with them (color_input_type.h). M9's style grows it to the rest of
// Blink's CSSParser.
//
// The CSS colors of the Runtime are these with color.h, color_data.cc,
// color_conversions.h, css_color_function_parser.h, css_parser_fast_paths.h
// and style_color.h.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#ifndef MITTO_CSS_CSS_PARSER_H_
#define MITTO_CSS_CSS_PARSER_H_

#include <string_view>

#include "mitto/css/color.h"

namespace mitto {

// CSSParser::ParseColor() in strict mode: whether `string` is a named color,
// or a value of the color property that parses to an absolute color, which
// it gives in `color`. A keyword such as currentcolor, transparent or a
// system color, a color that Blink resolves only with a style, such as
// color-mix() or a relative color, and anything else, are not.
bool ParseColor(Color& color, std::u16string_view string);

// CSSParser::ParseSystemColor() in the light color scheme with no color
// provider: whether `string` is a system color keyword, whose color it
// gives in `color` (style_color.h).
bool ParseSystemColor(Color& color, std::u16string_view string);

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PARSER_H_
