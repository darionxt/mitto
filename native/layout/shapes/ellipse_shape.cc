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
// Upstream: third_party/blink/renderer/core/layout/shapes/ellipse_shape.cc

#include "mitto/layout/shapes/ellipse_shape.h"

#include <cmath>

#include "base/check_op.h"

namespace mitto {

namespace {

float EllipseXIntercept(float y, float rx, float ry) {
  DCHECK_GT(ry, 0);
  return rx * sqrt(1 - (y * y) / (ry * ry));
}

}  // namespace

EllipseShape::EllipseShape(const gfx::PointF& center,
                           float radius_inline,
                           float radius_block,
                           float margin)
    : Shape(margin),
      center_(center),
      margin_radius_inline_(radius_inline + margin),
      margin_radius_block_(radius_block + margin) {
  DCHECK_GE(radius_inline, 0);
  DCHECK_GE(radius_block, 0);
  DCHECK_GE(margin, 0);
}

EllipseShape::~EllipseShape() = default;

LogicalRect EllipseShape::ShapeMarginLogicalBoundingBox() const {
  return LogicalRect(LayoutUnit(center_.x() - margin_radius_inline_),
                     LayoutUnit(center_.y() - margin_radius_block_),
                     LayoutUnit(margin_radius_inline_ * 2),
                     LayoutUnit(margin_radius_block_ * 2));
}

LineSegment EllipseShape::GetExcludedInterval(LayoutUnit logical_top,
                                              LayoutUnit logical_height) const {
  if (!margin_radius_inline_ || !margin_radius_block_) {
    return LineSegment();
  }

  const float y1 = logical_top.ToFloat();
  const float y2 = (logical_top + logical_height).ToFloat();

  const float top = center_.y() - margin_radius_block_;
  const float bottom = center_.y() + margin_radius_block_;
  // The y interval doesn't intersect with the ellipse.
  if (y2 < top || y1 >= bottom) {
    return LineSegment();
  }

  // Assume the y interval covers the vertical center of the ellipse.
  float x_intercept = margin_radius_inline_;
  if (y1 > center_.y() || y2 < center_.y()) {
    // Recalculate x_intercept if the y interval only intersects the upper half
    // or the lower half of the ellipse.
    const float y_intercept =
        y1 > center_.y() ? y1 - center_.y() : y2 - center_.y();
    x_intercept = EllipseXIntercept(y_intercept, margin_radius_inline_,
                                    margin_radius_block_);
  }
  return LineSegment(center_.x() - x_intercept, center_.x() + x_intercept);
}

}  // namespace mitto
