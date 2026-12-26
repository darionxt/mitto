// Copyright (C) 2004, 2005, 2006 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Apple Inc. All rights reserved.
// Copyright (C) Research In Motion Limited 2011. All rights reserved.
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

#include "mitto/layout/svg/svg_length_functions.h"

#include <cmath>

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/layout_svg_viewport_container.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length.h"
#include "mitto/style/length_functions.h"

namespace mitto {

SVGViewportResolver::SVGViewportResolver(const LayoutObject* context)
    : SVGViewportResolver(context, context ? context->Parent() : nullptr) {}

SVGViewportResolver::SVGViewportResolver(const LayoutObject& context)
    : SVGViewportResolver(&context) {}

SVGViewportResolver::SVGViewportResolver(const LayoutObject* context,
                                         const LayoutObject* parent)
    : context_object_(context), parent_(parent) {}

// static
SVGViewportResolver SVGViewportResolver::ForChildOf(
    const LayoutObject& parent) {
  return SVGViewportResolver(/*context=*/nullptr, &parent);
}

gfx::SizeF SVGViewportResolver::ResolveViewport() const {
  // Root <svg> element lengths are resolved against the top level viewport.
  if (const auto* const svg_root = DynamicTo<LayoutSVGRoot>(context_object_)) {
    return svg_root->ViewportSize();
  }
  // Find the nearest viewport object and get the relevant viewport size.
  for (const LayoutObject* object = parent_; object;
       object = object->Parent()) {
    if (const auto* const outer_svg = DynamicTo<LayoutSVGRoot>(object)) {
      const gfx::SizeF viewbox_size = outer_svg->ViewBoxRect().size();
      return viewbox_size.IsEmpty() ? outer_svg->ViewportSize() : viewbox_size;
    }
    if (const auto* const inner_svg =
            DynamicTo<LayoutSVGViewportContainer>(object)) {
      const gfx::SizeF viewbox_size = inner_svg->ViewBoxRect().size();
      return viewbox_size.IsEmpty() ? inner_svg->Viewport().size()
                                    : viewbox_size;
    }
  }
  return gfx::SizeF();
}

float SVGViewportResolver::ViewportDimension(SVGLengthMode mode) const {
  const gfx::SizeF viewport_size = ResolveViewport();
  switch (mode) {
    case SVGLengthMode::kWidth:
      return viewport_size.width();
    case SVGLengthMode::kHeight:
      return viewport_size.height();
    case SVGLengthMode::kOther:
      // Returns the normalized diagonal length of the viewport, as defined in
      // https://www.w3.org/TR/SVG2/coords.html#Units.
      return ClampToFloat(std::sqrt(
          gfx::Vector2dF(viewport_size.width(), viewport_size.height())
              .LengthSquared() /
          2));
  }
  NOTREACHED();
}

float ValueForLength(const Length& length, float zoom, float dimension) {
  DCHECK_NE(zoom, 0);
  // Only "specified" lengths have meaning for SVG.
  if (!length.HasOnlyFixedAndPercent()) {
    return 0;
  }
  return FloatValueForLength(length, dimension * zoom) / zoom;
}

float ValueForLength(const Length& length,
                     const SVGViewportResolver& viewport_resolver,
                     float zoom,
                     SVGLengthMode mode) {
  const float dimension = length.MayHavePercentDependence()
                              ? viewport_resolver.ViewportDimension(mode)
                              : 0;
  return ValueForLength(length, zoom, dimension);
}

float ValueForLength(const Length& length,
                     const SVGViewportResolver& viewport_resolver,
                     const ComputedStyle& style,
                     SVGLengthMode mode) {
  return ValueForLength(length, viewport_resolver, style.EffectiveZoom(), mode);
}

gfx::Vector2dF VectorForLengthPair(const Length& x_length,
                                   const Length& y_length,
                                   const SVGViewportResolver& viewport_resolver,
                                   const ComputedStyle& style) {
  gfx::SizeF viewport_size;
  if (x_length.MayHavePercentDependence() ||
      y_length.MayHavePercentDependence()) {
    viewport_size = viewport_resolver.ResolveViewport();
  }
  // Blink makes the viewport 0 here for a length that is `auto`, whose value
  // is 0 in any viewport.
  const float zoom = style.EffectiveZoom();
  return gfx::Vector2dF(ValueForLength(x_length, zoom, viewport_size.width()),
                        ValueForLength(y_length, zoom, viewport_size.height()));
}

gfx::PointF PointForLengthPair(const Length& x_length,
                               const Length& y_length,
                               const SVGViewportResolver& viewport_resolver,
                               const ComputedStyle& style) {
  return gfx::PointAtOffsetFromOrigin(
      VectorForLengthPair(x_length, y_length, viewport_resolver, style));
}

float StrokeWidthFor(const LayoutObject& object) {
  return ValueForLength(object.Style().StrokeWidth(),
                        SVGViewportResolver(object), /*zoom=*/1);
}

}  // namespace mitto
