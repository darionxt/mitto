// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/zoom_adjusted_pixel_value.h

#include "mitto/style/computed_value_conversion.h"

#include <utility>

#include "base/check.h"
#include "base/containers/fixed_flat_map.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_box_values.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_family_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_quad_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/length.h"
#include "mitto/style/length_types.h"
#include "mitto/style/list_style_type_data.h"
#include "mitto/style/quotes_data.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_color_types.h"

namespace mitto::computed_value_conversion {

namespace {

using Values = CssValueList::Values;
using Font = StyleFontDescription;

scoped_refptr<const CssNumericLiteralValue> Literal(double value,
                                                    CssUnit unit) {
  return CssNumericLiteralValue::Create(value, unit);
}

scoped_refptr<const CssValue> StringValue(const std::u16string& text) {
  return base::MakeRefCounted<CssStringValue>(text);
}

// One of the colors of a list, where auto is the text's color.
scoped_refptr<const CssValue> ColorOrCurrent(const StyleAutoColor& color,
                                             const ComputedStyle& style) {
  return ValueOf(
      color.IsAutoColor() ? StyleColor::CurrentColor() : color.ToStyleColor(),
      style);
}

scoped_refptr<const CssValue> IntegerOrAuto(unsigned value) {
  return value ? IntegerValue(value) : AutoValue();
}

}  // namespace

scoped_refptr<const CssValue> KeywordValue(CssValueId keyword) {
  return base::MakeRefCounted<CssIdentifierValue>(keyword);
}

scoped_refptr<const CssValue> AutoOrNone(bool is_auto,
                                         const ComputedStyle& style) {
  return KeywordValue(is_auto ? CssValueId::kAuto : CssValueId::kNone);
}

scoped_refptr<const CssValue> IntegerValue(int value) {
  return Literal(value, CssUnit::kInteger);
}

scoped_refptr<const CssPrimitiveValue> NumberValue(double value) {
  return Literal(value, CssUnit::kNumber);
}

scoped_refptr<const CssValue> PercentageValue(double value) {
  return Literal(value, CssUnit::kPercentage);
}

scoped_refptr<const CssValue> PercentageValue(FontSelectionValue value,
                                              const ComputedStyle& style) {
  return PercentageValue(value.value());
}

scoped_refptr<const CssPrimitiveValue> PixelValue(float pixels,
                                                  const ComputedStyle& style) {
  return Literal(pixels / style.EffectiveZoom(), CssUnit::kPixels);
}

scoped_refptr<const CssValue> SpaceSeparated(Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSpace,
                                            std::move(values));
}

scoped_refptr<const CssValue> CommaSeparated(Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kComma,
                                            std::move(values));
}

// Lengths.

scoped_refptr<const CssValue> ValueOf(const Length& length,
                                      const ComputedStyle& style) {
  return length.IsFixed() ? PixelValue(length.Pixels(), style)
                          : CssValueOfLength(length, style.EffectiveZoom());
}

