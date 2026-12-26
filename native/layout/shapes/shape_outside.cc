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
// Upstream: third_party/blink/renderer/core/layout/shapes/shape_outside_info.cc

#include "mitto/layout/shapes/shape_outside.h"

#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/contoured_border_geometry.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/style/basic_shape.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/style_paint_types.h"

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
  const PhysicalRect reference_box(
      PhysicalOffset(), ToPhysicalSize(reference_box_size, writing_mode));
  return Shape::CreateForLayoutBox(ContouredBorder(style, reference_box),
                                   writing_mode, margin);
}

}  // namespace mitto
