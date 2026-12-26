// Copyright (C) 2012 Google, Inc.
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY UNIVERSITY OF SZEGED ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL UNIVERSITY OF SZEGED OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/layout/svg/layout_svg_ellipse.h"

#include <algorithm>

#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_elements.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

bool GeometryPropertiesChanged(const ComputedStyle& old_style,
                               const ComputedStyle& new_style) {
  return old_style.Rx() != new_style.Rx() || old_style.Ry() != new_style.Ry() ||
         old_style.Cx() != new_style.Cx() || old_style.Cy() != new_style.Cy() ||
         old_style.R() != new_style.R();
}

bool CalculateGeometryDependsOnViewport(const ComputedStyle& style,
                                        bool is_circle) {
  if (style.Cx().HasPercent() || style.Cy().HasPercent()) {
    return true;
  }
  return is_circle ? style.R().HasPercent()
                   : style.Rx().HasPercent() || style.Ry().HasPercent();
}

bool TreatAsAuto(const Length& dimension, float resolved_value) {
  return dimension.IsAuto() || resolved_value < 0;
}

}  // namespace

LayoutSVGEllipse::LayoutSVGEllipse(SVGGeometryElement* element)
    : LayoutSVGShape(element) {}

const char* LayoutSVGEllipse::GetName() const {
  return "LayoutSVGEllipse";
}

void LayoutSVGEllipse::StyleDidChange(const ComputedStyle* old_style,
                                      const ComputedStyle& new_style) {
  LayoutSVGShape::StyleDidChange(old_style, new_style);
  if (old_style && GeometryPropertiesChanged(*old_style, new_style)) {
    SetNeedsShapeUpdate();
  }
}

gfx::RectF LayoutSVGEllipse::UpdateShapeFromElement() {
  // Reset shape state.
  ClearPath();

  const ComputedStyle& style = Style();
  const bool is_circle_element = IsSVGElementNamed(GetElement(), u"circle");
  SetGeometryDependsOnViewport(
      CalculateGeometryDependsOnViewport(style, is_circle_element));

  // CalculateRadiiAndCenter().
  const SVGViewportResolver viewport_resolver(*this);
  const gfx::PointF center =
      PointForLengthPair(style.Cx(), style.Cy(), viewport_resolver, style);
  float radius_x;
  float radius_y;
  if (is_circle_element) {
    radius_x = radius_y = ValueForLength(style.R(), viewport_resolver, style);
  } else {
    const gfx::Vector2dF radii =
        VectorForLengthPair(style.Rx(), style.Ry(), viewport_resolver, style);
    radius_x = radii.x();
    radius_y = radii.y();
    if (TreatAsAuto(style.Rx(), radius_x)) {
      radius_x = radius_y;
    } else if (TreatAsAuto(style.Ry(), radius_y)) {
      radius_y = radius_x;
    }
  }

  // "Clamp any remaining negative values to zero to disable rendering. This
  // shouldn't happen, but we still allow negative values to be parsed."
  radius_x = std::max(radius_x, 0.f);
  radius_y = std::max(radius_y, 0.f);

  if (!radius_x || !radius_y) {
    SetGeometryType(GeometryType::kEmpty);
  } else {
    SetGeometryType(radius_x == radius_y ? GeometryType::kCircle
                                         : GeometryType::kEllipse);
  }
  return gfx::RectF(center.x() - radius_x, center.y() - radius_y, radius_x * 2,
                    radius_y * 2);
}

}  // namespace mitto
