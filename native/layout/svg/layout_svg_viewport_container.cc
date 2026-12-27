// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.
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

#include "mitto/layout/svg/layout_svg_viewport_container.h"

#include "base/check.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/dom/svg_length.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/svg/svg_layout_support.h"
#include "mitto/layout/svg/transform_helper.h"
#include "mitto/layout/svg/transformed_hit_test_location.h"

namespace mitto {

LayoutSVGViewportContainer::LayoutSVGViewportContainer(
    SVGViewportContainerElement* element)
    : LayoutSVGTransformableContainer(element, SvgType::kViewportContainer) {}

const char* LayoutSVGViewportContainer::GetName() const {
  return "LayoutSVGViewportContainer";
}

AffineTransform LayoutSVGViewportContainer::LocalToSVGParentTransform() const {
  return local_to_parent_transform_;
}

bool LayoutSVGViewportContainer::HasAdditionalTransform() const {
  return local_to_parent_transform_ != local_transform_;
}

SVGLayoutResult LayoutSVGViewportContainer::UpdateSVGLayout(
    const SVGLayoutInfo& layout_info) {
  DCHECK(NeedsLayout());

  SVGLayoutInfo child_layout_info = layout_info;
  child_layout_info.viewport_changed = SelfNeedsFullLayout();

  if (SelfNeedsFullLayout()) {
    auto& svg = static_cast<SVGViewportContainerElement&>(*GetElement());
    const gfx::RectF old_viewport = viewport_;
    viewport_.SetRect(svg.X()->UserUnits(), svg.Y()->UserUnits(),
                      svg.Width()->UserUnits(), svg.Height()->UserUnits());
    if (old_viewport != viewport_) {
      // The transform depends on viewport values.
      SetNeedsTransformUpdate();
    }
  }

  return LayoutSVGTransformableContainer::UpdateSVGLayout(child_layout_info);
}

SVGTransformChange LayoutSVGViewportContainer::UpdateLocalTransform(
    const gfx::RectF& reference_box) {
  const SVGTransformChangeDetector change_detector(local_to_parent_transform_);

  // If both `transform` and `viewBox` are applied to an element two new
  // coordinate systems are established. `transform` establishes the first new
  // coordinate system for the element. `viewBox` establishes a second
  // coordinate system for all descendants of the element. The first
  // coordinate system is post-multiplied by the second coordinate system.
  //
  // https://svgwg.org/svg2-draft/coords.html#ViewBoxAttribute
  local_transform_ = transform_helper::ComputeTransform(*this, reference_box);
  local_to_parent_transform_ = local_transform_ * ComputeViewboxTransform();

  return change_detector.ComputeChange(local_to_parent_transform_);
}

bool LayoutSVGViewportContainer::NodeAtPoint(
    HitTestResult& result,
    const HitTestLocation& hit_test_location,
    const PhysicalOffset& accumulated_offset,
    HitTestPhase phase) {
  // Respect the viewport clip which is in parent coordinates.
  if (svg_layout_support::IsOverflowHidden(Style()) &&
      !result.GetHitTestRequest().IsHitTestVisualOverflow()) {
    const TransformedHitTestLocation local_transformed_hit_location(
        hit_test_location, LocalSVGTransform());
    if (!local_transformed_hit_location ||
        !local_transformed_hit_location->Intersects(viewport_)) {
      return false;
    }
  }
  return LayoutSVGTransformableContainer::NodeAtPoint(
      result, hit_test_location, accumulated_offset, phase);
}

void LayoutSVGViewportContainer::IntersectChildren(
    HitTestResult& result,
    const HitTestLocation& location) const {
  Content().HitTest(result, location, HitTestPhase::kForeground);
}

gfx::RectF LayoutSVGViewportContainer::ViewBoxRect() const {
  return static_cast<SVGViewportContainerElement*>(GetElement())
      ->CurrentViewBoxRect();
}

AffineTransform LayoutSVGViewportContainer::ComputeViewboxTransform() const {
  return AffineTransform::Translation(viewport_.x(), viewport_.y()) *
         static_cast<SVGViewportContainerElement*>(GetElement())
             ->ViewBoxToViewTransform(viewport_.size());
}

}  // namespace mitto
