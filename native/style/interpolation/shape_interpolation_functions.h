// Copyright 2016 The Chromium Authors
// Copyright 2026 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How a shape such as circle(), path() or shape() goes over into another one
// that is made in the same way, for each property that takes shapes.
//
// Upstream: third_party/blink/renderer/core/animation/basic_shape_interpolation_functions.h
// Upstream: third_party/blink/renderer/core/animation/shape_interpolation_functions.h
// Upstream: third_party/blink/renderer/core/animation/shape_property_functions.h

#ifndef MITTO_STYLE_INTERPOLATION_SHAPE_INTERPOLATION_FUNCTIONS_H_
#define MITTO_STYLE_INTERPOLATION_SHAPE_INTERPOLATION_FUNCTIONS_H_

#include <memory>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/interpolation/interpolation_value.h"

namespace mitto {

class CssLengthResolver;

// A shape, and the box that it is in: kInvalid for a property without one.
struct ShapeInBox {
  scoped_refptr<const CssValue> shape;
  CssValueId box;
};

// That of a property but for border-shape, whose `value` is any that it takes,
// so the shape may be none.
ShapeInBox ShapeInBoxOf(CssPropertyId property_id, const CssValue& value);
// The property's value for one.
scoped_refptr<const CssValue> ValueOfShape(CssPropertyId property_id,
                                           const ShapeInBox& shape);

// circle(), ellipse(), polygon(), inset(), rect() and xywh(), or no value for
// any other one and for a radius that is a keyword.
InterpolationValue ConvertBasicShape(const ShapeInBox& shape);
// shape(), and a path() as the shape() that it is, or no value for any other
// one.
InterpolationValue ConvertShapeCommands(const ShapeInBox& shape,
                                        const CssLengthResolver& resolver);

// The rest is for what either of the two gives.

// Whether both are made in the same way, without which they do not go over.
bool AreShapesCompatible(const NonInterpolableValue& a,
                         const NonInterpolableValue& b);
ShapeInBox CreateShape(const InterpolableValue& interpolable_value,
                       const NonInterpolableValue& non_interpolable_value,
                       const CssLengthResolver& resolver);

}  // namespace mitto

#endif  // MITTO_STYLE_INTERPOLATION_SHAPE_INTERPOLATION_FUNCTIONS_H_
