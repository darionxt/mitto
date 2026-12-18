// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/css_parsing_utils.cc

#include "mitto/css/css_font_parsing.h"

#include <stddef.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "mitto/css/css_color_parsing.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_function_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parser_mode.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto::css_parsing_utils {

namespace {

bool IsFontFaceMode(const CssParserContext& context) {
  return context.mode() == CssParserMode::kCssFontFaceRuleMode;
}

// Whether a range may follow, whose start was just consumed.
bool MayBeRange(CssTokenStream& stream, const CssParserContext& context) {
  return IsFontFaceMode(context) && !stream.AtEnd();
}

scoped_refptr<const CssValueList> SpaceSeparated(CssValueList::Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

// A number from 1 to 1000. What calc() gives is clamped later.
scoped_refptr<const CssPrimitiveValue> ConsumeWeightNumber(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  // Looked at before it is consumed, so that in `font: 0/0 a` the size stays.
  const CssToken& token = stream.Peek();
  if (token.type == CssTokenType::kNumber &&
      (token.numeric_value < 1 || token.numeric_value > 1000)) {
    return nullptr;
  }
  return ConsumeNumber(stream, context, local_context,
                       CssValueRange::kNonNegative);
}

// Whether `oblique` may take the angle, which is at most 90 either way. As in
// Blink, in whatever unit it is, and calc() is not looked into.
bool IsAngleWithinLimits(const CssPrimitiveValue& angle) {
  const auto* literal = DynamicTo<CssNumericLiteralValue>(&angle);
  return !literal || std::abs(literal->DoubleValue()) <= 90.0;
}

bool IsAngleZero(const CssPrimitiveValue& angle) {
  const auto* literal = DynamicTo<CssNumericLiteralValue>(&angle);
  return literal && literal->DoubleValue() == 0.0;
}

// Consumes `normal`, or settings apart by commas, each a tag with a value.
template <typename Setting>
scoped_refptr<const CssValue> ConsumeFontSettings(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    scoped_refptr<const CssPrimitiveValue> (*consume_number)(
        CssTokenStream&,
        const CssParserContext&,
        CssParserLocalContext&)) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  CssValueList::Values settings;
  do {
    std::u16string tag = ConsumeFontTag(stream);
    if (tag.empty()) {
      return nullptr;
    }
    scoped_refptr<const CssPrimitiveValue> value =
        consume_number(stream, context, local_context);
    if (!value) {
      const scoped_refptr<const CssIdentifierValue> on_or_off =
          ConsumeIdent<CssValueId::kOn, CssValueId::kOff>(stream);
      const bool is_off =
          on_or_off && on_or_off->value_id() == CssValueId::kOff;
      value = CssNumericLiteralValue::Create(is_off ? 0 : 1, CssUnit::kNumber);
    }
    settings.push_back(
        base::MakeRefCounted<Setting>(std::move(tag), std::move(value)));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(settings));
}

// A palette with a percentage before it, after it or not at all.
std::optional<CssPaletteMixValue::Part> ConsumePaletteMixPart(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> palette =
      ConsumeFontPalette(stream, context, local_context);
  scoped_refptr<const CssPrimitiveValue> percentage =
      ConsumePercent(stream, context, local_context, CssValueRange::kAll);
  // Not again where the stream has not moved, as for color-mix().
  if (!palette && percentage) {
    palette = ConsumeFontPalette(stream, context, local_context);
  }
  const auto* literal = DynamicTo<CssNumericLiteralValue>(percentage.get());
  if (!palette || (literal && (literal->DoubleValue() < 0.0 ||
                               literal->DoubleValue() > 100.0))) {
    return std::nullopt;
  }
  return CssPaletteMixValue::Part(std::move(palette), std::move(percentage));
}

scoped_refptr<const CssValue> ConsumePaletteMixFunction(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  CssParserLocalContext::FunctionLocalContext function_context(
      CssValueId::kPaletteMix, local_context);
  scoped_refptr<const CssValue> result;
  {
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    std::optional<ColorInterpolationSpace> space = ColorInterpolationSpace();
    if (ConsumeIdent<CssValueId::kIn>(stream)) {
      space = ConsumeColorInterpolationSpace(stream, context);
    }
    // As in Blink, where the comma has to be there without a space, too.
    if (!space || !ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
    std::optional<CssPaletteMixValue::Part> first =
        ConsumePaletteMixPart(stream, context, local_context);
    if (!first || !ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
    std::optional<CssPaletteMixValue::Part> second =
        ConsumePaletteMixPart(stream, context, local_context);
    if (!second || !guard.Release()) {
      return nullptr;
    }
    result = base::MakeRefCounted<CssPaletteMixValue>(
        *std::move(first), *std::move(second), space->color_space,
        space->hue_interpolation);
  }
  stream.ConsumeWhitespace();
  return result;
}

}  // namespace

scoped_refptr<const CssValue> ConsumeFontFamily(
    CssTokenStream& stream,
    const CssParserContext& context) {
  CssValueList::Values families;
  do {
    scoped_refptr<const CssValue> family = ConsumeGenericFamily(stream);
    if (!family) {
      family = ConsumeFamilyName(stream, context.features());
    }
    if (!family) {
      return nullptr;
    }
    families.push_back(std::move(family));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(families));
}

scoped_refptr<const CssValueList> ConsumeNonGenericFamilyNames(
    CssTokenStream& stream,
    const CssParserContext& context) {
  CssValueList::Values families;
  do {
    scoped_refptr<const CssValue> family =
        ConsumeGenericFamily(stream)
            ? nullptr
            : ConsumeFamilyName(stream, context.features());
    if (!family) {
      return nullptr;
    }
    families.push_back(std::move(family));
  } while (ConsumeCommaIncludingWhitespace(stream));
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(families));
}

scoped_refptr<const CssValue> ConsumeFontSize(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    UnitlessQuirk unitless) {
  // As in Blink, a range of the keywords, which css_value_keywords.json5 keeps
  // in this order for it.
  const CssValueId id = stream.Peek().Id();
  if ((id >= CssValueId::kXxSmall && id <= CssValueId::kWebkitXxxLarge) ||
      id == CssValueId::kMath) {
    return ConsumeIdent(stream);
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kNonNegative, unitless);
}

scoped_refptr<const CssValue> ConsumeFontWeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  scoped_refptr<const CssValue> keyword =
      IsFontFaceMode(context)
          ? ConsumeIdent<CssValueId::kNormal, CssValueId::kBold,
                         CssValueId::kAuto>(stream)
          : ConsumeIdent<CssValueId::kNormal, CssValueId::kBold,
                         CssValueId::kBolder, CssValueId::kLighter>(stream);
  if (keyword) {
    return keyword;
  }
  scoped_refptr<const CssPrimitiveValue> start =
      ConsumeWeightNumber(stream, context, local_context);
  if (!start || !MayBeRange(stream, context)) {
    return start;
  }
  scoped_refptr<const CssPrimitiveValue> end =
      ConsumeWeightNumber(stream, context, local_context);
  return end ? SpaceSeparated({std::move(start), std::move(end)}) : nullptr;
}

