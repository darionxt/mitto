// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.  All rights reserved.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Apple Inc. All rights reserved.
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

#include "mitto/layout/svg/layout_svg_container.h"

#include <algorithm>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/svg_element.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/box_fragment_painter.h"
#include "mitto/layout/clip_path_clipper.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/svg_markers.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

LayoutSVGContainer::LayoutSVGContainer(SVGElement* element, SvgType type)
    : LayoutSVGModelObject(element, type) {}

LayoutSVGContainer::~LayoutSVGContainer() = default;

void LayoutSVGContainer::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(content_);
  LayoutSVGModelObject::Trace(visitor);
}

LayoutObjectChildList* LayoutSVGContainer::VirtualChildren() {
  return &content_.Children();
}

const LayoutObjectChildList* LayoutSVGContainer::VirtualChildren() const {
  return &content_.Children();
}

void LayoutSVGContainer::RemoveChild(LayoutObject* child) {
  LayoutSVGModelObject::RemoveChild(child);
  content_.MarkBoundsDirtyFromRemovedChild();
}

void LayoutSVGContainer::SetNeedsTransformUpdate() {
  needs_transform_update_ = true;
}

gfx::RectF LayoutSVGContainer::ObjectBoundingBox() const {
  return content_.ObjectBoundingBox();
}

gfx::RectF LayoutSVGContainer::StrokeBoundingBox() const {
  return content_.ComputeStrokeBoundingBox();
}

gfx::RectF LayoutSVGContainer::DecoratedBoundingBox() const {
  return content_.DecoratedBoundingBox();
}

SVGLayoutResult LayoutSVGContainer::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  DCHECK(NeedsLayout());
  if (layout_info.viewport_changed && HasViewportDependence() &&
      IsSVGTransformableContainer()) {
    SetNeedsTransformUpdate();
  }

  SVGTransformChange transform_change = SVGTransformChange::kNone;
  // Update the local transform in subclasses.
  // At this point our bounding box may be incorrect, so any box relative
  // transforms will be incorrect. Since descendants only require the scaling
  // components to be correct, this should be fine. We update the transform
  // again, if needed, after computing the bounding box below.
  if (needs_transform_update_) {
    transform_change = UpdateLocalTransform(gfx::RectF());
  }

  SVGLayoutInfo child_layout_info = layout_info;
  child_layout_info.scale_factor_changed |=
      transform_change == SVGTransformChange::kFull;

  const SVGLayoutResult content_result = content_.Layout(child_layout_info);

  bool bounds_changed = content_result.bounds_changed;
  if (UpdateAfterSVGLayout(layout_info, transform_change,
                           content_result.bounds_changed)) {
    bounds_changed = true;
  }

  const bool has_viewport_dependence =
      content_result.has_viewport_dependence ||
      GetElement()->SelfHasRelativeLengths() ||
      (transform_uses_reference_box_ &&
       Style().TransformBox() == ETransformBox::kViewBox);

  DCHECK(!needs_transform_update_);
  ClearNeedsLayout();
  return {.bounds_changed = bounds_changed,
          .has_viewport_dependence = has_viewport_dependence};
}

bool LayoutSVGContainer::NodeAtPoint(HitTestResult& result,
                                     const HitTestLocation& hit_test_location,
                                     const PhysicalOffset& accumulated_offset,
                                     HitTestPhase phase) {
  DCHECK(accumulated_offset == PhysicalOffset());
  const TransformedHitTestLocation local_location(hit_test_location,
                                                  LocalToSVGParentTransform());
  if (!local_location) {
    return false;
  }
  if (Style().ClipPath() && !HitTestClipPath(*this, *local_location)) {
    return false;
  }

  if (!ChildPaintBlockedByDisplayLock() &&
      content_.HitTest(result, *local_location, phase)) {
    return true;
  }

  const bool is_visual_overflow =
      result.GetHitTestRequest().IsHitTestVisualOverflow();
  // pointer-events: bounding-box makes it possible for containers to be
  // direct targets.
  if (!IsObjectBoundingBoxValid() ||
      (!is_visual_overflow &&
       Style().UsedPointerEvents() != EPointerEvents::kBoundingBox)) {
    return false;
  }
  const gfx::RectF bounds =
      is_visual_overflow ? svg_layout_support::ApplyFiltersToRect(
                               *this, DecoratedBoundingBoxWithMarkers(*this))
                         : ObjectBoundingBox();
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
  // 16.4: "If there are no graphics elements whose relevant graphics content is
  // under the pointer (i.e., there is no target element), the event is not
  // dispatched."
  return false;
}

bool LayoutSVGContainer::UpdateAfterSVGLayout(
    const SVGLayoutInfo& layout_info,
    SVGTransformChange transform_change,
    bool bbox_changed) {
  if (!needs_transform_update_ && transform_uses_reference_box_ &&
      CheckForImplicitTransformChange(layout_info, bbox_changed)) {
    SetNeedsTransformUpdate();
  }
  if (needs_transform_update_) {
    const gfx::RectF reference_box =
        transform_helper::ComputeReferenceBox(*this);
    transform_change =
        std::max(UpdateLocalTransform(reference_box), transform_change);
    needs_transform_update_ = false;
  }
  return transform_change != SVGTransformChange::kNone;
}

SVGTransformChange LayoutSVGContainer::UpdateLocalTransform(
    const gfx::RectF& reference_box) {
  return SVGTransformChange::kNone;
}

}  // namespace mitto