scoped_refptr<const CssValue> ValueOf(const LengthSize& size,
                                      const ComputedStyle& style) {
  return base::MakeRefCounted<CssValuePair>(
      ValueOf(size.Width(), style), ValueOf(size.Height(), style),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

scoped_refptr<const CssValue> ValueOf(const LengthBox& box,
                                      const ComputedStyle& style) {
  return base::MakeRefCounted<CssQuadValue>(
      ValueOf(box.Top(), style), ValueOf(box.Right(), style),
      ValueOf(box.Bottom(), style), ValueOf(box.Left(), style),
      CssQuadValue::TypeForSerialization::kSerializeAsRect);
}

scoped_refptr<const CssValue> ValueOf(const StyleIntrinsicLength& length,
                                      const ComputedStyle& style) {
  scoped_refptr<const CssValue> value =
      length.GetLength() ? ValueOf(*length.GetLength(), style)
                         : KeywordValue(CssValueId::kNone);
  return length.HasAuto() ? SpaceSeparated({AutoValue(), std::move(value)})
                          : value;
}

// Colors.

scoped_refptr<const CssValue> ValueOf(const StyleColor& color,
                                      const ComputedStyle& style) {
  return base::MakeRefCounted<CssColor>(style.ResolvedColor(color));
}

scoped_refptr<const CssValue> ValueOf(const StyleAutoColor& color,
                                      const ComputedStyle& style) {
  return color.IsAutoColor() ? AutoValue()
                             : ValueOf(color.ToStyleColor(), style);
}

scoped_refptr<const CssValue> ValueOf(const StyleCaretColor& color,
                                      const ComputedStyle& style) {
  scoped_refptr<const CssValue> fill = ColorOrCurrent(color.FillColor(), style);
  return color.TextColor().IsAutoColor()
             ? fill
             : SpaceSeparated(
                   {std::move(fill), ColorOrCurrent(color.TextColor(), style)});
}

scoped_refptr<const CssValue> ValueOf(const StyleScrollbarColor* color,
                                      const ComputedStyle& style) {
  return color ? SpaceSeparated({ValueOf(color->GetThumbColor(), style),
                                 ValueOf(color->GetTrackColor(), style)})
               : AutoValue();
}

// Boxes.

scoped_refptr<const CssValue> ValueOf(const StyleAspectRatio& ratio,
                                      const ComputedStyle& style) {
  if (ratio.GetTypeForComputedStyle() == EAspectRatioType::kAuto) {
    return AutoValue();
  }
  Values values;
  if (ratio.GetTypeForComputedStyle() == EAspectRatioType::kAutoAndRatio) {
    values.push_back(AutoValue());
  }
  values.push_back(base::MakeRefCounted<CssRatioValue>(
      NumberValue(ratio.GetRatio().width()),
      NumberValue(ratio.GetRatio().height())));
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(
    const std::optional<StyleOverflowClipMargin>& margin,
    const ComputedStyle& style) {
  using ReferenceBox = StyleOverflowClipMargin::ReferenceBox;
  Values values;
  if (margin) {
    switch (margin->GetReferenceBox()) {
      case ReferenceBox::kBorderBox:
        values.push_back(KeywordValue(CssValueId::kBorderBox));
        break;
      case ReferenceBox::kContentBox:
        values.push_back(KeywordValue(CssValueId::kContentBox));
        break;
      // The box where none is written.
      case ReferenceBox::kPaddingBox:
        break;
    }
    if (margin->GetMargin()) {
      values.push_back(PixelValue(margin->GetMargin(), style));
    }
  }
  if (values.empty()) {
    values.push_back(PixelValue(0, style));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const Superellipse& superellipse,
                                      const ComputedStyle& style) {
  return base::MakeRefCounted<CssSuperellipseValue>(
      NumberValue(superellipse.Parameter()));
}

// Text.

scoped_refptr<const CssValue> ValueOf(ETextTransform transform,
                                      const ComputedStyle& style) {
  const auto has = [transform](ETextTransform part) {
    return (transform & part) != ETextTransform::kNone;
  };
  if (transform == ETextTransform::kNone) {
    return KeywordValue(CssValueId::kNone);
  }
  if (transform == ETextTransform::kMathAuto) {
    return KeywordValue(CssValueId::kMathAuto);
  }
  Values values;
  if (has(ETextTransform::kCapitalize)) {
    values.push_back(KeywordValue(CssValueId::kCapitalize));
  } else if (has(ETextTransform::kUppercase)) {
    values.push_back(KeywordValue(CssValueId::kUppercase));
  } else if (has(ETextTransform::kLowercase)) {
    values.push_back(KeywordValue(CssValueId::kLowercase));
  }
  if (has(ETextTransform::kFullWidth)) {
    values.push_back(KeywordValue(CssValueId::kFullWidth));
  }
  if (has(ETextTransform::kFullSizeKana)) {
    values.push_back(KeywordValue(CssValueId::kFullSizeKana));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const ListStyleTypeData* data,
                                      const ComputedStyle& style) {
  if (!data) {
    return KeywordValue(CssValueId::kNone);
  }
  if (data->IsString()) {
    return StringValue(data->GetStringValue());
  }
  if (data->IsSymbols()) {
    return base::WrapRefCounted(&data->GetSymbols());
  }
  return base::MakeRefCounted<CssCustomIdentValue>(data->GetCounterStyleName());
}

scoped_refptr<const CssValue> ValueOf(const QuotesData* quotes,
                                      const ComputedStyle& style) {
  if (!quotes) {
    return AutoValue();
  }
  if (quotes->Pairs().empty()) {
    return KeywordValue(CssValueId::kNone);
  }
  Values values;
  for (const auto& [open, close] : quotes->Pairs()) {
    values.push_back(StringValue(open));
    values.push_back(StringValue(close));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const StyleHyphenateLimitChars& limits,
                                      const ComputedStyle& style) {
  if (limits == StyleHyphenateLimitChars()) {
    return AutoValue();
  }
  Values values = {IntegerOrAuto(limits.MinWordChars())};
  if (limits.MinBeforeChars() || limits.MinAfterChars()) {
    values.push_back(IntegerOrAuto(limits.MinBeforeChars()));
  }
  if (limits.MinAfterChars()) {
    values.push_back(IntegerValue(limits.MinAfterChars()));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const StyleInitialLetter& initial_letter,
                                      const ComputedStyle& style) {
  if (initial_letter.IsNormal()) {
    return KeywordValue(CssValueId::kNormal);
  }
  Values values = {NumberValue(initial_letter.Size())};
  if (initial_letter.IsIntegerSink()) {
    values.push_back(IntegerValue(initial_letter.Sink()));
  } else if (initial_letter.IsDrop()) {
    values.push_back(KeywordValue(CssValueId::kDrop));
  } else if (initial_letter.IsRaise()) {
    values.push_back(KeywordValue(CssValueId::kRaise));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const TabSize& tab_size,
                                      const ComputedStyle& style) {
  return tab_size.IsSpaces() ? NumberValue(tab_size.value)
                             : PixelValue(tab_size.value, style);
}

scoped_refptr<const CssValue> ValueOf(const TextBoxEdge& edge,
                                      const ComputedStyle& style) {
  return edge.IsUnderDefault() ? ValueOf(edge.Over(), style)
                               : SpaceSeparated({ValueOf(edge.Over(), style),
                                                 ValueOf(edge.Under(), style)});
}

scoped_refptr<const CssValue> ValueOf(const TextDecorationInset& inset,
                                      const ComputedStyle& style) {
  if (inset.GetStart().IsAuto()) {
    return AutoValue();
  }
  return base::MakeRefCounted<CssValuePair>(
      ValueOf(inset.GetStart(), style), ValueOf(inset.GetEnd(), style),
      CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
}

scoped_refptr<const CssValue> ValueOf(TextDecorationLine lines,
                                      const ComputedStyle& style) {
  switch (lines) {
    case TextDecorationLine::kNone:
      return KeywordValue(CssValueId::kNone);
    case TextDecorationLine::kSpellingError:
      return KeywordValue(CssValueId::kSpellingError);
    case TextDecorationLine::kGrammarError:
      return KeywordValue(CssValueId::kGrammarError);
    default:
      break;
  }
  const auto has = [lines](TextDecorationLine line) {
    return (lines & line) != TextDecorationLine::kNone;
  };
  Values values;
  if (has(TextDecorationLine::kUnderline)) {
    values.push_back(KeywordValue(CssValueId::kUnderline));
  }
  if (has(TextDecorationLine::kOverline)) {
    values.push_back(KeywordValue(CssValueId::kOverline));
  }
  if (has(TextDecorationLine::kLineThrough)) {
    values.push_back(KeywordValue(CssValueId::kLineThrough));
  }
  if (has(TextDecorationLine::kBlink)) {
    values.push_back(KeywordValue(CssValueId::kBlink));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(TextDecorationSkipSpaces spaces,
                                      const ComputedStyle& style) {
  if (spaces == TextDecorationSkipSpaces::kNone) {
    return KeywordValue(CssValueId::kNone);
  }
  if (spaces == TextDecorationSkipSpaces::kAll) {
    return KeywordValue(CssValueId::kAll);
  }
  Values values;
  if (HasAnyFlag(spaces, TextDecorationSkipSpaces::kStart)) {
    values.push_back(KeywordValue(CssValueId::kStart));
  }
  if (HasAnyFlag(spaces, TextDecorationSkipSpaces::kEnd)) {
    values.push_back(KeywordValue(CssValueId::kEnd));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const TextDecorationThickness& thickness,
                                      const ComputedStyle& style) {
  return thickness.IsFromFont() ? KeywordValue(CssValueId::kFromFont)
                                : ValueOf(thickness.Thickness(), style);
}

scoped_refptr<const CssValue> ValueOf(TextEmphasisPosition position,
                                      const ComputedStyle& style) {
  switch (position) {
    case TextEmphasisPosition::kOverRight:
      return SpaceSeparated({KeywordValue(CssValueId::kOver)});
    case TextEmphasisPosition::kOverLeft:
      return SpaceSeparated(
          {KeywordValue(CssValueId::kOver), KeywordValue(CssValueId::kLeft)});
    case TextEmphasisPosition::kUnderRight:
      return SpaceSeparated({KeywordValue(CssValueId::kUnder)});
    case TextEmphasisPosition::kUnderLeft:
      return SpaceSeparated(
          {KeywordValue(CssValueId::kUnder), KeywordValue(CssValueId::kLeft)});
    // Empty, as Chrome knows no auto here without its feature.
    case TextEmphasisPosition::kAuto:
      return SpaceSeparated({});
  }
}

scoped_refptr<const CssValue> ValueOf(const TextFit& fit,
                                      const ComputedStyle& style) {
  Values values;
  switch (fit.type) {
    case TextFitType::kNone:
      return SpaceSeparated({KeywordValue(CssValueId::kNone)});
    case TextFitType::kGrow:
      values.push_back(KeywordValue(CssValueId::kGrow));
      break;
    case TextFitType::kShrink:
      values.push_back(KeywordValue(CssValueId::kShrink));
      break;
  }
  switch (fit.target) {
    // What no keyword stands for.
    case TextFitTarget::kConsistent:
      break;
    case TextFitTarget::kPerLine:
      values.push_back(KeywordValue(CssValueId::kPerLine));
      break;
    case TextFitTarget::kPerLineAll:
      values.push_back(KeywordValue(CssValueId::kPerLineAll));
      break;
  }
  if (fit.scale_factor_limit) {
    values.push_back(PercentageValue(*fit.scale_factor_limit * 100));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const TextOverflowData& text_overflow,
                                      const ComputedStyle& style) {
  switch (text_overflow.GetType()) {
    case TextOverflowData::Type::kClip:
      return KeywordValue(CssValueId::kClip);
    case TextOverflowData::Type::kEllipsis:
      return KeywordValue(CssValueId::kEllipsis);
    case TextOverflowData::Type::kString:
      return StringValue(text_overflow.StringValue());
  }
}

scoped_refptr<const CssValue> ValueOf(const TextSizeAdjust& adjust,
                                      const ComputedStyle& style) {
  return adjust.IsAuto() ? AutoValue()
                         : PercentageValue(adjust.Multiplier() * 100);
}

scoped_refptr<const CssValue> ValueOf(TextUnderlinePosition position,
                                      const ComputedStyle& style) {
  if (position == TextUnderlinePosition::kAuto) {
    return AutoValue();
  }
  Values values;
  if (HasAnyFlag(position, TextUnderlinePosition::kFromFont)) {
    values.push_back(KeywordValue(CssValueId::kFromFont));
  } else if (HasAnyFlag(position, TextUnderlinePosition::kUnder)) {
    values.push_back(KeywordValue(CssValueId::kUnder));
  }
  if (HasAnyFlag(position, TextUnderlinePosition::kLeft)) {
    values.push_back(KeywordValue(CssValueId::kLeft));
  }
  if (HasAnyFlag(position, TextUnderlinePosition::kRight)) {
    values.push_back(KeywordValue(CssValueId::kRight));
  }
  return values.size() == 1 ? values.front()
                            : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const std::optional<std::u16string>& text,
                                      const ComputedStyle& style) {
  return text ? StringValue(*text) : AutoValue();
}

// Fonts.

scoped_refptr<const CssValue> ValueOf(
    const std::vector<fonts::FontFamily>& families,
    const ComputedStyle& style) {
  static constexpr auto kGenericFamilies =
      base::MakeFixedFlatMap<std::u16string_view, CssValueId>({
          {u"cursive", CssValueId::kCursive},
          {u"fantasy", CssValueId::kFantasy},
          {u"math", CssValueId::kMath},
          {u"monospace", CssValueId::kMonospace},
          {u"sans-serif", CssValueId::kSansSerif},
          {u"serif", CssValueId::kSerif},
          {u"system-ui", CssValueId::kSystemUi},
      });
  Values values;
  for (const fonts::FontFamily& family : families) {
    if (!family.is_generic) {
      values.push_back(base::MakeRefCounted<CssFontFamilyValue>(family.name));
      continue;
    }
    // Any other name is the standard family's, which -webkit-body stands for.
    const auto keyword = kGenericFamilies.find(family.name);
    values.push_back(KeywordValue(keyword == kGenericFamilies.end()
                                      ? CssValueId::kWebkitBody
                                      : keyword->second));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(FontSelectionValue value,
                                      const ComputedStyle& style) {
  return NumberValue(value.value());
}

scoped_refptr<const CssValue> ValueOf(Font::Kerning kerning,
                                      const ComputedStyle& style) {
  switch (kerning) {
    case Font::Kerning::kAuto:
      return AutoValue();
    case Font::Kerning::kNormal:
      return KeywordValue(CssValueId::kNormal);
    case Font::Kerning::kNone:
      return KeywordValue(CssValueId::kNone);
  }
}

scoped_refptr<const CssValue> ValueOf(
    const std::optional<Font::SizeAdjust>& size_adjust,
    const ComputedStyle& style) {
  if (!size_adjust || !size_adjust->value) {
    return KeywordValue(CssValueId::kNone);
  }
  scoped_refptr<const CssValue> number = NumberValue(*size_adjust->value);
  CssValueId metric;
  switch (size_adjust->metric) {
    case Font::SizeAdjust::Metric::kExHeight:
      return number;
    case Font::SizeAdjust::Metric::kCapHeight:
      metric = CssValueId::kCapHeight;
      break;
    case Font::SizeAdjust::Metric::kChWidth:
      metric = CssValueId::kChWidth;
      break;
    case Font::SizeAdjust::Metric::kIcWidth:
      metric = CssValueId::kIcWidth;
      break;
    case Font::SizeAdjust::Metric::kIcHeight:
      metric = CssValueId::kIcHeight;
      break;
  }
  return base::MakeRefCounted<CssValuePair>(
      KeywordValue(metric), std::move(number),
      CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
}

scoped_refptr<const CssValue> ValueOf(Font::VariantCaps caps,
                                      const ComputedStyle& style) {
  switch (caps) {
    case Font::VariantCaps::kNormal:
      return KeywordValue(CssValueId::kNormal);
    case Font::VariantCaps::kSmallCaps:
      return KeywordValue(CssValueId::kSmallCaps);
    case Font::VariantCaps::kAllSmallCaps:
      return KeywordValue(CssValueId::kAllSmallCaps);
    case Font::VariantCaps::kPetiteCaps:
      return KeywordValue(CssValueId::kPetiteCaps);
    case Font::VariantCaps::kAllPetiteCaps:
      return KeywordValue(CssValueId::kAllPetiteCaps);
    case Font::VariantCaps::kUnicase:
      return KeywordValue(CssValueId::kUnicase);
    case Font::VariantCaps::kTitlingCaps:
      return KeywordValue(CssValueId::kTitlingCaps);
  }
}

scoped_refptr<const CssValue> ValueOf(const Font::VariantEastAsian& east_asian,
                                      const ComputedStyle& style) {
  using Form = Font::VariantEastAsian::Form;
  using Width = Font::VariantEastAsian::Width;
  Values values;
  switch (east_asian.form) {
    case Form::kNormal:
      break;
    case Form::kJis78:
      values.push_back(KeywordValue(CssValueId::kJis78));
      break;
    case Form::kJis83:
      values.push_back(KeywordValue(CssValueId::kJis83));
      break;
    case Form::kJis90:
      values.push_back(KeywordValue(CssValueId::kJis90));
      break;
    case Form::kJis04:
      values.push_back(KeywordValue(CssValueId::kJis04));
      break;
    case Form::kSimplified:
      values.push_back(KeywordValue(CssValueId::kSimplified));
      break;
    case Form::kTraditional:
      values.push_back(KeywordValue(CssValueId::kTraditional));
      break;
  }
  switch (east_asian.width) {
    case Width::kNormal:
      break;
    case Width::kFull:
      values.push_back(KeywordValue(CssValueId::kFullWidth));
      break;
    case Width::kProportional:
      values.push_back(KeywordValue(CssValueId::kProportionalWidth));
      break;
  }
  if (east_asian.ruby) {
    values.push_back(KeywordValue(CssValueId::kRuby));
  }
  return values.empty() ? KeywordValue(CssValueId::kNormal)
                        : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(Font::VariantEmoji emoji,
                                      const ComputedStyle& style) {
  switch (emoji) {
    case Font::VariantEmoji::kNormal:
      return KeywordValue(CssValueId::kNormal);
    case Font::VariantEmoji::kText:
      return KeywordValue(CssValueId::kText);
    case Font::VariantEmoji::kEmoji:
      return KeywordValue(CssValueId::kEmoji);
    case Font::VariantEmoji::kUnicode:
      return KeywordValue(CssValueId::kUnicode);
  }
}

scoped_refptr<const CssValue> ValueOf(const Font::VariantLigatures& ligatures,
                                      const ComputedStyle& style) {
  using State = Font::LigaturesState;
  if (ligatures == Font::VariantLigatures{.common = State::kDisabled,
                                          .discretionary = State::kDisabled,
                                          .historical = State::kDisabled,
                                          .contextual = State::kDisabled}) {
    return KeywordValue(CssValueId::kNone);
  }
  Values values;
  const auto append = [&values](State state, CssValueId enabled,
                                CssValueId disabled) {
    if (state != State::kNormal) {
      values.push_back(
          KeywordValue(state == State::kEnabled ? enabled : disabled));
    }
  };
  append(ligatures.common, CssValueId::kCommonLigatures,
         CssValueId::kNoCommonLigatures);
  append(ligatures.discretionary, CssValueId::kDiscretionaryLigatures,
         CssValueId::kNoDiscretionaryLigatures);
  append(ligatures.historical, CssValueId::kHistoricalLigatures,
         CssValueId::kNoHistoricalLigatures);
  append(ligatures.contextual, CssValueId::kContextual,
         CssValueId::kNoContextual);
  return values.empty() ? KeywordValue(CssValueId::kNormal)
                        : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(const Font::VariantNumeric& numeric,
                                      const ComputedStyle& style) {
  using Figure = Font::VariantNumeric::Figure;
  using Spacing = Font::VariantNumeric::Spacing;
  using Fraction = Font::VariantNumeric::Fraction;
  Values values;
  if (numeric.figure != Figure::kNormal) {
    values.push_back(KeywordValue(numeric.figure == Figure::kLining
                                      ? CssValueId::kLiningNums
                                      : CssValueId::kOldstyleNums));
  }
  if (numeric.spacing != Spacing::kNormal) {
    values.push_back(KeywordValue(numeric.spacing == Spacing::kProportional
                                      ? CssValueId::kProportionalNums
                                      : CssValueId::kTabularNums));
  }
  if (numeric.fraction != Fraction::kNormal) {
    values.push_back(KeywordValue(numeric.fraction == Fraction::kDiagonal
                                      ? CssValueId::kDiagonalFractions
                                      : CssValueId::kStackedFractions));
  }
  if (numeric.ordinal) {
    values.push_back(KeywordValue(CssValueId::kOrdinal));
  }
  if (numeric.slashed_zero) {
    values.push_back(KeywordValue(CssValueId::kSlashedZero));
  }
  return values.empty() ? KeywordValue(CssValueId::kNormal)
                        : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(Font::VariantPosition position,
                                      const ComputedStyle& style) {
  switch (position) {
    case Font::VariantPosition::kNormal:
      return KeywordValue(CssValueId::kNormal);
    case Font::VariantPosition::kSub:
      return KeywordValue(CssValueId::kSub);
    case Font::VariantPosition::kSuper:
      return KeywordValue(CssValueId::kSuper);
  }
}

scoped_refptr<const CssValue> ValueOf(
    const std::vector<Font::Setting<int>>& settings,
    const ComputedStyle& style) {
  if (settings.empty()) {
    return KeywordValue(CssValueId::kNormal);
  }
  Values values;
  for (const auto& setting : settings) {
    values.push_back(base::MakeRefCounted<CssFontFeatureValue>(
        base::ASCIIToUTF16(setting.tag), NumberValue(setting.value)));
  }
  return CommaSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOf(
    const std::vector<Font::Setting<float>>& settings,
    const ComputedStyle& style) {
  if (settings.empty()) {
    return KeywordValue(CssValueId::kNormal);
  }
  Values values;
  for (const auto& setting : settings) {
    values.push_back(base::MakeRefCounted<CssFontVariationValue>(
        base::ASCIIToUTF16(setting.tag), NumberValue(setting.value)));
  }
  return CommaSeparated(std::move(values));
}

}  // namespace mitto::computed_value_conversion
