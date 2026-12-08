// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Upstream: third_party/blink/renderer/core/css/parser/css_parser.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_parser.h"

#include <optional>

#include "mitto/css/css_color_function_parser.h"
#include "mitto/css/css_parser_fast_paths.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/style_color.h"

namespace mitto {

namespace {

// css_parsing_utils::ConsumeColor() of an absolute color, for the color
// property in strict mode: a hex color or a color function that resolves
// when it is parsed. Its keywords, color-mix(), contrast-color(), alpha() and
// light-dark() give values that are not a CSSColor, so none here.
std::optional<Color> ConsumeAbsoluteColor(CssTokenStream& stream) {
  const CssToken& token = stream.Peek();
  // ParseHexColor().
  if (token.type == CssTokenType::kHash) {
    Color result;
    if (!Color::ParseHexColor(token.value, result)) {
      return std::nullopt;
    }
    stream.ConsumeIncludingWhitespace();
    return result;
  }

  // Parses the color inputs rgb(), rgba(), hsl(), hsla(), hwb(), lab(),
  // oklab(), lch(), oklch() and color(). https://www.w3.org/TR/css-color-4/
  ColorFunctionParser parser;
  return parser.ConsumeFunctionalSyntaxColor(stream);
}

}  // namespace

bool ParseColor(Color& color, std::u16string_view string) {
  if (string.empty()) {
    return false;
  }

  // The regular color parsers don't resolve named colors, so explicitly
  // handle these first.
  Color named_color;
  if (named_color.SetNamedColor(string)) {
    color = named_color;
    return true;
  }

  if (FastPathParseColor(string, color)) {
    return true;
  }

  // ParseSingleValue() of the color property: the value with whitespace
  // around it, and nothing else.
  CssTokenStream stream(string);
  stream.ConsumeWhitespace();
  const std::optional<Color> parsed = ConsumeAbsoluteColor(stream);
  if (!parsed) {
    return false;
  }
  stream.ConsumeWhitespace();
  if (!stream.AtEnd()) {
    return false;
  }
  color = *parsed;
  return true;
}

bool ParseSystemColor(Color& color, std::u16string_view string) {
  const std::optional<Color> system_color = DefaultSystemColor(string);
  if (!system_color) {
    return false;
  }
  color = *system_color;
  return true;
}

}  // namespace mitto