scoped_refptr<const CssValue> ConsumeFontStyle(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNormal, CssValueId::kItalic>(stream)) {
    return keyword;
  }
  if (IsFontFaceMode(context) && stream.Peek().Id() == CssValueId::kAuto) {
    return ConsumeIdent(stream);
  }
  scoped_refptr<const CssIdentifierValue> oblique =
      ConsumeIdent<CssValueId::kOblique>(stream);
  if (!oblique) {
    return nullptr;
  }
  scoped_refptr<const CssPrimitiveValue> start =
      ConsumeAngle(stream, context, local_context);
  if (!start) {
    return oblique;
  }
  if (!IsAngleWithinLimits(*start)) {
    return nullptr;
  }
  CssValueList::Values angles = {std::move(start)};
  if (MayBeRange(stream, context)) {
    scoped_refptr<const CssPrimitiveValue> end =
        ConsumeAngle(stream, context, local_context);
    if (!end || !IsAngleWithinLimits(*end)) {
      return nullptr;
    }
    angles.push_back(std::move(end));
  }
  if (context.features().IsEnabled(
          bindings::RuntimeFeature::kFontStyleObliqueZeroDegreeAsNormal) &&
      std::ranges::all_of(angles,
                          [](const scoped_refptr<const CssValue>& angle) {
                            return IsAngleZero(To<CssPrimitiveValue>(*angle));
                          })) {
    return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNormal);
  }
  return base::MakeRefCounted<CssFontStyleRangeValue>(
      std::move(oblique), SpaceSeparated(std::move(angles)));
}

