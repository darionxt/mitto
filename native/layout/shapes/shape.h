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
// The shape of a float, which says how much of a line it keeps free of text.
//
// Upstream: third_party/blink/renderer/core/layout/shapes/shape.h

#ifndef MITTO_LAYOUT_SHAPES_SHAPE_H_
#define MITTO_LAYOUT_SHAPES_SHAPE_H_

#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class ContouredRect;
class CssValue;

struct LineSegment {
  LineSegment() = default;
  LineSegment(float logical_left, float logical_right)
      : logical_left(logical_left),
        logical_right(logical_right),
        is_valid(true) {}

  LayoutUnit logical_left;
  LayoutUnit logical_right;
  bool is_valid = false;
};

// A representation of a basic shape that enables layout code to determine how
// to break a line up into segments that will fit within or around a shape. The
// line is defined by a pair of logical Y coordinates and the computed segments
// are returned as pairs of logical X coordinates. The basic shape itself is
// defined in physical coordinates.
//
// Logical coordinates are line relative: those of the writing mode of the
// float's containing block, from left to right.
//
// The exclusion spaces of many layouts share one, and so none changes.
class Shape : public base::RefCounted<Shape> {
 public:
  // `basic_shape` is a computed value with its lengths times the zoom. Null for
  // one that Blink makes a raster image of: path(), shape() and a
  // polygon() with a radius.
  static scoped_refptr<const Shape> Create(const CssValue& basic_shape,
                                           const LogicalSize& logical_box_size,
                                           WritingMode writing_mode,
                                           float margin);
  // The shape of a box with rounded corners, in physical coordinates.
  static scoped_refptr<const Shape> CreateForLayoutBox(
      const ContouredRect& contoured_rect,
      WritingMode writing_mode,
      float margin);

  Shape(const Shape&) = delete;
  Shape& operator=(const Shape&) = delete;

  virtual LogicalRect ShapeMarginLogicalBoundingBox() const = 0;
  virtual LineSegment GetExcludedInterval(LayoutUnit logical_top,
                                          LayoutUnit logical_height) const = 0;

  bool LineOverlapsShapeMarginBounds(LayoutUnit line_top,
                                     LayoutUnit line_height) const;

 protected:
  friend class base::RefCounted<Shape>;

  explicit Shape(float margin);
  virtual ~Shape();

  float ShapeMargin() const { return margin_; }

 private:
  const float margin_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SHAPES_SHAPE_H_
