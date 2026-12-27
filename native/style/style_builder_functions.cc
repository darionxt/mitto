// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#include "mitto/css/style_builder_functions.h"

#include <stdint.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/containers/fixed_flat_set.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/numerics/clamped_math.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_custom_ident_value.h"
#include "mitto/css/css_font_values.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_string_value.h"
#include "mitto/css/css_text_values.h"
#include "mitto/css/css_value_list.h"
#include "mitto/style/color_scheme_flags.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/font_builder.h"
#include "mitto/style/list_style_type_data.h"
#include "mitto/style/style_builder.h"
#include "mitto/style/style_builder_converter.h"
#include "mitto/style/style_resolver_state.h"
#include "mitto/style/style_tree_id.h"

namespace mitto::style_builder_functions {

namespace {

using style_builder_converter::ConvertKeyword;

// The widths of borders and outlines that no rule sets, `medium`.
constexpr int kInitialLineWidth = 3;

int InitialLineWidth(StyleResolverState& state) {
  return base::saturated_cast<int>(state.LengthConversionData().ComputedPixels(
      kInitialLineWidth, CssUnit::kPixels));
}

// Black, or white where the page is dark.
StyleColor InitialColor(const StyleResolverState& state) {
  return StyleColor(state.builder().DarkColorScheme() ? Color::kWhite
                                                      : Color::kBlack);
}

void SetColorScheme(StyleResolverState& state,
                    std::vector<std::u16string> names,
                    ColorSchemeFlags flags) {
  ComputedStyleBuilder& builder = state.builder();
  const bool has_dark = HasAnyFlag(flags, ColorSchemeFlags::kDark);
  const bool has_light = HasAnyFlag(flags, ColorSchemeFlags::kLight);
  builder.SetColorScheme(std::move(names));
  builder.SetDarkColorScheme(has_dark && (state.prefers_dark() || !has_light));
  // Only a user who forces pages to be dark forces a scheme.
  builder.SetColorSchemeForced(false);
  builder.SetColorSchemeFlagsIsNormal(flags == ColorSchemeFlags::kNormal);
}

// `display` from its two or three keywords, of which the parser leaves out
// those that the others imply.
EDisplay DisplayOf(const CssValueList& keywords) {
  bool is_inline = false;
  bool is_list_item = false;
  CssValueId inside = CssValueId::kFlow;
  for (const scoped_refptr<const CssValue>& item : keywords) {
    const CssValueId keyword = To<CssIdentifierValue>(*item).value_id();
    switch (keyword) {
      case CssValueId::kBlock:
        break;
      case CssValueId::kInline:
        is_inline = true;
        break;
      case CssValueId::kListItem:
        is_list_item = true;
        break;
      default:
        inside = keyword;
        break;
    }
  }
  if (is_list_item) {
    if (inside == CssValueId::kFlowRoot) {
      return is_inline ? EDisplay::kInlineFlowRootListItem
                       : EDisplay::kFlowRootListItem;
    }
    return is_inline ? EDisplay::kInlineListItem : EDisplay::kListItem;
  }
  switch (inside) {
    case CssValueId::kFlowRoot:
      return is_inline ? EDisplay::kInlineBlock : EDisplay::kFlowRoot;
    case CssValueId::kFlow:
      return is_inline ? EDisplay::kInline : EDisplay::kBlock;
    case CssValueId::kTable:
      return is_inline ? EDisplay::kInlineTable : EDisplay::kTable;
    case CssValueId::kFlex:
      return is_inline ? EDisplay::kInlineFlex : EDisplay::kFlex;
    case CssValueId::kGrid:
      return is_inline ? EDisplay::kInlineGrid : EDisplay::kGrid;
    case CssValueId::kGridLanes:
      return is_inline ? EDisplay::kInlineGridLanes : EDisplay::kGridLanes;
    case CssValueId::kMath:
      return is_inline ? EDisplay::kMath : EDisplay::kBlockMath;
    case CssValueId::kRuby:
      return is_inline ? EDisplay::kRuby : EDisplay::kBlockRuby;
    default:
      NOTREACHED();
  }
}

}  // namespace

// Colors.

void ApplyInitialColorScheme(StyleResolverState& state) {
  SetColorScheme(state, {}, state.page_color_schemes());
}

void ApplyInheritColorScheme(StyleResolverState& state) {
  ComputedStyleBuilder& builder = state.builder();
  const ComputedStyle& parent = state.parent_style();
  builder.SetColorScheme(parent.ColorScheme());
  builder.SetDarkColorScheme(parent.DarkColorScheme());
  builder.SetColorSchemeForced(parent.ColorSchemeForced());
}

void ApplyValueColorScheme(StyleResolverState& state, const CssValue& value) {
  const auto* const schemes = DynamicTo<CssValueList>(&value);
  if (!schemes) {
    // normal.
    ApplyInitialColorScheme(state);
    return;
  }
  std::vector<std::u16string> names;
  const ColorSchemeFlags flags =
      style_builder_converter::ExtractColorSchemes(*schemes, names);
  SetColorScheme(state, std::move(names), flags);
}

void ApplyInitialColor(StyleResolverState& state) {
  ComputedStyleBuilder& builder = state.builder();
  builder.SetColor(InitialColor(state));
  builder.SetColorIsCurrentColor(false);
  builder.SetColorIsDerivedFromParent(false);
}

void ApplyInheritColor(StyleResolverState& state) {
  ComputedStyleBuilder& builder = state.builder();
  const ComputedStyle& parent = state.parent_style();
  if (builder.ShouldPreserveParentColor()) {
    builder.SetColor(StyleColor(parent.ShouldForceColor(parent.Color())
                                    ? parent.GetInternalForcedCurrentColor()
                                    : parent.GetCurrentColor()));
    builder.SetColorIsDerivedFromParent(true);
  } else {
    builder.SetColor(parent.Color());
    builder.SetColorIsDerivedFromParent(false);
  }
  builder.SetColorIsCurrentColor(parent.ColorIsCurrentColor());
}

void ApplyValueColor(StyleResolverState& state, const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  StyleColor color = style_builder_converter::ConvertStyleColor(state, value);
  if (color.IsCurrentColor()) {
    // https://drafts.csswg.org/css-color-4/#resolving-other-colors: as inherit.
    ApplyInheritColor(state);
    builder.SetColorIsCurrentColor(true);
    if (state.is_for_highlight()) {
      builder.SetColor(state.originating_style()->Color());
    }
    return;
  }
  const bool is_of_parent = color.IsUnresolvedColorFunction();
  if (is_of_parent) {
    // currentcolor inside of a function is the parent's color too.
    color = StyleColor(color.Resolve(state.parent_style().GetCurrentColor()));
  }
  builder.SetColorIsDerivedFromParent(is_of_parent);
  builder.SetColor(std::move(color));
  builder.SetColorIsCurrentColor(false);
}

void ApplyInitialInternalForcedColor(StyleResolverState& state) {
  state.builder().ResetInternalForcedColor();
}

void ApplyInheritInternalForcedColor(StyleResolverState& state) {
  state.builder().SetInternalForcedColor(
      state.parent_style().InternalForcedColor());
}

void ApplyValueInternalForcedColor(StyleResolverState& state,
                                   const CssValue& value) {
  StyleColor color = style_builder_converter::ConvertStyleColor(state, value);
  if (color.IsCurrentColor()) {
    ApplyInheritInternalForcedColor(state);
    return;
  }
  state.builder().SetInternalForcedColor(std::move(color));
}

// Fonts.

void ApplyInitialFontFamily(StyleResolverState& state) {
  state.font_builder().SetFamily(FontBuilder::InitialFamily());
}

void ApplyInheritFontFamily(StyleResolverState& state) {
  const StyleFontDescription& parent =
      state.parent_style().GetFontDescription();
  FontBuilder::Family family;
  family.families = parent.families;
  family.generic_family = parent.generic_family;
  state.font_builder().SetFamily(std::move(family));
}

void ApplyValueFontFamily(StyleResolverState& state, const CssValue& value) {
  state.font_builder().SetFamily(
      style_builder_converter::ConvertFontFamily(value));
}

void ApplyInitialFontSize(StyleResolverState& state) {
  state.font_builder().SetSize(FontBuilder::InitialSize());
}

void ApplyInheritFontSize(StyleResolverState& state) {
  const StyleFontDescription& parent =
      state.parent_style().GetFontDescription();
  state.font_builder().SetSize({.keyword = parent.keyword_size,
                                .value = parent.specified_size,
                                .is_absolute = parent.is_absolute_size});
}

void ApplyValueFontSize(StyleResolverState& state, const CssValue& value) {
  state.font_builder().SetSize(
      style_builder_converter::ConvertFontSize(state, value));
}

void ApplyInheritFontStyle(StyleResolverState& state) {
  const StyleFontDescription& parent =
      state.parent_style().GetFontDescription();
  StyleFontDescription& description = state.font_builder().Description();
  description.style = parent.style;
  description.style_syntax = parent.style_syntax;
}

void ApplyValueFontStyle(StyleResolverState& state, const CssValue& value) {
  using StyleSyntax = StyleFontDescription::StyleSyntax;
  StyleSyntax syntax = StyleSyntax::kImplicitAngle;
  if (const auto* const keyword = DynamicTo<CssIdentifierValue>(&value)) {
    if (keyword->value_id() == CssValueId::kItalic) {
      syntax = StyleSyntax::kItalicKeyword;
    }
  } else if (const auto* const range =
                 DynamicTo<CssFontStyleRangeValue>(&value)) {
    if (!range->ObliqueValues().empty()) {
      syntax = StyleSyntax::kExplicitAngle;
    }
  }
  const FontSelectionValue style =
      style_builder_converter::ConvertFontStyle(state, value);
  StyleFontDescription& description = state.font_builder().Description();
  description.style = style;
  description.style_syntax = syntax;
}

void ApplyValueWebkitLocale(StyleResolverState& state, const CssValue& value) {
  state.font_builder().Description().locale =
      style_builder_converter::ConvertString<CssValueId::kAuto>(state, value);
}

void ApplyInitialTextSizeAdjust(StyleResolverState& state) {
  state.builder().ResetTextSizeAdjust();
}

void ApplyInheritTextSizeAdjust(StyleResolverState& state) {
  state.builder().SetTextSizeAdjust(state.parent_style().GetTextSizeAdjust());
}

void ApplyValueTextSizeAdjust(StyleResolverState& state,
                              const CssValue& value) {
  state.builder().SetTextSizeAdjust(
      style_builder_converter::ConvertTextSizeAdjust(state, value));
}

void ApplyInitialLetterSpacing(StyleResolverState& state) {
  state.font_builder().SetLetterSpacing(Length::Fixed());
}

void ApplyInheritLetterSpacing(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kLetterSpacing, state)) {
    return;
  }
  state.font_builder().SetLetterSpacing(
      state.parent_style().GetFontDescription().letter_spacing);
}

