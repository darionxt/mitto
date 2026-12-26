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
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDER "AS IS" AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE
// LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY,
// OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR
// TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF
// THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
// SUCH DAMAGE.
//
// Copyright 2020 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/shapes/shape_outside_info.cc
// Upstream: third_party/blink/renderer/core/paint/contoured_border_geometry.cc
// Upstream: third_party/blink/renderer/platform/geometry/contoured_rect.h

#include "mitto/layout/shapes/shape_outside.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/contoured_rect.h"
#include "mitto/style/basic_shape.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/length_types.h"
#include "mitto/style/style_box_types.h"
#include "mitto/style/style_paint_types.h"
#include "ui/gfx/geometry/line_f.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

// The computed value is a shape, a box, or a list of a shape and a box.
const CssValue& FirstOf(const CssValue& shape_outside) {
  const auto* const list = DynamicTo<CssValueList>(&shape_outside);
  return list ? list->Item(0) : shape_outside;
}

const CssValue& LastOf(const CssValue& shape_outside) {
  const auto* const list = DynamicTo<CssValueList>(&shape_outside);
  return list ? list->Item(list->size() - 1) : shape_outside;
}

gfx::SizeF CornerRadius(const LengthSize& radius,
                        const Superellipse& corner_shape,
                        const gfx::SizeF& box_size) {
  return corner_shape.IsDegenerate() ? gfx::SizeF()
                                     : SizeForLengthSize(radius, box_size);
}

float EffectiveCurvature(const Superellipse& corner_shape,
                         const gfx::SizeF& radius) {
  return radius.IsEmpty() ? ContouredRect::CornerCurvature::kRound
                          : static_cast<float>(corner_shape.Exponent());
}

// ContouredRect::Corner: the rect of a corner, from where its curve starts over
// the corner of the box to where it ends, and back over the one across from
// that of the box.
struct Corner {
  static constexpr float kStraight = 1000;

  // ComputeHullQuad(): a quad around the curve, up to the line that touches the
  // middle of it.
  gfx::QuadF Hull() const {
    const float clamped_curvature =
        std::clamp(curvature, 1 / kStraight, kStraight);
    const gfx::PointF half_corner =
        center + gfx::ScaleVector2d(outer - center,
                                    std::pow(0.5, 1 / clamped_curvature));
    const gfx::LineF tangent = {
        half_corner, half_corner + gfx::LineF(outer, half_corner).Normal()};
    return gfx::QuadF(
        start, tangent.IntersectionWith({start, center}).value_or(center),
        tangent.IntersectionWith({end, center}).value_or(center), end);
  }

  gfx::RectF rect;
  gfx::PointF start;
  gfx::PointF outer;
  gfx::PointF end;
  gfx::PointF center;
  float curvature;
};

// ScaleQuadFromOrigin().
gfx::QuadF Scaled(const gfx::QuadF& quad,
                  const gfx::PointF& origin,
                  double scale) {
  const auto scaled = [&](const gfx::PointF& point) {
    return gfx::PointF(static_cast<float>(scale * point.x() +
                                          (origin.x() - scale * origin.x())),
                       static_cast<float>(scale * point.y() +
                                          (origin.y() - scale * origin.y())));
  };
  return gfx::QuadF(scaled(quad.p1()), scaled(quad.p2()), scaled(quad.p3()),
                    scaled(quad.p4()));
}

// RadiiConstraintFactorForOppositeCorners(): how much smaller two corners
// across from each other have to be for their curves not to cross.
float FactorForOppositeCorners(const Corner& a, const Corner& b) {
  if (!a.rect.Intersects(b.rect)) {
    return 1;
  }
  const gfx::QuadF hull_a = a.Hull();
  const gfx::QuadF hull_b = b.Hull();
  const auto intersect = [&](float scale) {
    return Scaled(hull_a, a.outer, scale)
        .IntersectsQuad(Scaled(hull_b, b.outer, scale));
  };
  // The second one leaves out what rounding alone makes of two that touch.
  constexpr float kNearTouchingScale =
      1 - 5 * std::numeric_limits<float>::epsilon();
  if (!hull_a.IntersectsQuad(hull_b) || !intersect(kNearTouchingScale)) {
    return 1;
  }

  // SolveOptimalHullScale().
  constexpr float kEpsilon = 0.05;
  float min_scale = 0;
  float max_scale = 1;
  while (max_scale - min_scale > kEpsilon) {
    const float scale = (min_scale + max_scale) / 2;
    if (intersect(scale)) {
      max_scale = scale;
    } else {
      min_scale = scale;
    }
  }
  return min_scale;
}

