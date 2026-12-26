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

#include "base/check.h"
#include "mitto/geometry/stroke_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/svg/layout_svg_root.h"
#include "mitto/layout/svg/svg_length_functions.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "third_party/skia/include/core/SkPaint.h"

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

StrokeData StrokeDataFor(const LayoutObject& object) {
  const ComputedStyle& style = object.Style();
  return {.thickness = StrokeWidthFor(object),
          .line_cap = static_cast<SkPaint::Cap>(style.CapStyle()),
          .line_join = static_cast<SkPaint::Join>(style.JoinStyle()),
          .miter_limit = style.StrokeMiterLimit()};
}

}  // namespace mitto::svg_layout_support