void ApplyValueLetterSpacing(StyleResolverState& state, const CssValue& value) {
  state.font_builder().SetLetterSpacing(
      style_builder_converter::ConvertSpacing(state, value));
}

void ApplyInitialWordSpacing(StyleResolverState& state) {
  state.font_builder().SetWordSpacing(Length::Fixed());
}

void ApplyInheritWordSpacing(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kWordSpacing, state)) {
    return;
  }
  state.font_builder().SetWordSpacing(
      state.parent_style().GetFontDescription().word_spacing);
}

void ApplyValueWordSpacing(StyleResolverState& state, const CssValue& value) {
  state.font_builder().SetWordSpacing(
      style_builder_converter::ConvertSpacing(state, value));
}

// What other properties go by.

void ApplyInitialZoom(StyleResolverState& state) {
  state.SetZoom(1);
}

void ApplyInheritZoom(StyleResolverState& state) {
  state.SetZoom(state.parent_style().Zoom());
}

void ApplyValueZoom(StyleResolverState& state, const CssValue& value) {
  state.SetZoom(style_builder_converter::ConvertZoom(state, value));
}

void ApplyValueDirection(StyleResolverState& state, const CssValue& value) {
  state.builder().SetDirection(ConvertKeyword<TextDirection>(value));
}

