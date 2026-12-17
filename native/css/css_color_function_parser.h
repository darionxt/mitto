// Copyright 2023 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The color functions rgb(), rgba(), hsl(), hsla(), hwb(), lab(), lch(),
// oklab(), oklch(), color() and alpha(), as Blink's ColorFunctionParser parses
// them. A function whose channels are all known gives its color. What needs a
// style gives a value that keeps its parts: a relative color, "from" another
// color, a channel with a unit such as em, and any calc() in a channel of
// lab(), lch(), oklab() or oklch().
//
// Upstream: third_party/blink/renderer/core/css/properties/css_color_function_parser.cc
// Upstream: third_party/blink/renderer/core/css/color_function.h

#ifndef MITTO_CSS_CSS_COLOR_FUNCTION_PARSER_H_
#define MITTO_CSS_CSS_COLOR_FUNCTION_PARSER_H_

#include <array>
#include <optional>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/color.h"
#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssParserContext;
class CssParserLocalContext;
class CssTokenStream;

// Parses one function.
class ColorFunctionParser {
  STACK_ALLOCATED();

 public:
  enum class ChannelType { kNone, kPercentage, kNumber, kRelative };

  ColorFunctionParser(const CssParserContext& context,
                      CssParserLocalContext& local_context,
                      css_parsing_utils::AllowedColors allowed_colors);
  ColorFunctionParser(const ColorFunctionParser&) = delete;
  ColorFunctionParser& operator=(const ColorFunctionParser&) = delete;
  ~ColorFunctionParser();

  // The color of the function at the next token, which is consumed with the
  // whitespace after it: a CssColor, a CssRelativeColorValue or a
  // CssUnresolvedColorValue. Null, with nothing consumed, for another token
  // and a function that does not parse.
  scoped_refptr<const CssValue> ConsumeFunctionalSyntaxColor(
      CssTokenStream& stream);

  // The same for alpha().
  // https://drafts.csswg.org/css-color-5/#relative-alpha
  scoped_refptr<const CssValue> ConsumeRelativeAlphaFunction(
      CssTokenStream& stream);

  // The number that equals 100% for each channel of a color space, or NaN for a
  // hue, and the keyword that a relative color names each channel with.
  static std::array<double, 3> ChannelPercentages(
      Color::ColorSpace color_space);
  static std::array<CssValueId, 3> ChannelNames(Color::ColorSpace color_space);

  static void MakePerColorSpaceAdjustments(
      bool is_relative_color,
      bool is_legacy_syntax,
      Color::ColorSpace color_space,
      std::array<std::optional<double>, 3>& channels,
      std::optional<double>& alpha);

 private:
  struct Channel {
    ChannelType type = ChannelType::kNone;
    // A primitive value, none or the name of a channel.
    scoped_refptr<const CssValue> value;
  };

  bool IsRelativeColor() const { return !!origin_color_; }

  bool ConsumeColorSpaceAndOriginColor(CssTokenStream& stream,
                                       CssValueId function_id);
  bool ConsumeChannel(CssTokenStream& stream, int index);
  bool ConsumeAlpha(CssTokenStream& stream);
  // Whether the channels' types are ones that a function with commas takes.
  bool LegacyChannelTypesAreValid() const;
  bool AllChannelsAreResolvable() const;
  Color ResolveColor(bool is_legacy_syntax) const;

  const CssParserContext& context_;
  CssParserLocalContext& local_context_;
  const css_parsing_utils::AllowedColors allowed_colors_;

  Color::ColorSpace color_space_ = Color::ColorSpace::kNone;
  // The color after from.
  scoped_refptr<const CssValue> origin_color_;
  // The names that stand for the origin color's channels.
  CssColorChannelMap channel_names_;
  std::array<Channel, 3> channels_;
  std::optional<Channel> alpha_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_COLOR_FUNCTION_PARSER_H_
