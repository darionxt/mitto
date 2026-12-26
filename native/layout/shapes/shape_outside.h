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
// What a float makes of its shape-outside.
//
// Blink keeps the shape beside the float's box and makes it again when the box
// gets another size. Here a float that is placed makes it for its exclusion.
//
// Upstream: third_party/blink/renderer/core/layout/shapes/shape_outside_info.h

#ifndef MITTO_LAYOUT_SHAPES_SHAPE_OUTSIDE_H_
#define MITTO_LAYOUT_SHAPES_SHAPE_OUTSIDE_H_

#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/shapes/shape.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class ComputedStyle;
class ShapeValue;

// The box of a float that its shape is in.
ShapeBox ReferenceBoxOfShape(const ShapeValue& shape_outside);

// `style` is a float's, with a shape-outside. The size of the reference box is
// in `writing_mode`, the one of the float's containing block, and shape-margin
// takes its percentages of `percentage_resolution_inline_size`.
//
// Null for an image, which no Page loads, and for the shapes that
// Shape::Create() does not make.
scoped_refptr<const Shape> CreateShapeOutside(
    const ComputedStyle& style,
    const LogicalSize& reference_box_size,
    WritingMode writing_mode,
    LayoutUnit percentage_resolution_inline_size);

}  // namespace mitto

#endif  // MITTO_LAYOUT_SHAPES_SHAPE_OUTSIDE_H_
