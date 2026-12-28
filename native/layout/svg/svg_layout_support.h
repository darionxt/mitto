// Copyright (C) 2007 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.  All rights reserved.
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
// Copyright (C) 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/layout/svg/svg_layout_support.h
// Upstream: third_party/blink/renderer/core/layout/svg/svg_layout_support.cc

#ifndef MITTO_LAYOUT_SVG_SVG_LAYOUT_SUPPORT_H_
#define MITTO_LAYOUT_SVG_SVG_LAYOUT_SUPPORT_H_

#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/filter_rects.h"

namespace gfx {
class PointF;
class RectF;
}  // namespace gfx

namespace mitto {

class ComputedStyle;
class LayoutObject;
class LayoutSVGRoot;
class LayoutSVGText;
struct StrokeData;

namespace svg_layout_support {

// The transform of the coordinates of `object`, a box in an svg, to the border
// box of the outermost svg, which this returns.
const LayoutSVGRoot& ComputeTransformToSVGRoot(const LayoutObject& object,
                                               AffineTransform& transform);

// Determines whether the passed style's `overflow` clips a box of SVG.
bool IsOverflowHidden(const ComputedStyle& style);

// Those of ComputedStyle.
bool HasFill(const ComputedStyle& style);
bool HasStroke(const ComputedStyle& style);

// Blink's ApplyStrokeStyleToStrokeData(), where `dash_scale_factor` is what
// pathLength makes of the lengths of the dashes, and the same less the dashes.
StrokeData StrokeDataFor(const LayoutObject& object, float dash_scale_factor);
StrokeData StrokeDataWithoutDashesFor(const LayoutObject& object);

// The bounds of a <text>, or of an inline box in one, with its stroke, from
// those without.
gfx::RectF ExtendTextBBoxWithStroke(const LayoutObject& object,
                                    const gfx::RectF& text_bounds);

// LayoutObject::VisualRectInLocalSVGCoordinates(), of a box in an svg: all that
// it paints, in its own coordinates.
gfx::RectF VisualRectInLocalSVGCoordinates(const LayoutObject& object);

// What the FilterEffectBuilder for `object`, a box in an svg, is made with.
FilterGeometry FilterGeometryOf(const LayoutObject& object);
// What the filters of `object`, a box in an svg, draw of `rect`, in its own
// coordinates.
gfx::RectF ApplyFiltersToRect(const LayoutObject& object,
                              const gfx::RectF& rect);

// Whether `text` is a text that an element of a <text> may have in it: one of
// SVG that is not empty.
bool IsLayoutableTextNode(const LayoutObject& text);

// How much larger than in its own coordinates `object` is in those of the box
// around the outermost svg.
float CalculateScreenFontSizeScalingFactor(const LayoutObject& object);

// The <text> in `object` whose bounds are nearest `point`, which is in the
// coordinates of `object`, or null for none.
const LayoutSVGText* FindClosestLayoutSVGText(const LayoutObject& object,
                                              const gfx::PointF& point);

}  // namespace svg_layout_support

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_SVG_LAYOUT_SUPPORT_H_
