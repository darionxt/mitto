// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2005 Allan Sandfeld Jensen (kde@carewolf.com)
//           (C) 2005, 2006 Samuel Weinig (sam.weinig@gmail.com)
// Copyright (C) 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc.
//               All rights reserved.
// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
// Copyright (C) 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2010 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.h
// Upstream: third_party/blink/renderer/core/css/properties/computed_style_utils.cc
// Upstream: third_party/blink/renderer/core/css/properties/longhands/longhands_custom.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box.cc
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc

#include "mitto/layout/used_lengths.h"

#include <algorithm>

#include "base/no_destructor.h"
#include "base/notreached.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_property.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/sticky_position.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/logical_property.h"

namespace mitto {

namespace {

bool IsPositionOffset(CssPropertyId property) {
  return property == CssPropertyId::kTop || property == CssPropertyId::kRight ||
         property == CssPropertyId::kBottom || property == CssPropertyId::kLeft;
}

bool IsPadding(CssPropertyId property) {
  return property == CssPropertyId::kPaddingTop ||
         property == CssPropertyId::kPaddingRight ||
         property == CssPropertyId::kPaddingBottom ||
         property == CssPropertyId::kPaddingLeft;
}

// Whether the box or one around it is a float or a positioned box among the
// items of lines, which nothing lays out until lines exist. A fragment that it
// has is from an earlier layout. An atomic inline has none, as it was never
// laid out, and what is in it goes by its size of nothing, as in Chrome before
// a layout.
bool BelongsToLines(const LayoutObject& object) {
  for (const LayoutObject* box = &object; box; box = box->Parent()) {
    if (!box->IsFloatingOrOutOfFlowPositioned()) {
      continue;
    }
    LayoutObject* parent = box->Parent();
    while (parent && parent->IsLayoutInline()) {
      parent = parent->Parent();
    }
    auto* const block = DynamicTo<LayoutBlockFlow>(parent);
    if (block && block->ChildrenInline() &&
        !InlineNode(block).IsBlockLevel()) {
      return true;
    }
  }
  return false;
}

// Whether the size of the box's containing block is of an older layout.
bool HasStaleContainingBlock(const LayoutBox& box) {
  const LayoutBox* const container = box.ContainingBlock();
  return container && BelongsToLines(*container);
}

// Whether a relative inset of `box` along the axis of `property` resolves
// against the size of a box of an older layout.
bool HasStaleInsetContainer(const LayoutBox& box, CssPropertyId property) {
  const bool is_horizontal =
      property == CssPropertyId::kLeft || property == CssPropertyId::kRight;
  const LayoutObject* const container =
      is_horizontal == box.ContainingBlock()->Style().IsHorizontalWritingMode()
          ? box.ContainingBlock()
          : box.Container();
  return container && BelongsToLines(*container);
}

// Whether a sticky inset of `box` along the axis of `property` goes by the size
// of a scroll container of an older layout.
bool HasStaleScrollContainer(const LayoutBox& box, CssPropertyId property) {
  const LayoutBox* const container = StickyScrollContainer(
      box,
      property == CssPropertyId::kLeft || property == CssPropertyId::kRight
          ? PhysicalAxis::kHorizontal
          : PhysicalAxis::kVertical);
  return container &&
         (!container->PhysicalFragmentCount() || BelongsToLines(*container));
}

// Whether a relative inset of `style` needs the size of its containing block:
// where it, or the opposite one when it is auto, has a percentage.
bool NeedsContainerSize(const ComputedStyle& style, CssPropertyId property) {
  const Length* offset = nullptr;
  const Length* opposite = nullptr;
  switch (property) {
    case CssPropertyId::kLeft:
      offset = &style.Left();
      opposite = &style.Right();
      break;
    case CssPropertyId::kRight:
      offset = &style.Right();
      opposite = &style.Left();
      break;
    case CssPropertyId::kTop:
      offset = &style.Top();
      opposite = &style.Bottom();
      break;
    case CssPropertyId::kBottom:
      offset = &style.Bottom();
      opposite = &style.Top();
      break;
    default:
      NOTREACHED();
  }
  const auto by_size = [](const Length& length) {
    return length.IsPercent() || length.IsCalculated();
  };
  return by_size(*offset) || (offset->IsAuto() && by_size(*opposite));
}

// The room in the box beside its border, padding and scrollbars.
PhysicalSize ContentSize(const LayoutBox& box) {
  PhysicalRect rect = box.PhysicalPaddingBoxRect();
  if (box.PhysicalFragmentCount()) {
    rect.Contract(box.GetPhysicalFragment(0)->Padding());
  }
  return rect.size;
}

// LayoutBox::ContainingBlockLogicalWidthForContent().
LayoutUnit ContainingBlockInlineSize(const LayoutBox& box) {
  const LayoutBox& container = *box.ContainingBlock();
  const PhysicalSize size = box.IsOutOfFlowPositioned()
                                ? container.PhysicalPaddingBoxRect().size
                                : ContentSize(container);
  return container.Style().IsHorizontalWritingMode() ? size.width : size.height;
}

// LayoutBox::ContainingBlockLogicalHeightForRelPositioned().
LayoutUnit ContainerBlockSize(const LayoutBox& box) {
  const auto* const container = DynamicTo<LayoutBox>(box.Container());
  if (!container) {
    // The lines of an inline box, which there are none of yet.
    return LayoutUnit();
  }
  const PhysicalSize size = ContentSize(*container);
  return container->Style().IsHorizontalWritingMode() ? size.height
                                                      : size.width;
}

// LayoutBoxModelObject::ComputedPaddingOutsets().
PhysicalBoxStrut ComputedPadding(const LayoutBox& box) {
  const ComputedStyle& style = box.Style();
  const LayoutUnit percentage_size =
      style.PaddingTop().HasPercent() || style.PaddingRight().HasPercent() ||
              style.PaddingBottom().HasPercent() ||
              style.PaddingLeft().HasPercent()
          ? ContainingBlockInlineSize(box)
          : LayoutUnit();
  return {MinimumValueForLength(style.PaddingTop(), percentage_size),
          MinimumValueForLength(style.PaddingRight(), percentage_size),
          MinimumValueForLength(style.PaddingBottom(), percentage_size),
          MinimumValueForLength(style.PaddingLeft(), percentage_size)};
}

// LayoutBox::MarginOutsets().
PhysicalBoxStrut Margins(const LayoutBox& box) {
  return box.PhysicalFragmentCount() ? box.GetPhysicalFragment(0)->Margins()
                                     : PhysicalBoxStrut();
}

// ComputedStyleUtils::UsedBoxSize().
PhysicalSize UsedBoxSize(const LayoutBox& box) {
  if (box.Style().BoxSizing() == EBoxSizing::kBorderBox) {
    return box.StitchedSize();
  }
  // For "content-box", use the "computed" padding, instead of the "used".
  // This is important for a <table> with collapsed borders to round-trip.
  const PhysicalSize size = box.PhysicalPaddingBoxRect().size;
  const PhysicalBoxStrut padding = ComputedPadding(box);
  return PhysicalSize(size.width - padding.HorizontalSum(),
                      size.height - padding.VerticalSum());
}

// The offset, margin or padding of one side, or null for another property.
const Length* PhysicalLength(const ComputedStyle& style,
                             CssPropertyId property) {
  switch (property) {
    case CssPropertyId::kTop:
      return &style.Top();
    case CssPropertyId::kRight:
      return &style.Right();
    case CssPropertyId::kBottom:
      return &style.Bottom();
    case CssPropertyId::kLeft:
      return &style.Left();
    case CssPropertyId::kMarginTop:
      return &style.MarginTop();
    case CssPropertyId::kMarginRight:
      return &style.MarginRight();
    case CssPropertyId::kMarginBottom:
      return &style.MarginBottom();
    case CssPropertyId::kMarginLeft:
      return &style.MarginLeft();
    case CssPropertyId::kPaddingTop:
      return &style.PaddingTop();
    case CssPropertyId::kPaddingRight:
      return &style.PaddingRight();
    case CssPropertyId::kPaddingBottom:
      return &style.PaddingBottom();
    case CssPropertyId::kPaddingLeft:
      return &style.PaddingLeft();
    default:
      return nullptr;
  }
}

// The inset that the offset `property` says.
LayoutUnit SideOf(const PhysicalBoxStrut& insets, CssPropertyId property) {
  switch (property) {
    case CssPropertyId::kTop:
      return insets.top;
    case CssPropertyId::kRight:
      return insets.right;
    case CssPropertyId::kBottom:
      return insets.bottom;
    case CssPropertyId::kLeft:
      return insets.left;
    default:
      NOTREACHED();
  }
}

std::optional<LayoutUnit> InsetOf(const StickyPosition& position,
                                  CssPropertyId property) {
  switch (property) {
    case CssPropertyId::kTop:
      return position.AxisData(PhysicalAxis::kVertical).min_inset;
    case CssPropertyId::kRight:
      return position.AxisData(PhysicalAxis::kHorizontal).max_inset;
    case CssPropertyId::kBottom:
      return position.AxisData(PhysicalAxis::kVertical).max_inset;
    case CssPropertyId::kLeft:
      return position.AxisData(PhysicalAxis::kHorizontal).min_inset;
    default:
      NOTREACHED();
  }
}

// Whether `length` comes to the same at any size: zero percent, or a sum of
// pixels and zero percent.
bool IsOfAnySize(const Length& length) {
  if (length.IsPercent()) {
    return length.IsZero();
  }
  return length.IsCalculated() &&
         !length.GetCalculationValue().IsExpression() &&
         !length.GetPixelsAndPercent().percent;
}

// Whether the sticky inset of `box` at `property` goes by the size of a scroll
// container of an older layout.
bool HasStaleStickyInset(const LayoutBox& box, CssPropertyId property) {
  return !IsOfAnySize(*PhysicalLength(box.Style(), property)) &&
         HasStaleScrollContainer(box, property);
}

// A fixed length is the same as computed and as used.
std::optional<float> UnlessFixed(const Length& length, LayoutUnit used) {
  if (length.IsFixed()) {
    return std::nullopt;
  }
  return used.ToFloat();
}

}  // namespace

bool BoxUsedLengths::IsKnownGap(CssPropertyId property_id) const {
  const CssProperty& property = CssProperty::Get(property_id);
  // Chrome lays nothing out for these two, but for their longhands.
  if (!property.Has(CssProperty::kLayoutDependent) &&
      property_id != CssPropertyId::kPaddingInline &&
      property_id != CssPropertyId::kPaddingBlock) {
    return false;
  }
  const ComputedStyle& style = layout_object_.Style();
  if (property.IsLogical()) {
    return IsKnownGap(
        ResolveSurrogate(property, style.GetWritingMode(), style.Direction()));
  }
  if (property.IsShorthand()) {
    static const base::NoDestructor<bindings::RuntimeFeatureSet> features(
        bindings::RuntimeFeatureSet::Stable());
    return std::ranges::any_of(
        ShorthandForProperty(property_id, *features).longhands,
        [this](CssPropertyId longhand) { return IsKnownGap(longhand); });
  }

  switch (property_id) {
    case CssPropertyId::kGridTemplateColumns:
    case CssPropertyId::kGridTemplateRows:
      return layout_object_.IsLayoutGrid();
    case CssPropertyId::kTop:
    case CssPropertyId::kRight:
    case CssPropertyId::kBottom:
    case CssPropertyId::kLeft:
      if (!layout_object_.IsPositioned()) {
        return false;
      }
      break;
    default:
      break;
  }
  if (const Length* const length = PhysicalLength(style, property_id);
      length && length->IsFixed()) {
    return false;
  }
  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  if (!box && (property_id == CssPropertyId::kWidth ||
               property_id == CssPropertyId::kHeight)) {
    // That of an inline box is the computed one, in Chrome too.
    return false;
  }
  if (IsPositionOffset(property_id) && layout_object_.IsRelPositioned() &&
      !NeedsContainerSize(style, property_id)) {
    // It needs no layout.
    return false;
  }
  if (IsPositionOffset(property_id) && layout_object_.IsStickyPositioned() &&
      box && HasStaleScrollContainer(*box, property_id) &&
      IsOfAnySize(*PhysicalLength(style, property_id))) {
    // PositionOffset() gives it from the style.
    return false;
  }
  if (layout_object_.View()->HasStandInLayout()) {
    return true;
  }
  if (IsPadding(property_id)) {
    // It goes by the containing block alone, which may have no layout yet in
    // Chrome either, but not one of an older layout.
    return box && HasStaleContainingBlock(*box);
  }
  if (IsPositionOffset(property_id) && layout_object_.IsRelPositioned()) {
    // It goes by the size of a containing block at most, which may be of an
    // older layout.
    return box && (!box->PhysicalFragmentCount() ||
                   HasStaleInsetContainer(*box, property_id));
  }
  if (IsPositionOffset(property_id) && layout_object_.IsStickyPositioned() &&
      box) {
    // It goes by the size of a scroll container, which may be of an older
    // layout.
    return !box->PhysicalFragmentCount() ||
           HasStaleStickyInset(*box, property_id);
  }
  if (box && (!box->PhysicalFragmentCount() || BelongsToLines(*box))) {
    return true;
  }
  if (IsPositionOffset(property_id)) {
    // An inline box has a place only in lines.
    return layout_object_.IsStickyPositioned() && !box;
  }
  return property_id != CssPropertyId::kWidth &&
         property_id != CssPropertyId::kHeight &&
         !PhysicalLength(style, property_id);
}

std::optional<float> BoxUsedLengths::LengthOf(CssPropertyId longhand) const {
  if (IsPositionOffset(longhand)) {
    return PositionOffset(longhand);
  }
  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  if (!box) {
    return std::nullopt;
  }
  const ComputedStyle& style = box->Style();
  // The padding goes by the containing block alone, whose size is 0 before its
  // first layout, and of an older layout where it belongs to lines.
  if (IsPadding(longhand) && HasStaleContainingBlock(*box)) {
    return std::nullopt;
  }
  switch (longhand) {
    case CssPropertyId::kPaddingTop:
      return UnlessFixed(style.PaddingTop(), ComputedPadding(*box).top);
    case CssPropertyId::kPaddingRight:
      return UnlessFixed(style.PaddingRight(), ComputedPadding(*box).right);
    case CssPropertyId::kPaddingBottom:
      return UnlessFixed(style.PaddingBottom(), ComputedPadding(*box).bottom);
    case CssPropertyId::kPaddingLeft:
      return UnlessFixed(style.PaddingLeft(), ComputedPadding(*box).left);
    default:
      break;
  }
  if (!box->PhysicalFragmentCount() || BelongsToLines(*box)) {
    return std::nullopt;
  }
  switch (longhand) {
    case CssPropertyId::kWidth:
      return UsedBoxSize(*box).width.ToFloat();
    case CssPropertyId::kHeight:
      return UsedBoxSize(*box).height.ToFloat();
    case CssPropertyId::kMarginTop:
      return UnlessFixed(style.MarginTop(), Margins(*box).top);
    case CssPropertyId::kMarginRight:
      return UnlessFixed(style.MarginRight(), Margins(*box).right);
    case CssPropertyId::kMarginBottom:
      return UnlessFixed(style.MarginBottom(), Margins(*box).bottom);
    case CssPropertyId::kMarginLeft:
      return UnlessFixed(style.MarginLeft(), Margins(*box).left);
    default:
      return std::nullopt;
  }
}

std::optional<float> BoxUsedLengths::PositionOffset(
    CssPropertyId property) const {
  const ComputedStyle& style = layout_object_.Style();
  const Length* const offset = PhysicalLength(style, property);
  if (layout_object_.IsOutOfFlowPositioned()) {
    const auto& box = To<LayoutBox>(layout_object_);
    if (!box.PhysicalFragmentCount() || BelongsToLines(box)) {
      return std::nullopt;
    }
    const PhysicalBoxStrut insets =
        box.GetLayoutResult(0)
            ->OutOfFlowInsetsForGetComputedStyle()
            .ConvertToPhysical(
                box.ContainingBlock()->Style().GetWritingDirection());
    return UnlessFixed(*offset, SideOf(insets, property));
  }
  if (layout_object_.IsStickyPositioned()) {
    const auto* const box = DynamicTo<LayoutBox>(layout_object_);
    if (box && HasStaleScrollContainer(*box, property)) {
      // What an older layout left is of no use, but an inset of no size needs
      // none.
      if (!IsOfAnySize(*offset)) {
        return std::nullopt;
      }
      return MinimumValueForLength(*offset, LayoutUnit()).ToFloat();
    }
    const StickyPosition* const position =
        box ? box->GetStickyPosition() : nullptr;
    const std::optional<LayoutUnit> inset =
        position ? InsetOf(*position, property) : std::nullopt;
    return inset ? UnlessFixed(*offset, *inset) : std::nullopt;
  }
  if (!layout_object_.IsRelPositioned()) {
    return std::nullopt;
  }
  const Length* opposite = nullptr;
  bool is_horizontal = false;
  switch (property) {
    case CssPropertyId::kLeft:
      opposite = &style.Right();
      is_horizontal = true;
      break;
    case CssPropertyId::kRight:
      opposite = &style.Left();
      is_horizontal = true;
      break;
    case CssPropertyId::kTop:
      opposite = &style.Bottom();
      break;
    case CssPropertyId::kBottom:
      opposite = &style.Top();
      break;
    default:
      NOTREACHED();
  }

  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  if (box && NeedsContainerSize(style, property) &&
      HasStaleInsetContainer(*box, property)) {
    return std::nullopt;
  }
  const auto containing_block_size = [box, is_horizontal] {
    return is_horizontal ==
                   box->ContainingBlock()->Style().IsHorizontalWritingMode()
               ? ContainingBlockInlineSize(*box)
               : ContainerBlockSize(*box);
  };
  if ((offset->IsPercent() || offset->IsCalculated()) && box) {
    return ValueForLength(*offset, containing_block_size()).ToFloat();
  }
  if (!offset->IsAuto()) {
    return std::nullopt;
  }
  // If e.g. left is auto and right is not auto, then left's computed value is
  // negative right. So we get the opposite length unit and see if it is auto.
  if (opposite->IsAuto()) {
    return 0;
  }
  if (opposite->IsPercent() || opposite->IsCalculated()) {
    if (!box) {
      return std::nullopt;
    }
    return -FloatValueForLength(*opposite, containing_block_size().ToFloat());
  }
  return -opposite->Pixels();
}

}  // namespace mitto