void ApplyInitialWritingMode(StyleResolverState& state) {
  state.SetWritingMode(WritingMode::kHorizontalTb);
}

void ApplyInheritWritingMode(StyleResolverState& state) {
  state.SetWritingMode(state.parent_style().GetWritingMode());
}

void ApplyValueWritingMode(StyleResolverState& state, const CssValue& value) {
  state.SetWritingMode(ConvertKeyword<WritingMode>(value));
}

void ApplyInitialTextOrientation(StyleResolverState& state) {
  state.SetTextOrientation(ETextOrientation::kMixed);
}

void ApplyInheritTextOrientation(StyleResolverState& state) {
  state.SetTextOrientation(state.parent_style().GetTextOrientation());
}

void ApplyValueTextOrientation(StyleResolverState& state,
                               const CssValue& value) {
  state.SetTextOrientation(ConvertKeyword<ETextOrientation>(value));
}

void ApplyValueMathDepth(StyleResolverState& state, const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  const ComputedStyle& parent = state.parent_style();
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    // add(<integer>).
    builder.SetMathDepth(base::ClampAdd(
        parent.MathDepth(),
        style_builder_converter::ConvertInteger(state, list->First())));
  } else if (DynamicTo<CssIdentifierValue>(&value)) {
    // auto-add.
    builder.SetMathDepth(base::ClampAdd(
        parent.MathDepth(),
        static_cast<int16_t>(parent.MathStyle() == EMathStyle::kCompact)));
  } else {
    builder.SetMathDepth(base::saturated_cast<int16_t>(
        style_builder_converter::ConvertInteger(state, value)));
  }
}

