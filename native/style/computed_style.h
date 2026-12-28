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
// The computed style of an element or a pseudo-element, which does not change
// once it is built, and the builder of one.
//
// The style generator writes the storage and the getters and the setters of the
// fields (//mitto/css/style_generator/computed_style_writer.py).
//
// Upstream: third_party/blink/renderer/core/style/computed_style.h
// Upstream: third_party/blink/renderer/core/style/computed_style.cc

#ifndef MITTO_STYLE_COMPUTED_STYLE_H_
#define MITTO_STYLE_COMPUTED_STYLE_H_

#include <stddef.h>
#include <stdint.h>

#include <string_view>
#include <utility>

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/computed_style_builder_base.h"
#include "mitto/fonts/font_orientation.h"
#include "mitto/style/computed_style_getters.h"

namespace mitto {

class ComputedStyleBuilder;

class ComputedStyle final : public ComputedStyleGetters,
                            public base::RefCounted<ComputedStyle> {
 public:
  // The style where every property has its initial value.
  static const ComputedStyle& Initial();

  ComputedStyle(const ComputedStyle&) = delete;
  ComputedStyle& operator=(const ComputedStyle&) = delete;

  // Whether they have the same values, whatever animates either, and whichever
  // rules they come from.
  bool operator==(const ComputedStyle& other) const;

  // GetBaseComputedStyleOrThis(): the style without what animations and
  // transitions do to it.
  const ComputedStyle& BaseStyleOrThis() const {
    return base_style_ ? *base_style_ : *this;
  }

  // MatchResult::RulesHash() of the rules that the style comes from.
  size_t RulesHash() const { return rules_hash_; }

  // A child takes the value of a property that is not inherited. The initial
  // style, which all share, is never told.
  void SetChildHasExplicitInheritance() const {
    DCHECK(this != &Initial());
    ComputedStyleGetters::SetChildHasExplicitInheritance();
  }

 private:
  friend class base::RefCounted<ComputedStyle>;
  friend class ComputedStyleBuilder;

  ComputedStyle();
  ComputedStyle(const ComputedStyleGetters& builder,
                scoped_refptr<const ComputedStyle> base_style,
                size_t rules_hash);
  ~ComputedStyle();

  // Null for a style that nothing animates.
  const scoped_refptr<const ComputedStyle> base_style_;
  const size_t rules_hash_ = 0;
};

class ComputedStyleBuilder final : public ComputedStyleBuilderBase {
  STACK_ALLOCATED();

 public:
  // Whether an element's parent in the flat tree is outside of its shadow tree,
  // whose content is editable or not whatever is around it.
  enum class ShadowBoundary { kNone, kCrossed };

  // Starts from `style`.
  explicit ComputedStyleBuilder(const ComputedStyle& style);
  // Starts from the inherited values of `parent_style` and the others of
  // `initial_style`.
  ComputedStyleBuilder(const ComputedStyle& initial_style,
                       const ComputedStyle& parent_style,
                       ShadowBoundary shadow_boundary = ShadowBoundary::kNone);
  ComputedStyleBuilder(const ComputedStyleBuilder&) = delete;
  ComputedStyleBuilder& operator=(const ComputedStyleBuilder&) = delete;
  ~ComputedStyleBuilder();

  // The style that the builder has so far, which later changes leave as it is.
  scoped_refptr<const ComputedStyle> BuildStyle() const;

  // Blink's StyleBaseData: something animates the style, which would be
  // `base_style` without that. Null for one that nothing animates, also where
  // the builder starts from a style.
  void SetBaseStyle(scoped_refptr<const ComputedStyle> base_style) {
    base_style_ = std::move(base_style);
  }
  const ComputedStyle* BaseStyle() const { return base_style_.get(); }

  void SetRulesHash(size_t rules_hash) { rules_hash_ = rules_hash; }

  // The setters that do more than to set one field. A property whose value is
  // auto or a number has a setter for each.

  void SetBoxOrdinalGroup(unsigned ordinal_group);

  void SetClip(LengthBox clip);
  void SetHasAutoClip();

  void SetColumnCount(uint16_t count);
  void SetHasAutoColumnCount();
  void SetColumnWidth(float width);
  void SetHasAutoColumnWidth();
  void SetColumnHeight(float height);
  void SetHasAutoColumnHeight();

