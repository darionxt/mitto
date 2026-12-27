// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2009 Apple Inc. All rights reserved.
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_viewport_container.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_viewport_container.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_VIEWPORT_CONTAINER_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_VIEWPORT_CONTAINER_H_

#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_transformable_container.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class SVGViewportContainerElement;

// The box of an <svg> in another, and of a <symbol> that a <use> shows. It
// supports the `transform` property in addition to establishing a viewport via
// `viewBox`, so it shares the transform handling with
// `LayoutSVGTransformableContainer` and layers the viewBox transform on top of
// the element's local transform.
class LayoutSVGViewportContainer final
    : public LayoutSVGTransformableContainer {
 public:
  explicit LayoutSVGViewportContainer(SVGViewportContainerElement* element);

  const char* GetName() const override;
  AffineTransform LocalToSVGParentTransform() const override;
  bool HasAdditionalTransform() const override;
  SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info) override;
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& accumulated_offset,
                   HitTestPhase phase) override;
  // Hit tests the boxes in it, at a location in the coordinates in it.
  void IntersectChildren(HitTestResult& result,
                         const HitTestLocation& location) const;

  gfx::RectF Viewport() const { return viewport_; }
  gfx::RectF ViewBoxRect() const;
  AffineTransform ComputeViewboxTransform() const;

 private:
  SVGTransformChange UpdateLocalTransform(
      const gfx::RectF& reference_box) override;

  gfx::RectF viewport_;
  AffineTransform local_to_parent_transform_;
};

template <>
struct DowncastTraits<LayoutSVGViewportContainer> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGViewportContainer();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_VIEWPORT_CONTAINER_H_
