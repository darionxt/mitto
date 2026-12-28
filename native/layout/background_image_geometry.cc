// Copyright 2014 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/background_image_geometry.h"

#include <algorithm>

#include "base/check.h"
#include "mitto/css/color.h"
#include "mitto/css/css_value_id.h"
#include "mitto/geometry/contoured_rect.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/contoured_border_geometry.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

// OffsetInStitchedFragments().
PhysicalOffset OffsetInStitchedFragments(const PhysicalBoxFragment& fragment,
                                         const PhysicalSize& stitched_size) {
  const WritingDirectionMode writing_direction =
      fragment.Style().GetWritingDirection();
  LayoutUnit fragment_block_offset;
  const auto& box = To<LayoutBox>(*fragment.GetLayoutObject());
  const PhysicalBoxFragment& first_fragment = *box.GetPhysicalFragment(0);
  if (!first_fragment.GetBreakToken() ||
      !first_fragment.GetBreakToken()->IsRepeated()) {
    if (const BlockBreakToken* const previous_break_token =
            FindPreviousBreakToken(fragment)) {
      fragment_block_offset = previous_break_token->ConsumedBlockSize();
    }
  }
  const WritingModeConverter converter(writing_direction, stitched_size);
  return converter.ToPhysical(
      LogicalOffset(LayoutUnit(), fragment_block_offset), fragment.Size());
}

// BorderEdge::ObscuresBackground(), of a side that the box has.
bool ObscuresBackground(const ComputedStyle& style,
                        const StyleColor& color,
                        EBorderStyle border_style,
                        int width) {
  if (!style.ResolvedColor(color).IsOpaque() ||
      border_style == EBorderStyle::kHidden) {
    return false;
  }
  // BorderEdge::EffectiveStyle(): a double border needs 3 pixels.
  return border_style != EBorderStyle::kDotted &&
         border_style != EBorderStyle::kDashed &&
         (border_style != EBorderStyle::kDouble || width < 3);
}

// Return the amount of space to leave between image tiles for the
// background-repeat: space property.
LayoutUnit GetSpaceBetweenImageTiles(LayoutUnit area_size,
                                     LayoutUnit tile_size) {
  const int number_of_tiles = (area_size / tile_size).ToInt();
  LayoutUnit space(-1);
  if (number_of_tiles > 1) {
    // Spec doesn't specify rounding, so use the same method as for
    // background-repeat: round.
    space = (area_size - number_of_tiles * tile_size) / (number_of_tiles - 1);
  }
  return space;
}

LayoutUnit ComputeRoundedTileSize(LayoutUnit area_size, LayoutUnit tile_size) {
  const int nr_tiles = std::max(1, (area_size / tile_size).Round());
  return area_size / nr_tiles;
}

LayoutUnit ResolveClampedWidthForRatio(LayoutUnit height,
                                       const PhysicalSize& natural_ratio) {
  const LayoutUnit resolved_width = ResolveWidthForRatio(height, natural_ratio);
  if (natural_ratio.width >= 1 && resolved_width < 1) {
    return LayoutUnit(1);
  }
  return resolved_width;
}

LayoutUnit ResolveClampedHeightForRatio(LayoutUnit width,
                                        const PhysicalSize& natural_ratio) {
  const LayoutUnit resolved_height =
      ResolveHeightForRatio(width, natural_ratio);
  if (natural_ratio.height >= 1 && resolved_height < 1) {
    return LayoutUnit(1);
  }
  return resolved_height;
}

// ResolveXPosition() and ResolveYPosition().
LayoutUnit ResolvePosition(const FillLayer::Position& position,
                           LayoutUnit available_size,
                           LayoutUnit offset) {
  const LayoutUnit edge_relative_position =
      MinimumValueForLength(position.offset, available_size);
  // Convert from edge-relative form to absolute.
  const LayoutUnit absolute_position =
      position.is_from_far_edge ? available_size - edge_relative_position
                                : edge_relative_position;
  return absolute_position - offset;
}

}  // namespace

