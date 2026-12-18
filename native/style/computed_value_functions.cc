// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The values that computed_value_functions.h declares, which the style
// generator writes.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc

#include "mitto/css/computed_value_functions.h"

#include <algorithm>
#include <initializer_list>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/css_length_value.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/shadow_list.h"
#include "mitto/style/style_font.h"

namespace mitto::computed_value_functions {

namespace {

using computed_value_conversion::AutoValue;
using computed_value_conversion::CommaSeparated;
using computed_value_conversion::IntegerValue;
using computed_value_conversion::KeywordValue;
using computed_value_conversion::NumberValue;
using computed_value_conversion::PixelValue;
using computed_value_conversion::SpaceSeparated;
using computed_value_conversion::ValueOf;

scoped_refptr<const CssValue> KeywordValues(
    std::initializer_list<CssValueId> keywords) {
  CssValueList::Values values;
  for (const CssValueId keyword : keywords) {
    values.push_back(KeywordValue(keyword));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> BorderWidth(int specified_width,
                                          int width,
                                          const ComputedStyle& style,
                                          CssValuePhase phase) {
  return PixelValue(
      phase == CssValuePhase::kComputedValue ? specified_width : width, style);
}

scoped_refptr<const CssValue> MinSize(const Length& size,
                                      const ComputedStyle& style,
                                      CssValuePhase phase) {
  // The least size of most boxes is 0 for auto.
  if (size.IsAuto() && phase == CssValuePhase::kResolvedValue &&
      (!style.IsFlexOrGridOrCustomItem() || style.IsEnsuredInDisplayNone())) {
    return PixelValue(0, style);
  }
  return ValueOf(size, style);
}

scoped_refptr<const CssValue> Spacing(const Length& spacing,
                                      const ComputedStyle& style) {
  // As Blink has it, a calculation goes without the element's own zoom alone.
  return spacing.IsFixed() ? PixelValue(spacing.Pixels(), style)
                           : CssValueOfLength(spacing, style.Zoom());
}

scoped_refptr<const CssValue> Shadows(const ShadowList* shadows,
                                      const ComputedStyle& style,
                                      bool has_spread) {
  if (!shadows) {
    return KeywordValue(CssValueId::kNone);
  }
  CssValueList::Values values;
  for (const ShadowData& shadow : shadows->Shadows()) {
    values.push_back(base::MakeRefCounted<CssShadowValue>(CssShadowValue::Parts{
        .x = PixelValue(shadow.offset.x(), style),
        .y = PixelValue(shadow.offset.y(), style),
        .blur = PixelValue(shadow.blur, style),
        .spread = has_spread ? PixelValue(shadow.spread, style) : nullptr,
        .style =
            shadow.style == ShadowStyle::kInset
                ? base::MakeRefCounted<CssIdentifierValue>(CssValueId::kInset)
                : nullptr,
        .color = ValueOf(shadow.color, style)}));
  }
  return CommaSeparated(std::move(values));
}

}  // namespace

scoped_refptr<const CssValue> ValueOfAppRegion(const ComputedStyle& style,
                                               CssValuePhase phase) {
  switch (style.DraggableRegionMode()) {
    case EDraggableRegionMode::kNone:
      return KeywordValue(CssValueId::kNone);
    case EDraggableRegionMode::kMove:
      return KeywordValue(CssValueId::kDrag);
    case EDraggableRegionMode::kNoDrag:
      return KeywordValue(CssValueId::kNoDrag);
  }
}

scoped_refptr<const CssValue> ValueOfBaselineShift(const ComputedStyle& style,
                                                   CssValuePhase phase) {
  switch (style.BaselineShiftType()) {
    case EBaselineShiftType::kSuper:
      return KeywordValue(CssValueId::kSuper);
    case EBaselineShiftType::kSub:
      return KeywordValue(CssValueId::kSub);
    case EBaselineShiftType::kLength:
      return ValueOf(style.BaselineShift(), style);
  }
}

scoped_refptr<const CssValue> ValueOfBorderBottomWidth(
    const ComputedStyle& style,
    CssValuePhase phase) {
  return BorderWidth(style.SpecifiedBorderBottomWidth(),
                     style.BorderBottomWidth(), style, phase);
}

scoped_refptr<const CssValue> ValueOfBorderLeftWidth(const ComputedStyle& style,
                                                     CssValuePhase phase) {
  return BorderWidth(style.SpecifiedBorderLeftWidth(), style.BorderLeftWidth(),
                     style, phase);
}

scoped_refptr<const CssValue> ValueOfBorderRightWidth(
    const ComputedStyle& style,
    CssValuePhase phase) {
  return BorderWidth(style.SpecifiedBorderRightWidth(),
                     style.BorderRightWidth(), style, phase);
}

scoped_refptr<const CssValue> ValueOfBorderTopWidth(const ComputedStyle& style,
                                                    CssValuePhase phase) {
  return BorderWidth(style.SpecifiedBorderTopWidth(), style.BorderTopWidth(),
                     style, phase);
}

scoped_refptr<const CssValue> ValueOfBoxShadow(const ComputedStyle& style,
                                               CssValuePhase phase) {
  return Shadows(style.BoxShadow(), style, /*has_spread=*/true);
}

scoped_refptr<const CssValue> ValueOfColor(const ComputedStyle& style,
                                           CssValuePhase phase) {
  return base::MakeRefCounted<CssColor>(style.GetCurrentColor());
}

scoped_refptr<const CssValue> ValueOfColorScheme(const ComputedStyle& style,
                                                 CssValuePhase phase) {
  if (style.ColorScheme().empty()) {
    return KeywordValue(CssValueId::kNormal);
  }
  CssValueList::Values values;
  for (const std::u16string& scheme : style.ColorScheme()) {
    values.push_back(base::MakeRefCounted<CssCustomIdentValue>(scheme));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfDisplay(const ComputedStyle& style,
                                             CssValuePhase phase) {
  switch (style.Display()) {
    case EDisplay::kBlockMath:
      return KeywordValues({CssValueId::kBlock, CssValueId::kMath});
    case EDisplay::kBlockRuby:
      return KeywordValues({CssValueId::kBlock, CssValueId::kRuby});
    case EDisplay::kInlineListItem:
      return KeywordValues({CssValueId::kInline, CssValueId::kListItem});
    case EDisplay::kFlowRootListItem:
      return KeywordValues({CssValueId::kFlowRoot, CssValueId::kListItem});
    case EDisplay::kInlineFlowRootListItem:
      return KeywordValues(
          {CssValueId::kInline, CssValueId::kFlowRoot, CssValueId::kListItem});
    default:
      return ValueOf(style.Display(), style);
  }
}

scoped_refptr<const CssValue> ValueOfFloat(const ComputedStyle& style,
                                           CssValuePhase phase) {
  return style.HasOutOfFlowPosition() ? KeywordValue(CssValueId::kNone)
                                      : ValueOf(style.Floating(), style);
}

scoped_refptr<const CssValue> ValueOfFontFamily(const ComputedStyle& style,
                                                CssValuePhase phase) {
  return ValueOf(style.GetFontDescription().families, style);
}

scoped_refptr<const CssValue> ValueOfFontLanguageOverride(
    const ComputedStyle& style,
    CssValuePhase phase) {
  const std::u16string& language = style.GetFontDescription().language_override;
  if (language.empty()) {
    return KeywordValue(CssValueId::kNormal);
  }
  return base::MakeRefCounted<CssStringValue>(language);
}

scoped_refptr<const CssValue> ValueOfFontSize(const ComputedStyle& style,
                                              CssValuePhase phase) {
  return PixelValue(style.GetFontDescription().computed_size, style);
}

scoped_refptr<const CssValue> ValueOfFontStyle(const ComputedStyle& style,
                                               CssValuePhase phase) {
  using StyleSyntax = StyleFontDescription::StyleSyntax;
  const StyleFontDescription& font = style.GetFontDescription();
  const float slope = std::clamp(font.style.value(), -90.0f, 90.0f);
  if (font.style_syntax == StyleSyntax::kItalicKeyword) {
    return KeywordValue(CssValueId::kItalic);
  }
  if (slope == fonts::kNormalSlopeValue) {
    return KeywordValue(CssValueId::kNormal);
  }
  if (font.style_syntax == StyleSyntax::kImplicitAngle &&
      slope == fonts::kItalicSlopeValue) {
    return KeywordValue(CssValueId::kOblique);
  }
  return base::MakeRefCounted<CssFontStyleRangeValue>(
      base::MakeRefCounted<CssIdentifierValue>(CssValueId::kOblique),
      base::MakeRefCounted<CssValueList>(
          CssValueList::Separator::kSpace,
          CssValueList::Values{
              CssNumericLiteralValue::Create(slope, CssUnit::kDegrees)}));
}

scoped_refptr<const CssValue> ValueOfLetterSpacing(const ComputedStyle& style,
                                                   CssValuePhase phase) {
  const Length& spacing = style.GetFontDescription().letter_spacing;
  return spacing.IsFixed() && spacing.IsZero()
             ? KeywordValue(CssValueId::kNormal)
             : Spacing(spacing, style);
}

scoped_refptr<const CssValue> ValueOfLineHeight(const ComputedStyle& style,
                                                CssValuePhase phase) {
  const Length& line_height = style.LineHeight();
  if (line_height.IsAuto()) {
    return KeywordValue(CssValueId::kNormal);
  }
  // A number, which is a percentage inside the style.
  if (phase == CssValuePhase::kComputedValue && line_height.IsPercent()) {
    return NumberValue(line_height.Percent() / 100.0);
  }
  return PixelValue(FloatValueForLength(
                        line_height, style.GetFontDescription().computed_size),
                    style);
}

scoped_refptr<const CssValue> ValueOfMarginTrim(const ComputedStyle& style,
                                                CssValuePhase phase) {
  return ValueOf(static_cast<EMarginTrim>(style.MarginTrim()), style);
}

scoped_refptr<const CssValue> ValueOfMinHeight(const ComputedStyle& style,
                                               CssValuePhase phase) {
  return MinSize(style.MinHeight(), style, phase);
}

scoped_refptr<const CssValue> ValueOfMinWidth(const ComputedStyle& style,
                                              CssValuePhase phase) {
  return MinSize(style.MinWidth(), style, phase);
}

scoped_refptr<const CssValue> ValueOfOutlineStyle(const ComputedStyle& style,
                                                  CssValuePhase phase) {
  return style.OutlineStyleIsAuto() ? AutoValue()
                                    : ValueOf(style.OutlineStyle(), style);
}

scoped_refptr<const CssValue> ValueOfOverlay(const ComputedStyle& style,
                                             CssValuePhase phase) {
  // Only an element in the top layer shows its own.
  return KeywordValue(CssValueId::kNone);
}

scoped_refptr<const CssValue> ValueOfPosition(const ComputedStyle& style,
                                              CssValuePhase phase) {
  return ValueOf(style.ComputedPosition(), style);
}

scoped_refptr<const CssValue> ValueOfTextEmphasisStyle(
    const ComputedStyle& style,
    CssValuePhase phase) {
  const TextEmphasisMark mark = style.GetTextEmphasisMark();
  if (mark == TextEmphasisMark::kCustom) {
    return ValueOf(style.TextEmphasisCustomMark(), style);
  }
  if (mark == TextEmphasisMark::kNone) {
    return KeywordValue(CssValueId::kNone);
  }
  if (style.GetTextEmphasisFill() == TextEmphasisFill::kFilled) {
    return SpaceSeparated({ValueOf(mark, style)});
  }
  return SpaceSeparated(
      {ValueOf(style.GetTextEmphasisFill(), style), ValueOf(mark, style)});
}

scoped_refptr<const CssValue> ValueOfTextIndent(const ComputedStyle& style,
                                                CssValuePhase phase) {
  scoped_refptr<const CssValue> length = ValueOf(style.TextIndent(), style);
  const TextIndentFlags flags = style.GetTextIndentFlags();
  if (flags == TextIndentFlags::kDefault) {
    return length;
  }
  CssValueList::Values values = {std::move(length)};
  if (HasAnyFlag(flags, TextIndentFlags::kHanging)) {
    values.push_back(KeywordValue(CssValueId::kHanging));
  }
  if (HasAnyFlag(flags, TextIndentFlags::kEachLine)) {
    values.push_back(KeywordValue(CssValueId::kEachLine));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ValueOfTextShadow(const ComputedStyle& style,
                                                CssValuePhase phase) {
  return Shadows(style.TextShadow(), style, /*has_spread=*/false);
}

scoped_refptr<const CssValue> ValueOfVerticalAlign(const ComputedStyle& style,
                                                   CssValuePhase phase) {
  return style.VerticalAlign() == EVerticalAlign::kLength
             ? ValueOf(style.GetVerticalAlignLength(), style)
             : ValueOf(style.VerticalAlign(), style);
}

scoped_refptr<const CssValue> ValueOfWebkitLineClamp(const ComputedStyle& style,
                                                     CssValuePhase phase) {
  if (!style.WebkitLineClamp()) {
    return KeywordValue(CssValueId::kNone);
  }
  return NumberValue(style.WebkitLineClamp());
}

scoped_refptr<const CssValue> ValueOfWebkitRubyPosition(
    const ComputedStyle& style,
    CssValuePhase phase) {
  switch (style.GetRubyPosition()) {
    case RubyPosition::kOver:
      return KeywordValue(CssValueId::kBefore);
    case RubyPosition::kUnder:
      return KeywordValue(CssValueId::kAfter);
  }
}

scoped_refptr<const CssValue> ValueOfWebkitTextCombine(
    const ComputedStyle& style,
    CssValuePhase phase) {
  return style.TextCombine() == ETextCombine::kAll
             ? KeywordValue(CssValueId::kHorizontal)
             : ValueOf(style.TextCombine(), style);
}

scoped_refptr<const CssValue> ValueOfWebkitTextDecorationsInEffect(
    const ComputedStyle& style,
    CssValuePhase phase) {
  return ValueOf(style.TextDecorationsInEffect(), style);
}

scoped_refptr<const CssValue> ValueOfWebkitTextOrientation(
    const ComputedStyle& style,
    CssValuePhase phase) {
  return style.GetTextOrientation() == ETextOrientation::kMixed
             ? KeywordValue(CssValueId::kVerticalRight)
             : ValueOf(style.GetTextOrientation(), style);
}

scoped_refptr<const CssValue> ValueOfWindowDrag(const ComputedStyle& style,
                                                CssValuePhase phase) {
  // It has no word for app-region's no-drag.
  return KeywordValue(style.DraggableRegionMode() == EDraggableRegionMode::kMove
                          ? CssValueId::kMove
                          : CssValueId::kNone);
}

scoped_refptr<const CssValue> ValueOfWordSpacing(const ComputedStyle& style,
                                                 CssValuePhase phase) {
  return Spacing(style.GetFontDescription().word_spacing, style);
}

scoped_refptr<const CssValue> ValueOfZIndex(const ComputedStyle& style,
                                            CssValuePhase phase) {
  return style.HasAutoZIndex() ? AutoValue() : IntegerValue(style.ZIndex());
}

}  // namespace mitto::computed_value_functions
