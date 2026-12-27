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
// Copyright (C) 2000 Lars Knoll (knoll@kde.org)
//           (C) 2000 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2006 Graham Dennis (graham.dennis@gmail.com)
// Copyright (C) 2003, 2006, 2007, 2009 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.h
// Upstream: third_party/blink/renderer/core/layout/layout_box_model_object.cc
// Upstream: third_party/blink/renderer/platform/transforms/translate_transform_operation.h

#include "mitto/layout/used_lengths.h"

#include <algorithm>
#include <utility>

#include "base/no_destructor.h"
#include "base/notreached.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_value_pair.h"
#include "mitto/css/style_property_shorthand.h"
#include "mitto/dom/svg_element.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/axis.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/grid/grid_area.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/layout_grid.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_box_model_object.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/list/layout_outside_list_marker.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/sticky_position.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/computed_value.h"
#include "mitto/style/computed_value_conversion.h"
#include "mitto/style/computed_value_paint.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/logical_property.h"
#include "mitto/style/style_grid_types.h"
#include "mitto/style/style_paint_types.h"
#include "mitto/style/transform_operations.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/transform.h"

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

// Blink's IsSVGObjectWithWidthAndHeight().
bool IsSVGObjectWithWidthAndHeight(const LayoutObject& object) {
  return object.IsSVGImage() || object.IsSVGForeignObject() ||
         (object.IsSVGShape() && IsSVGElementNamed(object.GetNode(), u"rect"));
}

// Whether the resolved `width` and `height` of the box are the used ones. Those
// of an inline box and of most in an `svg`, a <text>'s among them, are the
// computed ones.
bool HasUsedWidthAndHeight(const LayoutObject& object) {
  return object.IsSVGChild() ? IsSVGObjectWithWidthAndHeight(object)
                             : object.IsBox();
}

// The room in the box beside its border, padding and scrollbars.
PhysicalSize ContentSize(const LayoutBox& box) {
  PhysicalRect rect = box.PhysicalPaddingBoxRect();
  rect.Contract(box.PaddingOutsets());
  return rect.size;
}

// LayoutBox::ContainingBlockLogicalWidthForContent(), which goes by the block
// that holds the lines where an inline box contains the box.
LayoutUnit ContainingBlockInlineSize(const LayoutBoxModelObject& object) {
  if (const auto* const box = DynamicTo<LayoutBox>(object);
      box && box->HasOverrideContainingBlockContentLogicalWidth()) {
    return box->OverrideContainingBlockContentLogicalWidth();
  }
  const LayoutBox& container = *object.ContainingBlock();
  const PhysicalSize size = object.IsOutOfFlowPositioned()
                                ? container.PhysicalPaddingBoxRect().size
                                : ContentSize(container);
  return container.Style().IsHorizontalWritingMode() ? size.width : size.height;
}

// Whether the relative offset `property` goes by an area that the box had in
// its grid while it still had a margin or a padding. So it does in Chrome, but
// not where a script gave the box zeros in their place: Chrome puts these on
// top of the old style, and then goes on with the area of each layout.
bool GoesByFormerArea(const LayoutBox& box, CssPropertyId property) {
  const ComputedStyle& style = box.Style();
  const LayoutBox& container = *box.ContainingBlock();
  const bool is_horizontal =
      property == CssPropertyId::kLeft || property == CssPropertyId::kRight;
  return container.IsLayoutGrid() &&
         box.HasOverrideContainingBlockContentLogicalWidth() &&
         !style.MayHaveMargin() && !style.MayHavePadding() &&
         is_horizontal == container.Style().IsHorizontalWritingMode();
}

// LayoutBoxModelObject::ComputedPaddingOutsets().
PhysicalBoxStrut ComputedPadding(const LayoutBoxModelObject& object) {
  const ComputedStyle& style = object.Style();
  const LayoutUnit percentage_size =
      style.PaddingTop().HasPercent() || style.PaddingRight().HasPercent() ||
              style.PaddingBottom().HasPercent() ||
              style.PaddingLeft().HasPercent()
          ? ContainingBlockInlineSize(object)
          : LayoutUnit();
  return {MinimumValueForLength(style.PaddingTop(), percentage_size),
          MinimumValueForLength(style.PaddingRight(), percentage_size),
          MinimumValueForLength(style.PaddingBottom(), percentage_size),
          MinimumValueForLength(style.PaddingLeft(), percentage_size)};
}

// LayoutBoxModelObject::BorderPaddingBlockSize().
LayoutUnit BorderPaddingBlockSize(const LayoutInline& layout_inline) {
  const ComputedStyle& style = layout_inline.Style();
  const PhysicalBoxStrut padding = ComputedPadding(layout_inline);
  return ComputeBordersForInline(style).BlockSum() +
         (style.IsHorizontalWritingMode() ? padding.VerticalSum()
                                          : padding.HorizontalSum());
}