BoxBackgroundPaintContext::BoxBackgroundPaintContext(
    const PhysicalBoxFragment& fragment,
    const PhysicalRect& paint_rect)
    : style_(fragment.Style()),
      paint_rect_(paint_rect),
      borders_(fragment.Borders()),
      padding_(fragment.Padding()) {
  if (fragment.IsInlineBox() || fragment.IsOnlyForNode()) {
    return;
  }
  // The element is block-fragmented. We need to calculate the correct
  // background offset within an imaginary box where all the fragments have
  // been stitched together.
  stitched_size_ = To<LayoutBox>(*fragment.GetLayoutObject()).StitchedSize();
  // Set the start offset into the background image if box decorations are
  // sliced (default), so that one fragment will resume where the previous one
  // left off. Otherwise (if they are to be cloned, the offset will remain the
  // same for every fragment).
  if (Style().BoxDecorationBreak() == EBoxDecorationBreak::kSlice) {
    offset_in_stitched_box_ =
        OffsetInStitchedFragments(fragment, *stitched_size_);
  }
}

BoxBackgroundPaintContext::BoxBackgroundPaintContext(
    const LayoutBox& root_box,
    const PhysicalRect& paint_rect)
    : style_(root_box.Style()),
      paint_rect_(paint_rect),
      borders_(root_box.BorderOutsets()),
      padding_(root_box.PaddingOutsets()),
      stitched_size_(root_box.StitchedSize()),
      offset_in_stitched_box_(paint_rect.offset) {}

bool BoxBackgroundPaintContext::ShouldUseFixedAttachment(
    const FillLayer& fill_layer) const {
  return fixed_positioning_area_ && fill_layer.image &&
         fill_layer.attachment == CssValueId::kFixed;
}

PhysicalRect BoxBackgroundPaintContext::PositioningArea(
    const FillLayer& fill_layer) const {
  if (ShouldUseFixedAttachment(fill_layer)) {
    return *fixed_positioning_area_;
  }
  return stitched_size_ ? PhysicalRect(PhysicalOffset(), *stitched_size_)
                        : paint_rect_;
}

PhysicalOffset BoxBackgroundPaintContext::OffsetInBackground(
    const FillLayer& fill_layer) const {
  return ShouldUseFixedAttachment(fill_layer) ? PhysicalOffset()
                                              : offset_in_stitched_box_;
}

PhysicalBoxStrut BoxBackgroundPaintContext::InnerBorderOutsets(
    const PhysicalRect& dest_rect,
    const PhysicalRect& positioning_area) const {
  const gfx::RectF inner_border_rect =
      PixelSnappedContouredInnerBorder(Style(), positioning_area).Rect();
  return PhysicalBoxStrut(
      LayoutUnit(inner_border_rect.y()) - dest_rect.Y(),
      dest_rect.Right() - LayoutUnit(inner_border_rect.right()),
      dest_rect.Bottom() - LayoutUnit(inner_border_rect.bottom()),
      LayoutUnit(inner_border_rect.x()) - dest_rect.X());
}

BoxBackgroundPaintContext::SnappedAndUnsnappedOutsets
BoxBackgroundPaintContext::ObscuredBorderOutsets(
    const PhysicalRect& dest_rect,
    const PhysicalRect& positioning_area) const {
  const ComputedStyle& style = Style();
  const PhysicalBoxStrut inner =
      InnerBorderOutsets(dest_rect, positioning_area);
  SnappedAndUnsnappedOutsets adjust;
  if (ObscuresBackground(style, style.BorderTopColor(), style.BorderTopStyle(),
                         style.BorderTopWidth())) {
    adjust.snapped.top = inner.top;
    adjust.unsnapped.top = borders_.top;
  }
  if (ObscuresBackground(style, style.BorderRightColor(),
                         style.BorderRightStyle(), style.BorderRightWidth())) {
    adjust.snapped.right = inner.right;
    adjust.unsnapped.right = borders_.right;
  }
  if (ObscuresBackground(style, style.BorderBottomColor(),
                         style.BorderBottomStyle(),
                         style.BorderBottomWidth())) {
    adjust.snapped.bottom = inner.bottom;
    adjust.unsnapped.bottom = borders_.bottom;
  }
  if (ObscuresBackground(style, style.BorderLeftColor(),
                         style.BorderLeftStyle(), style.BorderLeftWidth())) {
    adjust.snapped.left = inner.left;
    adjust.unsnapped.left = borders_.left;
  }
  return adjust;
}

