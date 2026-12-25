// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/computed_style_getters.h"

#include <algorithm>
#include <initializer_list>
#include <set>
#include <string>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/strings/utf_string_conversion_utils.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/fonts/font.h"
#include "mitto/fonts/simple_font_data.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_will_change_data.h"
#include "mitto/style/variable_names.h"
#include "mitto/text/capitalize.h"
#include "mitto/text/case_map.h"
#include "mitto/text/math_transform.h"
#include "mitto/text/text_offset_map.h"

namespace mitto {

namespace {

int BorderWidth(EBorderStyle style, int width) {
  return style == EBorderStyle::kNone || style == EBorderStyle::kHidden ? 0
                                                                        : width;
}

// anchor-center centers a box that no anchor places.
StyleSelfAlignmentData ResolvedSelfAlignment(
    const StyleSelfAlignmentData& value,
    const StyleSelfAlignmentData& normal) {
  switch (value.GetComputedPosition()) {
    case ItemPosition::kLegacy:
    case ItemPosition::kNormal:
    case ItemPosition::kAuto:
      return normal;
    case ItemPosition::kAnchorCenter:
      return {ItemPosition::kCenter, value.Overflow(), value.PositionType()};
    default:
      return value;
  }
}

std::u16string ApplyMathAutoTransform(std::u16string_view text,
                                      text::TextOffsetMap* offset_map) {
  if (text.size() != 1) {
    return std::u16string(text);
  }
  const UChar32 transformed_character = text::ItalicMathVariant(text[0]);
  std::u16string transformed_text;
  base::WriteUnicodeCharacter(transformed_character, &transformed_text);
  if (transformed_text.size() != 1 && offset_map) {
    offset_map->Append(1, static_cast<uint32_t>(transformed_text.size()));
  }
  return transformed_text;
}

// Unicode 11 gave modern Georgian its capital letters, for text that is all in
// capitals. `text-transform: uppercase` leaves the letters as they are.
// https://www.unicode.org/charts/PDF/U10A0.pdf
// https://www.unicode.org/charts/PDF/U1C90.pdf
void DisableNewGeorgianCapitalLetters(std::u16string& text) {
  for (char16_t& character : text) {
    if (character >= 0x1C90 && character <= 0x1CBF) {
      character -= 0x1C90 - 0x10D0;
    }
  }
}

}  // namespace

ComputedStyleGetters::ComputedStyleGetters(const ComputedStyleGetters&) =
    default;

ComputedStyleGetters::~ComputedStyleGetters() = default;

bool ComputedStyleGetters::IsDisplayBlockContainer() const {
  switch (Display()) {
    case EDisplay::kBlock:
    case EDisplay::kListItem:
    case EDisplay::kInlineBlock:
    case EDisplay::kFlowRoot:
    case EDisplay::kFlowRootListItem:
    case EDisplay::kInlineFlowRootListItem:
    case EDisplay::kTableCell:
    case EDisplay::kTableCaption:
      return true;
    default:
      return false;
  }
}

bool ComputedStyleGetters::IsAtomicInlineDisplayType() const {
  switch (Display()) {
    case EDisplay::kInlineBlock:
    case EDisplay::kInlineFlex:
    case EDisplay::kInlineFlowRootListItem:
    case EDisplay::kInlineGrid:
    case EDisplay::kInlineLayoutCustom:
    case EDisplay::kInlineGridLanes:
    case EDisplay::kInlineTable:
    case EDisplay::kMath:
    case EDisplay::kWebkitInlineBox:
      return true;
    default:
      return false;
  }
}

bool ComputedStyleGetters::IsNonAtomicInlineDisplayType() const {
  return Display() == EDisplay::kInline ||
         Display() == EDisplay::kInlineListItem || Display() == EDisplay::kRuby;
}

bool ComputedStyleGetters::IsDisplayListItem() const {
  return Display() == EDisplay::kListItem ||
         Display() == EDisplay::kInlineListItem ||
         Display() == EDisplay::kFlowRootListItem ||
         Display() == EDisplay::kInlineFlowRootListItem;
}

bool ComputedStyleGetters::IsDisplayTable() const {
  return Display() == EDisplay::kTable || Display() == EDisplay::kInlineTable;
}

bool ComputedStyleGetters::IsDisplayTableType() const {
  switch (Display()) {
    case EDisplay::kTable:
    case EDisplay::kInlineTable:
    case EDisplay::kTableRowGroup:
    case EDisplay::kTableHeaderGroup:
    case EDisplay::kTableFooterGroup:
    case EDisplay::kTableRow:
    case EDisplay::kTableColumnGroup:
    case EDisplay::kTableColumn:
    case EDisplay::kTableCell:
    case EDisplay::kTableCaption:
      return true;
    default:
      return false;
  }
}

bool ComputedStyleGetters::IsDisplayFlex() const {
  return Display() == EDisplay::kFlex || Display() == EDisplay::kInlineFlex;
}

bool ComputedStyleGetters::IsDisplayWebkitBox() const {
  return Display() == EDisplay::kWebkitBox ||
         Display() == EDisplay::kWebkitInlineBox;
}

// static
const ComputedGridTrackList& ComputedStyleGetters::ComputedGridTemplate(
    const ComputedGridTrackList* template_tracks) {
  static const base::NoDestructor<scoped_refptr<ComputedGridTrackList>> kEmpty(
      base::MakeRefCounted<ComputedGridTrackList>());
  return template_tracks ? *template_tracks : **kEmpty;
}

bool ComputedStyleGetters::IsDisplayGrid() const {
  return Display() == EDisplay::kGrid || Display() == EDisplay::kInlineGrid;
}

bool ComputedStyleGetters::IsDisplayGridLanes() const {
  return Display() == EDisplay::kGridLanes ||
         Display() == EDisplay::kInlineGridLanes;
}

bool ComputedStyleGetters::IsDisplayMath() const {
  return Display() == EDisplay::kMath || Display() == EDisplay::kBlockMath;
}

bool ComputedStyleGetters::IsDisplayLayoutCustom() const {
  return Display() == EDisplay::kLayoutCustom ||
         Display() == EDisplay::kInlineLayoutCustom;
}

bool ComputedStyleGetters::BlockifiesChildren() const {
  return IsDisplayFlex() || IsDisplayGrid() || IsDisplayGridLanes() ||
         IsDisplayMath() || IsDisplayLayoutCustom() ||
         (Display() == EDisplay::kContents && IsInBlockifyingDisplay()) ||
         ForcesBlockifiesChildren();
}

bool ComputedStyleGetters::InlinifiesChildren() const {
  switch (Display()) {
    case EDisplay::kRuby:
    case EDisplay::kBlockRuby:
    case EDisplay::kRubyText:
      return true;
    case EDisplay::kContents:
    case EDisplay::kInline:
    case EDisplay::kInlineListItem:
      return IsInInlinifyingDisplay();
    default:
      return false;
  }
}

EPosition ComputedStyleGetters::GetPosition() const {
  if (PositionInternal() == EPosition::kSticky &&
      (Display() == EDisplay::kTableColumnGroup ||
       Display() == EDisplay::kTableColumn)) {
    return EPosition::kStatic;
  }
  return PositionInternal();
}

int ComputedStyleGetters::BorderTopWidth() const {
  return BorderWidth(BorderTopStyle(), SpecifiedBorderTopWidth());
}

int ComputedStyleGetters::BorderRightWidth() const {
  return BorderWidth(BorderRightStyle(), SpecifiedBorderRightWidth());
}

int ComputedStyleGetters::BorderBottomWidth() const {
  return BorderWidth(BorderBottomStyle(), SpecifiedBorderBottomWidth());
}

int ComputedStyleGetters::BorderLeftWidth() const {
  return BorderWidth(BorderLeftStyle(), SpecifiedBorderLeftWidth());
}

bool ComputedStyleGetters::BorderVisuallyEqual(
    const ComputedStyleGetters& other) const {
  auto is_side_equal = [](EBorderStyle style, EBorderStyle other_style,
                          int width, int other_width) {
    if (style != other_style) {
      return false;
    }
    return style == EBorderStyle::kNone || style == EBorderStyle::kHidden ||
           width == other_width;
  };
  return is_side_equal(BorderTopStyle(), other.BorderTopStyle(),
                       SpecifiedBorderTopWidth(),
                       other.SpecifiedBorderTopWidth()) &&
         is_side_equal(BorderRightStyle(), other.BorderRightStyle(),
                       SpecifiedBorderRightWidth(),
                       other.SpecifiedBorderRightWidth()) &&
         is_side_equal(BorderBottomStyle(), other.BorderBottomStyle(),
                       SpecifiedBorderBottomWidth(),
                       other.SpecifiedBorderBottomWidth()) &&
         is_side_equal(BorderLeftStyle(), other.BorderLeftStyle(),
                       SpecifiedBorderLeftWidth(),
                       other.SpecifiedBorderLeftWidth());
}

// static
EBorderStyle ComputedStyleGetters::CollapsedBorderStyle(EBorderStyle style) {
  // https://drafts.csswg.org/css-backgrounds-3/#border-style
  // states that in the collapsing border model, outset is treated as groove
  // and inset is treated as ridge
  if (style == EBorderStyle::kOutset) {
    return EBorderStyle::kGroove;
  }
  if (style == EBorderStyle::kInset) {
    return EBorderStyle::kRidge;
  }
  return style;
}

bool ComputedStyleGetters::IsFixedTableLayout() const {
  // https://www.w3.org/TR/css-tables-3/#table-layout-property
  return TableLayout() == ETableLayout::kFixed && !LogicalWidth().HasAuto() &&
         !LogicalWidth().HasMaxContent();
}

bool ComputedStyleGetters::HasBoxDecorationBackground() const {
  // A visited link's color has the same alpha.
  return ResolvedColor(BackgroundColor()).Alpha() > 0 || HasBorder() ||
         EffectiveAppearance() != AppearanceValue::kNone || BoxShadow();
}

bool ComputedStyleGetters::HasWillChangeAnyTransformProperty() const {
  // What the will-change longhand's ApplyValue() sets as
  // has_any_transform_property.
  const StyleWillChangeData* will_change = WillChange();
  if (!will_change) {
    return false;
  }
  return std::ranges::any_of(
      std::initializer_list<CssPropertyId>{
          CssPropertyId::kTransform, CssPropertyId::kPerspective,
          CssPropertyId::kTransformStyle, CssPropertyId::kTranslate,
          CssPropertyId::kScale, CssPropertyId::kRotate,
          CssPropertyId::kOffsetPath, CssPropertyId::kOffsetPosition},
      [&](CssPropertyId id) { return will_change->Longhands().Has(id); });
}

bool ComputedStyleGetters::HasWillChangeProperty(CssPropertyId id) const {
  return WillChange() && WillChange()->Longhands().Has(id);
}

bool ComputedStyleGetters::HasStackingGroupingProperty() const {
  return Opacity() < 1.0f || HasClipPath() ||
         Isolation() != EIsolation::kAuto ||
         GetBlendMode() != BlendMode::kNormal ||
         ElementIsViewTransitionParticipant();
}

unsigned ComputedStyleGetters::EffectiveContainment() const {
  unsigned effective = Contain();
  if (ContainerType() & kContainerTypeInlineSize) {
    effective |= kContainsStyle | kContainsInlineSize;
  }
  if (ContainerType() & kContainerTypeBlockSize) {
    effective |= kContainsStyle | kContainsBlockSize;
  }
  if (ContainerType() & kContainerTypeAnchored) {
    effective |= kContainsStyle;
  }
  if (ContentVisibility() != EContentVisibility::kVisible) {
    effective |= kContainsStyle | kContainsLayout | kContainsPaint;
  }
  // Blink marks the style of an element whose contents it skips, which those of
  // `content-visibility: hidden` always are.
  if (SkipsContents() || ContentVisibility() == EContentVisibility::kHidden ||
      HasSizeContainmentForViewTransitionScope()) {
    effective |= kContainsSize;
  }
  const bool is_overscroll_container =
      InternalOverscrollContainer() != EInternalOverscrollContainer::kNone &&
      OverscrollContainerType() != EOverscrollContainerType::kNone;
  if (is_overscroll_container || HasLayoutContainmentForViewTransitionScope()) {
    effective |= kContainsLayout;
  }
  return effective;
}

bool ComputedStyleGetters::ShouldApplyAnyContainment() const {
  if (ContainsStyle()) {
    return true;
  }
  const EDisplay display = Display();
  if (display == EDisplay::kNone || display == EDisplay::kContents ||
      display == EDisplay::kInline) {
    return false;
  }
  if ((EffectiveContainment() & kContainsSize) &&
      (!IsDisplayTableType() || display == EDisplay::kTableCaption)) {
    return true;
  }
  return (ContainsLayout() || ContainsPaint()) &&
         (!IsDisplayTableType() || display == EDisplay::kTable ||
          display == EDisplay::kInlineTable ||
          display == EDisplay::kTableCell ||
          display == EDisplay::kTableCaption);
}

EFloat ComputedStyleGetters::Floating(TextDirection container) const {
  const EFloat value = Floating();
  switch (value) {
    case EFloat::kInlineStart:
      return IsLtr(container) ? EFloat::kLeft : EFloat::kRight;
    case EFloat::kInlineEnd:
      return IsLtr(container) ? EFloat::kRight : EFloat::kLeft;
    default:
      return value;
  }
}

EClear ComputedStyleGetters::Clear(TextDirection container) const {
  const EClear value = Clear();
  switch (value) {
    case EClear::kInlineStart:
      return IsLtr(container) ? EClear::kLeft : EClear::kRight;
    case EClear::kInlineEnd:
      return IsLtr(container) ? EClear::kRight : EClear::kLeft;
    default:
      return value;
  }
}

StyleSelfAlignmentData ComputedStyleGetters::ResolvedAlignSelf(
    const StyleSelfAlignmentData& normal,
    const ComputedStyleGetters* parent_style) const {
  if (!parent_style ||
      AlignSelf().GetComputedPosition() != ItemPosition::kAuto) {
    return ResolvedSelfAlignment(AlignSelf(), normal);
  }
  return ResolvedSelfAlignment(parent_style->AlignItems(), normal);
}

StyleSelfAlignmentData ComputedStyleGetters::ResolvedJustifySelf(
    const StyleSelfAlignmentData& normal,
    const ComputedStyleGetters* parent_style) const {
  if (!parent_style ||
      JustifySelf().GetComputedPosition() != ItemPosition::kAuto) {
    return ResolvedSelfAlignment(JustifySelf(), normal);
  }
  return ResolvedSelfAlignment(parent_style->JustifyItems(), normal);
}

FontBaseline ComputedStyleGetters::GetFontBaseline() const {
  // Only a box of SVG has a value besides auto here, and none has one of the
  // three that the cascade computes away.
  switch (CssDominantBaseline()) {
    case EDominantBaseline::kAuto:
      break;
    case EDominantBaseline::kMiddle:
      return kXMiddleBaseline;
    case EDominantBaseline::kAlphabetic:
      return kAlphabeticBaseline;
    case EDominantBaseline::kHanging:
      return kHangingBaseline;
    case EDominantBaseline::kCentral:
      return kCentralBaseline;
    case EDominantBaseline::kTextBeforeEdge:
      return kTextOverBaseline;
    case EDominantBaseline::kTextAfterEdge:
      return kTextUnderBaseline;
    case EDominantBaseline::kIdeographic:
      return kIdeographicUnderBaseline;
    case EDominantBaseline::kMathematical:
      return kMathBaseline;
    case EDominantBaseline::kUseScript:
    case EDominantBaseline::kNoChange:
    case EDominantBaseline::kResetSize:
      NOTREACHED();
  }

  // Vertical flow (except 'text-orientation: sideways') uses the central
  // baseline: https://drafts.csswg.org/css-writing-modes-3/#text-baselines
  const bool is_vertical = GetWritingMode() == WritingMode::kVerticalRl ||
                           GetWritingMode() == WritingMode::kVerticalLr;
  const ETextOrientation orientation = GetTextOrientation();
  return is_vertical && (orientation == ETextOrientation::kMixed ||
                         orientation == ETextOrientation::kUpright)
             ? kCentralBaseline
             : kAlphabeticBaseline;
}

FontHeight ComputedStyleGetters::GetFontHeight() const {
  return GetFont()->GetFont().PrimaryFont().metrics().GetFontHeight(
      GetFontBaseline());
}

float ComputedStyleGetters::ComputedFontSize() const {
  return GetFontDescription().computed_size;
}

LayoutUnit ComputedStyleGetters::ComputedFontSizeAsFixed() const {
  return LayoutUnit::FromFloatRound(ComputedFontSize());
}

int ComputedStyleGetters::FontSize() const {
  return static_cast<int>(GetFontDescription().computed_size + 0.5f);
}

LayoutUnit ComputedStyleGetters::ComputedLineHeightAsFixed() const {
  const Length& line_height = LineHeight();
  // The font's own spacing, for normal.
  if (line_height.IsAuto()) {
    return LayoutUnit::FromFloatRound(
        GetFont()->GetFont().PrimaryFont().metrics().line_spacing);
  }
  if (line_height.HasPercent()) {
    return MinimumValueForLength(line_height, ComputedFontSizeAsFixed());
  }
  DCHECK(line_height.IsFixed());
  return LayoutUnit::FromFloatRound(line_height.Pixels());
}

FontSizeStyle ComputedStyleGetters::GetFontSizeStyle() const {
  return FontSizeStyle(base::WrapRefCounted(GetFont()), LineHeight(),
                       EffectiveZoom());
}

std::u16string ComputedStyleGetters::ApplyTextTransform(
    std::u16string_view text,
    UChar32 previous_character,
    text::TextOffsetMap* offset_map) const {
  const auto locale = [this] {
    return base::UTF16ToUTF8(GetFontDescription().locale.value_or(u""));
  };
  switch (TextTransform()) {
    case ETextTransform::kNone:
      return std::u16string(text);
    case ETextTransform::kMathAuto:
      return ApplyMathAutoTransform(text, offset_map);
    case ETextTransform::kCapitalize:
      return text::Capitalize(text, previous_character);
    case ETextTransform::kUppercase: {
      std::u16string result = text::CaseMap(locale()).ToUpper(text, offset_map);
      DisableNewGeorgianCapitalLetters(result);
      return result;
    }
    case ETextTransform::kLowercase:
      return text::CaseMap(locale()).ToLower(text, offset_map);
    // Chrome 157 parses neither of the two, nor more than one keyword.
    case ETextTransform::kFullWidth:
    case ETextTransform::kFullSizeKana:
      break;
  }
  NOTREACHED();
}

std::u16string ComputedStyleGetters::HyphenString() const {
  if (const std::optional<std::u16string>& hyphenation_string =
          HyphenationString()) {
    return *hyphenation_string;
  }
  // FIXME: This should depend on locale.
  constexpr char16_t kHyphen = 0x2010;
  constexpr char16_t kHyphenMinus = u'-';
  return std::u16string(1,
                        GetFont()->GetFont().PrimaryFont().HasCharacter(kHyphen)
                            ? kHyphen
                            : kHyphenMinus);
}

ETextAlign ComputedStyleGetters::GetTextAlign(bool is_last_line) const {
  if (!is_last_line) {
    return GetTextAlign();
  }

  // When this is the last line of a block, or the line ends with a forced line
  // break.
  // https://drafts.csswg.org/css-text-3/#propdef-text-align-last
  switch (TextAlignLast()) {
    case ETextAlignLast::kStart:
      return ETextAlign::kStart;
    case ETextAlignLast::kEnd:
      return ETextAlign::kEnd;
    case ETextAlignLast::kLeft:
      return ETextAlign::kLeft;
    case ETextAlignLast::kRight:
      return ETextAlign::kRight;
    case ETextAlignLast::kCenter:
      return ETextAlign::kCenter;
    case ETextAlignLast::kJustify:
      return ETextAlign::kJustify;
    case ETextAlignLast::kMatchParent:
      return ETextAlign::kMatchParent;
    case ETextAlignLast::kAuto:
      const ETextAlign text_align = GetTextAlign();
      if (text_align == ETextAlign::kJustify) {
        return ETextAlign::kStart;
      }
      return text_align;
  }
  NOTREACHED();
}

TextEmphasisMark ComputedStyleGetters::GetTextEmphasisMark() const {
  if (TextEmphasisMarkInternal() != TextEmphasisMark::kAuto) {
    return TextEmphasisMarkInternal();
  }
  const bool is_upright = GetWritingMode() == WritingMode::kVerticalRl ||
                          GetWritingMode() == WritingMode::kVerticalLr;
  return is_upright ? TextEmphasisMark::kSesame : TextEmphasisMark::kDot;
}

LineLogicalSide ComputedStyleGetters::GetTextEmphasisLineLogicalSide() const {
  const TextEmphasisPosition position = GetTextEmphasisPosition();
  if (IsHorizontalWritingMode()) {
    return IsOver(position) ? LineLogicalSide::kOver : LineLogicalSide::kUnder;
  }
  if (GetWritingMode() != WritingMode::kSidewaysLr) {
    return IsRight(position) ? LineLogicalSide::kOver : LineLogicalSide::kUnder;
  }
  return IsLeft(position) ? LineLogicalSide::kOver : LineLogicalSide::kUnder;
}

mitto::Color ComputedStyleGetters::GetCurrentColor() const {
  return Color().GetColor();
}

mitto::Color ComputedStyleGetters::GetInternalVisitedCurrentColor() const {
  return InternalVisitedColor().GetColor();
}

mitto::Color ComputedStyleGetters::GetInternalForcedCurrentColor() const {
  return Color().IsSystemColor() ? GetCurrentColor()
                                 : InternalForcedColor().GetColor();
}

const CssVariableData* ComputedStyleGetters::GetVariableData(
    std::u16string_view name) const {
  if (auto data = InheritedVariables().GetData(name)) {
    return *data;
  }
  return NonInheritedVariables().GetData(name).value_or(nullptr);
}

std::vector<std::u16string> ComputedStyleGetters::GetVariableNames() const {
  std::set<std::u16string> names;
  InheritedVariables().CollectNames(names);
  NonInheritedVariables().CollectNames(names);
  return InHashTableOrder(names);
}

const CssValue* ComputedStyleGetters::GetVariableValue(
    std::u16string_view name) const {
  if (auto value = InheritedVariables().GetValue(name)) {
    return *value;
  }
  return NonInheritedVariables().GetValue(name).value_or(nullptr);
}

}  // namespace mitto
