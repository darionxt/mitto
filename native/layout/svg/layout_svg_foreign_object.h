// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_foreign_object.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_foreign_object.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_FOREIGN_OBJECT_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_FOREIGN_OBJECT_H_

#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/hit_test_phase.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_block.h"
#include "mitto/layout/svg/svg_layout_info.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class ComputedStyle;
class HitTestLocation;
class HitTestResult;
class SVGElement;

// LayoutSVGForeignObject is the LayoutObject associated with <foreignobject>.
// http://www.w3.org/TR/SVG/extend.html#ForeignObjectElement
//
// Foreign object is a way of inserting arbitrary non-SVG content into SVG.
// A good example of this is HTML in SVG. Because of this, CSS content has to
// be aware of SVG: e.g. when determining containing blocks we stop at the
// enclosing foreign object (see LayoutObject::ComputeIsFixedContainer).
//
// The coordinate space for the descendants of the foreignObject does not
// include the effective zoom (it is baked into any lengths as usual). The
// transform that defines the userspace of the element is:
//
//   [CSS transform] * [inverse effective zoom] (* ['x' and 'y' translation])
//
// Because of this, the frame rect and visual rect includes effective zoom. The
// object bounding box (ObjectBoundingBox method) is however not zoomed to be
// compatible with the expectations of the getBBox() DOM interface.
class LayoutSVGForeignObject final : public LayoutSVGBlock {
 public:
  explicit LayoutSVGForeignObject(SVGElement* element);

  bool IsObjectBoundingBoxValid() const { return !viewport_.IsEmpty(); }

  // LayoutObject:
  const char* GetName() const override;
  bool IsReplacedNormalFlowStackingContext() const override;
  bool IsChildAllowed(LayoutObject* child,
                      const ComputedStyle& style) const override;
  gfx::RectF ObjectBoundingBox() const override;
  gfx::RectF StrokeBoundingBox() const override;
  gfx::RectF DecoratedBoundingBox() const override;
  AffineTransform LocalToSVGParentTransform() const override;
  SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info) override;
  // Blink's NodeAtPointFromSVG(): through the layer that it always has, which
  // no other layer hit tests.
  bool NodeAtPoint(HitTestResult& result,
                   const HitTestLocation& hit_test_location,
                   const PhysicalOffset& accumulated_offset,
                   HitTestPhase phase) override;

  // LayoutBox:
  PhysicalOffset PhysicalLocation() const override;
  bool CreatesNewFormattingContext() const override;

 private:
  // The resolved viewport in the regular SVG coordinate space (after any
  // 'transform' has been applied but without zoom-adjustment).
  gfx::RectF viewport_;
  // Its place in the svg's coordinates with the zoom, as no fragment holds its
  // own.
  PhysicalOffset location_;
};

template <>
struct DowncastTraits<LayoutSVGForeignObject> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGForeignObject();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_FOREIGN_OBJECT_H_
