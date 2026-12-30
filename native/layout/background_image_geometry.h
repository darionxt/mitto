// Copyright 2014 The Chromium Authors
// Copyright 2023 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the image of a background paints in its box, and how large each copy
// of it is. Blink also works out which point of the image is at the corner of
// that rect and how far apart the copies are, which only painting asks for.
//
// Upstream: third_party/blink/renderer/core/paint/background_image_geometry.h
// Upstream: third_party/blink/renderer/core/paint/background_image_geometry.cc
// Upstream: third_party/blink/renderer/core/paint/box_background_paint_context.h
// Upstream: third_party/blink/renderer/core/paint/box_background_paint_context.cc
// Upstream: third_party/blink/renderer/core/layout/fragmentation_utils.cc
// Upstream: third_party/blink/renderer/core/style/border_edge.cc

#ifndef MITTO_LAYOUT_BACKGROUND_IMAGE_GEOMETRY_H_
#define MITTO_LAYOUT_BACKGROUND_IMAGE_GEOMETRY_H_

#include <optional>

#include "base/memory/raw_ref.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/natural_sizing_info.h"
#include "mitto/style/fill_layers.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class ComputedStyle;
class LayoutBox;
class PhysicalBoxFragment;

// The box that a background is painted in. Those of the parts of a table, which
// each cell paints, are not here.
class BoxBackgroundPaintContext {
  CPPGC_STACK_ALLOCATED();

 public:
  // A fragment of a box, or what an inline box has in one line, whose
  // background paints in `paint_rect`.
  BoxBackgroundPaintContext(const PhysicalBoxFragment& fragment,
                            const PhysicalRect& paint_rect);
  // The view, whose background has its place by the box of the root element and
  // paints in `paint_rect`, all of the canvas in the coordinates of that box.
  BoxBackgroundPaintContext(const LayoutBox& root_box,
                            const PhysicalRect& paint_rect);

  // FixedAttachmentPositioningArea(): the viewport, in the coordinates of the
  // rect that this paints in. Without it `background-attachment: fixed` is like
  // `scroll`, as it is for a box that something transforms.
  void SetFixedPositioningArea(const PhysicalRect& area) {
    fixed_positioning_area_ = area;
  }

  const ComputedStyle& Style() const { return *style_; }
  const PhysicalRect& PaintRect() const { return paint_rect_; }
  const PhysicalBoxStrut& BorderOutsets() const { return borders_; }
  const PhysicalBoxStrut& PaddingOutsets() const { return padding_; }

  bool ShouldUseFixedAttachment(const FillLayer& fill_layer) const;
  // Of a layer that ShouldUseFixedAttachment() or not.
  PhysicalRect PositioningArea(const FillLayer& fill_layer) const;
  // Where the corner of the fragment is in the box that all of them make up.
  PhysicalOffset OffsetInBackground(const FillLayer& fill_layer) const;

  // The distances from the edges of `dest_rect` to the inner edges of the
  // borders, as those are painted, on whole pixels.
  PhysicalBoxStrut InnerBorderOutsets(
      const PhysicalRect& dest_rect,
      const PhysicalRect& positioning_area) const;

  struct SnappedAndUnsnappedOutsets {
    PhysicalBoxStrut snapped;
    PhysicalBoxStrut unsnapped;
  };
  // Those of the borders that hide what is painted under them.
  SnappedAndUnsnappedOutsets ObscuredBorderOutsets(
      const PhysicalRect& dest_rect,
      const PhysicalRect& positioning_area) const;
  // Whether where the borders are painted says nothing of the background.
  bool DisallowBorderDerivedAdjustment() const;

 private:
  const raw_ref<const ComputedStyle> style_;
  const PhysicalRect paint_rect_;
  const PhysicalBoxStrut borders_;
  const PhysicalBoxStrut padding_;
  // Of a box that breaks, or of the root element for the view: the size that
  // its fragments have together.
  std::optional<PhysicalSize> stitched_size_;
  PhysicalOffset offset_in_stitched_box_;
  std::optional<PhysicalRect> fixed_positioning_area_;
};

class BackgroundImageGeometry {
  CPPGC_STACK_ALLOCATED();

 public:
  // Of `fill_layer`, a layer of a background and not of a mask, whose image has
  // `sizing_info` at the zoom of the box.
  BackgroundImageGeometry(const FillLayer& fill_layer,
                          const BoxBackgroundPaintContext& paint_context,
                          const NaturalSizingInfo& sizing_info);

  // What the image paints, on whole pixels, which match the inner edges of the
  // borders where those say so.
  const PhysicalRect& SnappedDestRect() const { return snapped_dest_rect_; }
  // The area that one copy of the image takes. Nothing paints where it is
  // empty.
  const PhysicalSize& TileSize() const { return tile_size_; }

 private:
  using SnappedAndUnsnappedOutsets =
      BoxBackgroundPaintContext::SnappedAndUnsnappedOutsets;

  void SetNoRepeatX(LayoutUnit x_offset, LayoutUnit snapped_x_offset);
  void SetNoRepeatY(LayoutUnit y_offset, LayoutUnit snapped_y_offset);

  // By background-clip.
  SnappedAndUnsnappedOutsets ComputeDestRectAdjustments(
      const FillLayer& fill_layer,
      const BoxBackgroundPaintContext& paint_context,
      const PhysicalRect& unsnapped_positioning_area) const;
  // By background-origin.
  SnappedAndUnsnappedOutsets ComputePositioningAreaAdjustments(
      const FillLayer& fill_layer,
      const BoxBackgroundPaintContext& paint_context,
      const PhysicalRect& unsnapped_positioning_area) const;

  void CalculateFillTileSize(const FillLayer& fill_layer,
                             const NaturalSizingInfo& sizing_info,
                             const PhysicalSize& unsnapped_positioning_area,
                             const PhysicalSize& snapped_positioning_area);
  void CalculateRepeatAndPosition(
      const FillLayer& fill_layer,
      const PhysicalOffset& offset_in_background,
      const PhysicalSize& unsnapped_positioning_area,
      const PhysicalSize& snapped_positioning_area,
      const PhysicalOffset& unsnapped_box_offset,
      const PhysicalOffset& snapped_box_offset);

  PhysicalRect unsnapped_dest_rect_;
  PhysicalRect snapped_dest_rect_;
  PhysicalSize tile_size_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_BACKGROUND_IMAGE_GEOMETRY_H_