// Boxes.

void ApplyInitialBorderBottomWidth(StyleResolverState& state) {
  state.builder().SetBorderBottomWidth(InitialLineWidth(state));
}

void ApplyInheritBorderBottomWidth(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kBorderBottomWidth, state)) {
    return;
  }
  state.builder().SetBorderBottomWidth(
      state.parent_style().SpecifiedBorderBottomWidth());
}

void ApplyInitialBorderLeftWidth(StyleResolverState& state) {
  state.builder().SetBorderLeftWidth(InitialLineWidth(state));
}

void ApplyInheritBorderLeftWidth(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kBorderLeftWidth, state)) {
    return;
  }
  state.builder().SetBorderLeftWidth(
      state.parent_style().SpecifiedBorderLeftWidth());
}

void ApplyInitialBorderRightWidth(StyleResolverState& state) {
  state.builder().SetBorderRightWidth(InitialLineWidth(state));
}

void ApplyInheritBorderRightWidth(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kBorderRightWidth, state)) {
    return;
  }
  state.builder().SetBorderRightWidth(
      state.parent_style().SpecifiedBorderRightWidth());
}

void ApplyInitialBorderTopWidth(StyleResolverState& state) {
  state.builder().SetBorderTopWidth(InitialLineWidth(state));
}

void ApplyInheritBorderTopWidth(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kBorderTopWidth, state)) {
    return;
  }
  state.builder().SetBorderTopWidth(
      state.parent_style().SpecifiedBorderTopWidth());
}

void ApplyInitialOutlineWidth(StyleResolverState& state) {
  state.builder().SetOutlineWidth(InitialLineWidth(state));
}

void ApplyInheritOutlineWidth(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kOutlineWidth, state)) {
    return;
  }
  state.builder().SetOutlineWidth(state.parent_style().OutlineWidth());
}

void ApplyInitialOutlineStyle(StyleResolverState& state) {
  state.builder().ResetOutlineStyleIsAuto();
  state.builder().SetOutlineStyle(EBorderStyle::kNone);
}