  // A margin or a padding other than zero also raises MayHaveMargin() or
  // MayHavePadding().
  void SetMarginTop(Length margin);
  void SetMarginRight(Length margin);
  void SetMarginBottom(Length margin);
  void SetMarginLeft(Length margin);
  void SetPageMarginSafety(EPageMarginSafety safety);
  void SetPaddingTop(Length padding);
  void SetPaddingRight(Length padding);
  void SetPaddingBottom(Length padding);
  void SetPaddingLeft(Length padding);

  void SetBackgroundLayers(FillLayers layers);
  void SetMaskLayers(FillLayers layers);
  // See FillLayers::Adjust().
  void AdjustBackgroundLayers();
  void AdjustMaskLayers();
  void ClearBackgroundImages();
  void SetMaskBoxImage(NinePieceImage image);
  void SetBorderImageSource(scoped_refptr<const StyleImage> image);
  void ResetBorderImageSource() { SetBorderImageSource(nullptr); }
  void SetMaskBoxImageSource(scoped_refptr<const StyleImage> image);
  void ResetMaskBoxImageSource() { SetMaskBoxImageSource(nullptr); }
  void SetClipPath(scoped_refptr<const CssValue> clip_path);
  void SetCursors(scoped_refptr<const CursorList> cursors);
  void SetPerspectiveOriginX(Length x);
  void ResetPerspectiveOriginX() { SetPerspectiveOriginX(Length::Percent(50)); }
  void SetPerspectiveOriginY(Length y);
  void ResetPerspectiveOriginY() { SetPerspectiveOriginY(Length::Percent(50)); }
  void SetTransformOriginX(Length x);
  void ResetTransformOriginX() { SetTransformOriginX(TransformOrigin().x); }
  void SetTransformOriginY(Length y);
  void ResetTransformOriginY() { SetTransformOriginY(TransformOrigin().y); }
  void SetTransformOriginZ(float z);
  void ResetTransformOriginZ() { SetTransformOriginZ(TransformOrigin().z); }

  void SetAnimations(scoped_refptr<const StyleAnimationData> animations);
  void SetTransitions(scoped_refptr<const StyleAnimationData> transitions);

  // Each also raises MaybeHasGapDecorations().
  void SetColumnRuleColor(GapDataList<StyleColor> colors);
  void SetColumnRuleStyle(GapDataList<EBorderStyle> styles);
  void SetColumnRuleWidth(GapDataList<int> widths);
  void SetRowRuleColor(GapDataList<StyleColor> colors);
  void SetRowRuleStyle(GapDataList<EBorderStyle> styles);
  void SetRowRuleWidth(GapDataList<int> widths);
  // The width of a rule that nothing sets.
  void SetInitialGapRuleWidth(int width);

  void SetOpacity(float opacity);
  void SetShapeImageThreshold(float threshold);
  void SetOrphans(int16_t orphans);
  void SetWidows(int16_t widows);
  void SetTabSize(TabSize tab_size);

  void SetVerticalAlign(EVerticalAlign vertical_align);
  void SetVerticalAlignLength(Length length);

  void SetZIndex(int z_index);
  void SetHasAutoZIndex();

  // Says whether it changes the zoom.
  bool SetEffectiveZoom(float zoom);

  // The orientation of the style's fonts, from the writing mode and
  // `text-orientation`, which FontBuilder gives them.
  fonts::FontOrientation ComputeFontOrientation() const;
  // Gives the font that orientation if it has another, after a change to the
  // writing mode or to `text-orientation` that came after FontBuilder.
  void UpdateFontOrientation();

  // Null where the property is invalid at computed-value time.
  void SetVariableData(std::u16string_view name,
                       scoped_refptr<const CssVariableData> data,
                       bool is_inherited_property);
  void SetVariableValue(std::u16string_view name,
                        scoped_refptr<const CssValue> value,
                        bool is_inherited_property);

 private:
  scoped_refptr<const ComputedStyle> base_style_;
  size_t rules_hash_ = 0;
};

}  // namespace mitto

#endif  // MITTO_STYLE_COMPUTED_STYLE_H_