bool BoxBackgroundPaintContext::DisallowBorderDerivedAdjustment() const {
  return stitched_size_ || Style().BorderImageSource() ||
         Style().BorderCollapse() == EBorderCollapse::kCollapse;
}

BackgroundImageGeometry::BackgroundImageGeometry(
    const FillLayer& fill_layer,
    const BoxBackgroundPaintContext& paint_context,
    const NaturalSizingInfo& sizing_info) {
  // Unsnapped positioning area is used to derive quantities
  // that reference source image maps and define non-integer values, such
  // as phase and position.
  PhysicalRect unsnapped_positioning_area =
      paint_context.PositioningArea(fill_layer);
  // Snapped positioning area is used for sizing images based on the
  // background area (like cover and contain), and for setting the repeat
  // spacing.
  PhysicalRect snapped_positioning_area = unsnapped_positioning_area;
  // Additional offset from the corner of the positioning box.
  PhysicalOffset unsnapped_box_offset;
  PhysicalOffset snapped_box_offset;

  const PhysicalRect& paint_rect = paint_context.PaintRect();
  if (paint_context.ShouldUseFixedAttachment(fill_layer)) {
    unsnapped_dest_rect_ = snapped_dest_rect_ = unsnapped_positioning_area;
  } else {
    // AdjustPositioningArea().
    unsnapped_dest_rect_ = paint_rect;
    const SnappedAndUnsnappedOutsets dest_adjust = ComputeDestRectAdjustments(
        fill_layer, paint_context, unsnapped_positioning_area);
    const SnappedAndUnsnappedOutsets box_outset =
        ComputePositioningAreaAdjustments(fill_layer, paint_context,
                                          unsnapped_positioning_area);

    // Offset of the positioning area from the corner of the positioning box.
    unsnapped_box_offset =
        box_outset.unsnapped.Offset() - dest_adjust.unsnapped.Offset();
    snapped_box_offset =
        box_outset.snapped.Offset() - dest_adjust.snapped.Offset();

    // Apply the adjustments.
    snapped_dest_rect_ = unsnapped_dest_rect_;
    snapped_dest_rect_.Contract(dest_adjust.snapped);
    snapped_dest_rect_ = PhysicalRect(ToPixelSnappedRect(snapped_dest_rect_));
    snapped_dest_rect_.size.ClampNegativeToZero();
    unsnapped_dest_rect_.Contract(dest_adjust.unsnapped);
    unsnapped_dest_rect_.size.ClampNegativeToZero();
    snapped_positioning_area.Contract(box_outset.snapped);
    snapped_positioning_area =
        PhysicalRect(ToPixelSnappedRect(snapped_positioning_area));
    snapped_positioning_area.size.ClampNegativeToZero();
    unsnapped_positioning_area.Contract(box_outset.unsnapped);
    unsnapped_positioning_area.size.ClampNegativeToZero();
  }

  CalculateFillTileSize(fill_layer, sizing_info,
                        unsnapped_positioning_area.size,
                        snapped_positioning_area.size);
  CalculateRepeatAndPosition(
      fill_layer, paint_context.OffsetInBackground(fill_layer),
      unsnapped_positioning_area.size, snapped_positioning_area.size,
      unsnapped_box_offset, snapped_box_offset);

  // Clip the final output rect to the paint rect.
  snapped_dest_rect_.Intersect(paint_rect);
  // Re-snap the dest rect as we may have adjusted it with unsnapped values.
  snapped_dest_rect_ = PhysicalRect(ToPixelSnappedRect(snapped_dest_rect_));
}

