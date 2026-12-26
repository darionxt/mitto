// Copyright (C) 2012 Adobe Systems Incorporated. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
// 1. Redistributions of source code must retain the above
//    copyright notice, this list of conditions and the following
//    disclaimer.
// 2. Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials
//    provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The shape of polygon().
//
// Upstream: third_party/blink/renderer/core/layout/shapes/polygon_shape.h
// Upstream: third_party/blink/renderer/platform/geometry/float_polygon.h

#ifndef MITTO_LAYOUT_SHAPES_POLYGON_SHAPE_H_
#define MITTO_LAYOUT_SHAPES_POLYGON_SHAPE_H_

#include <vector>

#include "mitto/layout/shapes/shape.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

class PolygonShape final : public Shape {
 public:
  struct Edge {
    float MinX() const;
    float MinY() const;
    float MaxX() const;
    float MaxY() const;

    gfx::PointF vertex1;
    gfx::PointF vertex2;
  };

  // The vertices are in logical coordinates.
  PolygonShape(const std::vector<gfx::PointF>& vertices, float margin);

  LogicalRect ShapeMarginLogicalBoundingBox() const override;
  LineSegment GetExcludedInterval(LayoutUnit logical_top,
                                  LayoutUnit logical_height) const override;

 private:
  ~PolygonShape() override;

  gfx::RectF bounding_box_;
  // Without the vertices on a line between their neighbors. None for a polygon
  // that has no area.
  std::vector<Edge> edges_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SHAPES_POLYGON_SHAPE_H_
