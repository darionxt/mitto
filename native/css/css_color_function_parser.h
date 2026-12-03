// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.
//
// Copyright 2024 The Chromium Authors Use of this source code is governed by a
// BSD-style license that can be found in the LICENSE file.
//
// The color functions rgb(), rgba(), hsl(), hsla(), hwb(), lab(), lch(),
// oklab(), oklch() and color(), as Blink's ColorFunctionParser parses them,
// to the absolute Color that Blink resolves when it parses one: each channel
// a number, a percentage, an angle for a hue, or none, with the legacy
// syntax of commas, and calc() of numbers and angles through
// css_math_expression.h.
//
// What Blink keeps unresolved until it computes a style gives no Color here:
// a relative color, "from" another color, and calc() in a channel of lab(),
// lch(), oklab() or oklch(). That comes with M9's style. Known Gaps:
// calc() of a percentage in a channel, and a math function other than
// calc(), -webkit-calc(), min(), max() and clamp(), such as pow(), which
// css_math_expression.h does not parse, so the color does not parse either,
// where Chrome resolves it.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_color_function_parser.cc
// Upstream: third_party/blink/renderer/core/css/color_function.h

#ifndef MITTO_CSS_CSS_COLOR_FUNCTION_PARSER_H_
#define MITTO_CSS_CSS_COLOR_FUNCTION_PARSER_H_

#include <array>
#include <optional>

#include "mitto/css/color.h"

namespace mitto {

class CssTokenStream;

class ColorFunctionParser {
 public:
  enum class ChannelType { kNone, kPercentage, kNumber, kRelative };

  ColorFunctionParser() = default;

  // The color of the function at the next token, which it consumes with the
  // whitespace after it; nullopt, consuming nothing, for another token, a
  // function that does not parse, and a color that Blink leaves unresolved.
  std::optional<Color> ConsumeFunctionalSyntaxColor(CssTokenStream& stream);

  static void MakePerColorSpaceAdjustments(
      bool is_relative_color,
      bool is_legacy_syntax,
      Color::ColorSpace color_space,
      std::array<std::optional<double>, 3>& channels,
      std::optional<double>& alpha);

 private:
  // A channel as it was written: its type, its value (in degrees for an
  // angle, as a percentage's number for a percentage), and whether a math
  // function gave it.
  struct Channel {
    ChannelType type = ChannelType::kNone;
    double value = 0;
    bool is_math_function = false;
  };

  bool ConsumeChannel(CssTokenStream& stream, int index);
  bool ConsumeAlpha(CssTokenStream& stream);
  bool AllChannelsAreResolvable() const;

  Color::ColorSpace color_space_ = Color::ColorSpace::kNone;
  std::array<Channel, 3> channels_;
  std::optional<Channel> alpha_;
  bool has_none_ = false;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_COLOR_FUNCTION_PARSER_H_
