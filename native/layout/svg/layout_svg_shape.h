// Copyright (C) 2004, 2005, 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005 Rob Buis <buis@kde.org>
// Copyright (C) 2005 Eric Seidel <eric@webkit.org>
// Copyright (C) 2006 Apple Computer, Inc
// Copyright (C) 2009 Google, Inc.
// Copyright (C) 2011 Renata Hodovan <reni@webkit.org>
// Copyright (C) 2011 University of Szeged
// Copyright (C) 2004, 2005, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2005, 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2009 Jeff Schiller <codedread@gmail.com>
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
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_shape.h
// Upstream: third_party/blink/renderer/core/layout/svg/layout_svg_shape.cc

#ifndef MITTO_LAYOUT_SVG_LAYOUT_SVG_SHAPE_H_
#define MITTO_LAYOUT_SVG_LAYOUT_SVG_SHAPE_H_

#include <stdint.h>

#include <memory>

#include "base/check.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/path.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_model_object.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class SVGGeometryElement;

class LayoutSVGShape : public LayoutSVGModelObject {
 public:
  enum class GeometryType : uint8_t {
    kEmpty,

    kPath,
    kLine,

    kRectangle,
    kRoundedRectangle,

    kEllipse,
    kCircle,
  };

  ~LayoutSVGShape() override;

  void SetNeedsShapeUpdate() { needs_shape_update_ = true; }
  void SetNeedsTransformUpdate() final;

  GeometryType GetGeometryType() const { return geometry_type_; }
  bool IsShapeEmpty() const {
    return GetGeometryType() == GeometryType::kEmpty;
  }

  bool HasNonScalingStroke() const;

  gfx::RectF ObjectBoundingBox() const final;
  // The tight stroke bounding box of the shape excluding any dash pattern.
  gfx::RectF StrokeBoundingBox() const final;
  gfx::RectF DecoratedBoundingBox() const final;
  AffineTransform LocalToSVGParentTransform() const final;
  AffineTransform LocalSVGTransform() const final;
  SVGLayoutResult UpdateSVGLayout(const SVGLayoutInfo& layout_info) final;

 protected:
  explicit LayoutSVGShape(SVGGeometryElement* element);

  SVGGeometryElement& GetGeometryElement() const;

  void StyleDidChange(const ComputedStyle* old_style,
                      const ComputedStyle& new_style) override;

  // Update (cached) shape data and the (object) bounding box.
  virtual gfx::RectF UpdateShapeFromElement() = 0;

  void ClearPath() { path_.reset(); }
  // Gives the shape the outline of its element.
  const Path& CreatePath();

  void SetGeometryType(GeometryType geometry_type) {
    geometry_type_ = geometry_type;
  }
  void SetGeometryDependsOnViewport(bool depends_on_viewport) {
    geometry_depends_on_viewport_ = depends_on_viewport;
  }

 private:
  // Of a shape with `vector-effect: non-scaling-stroke`: the coordinates that
  // it is stroked in, those of the outermost svg, and its outline there.
  struct NonScalingStroke {
    Path path;
    AffineTransform transform;
  };

  // Update LayoutObject state after layout has completed. Returns true if
  // boundaries needs to be propagated (because of a change to the transform).
  bool UpdateAfterSVGLayout(const SVGLayoutInfo& layout_info,
                            bool bbox_changed);

  // Compute an approximation of the bounding box that this stroke geometry
  // would generate when applied to the shape.
  gfx::RectF ApproximateStrokeBoundingBox(const gfx::RectF& shape_bounds) const;
  gfx::RectF CalculateStrokeBoundingBox() const;
  gfx::RectF CalculateNonScalingStrokeBoundingBox() const;
  void UpdateNonScalingStroke();

  gfx::RectF fill_bounding_box_;
  gfx::RectF decorated_bounding_box_;
  AffineTransform local_transform_;

  std::unique_ptr<Path> path_;
  std::unique_ptr<NonScalingStroke> non_scaling_stroke_;

  // A description (classification) of what geometric shape is represented -
  // used for computing stroke bounds more efficiently and determining if a
  // shape is "empty".
  GeometryType geometry_type_ = GeometryType::kEmpty;
  // True if the geometry represented by this object depends on the size of the
  // viewport.
  bool geometry_depends_on_viewport_ : 1 = false;
  // True if the stroke of this object depends on the size of the viewport.
  bool stroke_depends_on_viewport_ : 1 = false;
  // True if the bounds of this object are not up-to-date.
  bool needs_boundaries_update_ : 1 = false;
  // True if the associated shape data (`path_` et al) is not up-to-date.
  bool needs_shape_update_ : 1 = true;
  // True if `local_transform_` is not up-to-date.
  bool needs_transform_update_ : 1 = true;
  // The transform applied to the object depends on the reference box (i.e
  // translate(50%, 50%) or similar).
  bool transform_uses_reference_box_ : 1 = false;
};

template <>
struct DowncastTraits<LayoutSVGShape> {
  static bool AllowFrom(const LayoutObject& object) {
    return object.IsSVGShape();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_LAYOUT_SVG_SHAPE_H_
