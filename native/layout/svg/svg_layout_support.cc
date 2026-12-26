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
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/css/css_value_list.h"
#include "mitto/geometry/stroke_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_inline_text.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/layout/svg/svg_markers.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/css_length_conversion.h"
#include "mitto/style/length.h"
#include "mitto/style/shadow_list.h"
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

bool HasFill(const ComputedStyle& style) {
  return style.FillPaint().type != SvgPaint::Type::kNone;
}

bool HasStroke(const ComputedStyle& style) {
  return style.StrokePaint().type != SvgPaint::Type::kNone;
}

StrokeData StrokeDataFor(const LayoutObject& object, float dash_scale_factor) {
  StrokeData stroke_data = StrokeDataWithoutDashesFor(object);
  const ComputedStyle& style = object.Style();
  if (!style.StrokeDashArray()) {
    return stroke_data;
  }

  // ResolveSVGDashArray(). Blink's list has the lengths already.
  const SVGViewportResolver viewport_resolver(object);
  const CssFixedLengthResolver length_resolver({});
  std::vector<float> dashes;
  for (const auto& dash : To<CssValueList>(*style.StrokeDashArray())) {
    const Length length =
        ConvertToLength(To<CssPrimitiveValue>(*dash), length_resolver);
    dashes.push_back(ValueForLength(length, viewport_resolver, /*zoom=*/1));
  }
  float dash_offset =
      ValueForLength(style.StrokeDashOffset(), viewport_resolver, style);

  // Apply scaling from 'pathLength'.
  if (dash_scale_factor != 1) {
    DCHECK_GE(dash_scale_factor, 0);
    dash_offset *= dash_scale_factor;
    for (float& dash : dashes) {
      dash *= dash_scale_factor;
    }
  }
  stroke_data.SetLineDash(dashes, dash_offset);
  return stroke_data;
}

StrokeData StrokeDataWithoutDashesFor(const LayoutObject& object) {
  const ComputedStyle& style = object.Style();
  StrokeData stroke_data;
  stroke_data.thickness = StrokeWidthFor(object);
  stroke_data.line_cap = static_cast<SkPaint::Cap>(style.CapStyle());
  stroke_data.line_join = static_cast<SkPaint::Join>(style.JoinStyle());
  stroke_data.miter_limit = style.StrokeMiterLimit();
  return stroke_data;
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

gfx::RectF VisualRectInLocalSVGCoordinates(const LayoutObject& object) {
  if (object.IsSVGHiddenContainer()) {
    return gfx::RectF();
  }
  gfx::RectF visual_rect = DecoratedBoundingBoxWithMarkers(object);
  // ComputeVisualRectForText().
  if (object.IsSVGText() && !object.ObjectBoundingBox().IsEmpty()) {
    if (const ShadowList* const text_shadow = object.Style().TextShadow()) {
      visual_rect.Outset(text_shadow->RectOutsetsIncludingOriginal());
    }
  }
  return visual_rect;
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
