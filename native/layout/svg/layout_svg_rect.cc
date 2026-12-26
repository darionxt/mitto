// Copyright (C) 2011 University of Szeged
// Copyright (C) 2011 Renata Hodovan <reni@webkit.org>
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

#include "mitto/layout/svg/layout_svg_rect.h"

#include "mitto/dom/svg_elements.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

bool GeometryPropertiesChanged(const ComputedStyle& old_style,
                               const ComputedStyle& new_style) {
  return old_style.X() != new_style.X() || old_style.Y() != new_style.Y() ||
         old_style.Width() != new_style.Width() ||
         old_style.Height() != new_style.Height() ||
         old_style.Rx() != new_style.Rx() || old_style.Ry() != new_style.Ry();
}

bool CalculateGeometryDependsOnViewport(const ComputedStyle& style) {
  return style.Width().HasPercent() || style.Height().HasPercent() ||
         style.X().HasPercent() || style.Y().HasPercent() ||
         style.Rx().HasPercent() || style.Ry().HasPercent();
}

}  // namespace

LayoutSVGRect::LayoutSVGRect(SVGGeometryElement* element)
    : LayoutSVGShape(element) {}

const char* LayoutSVGRect::GetName() const {
  return "LayoutSVGRect";
}

void LayoutSVGRect::StyleDidChange(const ComputedStyle* old_style,
                                   const ComputedStyle& new_style) {
  LayoutSVGShape::StyleDidChange(old_style, new_style);
  if (old_style && GeometryPropertiesChanged(*old_style, new_style)) {
    SetNeedsShapeUpdate();
  }
}

gfx::RectF LayoutSVGRect::UpdateShapeFromElement() {
  // Reset shape state.
  ClearPath();
  SetGeometryType(GeometryType::kEmpty);

  const ComputedStyle& style = Style();
  SetGeometryDependsOnViewport(CalculateGeometryDependsOnViewport(style));

  const SVGViewportResolver viewport_resolver(*this);
  const gfx::PointF origin =
      PointForLengthPair(style.X(), style.Y(), viewport_resolver, style);
  const gfx::Vector2dF size = VectorForLengthPair(style.Width(), style.Height(),
                                                  viewport_resolver, style);
  // Spec: "A negative value is an error." gfx::SizeF() clamps negative
  // width/height to 0.
  const gfx::RectF bounding_box(origin, gfx::SizeF(size.x(), size.y()));

  // Spec: "A value of zero disables rendering of the element."
  if (!bounding_box.IsEmpty()) {
    const gfx::Vector2dF radii =
        VectorForLengthPair(style.Rx(), style.Ry(), viewport_resolver, style);
    if (radii.x() > 0 || radii.y() > 0) {
      SetGeometryType(GeometryType::kRoundedRectangle);
      // If this is a rounded rectangle, we'll need a Path.
      CreatePath();
    } else {
      SetGeometryType(GeometryType::kRectangle);
    }
  }
  return bounding_box;
}

}  // namespace mitto
