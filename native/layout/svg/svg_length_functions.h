// Copyright (C) Research In Motion Limited 2011. All rights reserved.
// Copyright (C) 2004, 2005, 2006 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2004, 2005, 2006, 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Apple Inc. All rights reserved.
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
// The lengths of SVG's properties in user units, as Blink has them with the
// feature SvgNewZoom off: a style's lengths are zoomed, but what is in an svg
// is laid out unzoomed, and the svg's box scales it.
//
// Upstream: third_party/blink/renderer/core/svg/svg_length_functions.h
// Upstream: third_party/blink/renderer/core/svg/svg_length_functions.cc

#ifndef MITTO_LAYOUT_SVG_SVG_LENGTH_FUNCTIONS_H_
#define MITTO_LAYOUT_SVG_SVG_LENGTH_FUNCTIONS_H_

#include "mitto/dom/svg_length_mode.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class ComputedStyle;
class LayoutObject;
class Length;

// What a percentage in a box of SVG is of: the size of the nearest viewport
// around it, or its own content box for an outermost svg. Empty for no box.
class SVGViewportResolver {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit SVGViewportResolver(const LayoutObject* context);
  explicit SVGViewportResolver(const LayoutObject& context);

  // For an element whose box would be in `parent` and is not made yet.
  static SVGViewportResolver ForChildOf(const LayoutObject& parent);

  gfx::SizeF ResolveViewport() const;
  float ViewportDimension(SVGLengthMode mode) const;

 private:
  SVGViewportResolver(const LayoutObject* context, const LayoutObject* parent);

  const LayoutObject* const context_object_;
  const LayoutObject* const parent_;
};

float ValueForLength(const Length& length, float zoom, float dimension);
float ValueForLength(const Length& length,
                     const SVGViewportResolver& viewport_resolver,
                     float zoom,
                     SVGLengthMode mode = SVGLengthMode::kOther);
float ValueForLength(const Length& length,
                     const SVGViewportResolver& viewport_resolver,
                     const ComputedStyle& style,
                     SVGLengthMode mode = SVGLengthMode::kOther);

gfx::Vector2dF VectorForLengthPair(const Length& x_length,
                                   const Length& y_length,
                                   const SVGViewportResolver& viewport_resolver,
                                   const ComputedStyle& style);
gfx::PointF PointForLengthPair(const Length& x_length,
                               const Length& y_length,
                               const SVGViewportResolver& viewport_resolver,
                               const ComputedStyle& style);

// stroke-width, which a style holds unzoomed.
float StrokeWidthFor(const LayoutObject& object);

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_LENGTH_FUNCTIONS_H_
