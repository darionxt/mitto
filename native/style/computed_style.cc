// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2011 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All
// rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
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

#include "mitto/style/computed_style.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <utility>

#include "base/no_destructor.h"
#include "base/notreached.h"
#include "mitto/style/style_font.h"

namespace mitto {

namespace {

// Whether a custom property that has `found` has nothing to take from `data`.
// Many pages set the same ones for every element, whose styles then go on to
// share them. Data that are equal may still be tainted by an animation or not.
bool IsAlready(const std::optional<const CssVariableData*>& found,
               const CssVariableData* data) {
  if (!found || !*found || !data) {
    return found && *found == data;
  }
  return **found == *data &&
         (*found)->IsAnimationTainted() == data->IsAnimationTainted() &&
         (*found)->features() == data->features();
}

}  // namespace

// static
const ComputedStyle& ComputedStyle::Initial() {
  static const base::NoDestructor<scoped_refptr<const ComputedStyle>> initial(
      base::WrapRefCounted(new ComputedStyle()));
  return **initial;
}

ComputedStyle::ComputedStyle() = default;

ComputedStyle::ComputedStyle(const ComputedStyleGetters& builder,
                             scoped_refptr<const ComputedStyle> base_style,
                             size_t rules_hash)
    : ComputedStyleGetters(builder),
      base_style_(std::move(base_style)),
      rules_hash_(rules_hash) {}

ComputedStyle::~ComputedStyle() = default;

bool ComputedStyle::operator==(const ComputedStyle& other) const {
  return InheritedEqual(other) && InheritedVariablesEqual(other) &&
         NonInheritedEqual(other);
}

ComputedStyleBuilder::ComputedStyleBuilder(const ComputedStyle& style)
    : ComputedStyleBuilderBase(style), rules_hash_(style.RulesHash()) {}

ComputedStyleBuilder::ComputedStyleBuilder(const ComputedStyle& initial_style,
                                           const ComputedStyle& parent_style,
                                           ShadowBoundary shadow_boundary)
    : ComputedStyleBuilderBase(initial_style, parent_style) {
  if (shadow_boundary == ShadowBoundary::kCrossed) {
    SetUserModify(initial_style.UserModify());
  }
  if (parent_style.UserSelect() == EUserSelect::kContain) {
    SetUserSelect(EUserSelect::kAuto);
  }
}

ComputedStyleBuilder::~ComputedStyleBuilder() = default;

scoped_refptr<const ComputedStyle> ComputedStyleBuilder::BuildStyle() const {
  return base::WrapRefCounted(
      new ComputedStyle(*this, base_style_, rules_hash_));
}

void ComputedStyleBuilder::SetBoxOrdinalGroup(unsigned ordinal_group) {
  SetBoxOrdinalGroupInternal(
      std::min(std::numeric_limits<unsigned>::max() - 1, ordinal_group));
}

void ComputedStyleBuilder::SetClip(LengthBox clip) {
  SetHasAutoClipInternal(false);
  SetClipInternal(std::move(clip));
}

void ComputedStyleBuilder::SetHasAutoClip() {
  ResetHasAutoClip();
  ResetClip();
}

void ComputedStyleBuilder::SetColumnCount(uint16_t count) {
  SetHasAutoColumnCountInternal(false);
  SetColumnCountInternal(std::max<uint16_t>(count, 1));
}

void ComputedStyleBuilder::SetHasAutoColumnCount() {
  ResetHasAutoColumnCount();
  ResetColumnCount();
}

void ComputedStyleBuilder::SetColumnWidth(float width) {
  SetHasAutoColumnWidthInternal(false);
  SetColumnWidthInternal(width);
}

void ComputedStyleBuilder::SetHasAutoColumnWidth() {
  ResetHasAutoColumnWidth();
  ResetColumnWidth();
}

void ComputedStyleBuilder::SetColumnHeight(float height) {
  SetHasAutoColumnHeightInternal(false);
  SetColumnHeightInternal(height);
}

void ComputedStyleBuilder::SetHasAutoColumnHeight() {
  ResetHasAutoColumnHeight();
  ResetColumnHeight();
}

void ComputedStyleBuilder::SetAnimations(
    scoped_refptr<const StyleAnimationData> animations) {
  SetAnimationsInternal(std::move(animations));
}

void ComputedStyleBuilder::SetTransitions(
    scoped_refptr<const StyleAnimationData> transitions) {
  SetTransitionsInternal(std::move(transitions));
}

void ComputedStyleBuilder::SetColumnRuleColor(GapDataList<StyleColor> colors) {
  SetMaybeHasGapDecorations();
  SetColumnRuleColorInternal(std::move(colors));
}

void ComputedStyleBuilder::SetColumnRuleStyle(
    GapDataList<EBorderStyle> styles) {
  SetMaybeHasGapDecorations();
  SetColumnRuleStyleInternal(std::move(styles));
}

void ComputedStyleBuilder::SetColumnRuleWidth(GapDataList<int> widths) {
  SetMaybeHasGapDecorations();
  SetColumnRuleWidthInternal(std::move(widths));
}

void ComputedStyleBuilder::SetRowRuleColor(GapDataList<StyleColor> colors) {
  SetMaybeHasGapDecorations();
  SetRowRuleColorInternal(std::move(colors));
}

void ComputedStyleBuilder::SetRowRuleStyle(GapDataList<EBorderStyle> styles) {
  SetMaybeHasGapDecorations();
  SetRowRuleStyleInternal(std::move(styles));
}

void ComputedStyleBuilder::SetRowRuleWidth(GapDataList<int> widths) {
  SetMaybeHasGapDecorations();
  SetRowRuleWidthInternal(std::move(widths));
}

void ComputedStyleBuilder::SetInitialGapRuleWidth(int width) {
  SetColumnRuleWidthInternal(GapDataList<int>(width));
  SetRowRuleWidthInternal(GapDataList<int>(width));
}

void ComputedStyleBuilder::SetMarginTop(Length margin) {
  if (!margin.IsZero() || margin.IsAuto()) {
    SetMayHaveMargin();
  }
  SetMarginTopInternal(std::move(margin));
}

void ComputedStyleBuilder::SetMarginRight(Length margin) {
  if (!margin.IsZero() || margin.IsAuto()) {
    SetMayHaveMargin();
  }
  SetMarginRightInternal(std::move(margin));
}

void ComputedStyleBuilder::SetMarginBottom(Length margin) {
  if (!margin.IsZero() || margin.IsAuto()) {
    SetMayHaveMargin();
  }
  SetMarginBottomInternal(std::move(margin));
}

void ComputedStyleBuilder::SetMarginLeft(Length margin) {
  if (!margin.IsZero() || margin.IsAuto()) {
    SetMayHaveMargin();
  }
  SetMarginLeftInternal(std::move(margin));
}

void ComputedStyleBuilder::SetPageMarginSafety(EPageMarginSafety safety) {
  if (safety != EPageMarginSafety::kNone) {
    SetMayHaveMargin();
  }
  SetPageMarginSafetyInternal(safety);
}

void ComputedStyleBuilder::SetPaddingTop(Length padding) {
  if (!padding.IsZero()) {
    SetMayHavePadding();
  }
  SetPaddingTopInternal(std::move(padding));
}

void ComputedStyleBuilder::SetPaddingRight(Length padding) {
  if (!padding.IsZero()) {
    SetMayHavePadding();
  }
  SetPaddingRightInternal(std::move(padding));
}

void ComputedStyleBuilder::SetPaddingBottom(Length padding) {
  if (!padding.IsZero()) {
    SetMayHavePadding();
  }
  SetPaddingBottomInternal(std::move(padding));
}

void ComputedStyleBuilder::SetPaddingLeft(Length padding) {
  if (!padding.IsZero()) {
    SetMayHavePadding();
  }
  SetPaddingLeftInternal(std::move(padding));
}

void ComputedStyleBuilder::SetBackgroundLayers(FillLayers layers) {
  SetBackgroundInternal(std::move(layers));
}

void ComputedStyleBuilder::SetMaskLayers(FillLayers layers) {
  SetMaskInternal(std::move(layers));
}

void ComputedStyleBuilder::AdjustBackgroundLayers() {
  if (BackgroundLayers().Layers().size() > 1) {
    MutableBackgroundInternal().Adjust();
  }
}

void ComputedStyleBuilder::AdjustMaskLayers() {
  if (MaskLayers().Layers().size() > 1) {
    MutableMaskInternal().Adjust();
  }
}

void ComputedStyleBuilder::ClearBackgroundImages() {
  MutableBackgroundInternal().ClearImages();
}

void ComputedStyleBuilder::SetMaskBoxImage(NinePieceImage image) {
  SetMaskBoxImageInternal(std::move(image));
}

void ComputedStyleBuilder::SetBorderImageSource(
    scoped_refptr<const StyleImage> image) {
  NinePieceImage border_image = BorderImage();
  border_image.SetImage(std::move(image));
  SetBorderImage(std::move(border_image));
}

void ComputedStyleBuilder::SetMaskBoxImageSource(
    scoped_refptr<const StyleImage> image) {
  NinePieceImage mask_box_image = MaskBoxImage();
  mask_box_image.SetImage(std::move(image));
  SetMaskBoxImage(std::move(mask_box_image));
}

void ComputedStyleBuilder::SetClipPath(
    scoped_refptr<const CssValue> clip_path) {
  SetHasClipPath(clip_path != nullptr);
  SetClipPathInternal(std::move(clip_path));
}

void ComputedStyleBuilder::SetCursors(scoped_refptr<const CursorList> cursors) {
  SetCursorDataInternal(std::move(cursors));
}

void ComputedStyleBuilder::SetPerspectiveOriginX(Length x) {
  SetPerspectiveOrigin(LengthPoint(std::move(x), PerspectiveOrigin().Y()));
}

void ComputedStyleBuilder::SetPerspectiveOriginY(Length y) {
  SetPerspectiveOrigin(LengthPoint(PerspectiveOrigin().X(), std::move(y)));
}

void ComputedStyleBuilder::SetTransformOriginX(Length x) {
  TransformOrigin origin = GetTransformOrigin();
  origin.x = std::move(x);
  SetTransformOrigin(std::move(origin));
}

void ComputedStyleBuilder::SetTransformOriginY(Length y) {
  TransformOrigin origin = GetTransformOrigin();
  origin.y = std::move(y);
  SetTransformOrigin(std::move(origin));
}

void ComputedStyleBuilder::SetTransformOriginZ(float z) {
  TransformOrigin origin = GetTransformOrigin();
  origin.z = z;
  SetTransformOrigin(std::move(origin));
}

void ComputedStyleBuilder::SetOpacity(float opacity) {
  SetOpacityInternal(std::clamp(opacity, 0.0f, 1.0f));
}

void ComputedStyleBuilder::SetShapeImageThreshold(float threshold) {
  SetShapeImageThresholdInternal(std::clamp(threshold, 0.0f, 1.0f));
}

void ComputedStyleBuilder::SetOrphans(int16_t orphans) {
  SetOrphansInternal(std::max<int16_t>(orphans, 1));
}

void ComputedStyleBuilder::SetWidows(int16_t widows) {
  SetWidowsInternal(std::max<int16_t>(widows, 1));
}

void ComputedStyleBuilder::SetTabSize(TabSize tab_size) {
  tab_size.value = std::max(tab_size.value, 0.0f);
  SetTabSizeInternal(tab_size);
}

void ComputedStyleBuilder::SetVerticalAlign(EVerticalAlign vertical_align) {
  SetVerticalAlignInternal(static_cast<unsigned>(vertical_align));
}

void ComputedStyleBuilder::SetVerticalAlignLength(Length length) {
  SetVerticalAlign(EVerticalAlign::kLength);
  SetVerticalAlignLengthInternal(std::move(length));
}

void ComputedStyleBuilder::SetZIndex(int z_index) {
  SetHasAutoZIndexInternal(false);
  SetZIndexInternal(z_index);
}

void ComputedStyleBuilder::SetHasAutoZIndex() {
  ResetHasAutoZIndex();
  ResetZIndex();
}

bool ComputedStyleBuilder::SetEffectiveZoom(float zoom) {
  // Keeps what is calculated with the zoom from overflowing.
  zoom = std::clamp(zoom, 1e-6f, 1e6f);
  if (EffectiveZoom() == zoom) {
    return false;
  }
  SetEffectiveZoomInternal(zoom);
  return true;
}

// Compute the FontOrientation from this style. It's derived from WritingMode
// and TextOrientation.
fonts::FontOrientation ComputedStyleBuilder::ComputeFontOrientation() const {
  // https://drafts.csswg.org/css-writing-modes/#propdef-text-orientation
  // > the property has no effect in horizontal typographic modes.
  const WritingMode writing_mode = GetWritingMode();
  if (writing_mode == WritingMode::kHorizontalTb ||
      writing_mode == WritingMode::kSidewaysLr ||
      writing_mode == WritingMode::kSidewaysRl) {
    return fonts::FontOrientation::kHorizontal;
  }
  switch (GetTextOrientation()) {
    case ETextOrientation::kMixed:
      return fonts::FontOrientation::kVerticalMixed;
    case ETextOrientation::kUpright:
      return fonts::FontOrientation::kVerticalUpright;
    case ETextOrientation::kSideways:
      return fonts::FontOrientation::kVerticalRotated;
    default:
      NOTREACHED();
  }
}

// Update FontOrientation in FontDescription if it is different. FontBuilder
// takes care of updating it, but if WritingMode or TextOrientation were
// changed after the style was constructed, this function synchronizes
// FontOrientation to match to this style.
void ComputedStyleBuilder::UpdateFontOrientation() {
  const fonts::FontOrientation orientation = ComputeFontOrientation();
  if (GetFontDescription().orientation == orientation) {
    return;
  }
  StyleFontDescription font_description = GetFontDescription();
  font_description.orientation = orientation;
  SetFont(GetFont()->WithDescription(std::move(font_description)));
}

void ComputedStyleBuilder::SetVariableData(
    std::u16string_view name,
    scoped_refptr<const CssVariableData> data,
    bool is_inherited_property) {
  if (is_inherited_property) {
    if (!IsAlready(InheritedVariables().GetData(name), data.get())) {
      MutableInheritedVariablesInternal().SetData(name, std::move(data));
    }
  } else if (!IsAlready(NonInheritedVariables().GetData(name), data.get())) {
    MutableNonInheritedVariablesInternal().SetData(name, std::move(data));
  }
}

void ComputedStyleBuilder::SetVariableValue(std::u16string_view name,
                                            scoped_refptr<const CssValue> value,
                                            bool is_inherited_property) {
  // Only the same object counts here: URLs that are equal may still differ in
  // their modifiers.
  if (is_inherited_property) {
    if (InheritedVariables().GetValue(name) != value.get()) {
      MutableInheritedVariablesInternal().SetValue(name, std::move(value));
    }
  } else if (NonInheritedVariables().GetValue(name) != value.get()) {
    MutableNonInheritedVariablesInternal().SetValue(name, std::move(value));
  }
}

}  // namespace mitto