scoped_refptr<const CssValue> ConsumeFontStretch(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeFontStretchKeywordOnly(stream, context)) {
    return keyword;
  }
  scoped_refptr<const CssPrimitiveValue> start = ConsumePercent(
      stream, context, local_context, CssValueRange::kNonNegative);
  if (!start || !MayBeRange(stream, context)) {
    return start;
  }
  scoped_refptr<const CssPrimitiveValue> end = ConsumePercent(
      stream, context, local_context, CssValueRange::kNonNegative);
  return end ? SpaceSeparated({std::move(start), std::move(end)}) : nullptr;
}

scoped_refptr<const CssIdentifierValue> ConsumeFontStretchKeywordOnly(
    CssTokenStream& stream,
    const CssParserContext& context) {
  const CssValueId id = stream.Peek().Id();
  return id == CssValueId::kNormal ||
                 (id >= CssValueId::kUltraCondensed &&
                  id <= CssValueId::kUltraExpanded) ||
                 (id == CssValueId::kAuto && IsFontFaceMode(context))
             ? ConsumeIdent(stream)
             : nullptr;
}

scoped_refptr<const CssValue> ConsumeLineHeight(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kNormal) {
    return ConsumeIdent(stream);
  }
  if (scoped_refptr<const CssValue> number = ConsumeNumber(
          stream, context, local_context, CssValueRange::kNonNegative)) {
    return number;
  }
  return ConsumeLengthOrPercent(stream, context, local_context,
                                CssValueRange::kNonNegative);
}

scoped_refptr<const CssValue> ConsumeFontFeatureSettings(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeFontSettings<CssFontFeatureValue>(
      stream, context, local_context,
      [](CssTokenStream& number_stream, const CssParserContext& number_context,
         CssParserLocalContext& number_local_context) {
        return ConsumeInteger(number_stream, number_context,
                              number_local_context);
      });
}

scoped_refptr<const CssValue> ConsumeFontVariationSettings(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  return ConsumeFontSettings<CssFontVariationValue>(
      stream, context, local_context,
      [](CssTokenStream& number_stream, const CssParserContext& number_context,
         CssParserLocalContext& number_local_context) {
        return ConsumeNumber(number_stream, number_context,
                             number_local_context, CssValueRange::kAll);
      });
}

std::u16string ConsumeFontTag(CssTokenStream& stream) {
  static constexpr size_t kTagLength = 4;
  const CssToken& token = stream.Peek();
  if (token.type != CssTokenType::kString ||
      token.value.length() != kTagLength ||
      !std::ranges::all_of(token.value,
                           [](char16_t c) { return c >= 0x20 && c <= 0x7E; })) {
    return {};
  }
  return stream.ConsumeIncludingWhitespace().value;
}

scoped_refptr<const CssValue> ConsumeFontPalette(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (scoped_refptr<const CssValue> keyword =
          ConsumeIdent<CssValueId::kNormal, CssValueId::kLight,
                       CssValueId::kDark>(stream)) {
    return keyword;
  }
  if (stream.Peek().FunctionId() == CssValueId::kPaletteMix) {
    return ConsumePaletteMixFunction(stream, context, local_context);
  }
  return ConsumeDashedIdent(stream, context, local_context);
}

scoped_refptr<const CssValue> ConsumeMathDepth(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context) {
  if (stream.Peek().Id() == CssValueId::kAutoAdd) {
    return ConsumeIdent(stream);
  }
  if (scoped_refptr<const CssValue> integer =
          ConsumeInteger(stream, context, local_context)) {
    return integer;
  }
  if (stream.Peek().FunctionId() != CssValueId::kAdd) {
    return nullptr;
  }
  scoped_refptr<const CssValue> added;
  {
    const CssTokenStream::BlockGuard guard(stream);
    stream.ConsumeWhitespace();
    added = ConsumeInteger(stream, context, local_context);
    if (!added || !stream.AtEnd()) {
      return nullptr;
    }
  }
  stream.ConsumeWhitespace();
  return base::MakeRefCounted<CssFunctionValue>(
      CssValueId::kAdd, CssValueList::Separator::kComma,
      CssValueList::Values{std::move(added)});
}

}  // namespace mitto::css_parsing_utils