void ApplyInheritOutlineStyle(StyleResolverState& state) {
  state.builder().SetOutlineStyleIsAuto(
      state.parent_style().OutlineStyleIsAuto());
  state.builder().SetOutlineStyle(state.parent_style().OutlineStyle());
}

void ApplyValueOutlineStyle(StyleResolverState& state, const CssValue& value) {
  state.builder().SetOutlineStyleIsAuto(
      To<CssIdentifierValue>(value).value_id() == CssValueId::kAuto);
  // auto is drawn as dotted.
  state.builder().SetOutlineStyle(ConvertKeyword<EBorderStyle>(value));
}

void ApplyInitialDisplay(StyleResolverState& state) {
  state.builder().ResetDisplay();
  state.builder().ResetDisplayLayoutCustomName();
}

void ApplyInheritDisplay(StyleResolverState& state) {
  state.builder().SetDisplay(state.parent_style().Display());
  state.builder().SetDisplayLayoutCustomName(
      state.parent_style().DisplayLayoutCustomName());
}

void ApplyValueDisplay(StyleResolverState& state, const CssValue& value) {
  const auto* const keywords = DynamicTo<CssValueList>(&value);
  state.builder().SetDisplay(keywords ? DisplayOf(*keywords)
                                      : ConvertKeyword<EDisplay>(value));
  // layout() is not in stable.
  state.builder().ResetDisplayLayoutCustomName();
}

void ApplyInitialMaxContentSizing(StyleResolverState& state) {
  state.builder().ResetMaxContentSizing();
  state.builder().ResetIsInShrinkToFitSubtree();
}

void ApplyInheritMaxContentSizing(StyleResolverState& state) {
  state.builder().SetMaxContentSizing(state.parent_style().MaxContentSizing());
  state.builder().SetIsInShrinkToFitSubtree(
      state.parent_style().IsInShrinkToFitSubtree());
}

void ApplyValueMaxContentSizing(StyleResolverState& state,
                                const CssValue& value) {
  const auto sizing = ConvertKeyword<EMaxContentSizing>(value);
  state.builder().SetMaxContentSizing(sizing);
  state.builder().SetIsInShrinkToFitSubtree(sizing ==
                                            EMaxContentSizing::kShrinkToFit);
}

namespace {

void SetOverflowX(StyleResolverState& state, EOverflow overflow) {
  state.builder().SetOverflowX(overflow);
  if (overflow == EOverflow::kVisible) {
    state.builder().SetHasExplicitOverflowXVisible();
  }
}

void SetOverflowY(StyleResolverState& state, EOverflow overflow) {
  state.builder().SetOverflowY(overflow);
  if (overflow == EOverflow::kVisible) {
    state.builder().SetHasExplicitOverflowYVisible();
  }
}

}  // namespace

void ApplyInitialOverflowX(StyleResolverState& state) {
  SetOverflowX(state, EOverflow::kVisible);
}

void ApplyInheritOverflowX(StyleResolverState& state) {
  SetOverflowX(state, state.parent_style().OverflowX());
}

void ApplyValueOverflowX(StyleResolverState& state, const CssValue& value) {
  SetOverflowX(state, ConvertKeyword<EOverflow>(value));
}

void ApplyInitialOverflowY(StyleResolverState& state) {
  SetOverflowY(state, EOverflow::kVisible);
}

void ApplyInheritOverflowY(StyleResolverState& state) {
  SetOverflowY(state, state.parent_style().OverflowY());
}

void ApplyValueOverflowY(StyleResolverState& state, const CssValue& value) {
  SetOverflowY(state, ConvertKeyword<EOverflow>(value));
}

void ApplyValueResize(StyleResolverState& state, const CssValue& value) {
  const CssValueId keyword = To<CssIdentifierValue>(value).value_id();
  // auto is what Chrome's setting for text areas says.
  state.builder().SetResize(keyword == CssValueId::kAuto ||
                                    keyword == CssValueId::kInternalTextareaAuto
                                ? EResize::kBoth
                                : ConvertKeyword<EResize>(value));
}

