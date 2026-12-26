// Copyright (C) 2013 Adobe Systems Incorporated. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT,
// INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
// (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
// SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
// HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
// STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED
// OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The shape of a box with rounded corners, and that of inset().
//
// Upstream: third_party/blink/renderer/core/layout/shapes/box_shape.h

#ifndef MITTO_LAYOUT_SHAPES_BOX_SHAPE_H_
#define MITTO_LAYOUT_SHAPES_BOX_SHAPE_H_

#include "mitto/layout/geometry/contoured_rect.h"
#include "mitto/layout/shapes/shape.h"

namespace mitto {

class WritingModeConverter;

class BoxShape final : public Shape {
 public:
  // `bounds` is a logical rounded rectangle.
  BoxShape(const ContouredRect& bounds, float margin);

  LogicalRect ShapeMarginLogicalBoundingBox() const override;
  LineSegment GetExcludedInterval(LayoutUnit logical_top,
                                  LayoutUnit logical_height) const override;

  static ContouredRect ToLogical(const ContouredRect& rect,
                                 const WritingModeConverter& converter);

 private:
  ~BoxShape() override;

  ContouredRect ShapeMarginBounds() const;

  const ContouredRect bounds_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SHAPES_BOX_SHAPE_H_