void BackgroundImageGeometry::SetNoRepeatX(LayoutUnit x_offset,
                                           LayoutUnit snapped_x_offset) {
  if (x_offset > 0) {
    // Move the dest rect if the offset is positive. The image "stays" where
    // it is over the dest rect, so this effectively modifies the phase.
    unsnapped_dest_rect_.Move(PhysicalOffset(x_offset, LayoutUnit()));
    snapped_dest_rect_.SetX(LayoutUnit(unsnapped_dest_rect_.X().Round()));

    // Make the dest as wide as a tile, which will reduce the dest
    // rect if the tile is too small to fill the paint_rect. If not,
    // the dest rect will be clipped when intersected with the paint
    // rect.
    unsnapped_dest_rect_.SetWidth(tile_size_.width);
    snapped_dest_rect_.SetWidth(tile_size_.width);
  } else {
    // Reduce the width of the dest rect to draw only the portion of the
    // tile that remains visible after offsetting the image.
    unsnapped_dest_rect_.SetWidth(tile_size_.width + x_offset);
    snapped_dest_rect_.SetWidth(tile_size_.width + snapped_x_offset);
  }
}

void BackgroundImageGeometry::SetNoRepeatY(LayoutUnit y_offset,
                                           LayoutUnit snapped_y_offset) {
  if (y_offset > 0) {
    unsnapped_dest_rect_.Move(PhysicalOffset(LayoutUnit(), y_offset));
    snapped_dest_rect_.SetY(LayoutUnit(unsnapped_dest_rect_.Y().Round()));
    unsnapped_dest_rect_.SetHeight(tile_size_.height);
    snapped_dest_rect_.SetHeight(tile_size_.height);
  } else {
    unsnapped_dest_rect_.SetHeight(tile_size_.height + y_offset);
    snapped_dest_rect_.SetHeight(tile_size_.height + snapped_y_offset);
  }
}

BoxBackgroundPaintContext::SnappedAndUnsnappedOutsets
BackgroundImageGeometry::ComputeDestRectAdjustments(
    const FillLayer& fill_layer,
    const BoxBackgroundPaintContext& paint_context,
    const PhysicalRect& unsnapped_positioning_area) const {
  const bool disallow_border_derived_adjustment =
      paint_context.DisallowBorderDerivedAdjustment();
  SnappedAndUnsnappedOutsets dest_adjust;
  switch (fill_layer.clip) {
    case CssValueId::kContentBox:
      // If the PaddingOutsets are zero then this is equivalent to
      // kPadding and we should apply the snapping logic.
      dest_adjust.unsnapped = paint_context.PaddingOutsets();
      if (!dest_adjust.unsnapped.IsZero()) {
        dest_adjust.unsnapped += paint_context.BorderOutsets();
        // We're not trying to match a border position, so don't snap.
        dest_adjust.snapped = dest_adjust.unsnapped;
        break;
      }
      [[fallthrough]];
    case CssValueId::kPaddingBox:
      dest_adjust.unsnapped = paint_context.BorderOutsets();
      if (disallow_border_derived_adjustment) {
        // Nothing to drive snapping behavior, so don't snap.
        dest_adjust.snapped = dest_adjust.unsnapped;
      } else {
        // Force the snapped dest rect to match the inner border to
        // avoid gaps between the background and border.
        dest_adjust.snapped = paint_context.InnerBorderOutsets(
            unsnapped_dest_rect_, unsnapped_positioning_area);
      }
      break;
    case CssValueId::kBorderBox:
      if (!disallow_border_derived_adjustment) {
        // The dest rects can be adjusted. The snapped dest rect is forced
        // to match the inner border to avoid gaps between the background and
        // border, while the unsnapped dest moves according to the
        // border box outsets.
        dest_adjust = paint_context.ObscuredBorderOutsets(
            unsnapped_dest_rect_, unsnapped_positioning_area);
      }
      break;
    default:
      // Of text and of the border area, which leave all of the border box.
      break;
  }
  return dest_adjust;
}

BoxBackgroundPaintContext::SnappedAndUnsnappedOutsets
BackgroundImageGeometry::ComputePositioningAreaAdjustments(
    const FillLayer& fill_layer,
    const BoxBackgroundPaintContext& paint_context,
    const PhysicalRect& unsnapped_positioning_area) const {
  SnappedAndUnsnappedOutsets box_outset;
  switch (fill_layer.origin) {
    case CssValueId::kContentBox:
      box_outset.unsnapped = paint_context.PaddingOutsets();
      if (!box_outset.unsnapped.IsZero()) {
        box_outset.unsnapped += paint_context.BorderOutsets();
        // We're not trying to match a border position, so don't snap.
        box_outset.snapped = box_outset.unsnapped;
        break;
      }
      [[fallthrough]];
    case CssValueId::kPaddingBox:
      box_outset.unsnapped = paint_context.BorderOutsets();
      if (paint_context.DisallowBorderDerivedAdjustment()) {
        box_outset.snapped = box_outset.unsnapped;
      } else {
        // Force the snapped positioning area to fill to the borders.
        box_outset.snapped = paint_context.InnerBorderOutsets(
            unsnapped_positioning_area, unsnapped_positioning_area);
      }
      break;
    default:
      // The border box: all adjustments remain 0.
      break;
  }
  return box_outset;
}