void ApplyValueWindowDrag(StyleResolverState& state, const CssValue& value) {
  const CssValueId keyword = To<CssIdentifierValue>(value).value_id();
  // `drag` is app-region's, whose `none` and `no-drag` are the same.
  state.builder().SetDraggableRegionMode(keyword == CssValueId::kMove ||
                                                 keyword == CssValueId::kDrag
                                             ? EDraggableRegionMode::kMove
                                             : EDraggableRegionMode::kNoDrag);
}

// Text.

void ApplyInheritBaselineShift(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kBaselineShift, state)) {
    return;
  }
  state.builder().SetBaselineShiftType(
      state.parent_style().BaselineShiftType());
  state.builder().SetBaselineShift(state.parent_style().BaselineShift());
}

void ApplyValueBaselineShift(StyleResolverState& state, const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  const auto* const keyword = DynamicTo<CssIdentifierValue>(&value);
  if (!keyword) {
    builder.SetBaselineShiftType(EBaselineShiftType::kLength);
    builder.SetBaselineShift(
        style_builder_converter::ConvertLength(state, value));
    return;
  }
  switch (keyword->value_id()) {
    case CssValueId::kBaseline:
      builder.SetBaselineShiftType(EBaselineShiftType::kLength);
      break;
    case CssValueId::kSub:
      builder.SetBaselineShiftType(EBaselineShiftType::kSub);
      break;
    case CssValueId::kSuper:
      builder.SetBaselineShiftType(EBaselineShiftType::kSuper);
      break;
    default:
      NOTREACHED();
  }
  builder.SetBaselineShift(Length::Fixed());
}

void ApplyInheritVerticalAlign(StyleResolverState& state) {
  if (ApplyParentValueIfZoomChanged(CssPropertyId::kVerticalAlign, state)) {
    return;
  }
  const ComputedStyle& parent = state.parent_style();
  if (parent.VerticalAlign() == EVerticalAlign::kLength) {
    state.builder().SetVerticalAlignLength(parent.GetVerticalAlignLength());
  } else {
    state.builder().SetVerticalAlign(parent.VerticalAlign());
  }
}

void ApplyValueVerticalAlign(StyleResolverState& state, const CssValue& value) {
  if (DynamicTo<CssIdentifierValue>(&value)) {
    state.builder().SetVerticalAlign(ConvertKeyword<EVerticalAlign>(value));
  } else {
    state.builder().SetVerticalAlignLength(
        style_builder_converter::ConvertLength(state, value));
  }
}

// Those that no @counter-style defines anew:
// https://drafts.csswg.org/css-counter-styles/#the-counter-style-rule
bool IsNonOverridableCounterStyle(std::u16string_view name) {
  static constexpr auto kNames = base::MakeFixedFlatSet<std::u16string_view>(
      {u"circle", u"decimal", u"disc", u"disclosure-closed", u"disclosure-open",
       u"square"});
  return kNames.contains(name);
}

void ApplyValueListStyleType(StyleResolverState& state, const CssValue& value) {
  scoped_refptr<const ListStyleTypeData> type;
  if (const auto* const string = DynamicTo<CssStringValue>(&value)) {
    type = ListStyleTypeData::CreateString(string->Value());
  } else if (const auto* const symbols = DynamicTo<CssSymbolsValue>(&value)) {
    type = ListStyleTypeData::CreateSymbols(base::WrapRefCounted(symbols));
  } else if (const auto* const name = DynamicTo<CssCustomIdentValue>(&value)) {
    type = ListStyleTypeData::CreateCounterStyle(
        name->Value(), IsNonOverridableCounterStyle(name->Value())
                           ? StyleTreeId()
                           : state.ValueTreeId());
  } else {
    DCHECK(To<CssIdentifierValue>(value).value_id() == CssValueId::kNone);
  }
  state.builder().SetListStyleType(std::move(type));
}

