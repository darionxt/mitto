// Copyright (C) 2007, 2008 Rob Buis <buis@kde.org>
// Copyright (C) 2007 Nikolas Zimmermann <zimmermann@kde.org>
// Copyright (C) 2007 Eric Seidel <eric@webkit.org>
// Copyright (C) 2009 Google, Inc.  All rights reserved.
// Copyright (C) 2009 Dirk Schulze <krit@webkit.org>
// Copyright (C) Research In Motion Limited 2009-2010. All rights reserved.
// Copyright (C) 2007 Rob Buis <buis@kde.org>
// Copyright (C) Research In Motion Limited 2010. All rights reserved.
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

#include "mitto/layout/svg/svg_layout_support.h"

#include <cmath>

#include "base/check.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/geometry/stroke_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_inline_text.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_paint_types.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto::svg_layout_support {

static_assert(static_cast<int>(kButtCap) == SkPaint::kButt_Cap);
static_assert(static_cast<int>(kRoundCap) == SkPaint::kRound_Cap);
static_assert(static_cast<int>(kSquareCap) == SkPaint::kSquare_Cap);
static_assert(static_cast<int>(kMiterJoin) == SkPaint::kMiter_Join);
static_assert(static_cast<int>(kRoundJoin) == SkPaint::kRound_Join);
static_assert(static_cast<int>(kBevelJoin) == SkPaint::kBevel_Join);

const LayoutSVGRoot& ComputeTransformToSVGRoot(const LayoutObject& object,
                                               AffineTransform& transform) {
  DCHECK(object.IsSVGChild());

  const LayoutObject* parent = &object;
  for (; !parent->IsSVGRoot(); parent = parent->Parent()) {
    transform.PostConcat(parent->LocalToSVGParentTransform());
  }

  const auto& svg_root = To<LayoutSVGRoot>(*parent);
  transform.PostConcat(svg_root.LocalToBorderBoxTransform());
  return svg_root;
}

bool IsOverflowHidden(const ComputedStyle& style) {
  return style.OverflowX() == EOverflow::kHidden ||
         style.OverflowX() == EOverflow::kClip ||
         style.OverflowX() == EOverflow::kScroll;
}

bool HasStroke(const ComputedStyle& style) {
  return style.StrokePaint().type != SvgPaint::Type::kNone;
}

StrokeData StrokeDataFor(const LayoutObject& object) {
  const ComputedStyle& style = object.Style();
  return {.thickness = StrokeWidthFor(object),
          .line_cap = static_cast<SkPaint::Cap>(style.CapStyle()),
          .line_join = static_cast<SkPaint::Join>(style.JoinStyle()),
          .miter_limit = style.StrokeMiterLimit()};
}

gfx::RectF ExtendTextBBoxWithStroke(const LayoutObject& object,
                                    const gfx::RectF& text_bounds) {
  DCHECK(object.IsSVGText() || object.IsSVGInline());
  gfx::RectF bounds = text_bounds;
  if (HasStroke(object.Style())) {
    bounds.Outset(StrokeWidthFor(object));
  }
  return bounds;
}

bool IsLayoutableTextNode(const LayoutObject& text) {
  DCHECK(text.IsText());
  // <br> is marked as text, but is not handled by the SVG layout code-path.
  const auto* const svg_inline_text = DynamicTo<LayoutSVGInlineText>(text);
  return svg_inline_text && !svg_inline_text->HasEmptyText();
}

float CalculateScreenFontSizeScalingFactor(const LayoutObject& object) {
  // DeprecatedCalculateTransformToLayer().
  AffineTransform transform;
  for (const LayoutObject* current = &object; current;
       current = current->Parent()) {
    transform.PostConcat(current->LocalToSVGParentTransform());
    if (current->IsSVGRoot()) {
      break;
    }
  }
  return ClampToFloat(
      std::sqrt((transform.XScaleSquared() + transform.YScaleSquared()) / 2));
}

}  // namespace mitto::svg_layout_support