// LayoutBox::ContainingBlockLogicalHeightForRelPositioned().
LayoutUnit ContainerBlockSize(const LayoutBox& box) {
  const LayoutObject& container = *box.Container();
  if (const auto* const layout_inline = DynamicTo<LayoutInline>(container)) {
    // If the containing block is empty, return a height of 0.
    if (!layout_inline->HasInlineFragments()) {
      return LayoutUnit();
    }
    // All of its lines count, and not the block that holds them, which layout
    // goes by.
    const LayoutUnit block_size =
        ToLogicalSize(layout_inline->PhysicalLinesBoundingBox().size,
                      layout_inline->Style().GetWritingMode())
            .block_size;
    return (block_size - BorderPaddingBlockSize(*layout_inline))
        .ClampNegativeToZero();
  }
  const PhysicalSize size = ContentSize(To<LayoutBox>(container));
  return container.Style().IsHorizontalWritingMode() ? size.height : size.width;
}

// LayoutBox::MarginOutsets().
PhysicalBoxStrut Margins(const LayoutBox& box) {
  return box.PhysicalFragmentCount() ? box.GetPhysicalFragment(0)->Margins()
                                     : PhysicalBoxStrut();
}

// Whether layout gave the box a place. A column has one without a fragment of
// its own.
bool HasGeometry(const LayoutBox& box) {
  return box.PhysicalFragmentCount() || box.IsLayoutTableCol();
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
      if (!layout_object_.IsLayoutGrid()) {
        return false;
      }
      break;
    // Blink marks it as layout dependent, but its resolved value is the
    // computed one.
    case CssPropertyId::kTranslate:
      return false;
    // By the border box, whose size may not be Chrome's yet. Not every
    // transform goes by that.
    case CssPropertyId::kTransform:
    case CssPropertyId::kTransformOrigin:
    case CssPropertyId::kPerspectiveOrigin: {
      if (property_id == CssPropertyId::kTransform &&
          !std::ranges::any_of(style.Transform(),
                               &TransformOperation::DependsOnBoxSize)) {
        return false;
      }
      if (layout_object_.View()->HasStandInLayout()) {
        return true;
      }
      const auto* const box = DynamicTo<LayoutBox>(layout_object_);
      return box && !HasGeometry(*box);
    }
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
  if ((property_id == CssPropertyId::kWidth ||
       property_id == CssPropertyId::kHeight) &&
      !HasUsedWidthAndHeight(layout_object_)) {
    return false;
  }
  if (IsPositionOffset(property_id) &&
      ((layout_object_.IsRelPositioned() &&
        !NeedsContainerSize(style, property_id)) ||
       (layout_object_.IsStickyPositioned() &&
        IsOfAnySize(*PhysicalLength(style, property_id))))) {
    // It goes by the size of no box.
    return false;
  }
  if (layout_object_.View()->HasStandInLayout()) {
    return true;
  }
  if (IsPadding(property_id)) {
    // It goes by the containing block alone, which may have no layout yet in
    // Chrome either.
    return false;
  }
  if (box && !HasGeometry(*box)) {
    return true;
  }
  if (const auto* const marker =
          DynamicTo<LayoutOutsideListMarker>(layout_object_);
      marker && marker->HasStandInSize()) {
    return true;
  }
  if (box && box->IsRelPositioned() && IsPositionOffset(property_id) &&
      GoesByFormerArea(*box, property_id)) {
    return true;
  }
  return property_id != CssPropertyId::kWidth &&
         property_id != CssPropertyId::kHeight &&
         property_id != CssPropertyId::kGridTemplateColumns &&
         property_id != CssPropertyId::kGridTemplateRows &&
         !PhysicalLength(style, property_id);
}

