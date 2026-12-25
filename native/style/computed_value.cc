// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/css_property.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/css/properties/shorthands/shorthands_custom.cc

#include "mitto/style/computed_value.h"

#include <array>
#include <initializer_list>
#include <optional>
#include <utility>

#include "base/containers/fixed_flat_map.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/no_destructor.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_color_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/computed_value_layout.h"
#include "mitto/style/computed_value_paint.h"
#include "mitto/style/computed_value_table.h"
#include "mitto/style/length_types.h"
#include "mitto/style/logical_property.h"
#include "mitto/style/style_color.h"
#include "mitto/style/style_font.h"

namespace mitto {

namespace {

using computed_value_conversion::KeywordValue;
using computed_value_conversion::LayerPositionsValue;
using computed_value_conversion::PixelValue;
using computed_value_conversion::SpaceSeparated;
using computed_value_conversion::ValueOf;

using Values = CssValueList::Values;

bool IsKeyword(const CssValue& value, CssValueId keyword) {
  const auto* const identifier = DynamicTo<CssIdentifierValue>(&value);
  return identifier && identifier->value_id() == keyword;
}

bool IsNormal(const CssValue& value) {
  return IsKeyword(value, CssValueId::kNormal);
}

scoped_refptr<const CssValue> SlashSeparated(Values values) {
  return base::MakeRefCounted<CssValueList>(CssValueList::Separator::kSlash,
                                            std::move(values));
}

// The longhands of a shorthand that has the same ones whatever feature is on.
base::span<const CssPropertyId> LonghandsOf(CssPropertyId shorthand) {
  static const base::NoDestructor<bindings::RuntimeFeatureSet> features(
      bindings::RuntimeFeatureSet::Stable());
  return ShorthandForProperty(shorthand, *features).longhands;
}

// How many of a shorthand's four sides it writes, as it leaves out the last
// ones that the others imply.
template <typename T>
size_t WrittenSides(const T& top,
                    const T& right,
                    const T& bottom,
                    const T& left) {
  if (!(left == right)) {
    return 4;
  }
  if (!(bottom == top)) {
    return 3;
  }
  return right == top ? 1 : 2;
}

// The values of one shorthand's longhands.
class ShorthandValues {
  STACK_ALLOCATED();

 public:
  ShorthandValues(CssPropertyId shorthand,
                  const ComputedStyle& style,
                  CssValuePhase phase,
                  const UsedLengths* used_lengths)
      : shorthand_(shorthand),
        style_(style),
        phase_(phase),
        used_lengths_(used_lengths) {}
  ShorthandValues(const ShorthandValues&) = delete;
  ShorthandValues& operator=(const ShorthandValues&) = delete;

  // All of them.
  scoped_refptr<const CssValue> List() const {
    return SpaceSeparated(Longhands());
  }
  scoped_refptr<const CssValue> SlashList() const {
    return SlashSeparated(Longhands());
  }
  // Those of the four sides, in CSS's order.
  scoped_refptr<const CssValue> Sides() const {
    Values values = Longhands();
    CHECK_EQ(values.size(), 4u);
    values.resize(WrittenSides(*values[0], *values[1], *values[2], *values[3]));
    return SpaceSeparated(std::move(values));
  }
  // Those of two sides.
  scoped_refptr<const CssValue> Pair() const {
    Values values = Longhands();
    CHECK_EQ(values.size(), 2u);
    return base::MakeRefCounted<CssValuePair>(
        std::move(values[0]), std::move(values[1]),
        CssValuePair::IdenticalValuesPolicy::kDropIdenticalValues);
  }
  // The same as a list.
  scoped_refptr<const CssValue> DistinctPair() const {
    Values values = Longhands();
    CHECK_EQ(values.size(), 2u);
    if (*values[0] == *values[1]) {
      values.pop_back();
    }
    return SpaceSeparated(std::move(values));
  }
  // The insets of a rule's two ends at a cap and at a junction.
  scoped_refptr<const CssValue> RuleInsets() const {
    Values values = Longhands();
    CHECK_EQ(values.size(), 4u);
    if (*values[0] == *values[1] && *values[0] == *values[2] &&
        *values[0] == *values[3]) {
      return values[0];
    }
    return SlashSeparated(
        {SpaceSeparated({std::move(values[0]), std::move(values[1])}),
         SpaceSeparated({std::move(values[2]), std::move(values[3])})});
  }
  // The one value that other properties share, or null.
  scoped_refptr<const CssValue> Common(
      std::initializer_list<CssPropertyId> properties) const {
    scoped_refptr<const CssValue> common;
    for (const CssPropertyId property : properties) {
      scoped_refptr<const CssValue> value =
          ComputedValue(property, style_, phase_, used_lengths_);
      if (!value || (common && !(*common == *value))) {
        return nullptr;
      }
      common = std::move(value);
    }
    return common;
  }

