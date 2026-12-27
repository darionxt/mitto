// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resize_observer_utilities.h"

#include <optional>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/dom/node.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_properties.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// ComputeSnappedDevicePixelContentBox().
gfx::SizeF SnappedDevicePixelContentBox(const PhysicalSize& size,
                                        const LayoutBox& layout_box,
                                        const ComputedStyle& style) {
  // FirstFragment().PaintOffset().
  const PhysicalOffset paint_offset =
      PaintProperties::PaintOffsetOf(layout_box);
  const int width = SnapSizeToPixel(size.width, paint_offset.left);
  const int height = SnapSizeToPixel(size.height, paint_offset.top);
  return style.IsHorizontalWritingMode() ? gfx::SizeF(width, height)
                                         : gfx::SizeF(height, width);
}

gfx::SizeF AdjustSize(const LogicalSize& size, const ComputedStyle& style) {
  return gfx::SizeF(
      AdjustForAbsoluteZoom::AdjustLayoutUnit(size.inline_size, style),
      AdjustForAbsoluteZoom::AdjustLayoutUnit(size.block_size, style));
}

}  // namespace

gfx::SizeF ComputeZoomAdjustedBox(ResizeObserverBoxOptions box_option,
                                  const LayoutBox& layout_box,
                                  const ComputedStyle& style) {
  switch (box_option) {
    case ResizeObserverBoxOptions::kContentBox:
      return AdjustSize(ToLogicalSize(PhysicalContentBoxRect(layout_box).size,
                                      style.GetWritingMode()),
                        style);
    case ResizeObserverBoxOptions::kBorderBox:
      return AdjustSize(
          ToLogicalSize(layout_box.StitchedSize(), style.GetWritingMode()),
          style);
    case ResizeObserverBoxOptions::kDevicePixelContentBox:
      return SnappedDevicePixelContentBox(
          PhysicalContentBoxRect(layout_box).size, layout_box, style);
  }
  NOTREACHED();
}

std::optional<gfx::SizeF> ComputeZoomAdjustedSVGBox(
    ResizeObserverBoxOptions box_option,
    const LayoutObject& layout_object) {
  DCHECK(layout_object.IsSVGChild());
  Node* const node = layout_object.GetNode();
  if (!IsSVGElement(node) ||
      !static_cast<SVGElement*>(node)->IsSVGGraphicsElement()) {
    return std::nullopt;
  }
  const gfx::SizeF size =
      static_cast<SVGGraphicsElement*>(node)->GetBBox().size();
  if (box_option != ResizeObserverBoxOptions::kDevicePixelContentBox) {
    return size;
  }
  // The paint offset is that of nothing: the transform of the outermost svg has
  // it for what is in there.
  const gfx::SizeF scaled =
      gfx::ScaleSize(size, layout_object.Style().EffectiveZoom());
  const int width = SnapSizeToPixel(LayoutUnit(scaled.width()), LayoutUnit());
  const int height = SnapSizeToPixel(LayoutUnit(scaled.height()), LayoutUnit());
  return gfx::SizeF(width, height);
}

gfx::RectF ZoomAdjustedPhysicalRect(const PhysicalRect& content_rect,
                                    const ComputedStyle& style) {
  return gfx::RectF(
      AdjustForAbsoluteZoom::AdjustLayoutUnit(content_rect.X(), style),
      AdjustForAbsoluteZoom::AdjustLayoutUnit(content_rect.Y(), style),
      AdjustForAbsoluteZoom::AdjustLayoutUnit(content_rect.Width(), style),
      AdjustForAbsoluteZoom::AdjustLayoutUnit(content_rect.Height(), style));
}

}  // namespace mitto