scoped_refptr<const CssValue> BoxUsedLengths::TransformValueOf(
    CssPropertyId longhand,
    const ComputedStyle& style) const {
  using computed_value_conversion::PixelValue;
  using computed_value_conversion::SpaceSeparated;

  const auto* const layout_box = DynamicTo<LayoutBox>(layout_object_);
  const gfx::RectF reference_box = ReferenceBoxForTransform();
  switch (longhand) {
    case CssPropertyId::kTransform: {
      // ComputedStyleUtils::ResolvedTransform().
      if (!style.HasTransformOperations()) {
        return base::MakeRefCounted<CssIdentifierValue>(CssValueId::kNone);
      }
      gfx::Transform transform;
      ApplyTransform(style, transform, layout_box, reference_box,
                     ComputedStyle::kIncludeTransformOperations,
                     ComputedStyle::kExcludeTransformOrigin,
                     ComputedStyle::kExcludeMotionPath,
                     ComputedStyle::kExcludeIndependentTransformProperties);
      // FIXME: Need to print out individual functions
      // (https://bugs.webkit.org/show_bug.cgi?id=23924)
      return SpaceSeparated({MatrixValue(transform, style.EffectiveZoom(),
                                         /*force_matrix3d=*/false)});
    }
    case CssPropertyId::kTransformOrigin: {
      const TransformOrigin& origin = style.GetTransformOrigin();
      CssValueList::Values values = {
          PixelValue(FloatValueForLength(origin.x, reference_box.width()),
                     style),
          PixelValue(FloatValueForLength(origin.y, reference_box.height()),
                     style)};
      if (origin.z != 0) {
        values.push_back(PixelValue(origin.z, style));
      }
      return SpaceSeparated(std::move(values));
    }
    case CssPropertyId::kPerspectiveOrigin: {
      const PhysicalSize box_size =
          layout_box ? PhysicalBorderBoxRect(*layout_box).size : PhysicalSize();
      return base::MakeRefCounted<CssValuePair>(
          PixelValue(MinimumValueForLength(style.PerspectiveOrigin().X(),
                                           box_size.width)
                         .ToFloat(),
                     style),
          PixelValue(MinimumValueForLength(style.PerspectiveOrigin().Y(),
                                           box_size.height)
                         .ToFloat(),
                     style),
          CssValuePair::IdenticalValuesPolicy::kKeepIdenticalValues);
    }
    default:
      return nullptr;
  }
}

scoped_refptr<const CssValue> BoxUsedLengths::ComputedTransformList(
    const ComputedStyle& style) const {
  return computed_value_conversion::ComputedTransformList(
      style, ReferenceBoxForTransform().size());
}

gfx::RectF BoxUsedLengths::ReferenceBoxForTransform() const {
  if (layout_object_.IsSVGChild()) {
    return transform_helper::ComputeReferenceBox(layout_object_);
  }
  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  return box ? gfx::RectF(PhysicalBorderBoxRect(*box)) : gfx::RectF();
}

std::optional<float> BoxUsedLengths::LengthOf(CssPropertyId longhand) const {
  if (IsPositionOffset(longhand)) {
    return PositionOffset(longhand);
  }
  if ((longhand == CssPropertyId::kWidth ||
       longhand == CssPropertyId::kHeight) &&
      !HasUsedWidthAndHeight(layout_object_)) {
    return std::nullopt;
  }
  if (layout_object_.IsSVGChild() &&
      IsSVGObjectWithWidthAndHeight(layout_object_)) {
    // The CSS value producer will divide by EffectiveZoom, so the value
    // returned here must be in zoomed-pixel units.
    const gfx::SizeF size =
        gfx::ScaleSize(layout_object_.ObjectBoundingBox().size(),
                       layout_object_.Style().EffectiveZoom());
    if (longhand == CssPropertyId::kWidth) {
      return size.width();
    }
    if (longhand == CssPropertyId::kHeight) {
      return size.height();
    }
  }
  const auto* const box = DynamicTo<LayoutBox>(layout_object_);
  if (!box) {
    return std::nullopt;
  }
  const ComputedStyle& style = box->Style();
  // The padding goes by the containing block alone, whose size is 0 before its
  // first layout.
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
  if (!HasGeometry(*box)) {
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

std::optional<UsedGridTracks> BoxUsedLengths::GridTracksOf(
    CssPropertyId longhand) const {
  const auto* const grid = DynamicTo<LayoutGrid>(layout_object_);
  if (!grid || !grid->LayoutData()) {
    return std::nullopt;
  }
  const GridTrackSizingDirection direction =
      longhand == CssPropertyId::kGridTemplateColumns ? kForColumns : kForRows;
  return UsedGridTracks{
      .sizes = grid->TrackSizesForComputedStyle(direction),
      .explicit_start = grid->ExplicitGridStartForDirection(direction),
      .explicit_end = grid->ExplicitGridEndForDirection(direction),
      .auto_repeat_track_count = grid->AutoRepeatCountForDirection(direction),
      .is_subgrid =
          grid->HasCachedPlacementData() &&
          grid->CachedPlacementData().SubgridSpanSize(direction) != kNotFound};
}

std::optional<float> BoxUsedLengths::PositionOffset(
    CssPropertyId property) const {
  const ComputedStyle& style = layout_object_.Style();
  const Length* const offset = PhysicalLength(style, property);
  if (layout_object_.IsOutOfFlowPositioned()) {
    const auto& box = To<LayoutBox>(layout_object_);
    if (!box.PhysicalFragmentCount()) {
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
    const StickyPosition* const position =
        To<LayoutBoxModelObject>(layout_object_).GetStickyPosition();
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