void BackgroundImageGeometry::CalculateFillTileSize(
    const FillLayer& fill_layer,
    const NaturalSizingInfo& sizing_info,
    const PhysicalSize& unsnapped_positioning_area,
    const PhysicalSize& snapped_positioning_area) {
  const PhysicalSize image_aspect_ratio =
      PhysicalSize::FromSizeFFloor(sizing_info.aspect_ratio);
  // Tile size is snapped for images without intrinsic dimensions (typically
  // generated content) and unsnapped for content that has intrinsic
  // dimensions. Once we choose here we stop tracking whether the tile size is
  // snapped or unsnapped.
  const bool has_intrinsic_size = sizing_info.has_width ||
                                  sizing_info.has_height ||
                                  !sizing_info.aspect_ratio.IsEmpty();
  const PhysicalSize positioning_area_size = has_intrinsic_size
                                                 ? unsnapped_positioning_area
                                                 : snapped_positioning_area;

  if (fill_layer.size.keyword == CssValueId::kContain ||
      fill_layer.size.keyword == CssValueId::kCover) {
    // Always use the snapped positioning area size for this computation,
    // so that we resize the image to completely fill the actual painted
    // area.
    tile_size_ = snapped_positioning_area;
    if (image_aspect_ratio.IsEmpty()) {
      return;
    }
    // Force the dimension that determines the size to exactly match the
    // positioning_area_size in that dimension.
    const bool is_cover = fill_layer.size.keyword == CssValueId::kCover;
    tile_size_ = snapped_positioning_area.FitToAspectRatio(
        image_aspect_ratio,
        is_cover ? kAspectRatioFitGrow : kAspectRatioFitShrink);
    // Snap the dependent dimension to avoid bleeding/blending artifacts
    // at the edge of the image when we paint it.
    const auto snap = [is_cover](LayoutUnit& tile, LayoutUnit area) {
      if (tile == area) {
        return;
      }
      tile = is_cover ? std::max(LayoutUnit(1), tile)
                      : LayoutUnit(std::max(1, tile.Round()));
    };
    snap(tile_size_.width, snapped_positioning_area.width);
    snap(tile_size_.height, snapped_positioning_area.height);
    return;
  }

  tile_size_ = positioning_area_size;
  const Length& layer_width = fill_layer.size.lengths.Width();
  const Length& layer_height = fill_layer.size.lengths.Height();
  if (!layer_width.IsAuto()) {
    tile_size_.width = ValueForLength(layer_width, positioning_area_size.width);
  }
  if (!layer_height.IsAuto()) {
    tile_size_.height =
        ValueForLength(layer_height, positioning_area_size.height);
  }

  // An auto value for one dimension is resolved by using the image's
  // natural aspect ratio and the size of the other dimension, or failing
  // that, using the image's natural size, or failing that, treating it as
  // 100%.
  // If both values are auto then the natural width and/or height of the
  // image should be used, if any, the missing dimension (if any)
  // behaving as auto as described above. If the image has neither
  // natural size, its size is determined as for contain.
  if (layer_width.IsAuto() && !layer_height.IsAuto()) {
    if (!image_aspect_ratio.IsEmpty()) {
      tile_size_.width =
          ResolveClampedWidthForRatio(tile_size_.height, image_aspect_ratio);
    } else if (sizing_info.has_width) {
      tile_size_.width = LayoutUnit::FromFloatFloor(sizing_info.size.width());
    }
  } else if (!layer_width.IsAuto() && layer_height.IsAuto()) {
    if (!image_aspect_ratio.IsEmpty()) {
      tile_size_.height =
          ResolveClampedHeightForRatio(tile_size_.width, image_aspect_ratio);
    } else if (sizing_info.has_height) {
      tile_size_.height = LayoutUnit::FromFloatFloor(sizing_info.size.height());
    }
  } else if (layer_width.IsAuto() && layer_height.IsAuto()) {
    tile_size_ = PhysicalSize::FromSizeFFloor(
        ConcreteObjectSize(sizing_info, gfx::SizeF(positioning_area_size)));
  }
  tile_size_.ClampNegativeToZero();
}

