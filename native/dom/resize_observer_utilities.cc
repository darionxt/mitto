// Copyright 2015 The Chromium Authors
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/resize_observer_utilities.h"

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/css/css_property_id.h"
#include "mitto/dom/node.h"
#include "mitto/dom/svg_element.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/adjust_for_absolute_zoom.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

// A box whose `will-change` names one of these gets a layer of the compositor,
// which is on whole pixels.
constexpr CssPropertyId kPreventingSubpixelAccumulation[] = {
    CssPropertyId::kPerspective, CssPropertyId::kRotate, CssPropertyId::kScale,
    CssPropertyId::kTransform, CssPropertyId::kTransformStyle};

// The part of FirstFragment().PaintOffset() that snapping goes by, which is
// where between two pixels it is. Blink gives a scroller, a transformed box and
// others a coordinate space of their own, which moves by whole pixels and
// passes the rest on (FragmentPaintPropertyTreeBuilder), so the offsets add up
// through each of them, but through a transform that does more than move
// (CanPropagateSubpixelAccumulation()).
// Upstream: third_party/blink/renderer/core/paint/paint_property_tree_builder.cc
PhysicalOffset SubpixelPaintOffset(const LayoutBox& layout_box) {
  PhysicalOffset offset;
  bool can_propagate_x = true;
  bool can_propagate_y = true;
  for (const LayoutBox* box = &layout_box;
       box && (can_propagate_x || can_propagate_y);
       box = box->LocationContainer()) {
    // CompositingReasonCombos::kPreventingSubpixelAccumulationReasons.
    // Upstream: third_party/blink/renderer/core/paint/compositing/compositing_reason_finder.cc
    const ComputedStyle& style = box->Style();
    if (std::ranges::any_of(kPreventingSubpixelAccumulation,
                            [&style](CssPropertyId id) {
                              return style.HasWillChangeProperty(id);
                            })) {
      break;
    }
    if (const std::optional<gfx::Transform> transform = LayerTransform(*box);
        transform && !transform->IsIdentityOrTranslation()) {
      const bool is_scale = transform->IsScaleOrTranslation();
      const gfx::Vector2dF scale =
          is_scale ? transform->To2dScale() : gfx::Vector2dF();
      can_propagate_x &= is_scale && scale.x() == 1;
      can_propagate_y &= is_scale && scale.y() == 1;
    }
    const PhysicalOffset location = box->PhysicalLocation();
    if (can_propagate_x) {
      offset.left += location.left;
    }
    if (can_propagate_y) {
      offset.top += location.top;
    }
  }
  return offset;
}

// ComputeSnappedDevicePixelContentBox().
gfx::SizeF SnappedDevicePixelContentBox(const PhysicalSize& size,
                                        const LayoutBox& layout_box,
                                        const ComputedStyle& style) {
  const PhysicalOffset paint_offset = SubpixelPaintOffset(layout_box);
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
  const Node* const node = layout_object.GetNode();
  if (!IsSVGElement(node) ||
      !static_cast<const SVGElement*>(node)->IsSVGGraphicsElement()) {
    return std::nullopt;
  }
  const gfx::SizeF size = layout_object.ObjectBoundingBox().size();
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