void ApplyValueTextAlign(StyleResolverState& state, const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  const ETextAlign parent = state.parent_style().GetTextAlign();
  const CssValueId keyword = To<CssIdentifierValue>(value).value_id();
  if (keyword == CssValueId::kMatchParent ||
      keyword == CssValueId::kWebkitMatchParent) {
    const bool is_ltr = state.parent_style().Direction() == TextDirection::kLtr;
    if (state.is_root_element()) {
      builder.SetTextAlign(ETextAlign::kStart);
    } else if (parent == ETextAlign::kStart) {
      builder.SetTextAlign(is_ltr ? ETextAlign::kLeft : ETextAlign::kRight);
    } else if (parent == ETextAlign::kEnd) {
      builder.SetTextAlign(is_ltr ? ETextAlign::kRight : ETextAlign::kLeft);
    } else {
      builder.SetTextAlign(parent);
    }
    return;
  }
  // The style sheet's alignment of a th gives way to one that its parent has:
  // https://html.spec.whatwg.org/C/#tables-2
  builder.SetTextAlign(keyword == CssValueId::kInternalCenter &&
                               parent != ETextAlign::kStart
                           ? parent
                           : ConvertKeyword<ETextAlign>(value));
}

void ApplyInitialTextEmphasisStyle(StyleResolverState& state) {
  state.builder().ResetTextEmphasisFill();
  state.builder().ResetTextEmphasisMark();
  state.builder().ResetTextEmphasisCustomMark();
}

void ApplyInheritTextEmphasisStyle(StyleResolverState& state) {
  const ComputedStyle& parent = state.parent_style();
  state.builder().SetTextEmphasisFill(parent.GetTextEmphasisFill());
  state.builder().SetTextEmphasisMark(parent.GetTextEmphasisMark());
  state.builder().SetTextEmphasisCustomMark(parent.TextEmphasisCustomMark());
}

void ApplyValueTextEmphasisStyle(StyleResolverState& state,
                                 const CssValue& value) {
  ComputedStyleBuilder& builder = state.builder();
  builder.SetTextEmphasisFill(TextEmphasisFill::kFilled);
  if (const auto* const string = DynamicTo<CssStringValue>(&value)) {
    builder.SetTextEmphasisMark(TextEmphasisMark::kCustom);
    builder.SetTextEmphasisCustomMark(string->Value());
    return;
  }
  // A fill with no shape takes the one that the writing mode has.
  builder.SetTextEmphasisMark(TextEmphasisMark::kAuto);
  builder.ResetTextEmphasisCustomMark();
  const auto set_keyword = [&](const CssValue& item) {
    const CssValueId keyword = To<CssIdentifierValue>(item).value_id();
    if (keyword == CssValueId::kFilled || keyword == CssValueId::kOpen) {
      builder.SetTextEmphasisFill(ConvertKeyword<TextEmphasisFill>(item));
    } else {
      builder.SetTextEmphasisMark(ConvertKeyword<TextEmphasisMark>(item));
    }
  };
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      set_keyword(*item);
    }
  } else {
    set_keyword(value);
  }
}

void ApplyValueTextIndent(StyleResolverState& state, const CssValue& value) {
  Length length = Length::Fixed();
  TextIndentFlags flags = TextIndentFlags::kDefault;
  const auto set_part = [&](const CssValue& item) {
    if (DynamicTo<CssPrimitiveValue>(&item)) {
      length = style_builder_converter::ConvertLength(state, item);
    } else {
      flags |= ConvertKeyword<TextIndentFlags>(item);
    }
  };
  if (const auto* const list = DynamicTo<CssValueList>(&value)) {
    for (const scoped_refptr<const CssValue>& item : *list) {
      set_part(*item);
    }
  } else {
    set_part(value);
  }
  state.builder().SetTextIndent(std::move(length));
  state.builder().SetTextIndentFlags(flags);
}

void ApplyValueWordBreak(StyleResolverState& state, const CssValue& value) {
  state.builder().SetWordBreak(ConvertKeyword<EWordBreak>(value));
}

}  // namespace mitto::style_builder_functions