void BackgroundImageGeometry::CalculateRepeatAndPosition(
    const FillLayer& fill_layer,
    const PhysicalOffset& offset_in_background,
    const PhysicalSize& unsnapped_positioning_area,
    const PhysicalSize& snapped_positioning_area,
    const PhysicalOffset& unsnapped_box_offset,
    const PhysicalOffset& snapped_box_offset) {
  CssValueId repeat_x = fill_layer.repeat.x;
  CssValueId repeat_y = fill_layer.repeat.y;

  // Maintain both snapped and unsnapped available widths and heights, from
  // before `round` changes the size of the tile.
  const PhysicalSize unsnapped_available =
      unsnapped_positioning_area - tile_size_;
  const PhysicalSize snapped_available = snapped_positioning_area - tile_size_;

  if (repeat_x == CssValueId::kRound &&
      snapped_positioning_area.width > LayoutUnit() &&
      tile_size_.width > LayoutUnit()) {
    const LayoutUnit rounded_width = ComputeRoundedTileSize(
        snapped_positioning_area.width, tile_size_.width);
    // Maintain aspect ratio if background-size: auto is set
    if (fill_layer.size.lengths.Height().IsAuto() &&
        repeat_y != CssValueId::kRound) {
      tile_size_.height =
          ResolveClampedHeightForRatio(rounded_width, tile_size_);
    }
    tile_size_.width = rounded_width;
  }
  if (repeat_y == CssValueId::kRound &&
      snapped_positioning_area.height > LayoutUnit() &&
      tile_size_.height > LayoutUnit()) {
    const LayoutUnit rounded_height = ComputeRoundedTileSize(
        snapped_positioning_area.height, tile_size_.height);
    // Maintain aspect ratio if background-size: auto is set
    if (fill_layer.size.lengths.Width().IsAuto() &&
        repeat_x != CssValueId::kRound) {
      tile_size_.width =
          ResolveClampedWidthForRatio(rounded_height, tile_size_);
    }
    tile_size_.height = rounded_height;
  }

  // Where one copy at most fits, `space` is like `no-repeat`.
  if (repeat_x == CssValueId::kSpace && tile_size_.width > LayoutUnit() &&
      GetSpaceBetweenImageTiles(snapped_positioning_area.width,
                                tile_size_.width) < LayoutUnit()) {
    repeat_x = CssValueId::kNoRepeat;
  }
  if (repeat_x == CssValueId::kNoRepeat) {
    // NoRepeat moves the dest rects, so needs both snapped and
    // unsnapped parameters.
    SetNoRepeatX(
        unsnapped_box_offset.left + ResolvePosition(fill_layer.position_x,
                                                    unsnapped_available.width,
                                                    offset_in_background.left),
        snapped_box_offset.left + ResolvePosition(fill_layer.position_x,
                                                  snapped_available.width,
                                                  offset_in_background.left));
  }
  if (repeat_y == CssValueId::kSpace && tile_size_.height > LayoutUnit() &&
      GetSpaceBetweenImageTiles(snapped_positioning_area.height,
                                tile_size_.height) < LayoutUnit()) {
    repeat_y = CssValueId::kNoRepeat;
  }
  if (repeat_y == CssValueId::kNoRepeat) {
    SetNoRepeatY(
        unsnapped_box_offset.top + ResolvePosition(fill_layer.position_y,
                                                   unsnapped_available.height,
                                                   offset_in_background.top),
        snapped_box_offset.top + ResolvePosition(fill_layer.position_y,
                                                 snapped_available.height,
                                                 offset_in_background.top));
  }
}

}  // namespace mitto