// The same for the corners of a box.
float FactorForConcaveCorners(const FloatRoundedRect& rect,
                              const ContouredRect::CornerCurvature& curvature) {
  constexpr float kBevel = ContouredRect::CornerCurvature::kBevel;
  if (curvature.top_left >= kBevel && curvature.top_right >= kBevel &&
      curvature.bottom_left >= kBevel && curvature.bottom_right >= kBevel) {
    return 1;
  }
  const gfx::RectF top_left = rect.TopLeftCorner();
  const gfx::RectF top_right = rect.TopRightCorner();
  const gfx::RectF bottom_left = rect.BottomLeftCorner();
  const gfx::RectF bottom_right = rect.BottomRightCorner();
  return std::min(
      FactorForOppositeCorners({.rect = top_left,
                                .start = top_left.bottom_left(),
                                .outer = top_left.origin(),
                                .end = top_left.top_right(),
                                .center = top_left.bottom_right(),
                                .curvature = curvature.top_left},
                               {.rect = bottom_right,
                                .start = bottom_right.top_right(),
                                .outer = bottom_right.bottom_right(),
                                .end = bottom_right.bottom_left(),
                                .center = bottom_right.origin(),
                                .curvature = curvature.bottom_right}),
      FactorForOppositeCorners({.rect = bottom_left,
                                .start = bottom_left.bottom_right(),
                                .outer = bottom_left.bottom_left(),
                                .end = bottom_left.origin(),
                                .center = bottom_left.top_right(),
                                .curvature = curvature.bottom_left},
                               {.rect = top_right,
                                .start = top_right.origin(),
                                .outer = top_right.top_right(),
                                .end = top_right.bottom_right(),
                                .center = top_right.bottom_left(),
                                .curvature = curvature.top_right}));
}

// The outline of a box with the corners of `style`.
ContouredRect ContouredBorder(const ComputedStyle& style,
                              const gfx::SizeF& box_size) {
  FloatRoundedRect rect(
      gfx::RectF(box_size),
      {.top_left = CornerRadius(style.BorderTopLeftRadius(),
                                style.CornerTopLeftShape(), box_size),
       .top_right = CornerRadius(style.BorderTopRightRadius(),
                                 style.CornerTopRightShape(), box_size),
       .bottom_left = CornerRadius(style.BorderBottomLeftRadius(),
                                   style.CornerBottomLeftShape(), box_size),
       .bottom_right = CornerRadius(style.BorderBottomRightRadius(),
                                    style.CornerBottomRightShape(), box_size)});
  rect.ConstrainRadii();
  FloatRoundedRect::Radii radii = rect.GetRadii();
  const ContouredRect::CornerCurvature curvature = {
      .top_left =
          EffectiveCurvature(style.CornerTopLeftShape(), radii.top_left),
      .top_right =
          EffectiveCurvature(style.CornerTopRightShape(), radii.top_right),
      .bottom_left =
          EffectiveCurvature(style.CornerBottomLeftShape(), radii.bottom_left),
      .bottom_right = EffectiveCurvature(style.CornerBottomRightShape(),
                                         radii.bottom_right)};
  radii.Scale(FactorForConcaveCorners(rect, curvature));
  return ContouredRect(FloatRoundedRect(rect.Rect(), radii), curvature);
}

}  // namespace

ShapeBox ReferenceBoxOfShape(const ShapeValue& shape_outside) {
  if (!shape_outside.Shape()) {
    return ShapeBox::kContentBox;
  }
  const auto* const box =
      DynamicTo<CssIdentifierValue>(&LastOf(*shape_outside.Shape()));
  if (!box) {
    return ShapeBox::kMarginBox;
  }
  switch (box->value_id()) {
    case CssValueId::kMarginBox:
      return ShapeBox::kMarginBox;
    case CssValueId::kBorderBox:
      return ShapeBox::kBorderBox;
    case CssValueId::kPaddingBox:
      return ShapeBox::kPaddingBox;
    case CssValueId::kContentBox:
      return ShapeBox::kContentBox;
    default:
      NOTREACHED();
  }
}

scoped_refptr<const Shape> CreateShapeOutside(
    const ComputedStyle& style,
    const LogicalSize& reference_box_size,
    WritingMode writing_mode,
    LayoutUnit percentage_resolution_inline_size) {
  const CssValue* const value = style.ShapeOutside()->ZoomedShape();
  if (!value) {
    return nullptr;
  }
  const float margin = FloatValueForLength(
      style.ShapeMargin(), percentage_resolution_inline_size.ToFloat());
  const CssValue& shape = FirstOf(*value);
  if (IsBasicShape(shape)) {
    return Shape::Create(shape, reference_box_size, writing_mode, margin);
  }
  return Shape::CreateForLayoutBox(
      ContouredBorder(
          style, gfx::SizeF(ToPhysicalSize(reference_box_size, writing_mode))),
      writing_mode, margin);
}

}  // namespace mitto