  scoped_refptr<const CssValue> BorderRadius() const;
  scoped_refptr<const CssValue> BorderSpacing() const;
  scoped_refptr<const CssValue> Font() const;
  scoped_refptr<const CssValue> FontSynthesis() const;
  scoped_refptr<const CssValue> FontVariant() const;
  scoped_refptr<const CssValue> TextBox() const;
  scoped_refptr<const CssValue> TextDecoration() const;
  scoped_refptr<const CssValue> TextWrap() const;
  scoped_refptr<const CssValue> WhiteSpace() const;

 private:
  Values Longhands() const {
    Values values;
    for (const CssPropertyId longhand : LonghandsOf(shorthand_)) {
      scoped_refptr<const CssValue> value =
          ComputedValue(longhand, style_, phase_, used_lengths_);
      CHECK(value);
      values.push_back(std::move(value));
    }
    return values;
  }

  const CssPropertyId shorthand_;
  const ComputedStyle& style_;
  const CssValuePhase phase_;
  const UsedLengths* const used_lengths_;
};

scoped_refptr<const CssValue> ShorthandValues::BorderRadius() const {
  const auto radii = [this](const Length& (LengthSize::*radius)() const) {
    const std::array<const Length*, 4> corners = {
        &(style_.BorderTopLeftRadius().*radius)(),
        &(style_.BorderTopRightRadius().*radius)(),
        &(style_.BorderBottomRightRadius().*radius)(),
        &(style_.BorderBottomLeftRadius().*radius)()};
    Values values;
    for (const Length* const corner : base::span(corners).first(WrittenSides(
             *corners[0], *corners[1], *corners[2], *corners[3]))) {
      values.push_back(ValueOf(*corner, style_));
    }
    return SpaceSeparated(std::move(values));
  };
  Values values = {radii(&LengthSize::Width)};
  scoped_refptr<const CssValue> vertical = radii(&LengthSize::Height);
  if (!(*vertical == *values[0])) {
    values.push_back(std::move(vertical));
  }
  return SlashSeparated(std::move(values));
}

scoped_refptr<const CssValue> ShorthandValues::BorderSpacing() const {
  Values values = {PixelValue(style_.HorizontalBorderSpacing(), style_)};
  if (style_.HorizontalBorderSpacing() != style_.VerticalBorderSpacing()) {
    values.push_back(PixelValue(style_.VerticalBorderSpacing(), style_));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ShorthandValues::Font() const {
  static constexpr auto kStretchKeywords =
      base::MakeFixedFlatMap<float, CssValueId>({
          {50, CssValueId::kUltraCondensed},
          {62.5, CssValueId::kExtraCondensed},
          {75, CssValueId::kCondensed},
          {87.5, CssValueId::kSemiCondensed},
          {100, CssValueId::kNormal},
          {112.5, CssValueId::kSemiExpanded},
          {125, CssValueId::kExpanded},
          {150, CssValueId::kExtraExpanded},
          {200, CssValueId::kUltraExpanded},
      });
  const StyleFontDescription& font = style_.GetFontDescription();
  const StyleFontDescription initial;
  // What the shorthand resets and has no words for.
  if (!(font.variant_ligatures == initial.variant_ligatures) ||
      !(font.variant_numeric == initial.variant_numeric) ||
      !(font.variant_east_asian == initial.variant_east_asian) ||
      !font.feature_settings.empty() || !font.variation_settings.empty() ||
      !font.language_override.empty() || font.kerning != initial.kerning ||
      !font.optical_sizing || font.size_adjust ||
      font.variant_position != initial.variant_position ||
      font.variant_emoji != initial.variant_emoji ||
      font.variant_alternates.get()) {
    return nullptr;
  }
  const auto stretch = kStretchKeywords.find(font.stretch.value());
  if (stretch == kStretchKeywords.end()) {
    return nullptr;
  }
  if (font.variant_caps != StyleFontDescription::VariantCaps::kNormal &&
      font.variant_caps != StyleFontDescription::VariantCaps::kSmallCaps) {
    return nullptr;
  }

  const auto value_of = [this](CssPropertyId longhand) {
    return LonghandValue(longhand, style_, CssValuePhase::kResolvedValue);
  };
  Values values;
  const auto append_if_not_normal =
      [&values](scoped_refptr<const CssValue> value) {
        if (!IsNormal(*value)) {
          values.push_back(std::move(value));
        }
      };
  append_if_not_normal(value_of(CssPropertyId::kFontStyle));
  append_if_not_normal(value_of(CssPropertyId::kFontVariantCaps));
  if (!(font.weight == initial.weight)) {
    values.push_back(value_of(CssPropertyId::kFontWeight));
  }
  append_if_not_normal(KeywordValue(stretch->second));
  scoped_refptr<const CssValue> line_height =
      value_of(CssPropertyId::kLineHeight);
  values.push_back(IsNormal(*line_height)
                       ? value_of(CssPropertyId::kFontSize)
                       : SlashSeparated({value_of(CssPropertyId::kFontSize),
                                         std::move(line_height)}));
  values.push_back(value_of(CssPropertyId::kFontFamily));
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ShorthandValues::FontSynthesis() const {
  const StyleFontDescription& font = style_.GetFontDescription();
  Values values;
  if (font.synthesis_weight) {
    values.push_back(KeywordValue(CssValueId::kWeight));
  }
  if (font.synthesis_style) {
    values.push_back(KeywordValue(CssValueId::kStyle));
  }
  if (font.synthesis_small_caps) {
    values.push_back(KeywordValue(CssValueId::kSmallCaps));
  }
  return values.empty() ? KeywordValue(CssValueId::kNone)
                        : SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ShorthandValues::FontVariant() const {
  Values values;
  for (const CssPropertyId longhand : LonghandsOf(shorthand_)) {
    scoped_refptr<const CssValue> value =
        LonghandValue(longhand, style_, phase_);
    if (!IsNormal(*value)) {
      values.push_back(std::move(value));
    }
  }
  if (values.empty()) {
    return KeywordValue(CssValueId::kNormal);
  }
  // Of the ligatures, which come first. No other value goes with it.
  if (IsKeyword(*values[0], CssValueId::kNone)) {
    return values.size() == 1 ? values[0] : nullptr;
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ShorthandValues::TextBox() const {
  const ETextBoxTrim trim = style_.TextBoxTrim();
  const TextBoxEdge edge = style_.GetTextBoxEdge();
  if (edge.IsAuto()) {
    return trim == ETextBoxTrim::kNone ? KeywordValue(CssValueId::kNormal)
                                       : ValueOf(trim, style_);
  }
  return trim == ETextBoxTrim::kTrimBoth
             ? ValueOf(edge, style_)
             : SpaceSeparated({ValueOf(trim, style_), ValueOf(edge, style_)});
}

scoped_refptr<const CssValue> ShorthandValues::TextDecoration() const {
  Values values;
  for (const CssPropertyId longhand : LonghandsOf(shorthand_)) {
    scoped_refptr<const CssValue> value =
        LonghandValue(longhand, style_, phase_);
    const bool is_initial =
        longhand == CssPropertyId::kTextDecorationColor
            ? style_.TextDecorationColor().IsCurrentColor()
            : IsKeyword(*value,
                        longhand == CssPropertyId::kTextDecorationLine
                            ? CssValueId::kNone
                        : longhand == CssPropertyId::kTextDecorationStyle
                            ? CssValueId::kSolid
                            : CssValueId::kAuto);
    if (!is_initial) {
      values.push_back(std::move(value));
    }
  }
  if (values.empty()) {
    values.push_back(KeywordValue(CssValueId::kNone));
  }
  return SpaceSeparated(std::move(values));
}

scoped_refptr<const CssValue> ShorthandValues::TextWrap() const {
  const TextWrapMode mode = style_.GetTextWrapMode();
  const TextWrapStyle wrap_style = style_.GetTextWrapStyle();
  if (wrap_style == TextWrapStyle::kAuto) {
    return ValueOf(mode, style_);
  }
  if (mode == TextWrapMode::kWrap) {
    return ValueOf(wrap_style, style_);
  }
  return SpaceSeparated({ValueOf(mode, style_), ValueOf(wrap_style, style_)});
}

scoped_refptr<const CssValue> ShorthandValues::WhiteSpace() const {
  const WhiteSpaceCollapse collapse = style_.GetWhiteSpaceCollapse();
  const TextWrapMode mode = style_.GetTextWrapMode();
  const bool wraps = mode == TextWrapMode::kWrap;
  // The keywords that set both.
  switch (collapse) {
    case WhiteSpaceCollapse::kCollapse:
      return KeywordValue(wraps ? CssValueId::kNormal : CssValueId::kNowrap);
    case WhiteSpaceCollapse::kPreserve:
      return KeywordValue(wraps ? CssValueId::kPreWrap : CssValueId::kPre);
    case WhiteSpaceCollapse::kPreserveBreaks:
      if (wraps) {
        return KeywordValue(CssValueId::kPreLine);
      }
      break;
    case WhiteSpaceCollapse::kBreakSpaces:
      if (wraps) {
        return KeywordValue(CssValueId::kBreakSpaces);
      }
      break;
  }
  return SpaceSeparated({ValueOf(collapse, style_), ValueOf(mode, style_)});
}

scoped_refptr<const CssValue> ShorthandValue(CssPropertyId shorthand,
                                             const ComputedStyle& style,
                                             CssValuePhase phase,
                                             const UsedLengths* used_lengths) {
  const ShorthandValues values(shorthand, style, phase, used_lengths);
  switch (shorthand) {
    case CssPropertyId::kBorder:
      return values.Common(
          {CssPropertyId::kBorderTop, CssPropertyId::kBorderRight,
           CssPropertyId::kBorderBottom, CssPropertyId::kBorderLeft});
    case CssPropertyId::kBorderBlock:
      return values.Common(
          {CssPropertyId::kBorderBlockStart, CssPropertyId::kBorderBlockEnd});
    case CssPropertyId::kBorderInline:
      return values.Common(
          {CssPropertyId::kBorderInlineStart, CssPropertyId::kBorderInlineEnd});

    case CssPropertyId::kColumnRuleInsetEnd:
      return values.Common({CssPropertyId::kColumnRuleInsetCapEnd,
                            CssPropertyId::kColumnRuleInsetJunctionEnd});
    case CssPropertyId::kColumnRuleInsetStart:
      return values.Common({CssPropertyId::kColumnRuleInsetCapStart,
                            CssPropertyId::kColumnRuleInsetJunctionStart});
    case CssPropertyId::kRowRuleInsetEnd:
      return values.Common({CssPropertyId::kRowRuleInsetCapEnd,
                            CssPropertyId::kRowRuleInsetJunctionEnd});
    case CssPropertyId::kRowRuleInsetStart:
      return values.Common({CssPropertyId::kRowRuleInsetCapStart,
                            CssPropertyId::kRowRuleInsetJunctionStart});
    case CssPropertyId::kRule:
      return values.Common(
          {CssPropertyId::kColumnRule, CssPropertyId::kRowRule});
    case CssPropertyId::kRuleBreak:
      return values.Common(
          {CssPropertyId::kColumnRuleBreak, CssPropertyId::kRowRuleBreak});
    case CssPropertyId::kRuleColor:
      return values.Common(
          {CssPropertyId::kColumnRuleColor, CssPropertyId::kRowRuleColor});
    case CssPropertyId::kRuleInset:
      return values.Common(
          {CssPropertyId::kColumnRuleInset, CssPropertyId::kRowRuleInset});
    case CssPropertyId::kRuleInsetCap:
      return values.Common({CssPropertyId::kColumnRuleInsetCap,
                            CssPropertyId::kRowRuleInsetCap});
    case CssPropertyId::kRuleInsetEnd:
      return values.Common({CssPropertyId::kColumnRuleInsetEnd,
                            CssPropertyId::kRowRuleInsetEnd});
    case CssPropertyId::kRuleInsetJunction:
      return values.Common({CssPropertyId::kColumnRuleInsetJunction,
                            CssPropertyId::kRowRuleInsetJunction});
    case CssPropertyId::kRuleInsetStart:
      return values.Common({CssPropertyId::kColumnRuleInsetStart,
                            CssPropertyId::kRowRuleInsetStart});
    case CssPropertyId::kRuleStyle:
      return values.Common(
          {CssPropertyId::kColumnRuleStyle, CssPropertyId::kRowRuleStyle});
    case CssPropertyId::kRuleVisibilityItems:
      return values.Common({CssPropertyId::kColumnRuleVisibilityItems,
                            CssPropertyId::kRowRuleVisibilityItems});
    case CssPropertyId::kRuleWidth:
      return values.Common(
          {CssPropertyId::kColumnRuleWidth, CssPropertyId::kRowRuleWidth});

    case CssPropertyId::kBorderBottom:
    case CssPropertyId::kBorderLeft:
    case CssPropertyId::kBorderRight:
    case CssPropertyId::kBorderTop:
    case CssPropertyId::kFlex:
    case CssPropertyId::kFlexFlow:
    case CssPropertyId::kListStyle:
    case CssPropertyId::kOutline:
    case CssPropertyId::kTextEmphasis:
    case CssPropertyId::kWebkitTextStroke:
      return values.List();
    case CssPropertyId::kGrid:
      return values.SlashList();

    case CssPropertyId::kBorderColor:
    case CssPropertyId::kBorderStyle:
    case CssPropertyId::kBorderWidth:
    case CssPropertyId::kCornerShape:
    case CssPropertyId::kInset:
    case CssPropertyId::kMargin:
    case CssPropertyId::kPadding:
    case CssPropertyId::kScrollMargin:
    case CssPropertyId::kScrollPadding:
      return values.Sides();

    case CssPropertyId::kBorderBlockColor:
    case CssPropertyId::kBorderBlockStyle:
    case CssPropertyId::kBorderBlockWidth:
    case CssPropertyId::kBorderInlineColor:
    case CssPropertyId::kBorderInlineStyle:
    case CssPropertyId::kBorderInlineWidth:
    case CssPropertyId::kGap:
    case CssPropertyId::kInsetBlock:
    case CssPropertyId::kInsetInline:
    case CssPropertyId::kInterestDelay:
    case CssPropertyId::kMarginBlock:
    case CssPropertyId::kMarginInline:
    case CssPropertyId::kPaddingBlock:
    case CssPropertyId::kPaddingInline:
    case CssPropertyId::kPlaceContent:
    case CssPropertyId::kPlaceItems:
    case CssPropertyId::kPlaceSelf:
    case CssPropertyId::kScrollMarginBlock:
    case CssPropertyId::kScrollMarginInline:
    case CssPropertyId::kScrollPaddingBlock:
    case CssPropertyId::kScrollPaddingInline:
      return values.Pair();

    case CssPropertyId::kContainIntrinsicSize:
      if (style.ContainIntrinsicWidth() == style.ContainIntrinsicHeight()) {
        return ValueOf(style.ContainIntrinsicWidth(), style);
      }
      return values.List();
    case CssPropertyId::kColumnRuleInsetCap:
    case CssPropertyId::kColumnRuleInsetJunction:
    case CssPropertyId::kCornerBlockEndShape:
    case CssPropertyId::kCornerBlockStartShape:
    case CssPropertyId::kCornerBottomShape:
    case CssPropertyId::kCornerInlineEndShape:
    case CssPropertyId::kCornerInlineStartShape:
    case CssPropertyId::kCornerLeftShape:
    case CssPropertyId::kCornerRightShape:
    case CssPropertyId::kCornerTopShape:
    case CssPropertyId::kOverflow:
    case CssPropertyId::kOverscrollBehavior:
    case CssPropertyId::kRowRuleInsetCap:
    case CssPropertyId::kRowRuleInsetJunction:
      return values.DistinctPair();
    case CssPropertyId::kColumnRuleInset:
    case CssPropertyId::kRowRuleInset:
      return values.RuleInsets();

    case CssPropertyId::kBackground:
      return computed_value_functions::ValueOfBackgroundShorthand(style, phase);
    case CssPropertyId::kBackgroundPosition:
      return LayerPositionsValue(style.BackgroundLayers(), style);
    case CssPropertyId::kBorderImage:
      return style.BorderImage().WholeValue(style);
    case CssPropertyId::kMarker:
      return computed_value_functions::ValueOfMarkerShorthand(style);
    case CssPropertyId::kMask:
      return computed_value_functions::ValueOfMaskShorthand(style);
    case CssPropertyId::kMaskPosition:
      return LayerPositionsValue(style.MaskLayers(), style);
    case CssPropertyId::kOffset:
      return computed_value_functions::ValueOfOffsetShorthand(style);
    case CssPropertyId::kWebkitMaskBoxImage:
      return style.MaskBoxImage().WholeValue(style);

    case CssPropertyId::kAnimation:
      return computed_value_functions::ValueOfAnimationShorthand(style);
    case CssPropertyId::kAnimationRange:
      return computed_value_functions::ValueOfAnimationRangeShorthand(
          style, StyleAnimationData::Part::kRangeStart,
          StyleAnimationData::Part::kRangeEnd);
    case CssPropertyId::kColumnRule:
      return computed_value_functions::ValueOfRuleShorthand(
          CssPropertyId::kColumnRuleWidth, CssPropertyId::kColumnRuleStyle,
          CssPropertyId::kColumnRuleColor, style, phase);
    case CssPropertyId::kColumns:
      return computed_value_functions::ValueOfColumnsShorthand(style, phase);
    case CssPropertyId::kContainer:
      return computed_value_functions::ValueOfContainerShorthand(style, phase);
    case CssPropertyId::kGridArea:
      return computed_value_functions::ValueOfGridAreaShorthand(style);
    case CssPropertyId::kGridColumn:
      return computed_value_functions::ValueOfGridLineShorthand(
          style.GridColumnStart(), style.GridColumnEnd(), style);
    case CssPropertyId::kGridRow:
      return computed_value_functions::ValueOfGridLineShorthand(
          style.GridRowStart(), style.GridRowEnd(), style);
    case CssPropertyId::kGridTemplate:
      return computed_value_functions::ValueOfGridTemplateShorthand(
          style, used_lengths);
    case CssPropertyId::kPageBreakAfter:
      return computed_value_functions::ValueOfPageBreak(style.BreakAfter());
    case CssPropertyId::kPageBreakBefore:
      return computed_value_functions::ValueOfPageBreak(style.BreakBefore());
    case CssPropertyId::kPageBreakInside:
      return computed_value_functions::ValueOfPageBreak(style.BreakInside());
    case CssPropertyId::kPositionTry:
      return computed_value_functions::ValueOfPositionTryShorthand(style);
    case CssPropertyId::kRowRule:
      return computed_value_functions::ValueOfRuleShorthand(
          CssPropertyId::kRowRuleWidth, CssPropertyId::kRowRuleStyle,
          CssPropertyId::kRowRuleColor, style, phase);
    case CssPropertyId::kScrollTimeline:
      return computed_value_functions::ValueOfScrollTimelineShorthand(style);
    case CssPropertyId::kTimelineTrigger:
      return computed_value_functions::ValueOfTimelineTriggerShorthand(style);
    case CssPropertyId::kTimelineTriggerActivationRange:
      return computed_value_functions::ValueOfAnimationRangeShorthand(
          style, StyleAnimationData::Part::kTimelineTriggerActivationRangeStart,
          StyleAnimationData::Part::kTimelineTriggerActivationRangeEnd);
    case CssPropertyId::kTimelineTriggerActiveRange:
      return computed_value_functions::ValueOfAnimationRangeShorthand(
          style, StyleAnimationData::Part::kTimelineTriggerActiveRangeStart,
          StyleAnimationData::Part::kTimelineTriggerActiveRangeEnd);
    case CssPropertyId::kTransition:
      return computed_value_functions::ValueOfTransitionShorthand(style);
    case CssPropertyId::kViewTimeline:
      return computed_value_functions::ValueOfViewTimelineShorthand(style);
    case CssPropertyId::kWebkitColumnBreakAfter:
      return computed_value_functions::ValueOfWebkitColumnBreak(
          style.BreakAfter());
    case CssPropertyId::kWebkitColumnBreakBefore:
      return computed_value_functions::ValueOfWebkitColumnBreak(
          style.BreakBefore());
    case CssPropertyId::kWebkitColumnBreakInside:
      return computed_value_functions::ValueOfWebkitColumnBreak(
          style.BreakInside());

    case CssPropertyId::kBorderRadius:
      return values.BorderRadius();
    case CssPropertyId::kBorderSpacing:
      return values.BorderSpacing();
    case CssPropertyId::kFont:
      return values.Font();
    case CssPropertyId::kFontSynthesis:
      return values.FontSynthesis();
    case CssPropertyId::kFontVariant:
      return values.FontVariant();
    case CssPropertyId::kTextBox:
      return values.TextBox();
    case CssPropertyId::kTextDecoration:
      return values.TextDecoration();
    case CssPropertyId::kTextWrap:
      return values.TextWrap();
    case CssPropertyId::kWhiteSpace:
      return values.WhiteSpace();
    default:
      return nullptr;
  }
}

// The color that a property has where the colors of a page are forced, or
// nullopt where it keeps the one that the page gives it. Every property of
// https://drafts.csswg.org/css-color-adjust-1/#forced-colors-properties is
// painted with a forced color, but only these show it to a page.
std::optional<Color> ForcedColorOf(CssPropertyId property_id,
                                   const ComputedStyle& style) {
  const auto forced_unless_system =
      [&style](const StyleColor& color,
               const StyleColor& forced) -> std::optional<Color> {
    if (!style.ShouldForceColor(color)) {
      return std::nullopt;
    }
    return forced.Resolve(style.GetInternalForcedCurrentColor());
  };
  switch (property_id) {
    case CssPropertyId::kColor:
      return forced_unless_system(style.Color(), StyleColor::CurrentColor());
    case CssPropertyId::kCaretColor: {
      const StyleAutoColor& color = style.CaretColor().FillColor();
      return forced_unless_system(color.IsAutoColor()
                                      ? StyleColor::CurrentColor()
                                      : color.ToStyleColor(),
                                  StyleColor::CurrentColor());
    }
    case CssPropertyId::kBackgroundColor: {
      std::optional<Color> color = forced_unless_system(
          style.BackgroundColor(), style.InternalForcedBackgroundColor());
      if (color) {
        // A page may depend on what shines through.
        color->SetAlpha(style.ResolvedColor(style.BackgroundColor()).Alpha());
      }
      return color;
    }
    case CssPropertyId::kBorderTopColor:
      return forced_unless_system(style.BorderTopColor(),
                                  style.InternalForcedBorderColor());
    case CssPropertyId::kBorderRightColor:
      return forced_unless_system(style.BorderRightColor(),
                                  style.InternalForcedBorderColor());
    case CssPropertyId::kBorderBottomColor:
      return forced_unless_system(style.BorderBottomColor(),
                                  style.InternalForcedBorderColor());
    case CssPropertyId::kBorderLeftColor:
      return forced_unless_system(style.BorderLeftColor(),
                                  style.InternalForcedBorderColor());
    case CssPropertyId::kOutlineColor:
      return forced_unless_system(style.OutlineColor(),
                                  style.InternalForcedOutlineColor());
    default:
      return std::nullopt;
  }
}

}  // namespace

scoped_refptr<const CssValue> ComputedValue(CssPropertyId property_id,
                                            const ComputedStyle& style,
                                            CssValuePhase phase,
                                            const UsedLengths* used_lengths) {
  const CssProperty& property = CssProperty::Get(property_id);
  if (property.IsLogical()) {
    return ComputedValue(
        ResolveSurrogate(property, style.GetWritingMode(), style.Direction()),
        style, phase, used_lengths);
  }
  if (property.IsShorthand()) {
    return ShorthandValue(property_id, style, phase, used_lengths);
  }
  if (style.InForcedColorsMode() && phase == CssValuePhase::kResolvedValue) {
    if (const std::optional<Color> color = ForcedColorOf(property_id, style)) {
      return base::MakeRefCounted<CssColor>(*color);
    }
  }
  if (used_lengths) {
    if (const std::optional<float> length =
            used_lengths->LengthOf(property_id)) {
      return PixelValue(*length, style);
    }
    if (property_id == CssPropertyId::kGridTemplateColumns ||
        property_id == CssPropertyId::kGridTemplateRows) {
      if (const std::optional<UsedGridTracks> tracks =
              used_lengths->GridTracksOf(property_id)) {
        return computed_value_conversion::ValueOfUsedGridTracks(
            property_id == CssPropertyId::kGridTemplateColumns
                ? style.GridTemplateColumns()
                : style.GridTemplateRows(),
            *tracks, style);
      }
    }
  }
  return LonghandValue(property_id, style, phase);
}

bool HoldsValueOf(CssPropertyId property_id) {
  switch (property_id) {
    // Chrome has no value for these three either.
    case CssPropertyId::kAll:
    case CssPropertyId::kPageMarginSafety:
    case CssPropertyId::kPageOrientation:
      return true;
    default:
      // Every shorthand can say what the initial values are.
      return !!ComputedValue(property_id, ComputedStyle::Initial(),
                             CssValuePhase::kResolvedValue);
  }
}

}  // namespace mitto
