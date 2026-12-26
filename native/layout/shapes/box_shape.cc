// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/shapes/box_shape.cc

#include "mitto/layout/shapes/box_shape.h"

#include <algorithm>
#include <optional>

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

using CornerCurvature = ContouredRect::CornerCurvature;
using Radii = FloatRoundedRect::Radii;

gfx::SizeF Transposed(gfx::SizeF size) {
  size.Transpose();
  return size;
}

}  // namespace

BoxShape::BoxShape(const ContouredRect& bounds, float margin)
    : Shape(margin), bounds_(bounds) {
  DCHECK_GE(bounds.Rect().width(), 0);
  DCHECK_GE(bounds.Rect().height(), 0);
}

BoxShape::~BoxShape() = default;

LogicalRect BoxShape::ShapeMarginLogicalBoundingBox() const {
  gfx::RectF margin_bounds = bounds_.Rect();
  if (ShapeMargin() > 0) {
    margin_bounds.Outset(ShapeMargin());
  }
  return LogicalRect::EnclosingRect(margin_bounds);
}

ContouredRect BoxShape::ShapeMarginBounds() const {
  ContouredRect margin_bounds = bounds_;
  if (ShapeMargin() > 0) {
    margin_bounds.OutsetForShapeMargin(ShapeMargin());
  }
  return margin_bounds;
}

LineSegment BoxShape::GetExcludedInterval(LayoutUnit logical_top,
                                          LayoutUnit logical_height) const {
  const ContouredRect margin_bounds = ShapeMarginBounds();
  if (margin_bounds.IsEmpty() ||
      !LineOverlapsShapeMarginBounds(logical_top, logical_height)) {
    return LineSegment();
  }

  const float y1 = logical_top.ToFloat();
  const float y2 = (logical_top + logical_height).ToFloat();
  const gfx::RectF& rect = margin_bounds.Rect();

  if (!margin_bounds.IsRounded()) {
    return LineSegment(rect.x(), rect.right());
  }

  const FloatRoundedRect& margin_rect = margin_bounds.AsRoundedRect();

  const float top_corner_max_y =
      std::max<float>(margin_rect.TopLeftCorner().bottom(),
                      margin_rect.TopRightCorner().bottom());
  const float bottom_corner_min_y = std::min<float>(
      margin_rect.BottomLeftCorner().y(), margin_rect.BottomRightCorner().y());

  if (top_corner_max_y <= bottom_corner_min_y && y1 <= top_corner_max_y &&
      y2 >= bottom_corner_min_y) {
    return LineSegment(rect.x(), rect.right());
  }

  float x1 = rect.right();
  float x2 = rect.x();

  if (y1 <= margin_rect.TopLeftCorner().bottom() &&
      y2 >= margin_rect.BottomLeftCorner().y()) {
    x1 = rect.x();
  }

  if (y1 <= margin_rect.TopRightCorner().bottom() &&
      y2 >= margin_rect.BottomRightCorner().y()) {
    x2 = rect.right();
  }

  for (const float y : {y1, y2}) {
    if (const std::optional<ContouredRect::Intercepts> intercepts =
            margin_bounds.XInterceptsAtY(y)) {
      x1 = std::min(x1, intercepts->min_x);
      x2 = std::max(x2, intercepts->max_x);
    }
  }

  DCHECK_GE(x2, x1);
  return LineSegment(x1, x2);
}

// static
ContouredRect BoxShape::ToLogical(const ContouredRect& rect,
                                  const WritingModeConverter& converter) {
  if (converter.GetWritingMode() == WritingMode::kHorizontalTb) {
    return rect;
  }

  const gfx::RectF logical_rect = converter.ToLogical(rect.Rect());
  const Radii& radii = rect.AsRoundedRect().GetRadii();
  const gfx::SizeF top_left = Transposed(radii.top_left);
  const gfx::SizeF top_right = Transposed(radii.top_right);
  const gfx::SizeF bottom_left = Transposed(radii.bottom_left);
  const gfx::SizeF bottom_right = Transposed(radii.bottom_right);
  const CornerCurvature& curvature = rect.GetCornerCurvature();
  // As Blink passes them, in the order of the arguments of CornerCurvature's
  // constructor, whose bottom corners come the other way round from
  // FloatRoundedRect's: a bottom corner takes the shape of the other one.

  switch (converter.GetWritingMode()) {
    case WritingMode::kHorizontalTb:
      NOTREACHED();
    case WritingMode::kVerticalLr:
      return ContouredRect(
          FloatRoundedRect(logical_rect, Radii{.top_left = top_left,
                                               .top_right = bottom_left,
                                               .bottom_left = top_right,
                                               .bottom_right = bottom_right}),
          CornerCurvature{.top_left = curvature.top_left,
                          .top_right = curvature.bottom_left,
                          .bottom_left = curvature.bottom_right,
                          .bottom_right = curvature.top_right});
    case WritingMode::kVerticalRl:
    case WritingMode::kSidewaysRl:
      return ContouredRect(
          FloatRoundedRect(logical_rect, Radii{.top_left = top_right,
                                               .top_right = bottom_right,
                                               .bottom_left = top_left,
                                               .bottom_right = bottom_left}),
          CornerCurvature{.top_left = curvature.top_right,
                          .top_right = curvature.bottom_right,
                          .bottom_left = curvature.bottom_left,
                          .bottom_right = curvature.top_left});
    case WritingMode::kSidewaysLr:
      return ContouredRect(
          FloatRoundedRect(logical_rect, Radii{.top_left = bottom_left,
                                               .top_right = top_left,
                                               .bottom_left = bottom_right,
                                               .bottom_right = top_right}),
          CornerCurvature{.top_left = curvature.bottom_left,
                          .top_right = curvature.top_left,
                          .bottom_left = curvature.top_right,
                          .bottom_right = curvature.bottom_right});
  }
  NOTREACHED();
}

}  // namespace mitto
