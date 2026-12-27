// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_foreign_object.cc

#include "mitto/layout/svg/layout_svg_foreign_object.h"

#include "base/check.h"
#include "mitto/dom/svg_element.h"
#include "mitto/geometry/infinite_int_rect.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_painter.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

LayoutSVGForeignObject::LayoutSVGForeignObject(SVGElement* element)
    : LayoutSVGBlock(element, SvgType::kForeignObject) {}

const char* LayoutSVGForeignObject::GetName() const {
  return "LayoutSVGForeignObject";
}

bool LayoutSVGForeignObject::IsReplacedNormalFlowStackingContext() const {
  return true;
}

bool LayoutSVGForeignObject::IsChildAllowed(LayoutObject* child,
                                            const ComputedStyle&) const {
  // Disallow arbitrary SVG content. Only allow proper <svg xmlns="svgNS">
  // subdocuments.
  return !child->IsSVGChild();
}

gfx::RectF LayoutSVGForeignObject::ObjectBoundingBox() const {
  return viewport_;
}

gfx::RectF LayoutSVGForeignObject::StrokeBoundingBox() const {
  return viewport_;
}

gfx::RectF LayoutSVGForeignObject::DecoratedBoundingBox() const {
  return gfx::RectF(PhysicalRect(PhysicalLocation(), StitchedSize()));
}

AffineTransform LayoutSVGForeignObject::LocalToSVGParentTransform() const {
  // Include a zoom inverse in the local-to-parent transform since descendants
  // of the <foreignObject> will have regular zoom applied, and thus need to
  // have that removed when moving into the <fO> ancestors chain (the SVG root
  // will then reapply the zoom again if that boundary is crossed).
  AffineTransform transform = LocalSVGTransform();
  transform.Scale(1 / Style().EffectiveZoom());
  return transform;
}

PhysicalOffset LayoutSVGForeignObject::PhysicalLocation() const {
  return location_;
}

bool LayoutSVGForeignObject::CreatesNewFormattingContext() const {
  // This is the root of a foreign object. Don't let anything inside it escape
  // to our ancestors.
  return true;
}

SVGLayoutResult LayoutSVGForeignObject::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  DCHECK(NeedsLayout());

  // Update our transform before layout, in case any of our descendants rely on
  // the transform being somewhat accurate.
  UpdateTransformBeforeLayout();

  const PhysicalRect old_frame_rect(PhysicalLocation(), StitchedSize());

  // Resolve the viewport in the local coordinate space - this does not include
  // zoom.
  const SVGViewportResolver viewport_resolver(*this);
  const ComputedStyle& style = Style();
  viewport_.set_origin(
      PointForLengthPair(style.X(), style.Y(), viewport_resolver, style));
  const gfx::Vector2dF size = VectorForLengthPair(style.Width(), style.Height(),
                                                  viewport_resolver, style);
  // gfx::SizeF() will clamp negative width/height to zero.
  viewport_.set_size(gfx::SizeF(size.x(), size.y()));

  // A generated physical fragment should have the size for viewport_.
  const float zoom = style.EffectiveZoom();
  const LogicalSize zoomed_size =
      ToLogicalSize(PhysicalSize(LayoutUnit(viewport_.width() * zoom),
                                 LayoutUnit(viewport_.height() * zoom)),
                    style.GetWritingMode());

  // Use the zoomed version of the viewport as the location, because we will
  // interpose a transform that "unzooms" the effective zoom to let the children
  // of the foreign object exist with their specified zoom.
  //
  // Set box origin to the foreignObject x/y translation, so positioned objects
  // in XHTML content get correct positions. A regular LayoutBoxModelObject
  // would pull this information from ComputedStyle - in SVG those properties
  // are ignored for non <svg> elements, so we mimic what happens when
  // specifying them through CSS.
  location_ = PhysicalOffset::FromPointFFloor(
      gfx::ScalePoint(viewport_.origin(), zoom));

  ConstraintSpaceBuilder builder(style.GetWritingMode(),
                                 style.GetWritingDirection(),
                                 /* is_new_fc */ true);
  builder.SetAvailableSize(zoomed_size);
  builder.SetIsFixedInlineSize(true);
  builder.SetIsFixedBlockSize(true);
  BlockNode(this).Layout(builder.ToConstraintSpace());

  bool bounds_changed =
      old_frame_rect != PhysicalRect(PhysicalLocation(), StitchedSize());
  if (UpdateTransformAfterLayout(layout_info, bounds_changed)) {
    bounds_changed = true;
  }

  const bool has_viewport_dependence =
      (TransformUsesReferenceBox() &&
       style.TransformBox() == ETransformBox::kViewBox) ||
      style.Width().HasPercent() || style.Height().HasPercent() ||
      style.X().HasPercent() || style.Y().HasPercent();

  DCHECK(!NeedsTransformUpdate());
  return {.bounds_changed = bounds_changed,
          .has_viewport_dependence = has_viewport_dependence};
}

bool LayoutSVGForeignObject::NodeAtPoint(
    HitTestResult& result,
    const HitTestLocation& hit_test_location,
    const PhysicalOffset& accumulated_offset,
    HitTestPhase) {
  DCHECK(accumulated_offset == PhysicalOffset());
  const TransformedHitTestLocation local_location(hit_test_location,
                                                  LocalToSVGParentTransform());
  if (!local_location) {
    return false;
  }

  if (result.GetHitTestRequest().IsHitTestVisualOverflow()) [[unlikely]] {
    const gfx::RectF bounds =
        svg_layout_support::ApplyFiltersToRect(*this, DecoratedBoundingBox());
    if (local_location->Intersects(bounds)) {
      UpdateHitTestResult(
          *this, result,
          PhysicalOffset::FromPointFRound(local_location->TransformedPoint()));
      if (result.AddNodeToListBasedTestResult(
              GetElement(), *local_location,
              PhysicalRect::EnclosingRect(bounds)) == kStopHitTesting) {
        return true;
      }
    }
  }

  // |local_location| already includes the offset of the <foreignObject>
  // element, but PaintLayer::HitTestLayer assumes it has not been.
  const HitTestLocation local_without_offset(*local_location,
                                             -PhysicalLocation());
  HitTestResult layer_result(result.GetHitTestRequest(), local_without_offset);
  const bool stops = View()->HitTestLayers().LayerOf(*this).HitTest(
      local_without_offset, layer_result, PhysicalRect(InfiniteIntRect()));

  // Preserve the "point in inner node frame" from the original request, since
  // |layer_result| is a hit test rooted at the <foreignObject> element, not the
  // frame.
  const PhysicalOffset original_point_in_inner_node_frame =
      result.PointInInnerNodeFrame();
  if (result.GetHitTestRequest().ListBased()) {
    result.Append(layer_result);
  } else {
    result = layer_result;
  }
  result.SetPointInInnerNodeFrame(original_point_in_inner_node_frame);
  return stops;
}

}  // namespace mitto
