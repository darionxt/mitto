// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/transform_helper.h
// Upstream: third_party/blink/renderer/core/layout/svg/transform_helper.cc

#ifndef MITTO_LAYOUT_SVG_TRANSFORM_HELPER_H_
#define MITTO_LAYOUT_SVG_TRANSFORM_HELPER_H_

#include "base/memory/stack_allocated.h"
#include "mitto/geometry/affine_transform.h"

namespace gfx {
class RectF;
}  // namespace gfx

namespace mitto {

class ComputedStyle;
class LayoutObject;

namespace transform_helper {

// Returns true if the passed in ComputedStyle has a transform that needs to
// resolve against the reference box.
bool DependsOnReferenceBox(const ComputedStyle& style);

// Check if ComputedStyle has changed in a way that could be reflected in the
// transform reference box.
bool CheckReferenceBoxDependencies(const ComputedStyle& old_style,
                                   const ComputedStyle& style);

// Computes the reference box for the LayoutObject based on the
// 'transform-box'. Applies zoom if needed.
gfx::RectF ComputeReferenceBox(const LayoutObject& object);

// Blink's ComputeTransformIncludingMotion(), without a motion of
// <animateMotion>, which a Page does not run: the transform of the box by its
// 'transform*' properties, with any 3D components flattened to 2D.
AffineTransform ComputeTransform(const LayoutObject& object,
                                 const gfx::RectF& reference_box);

}  // namespace transform_helper

// The following enumeration is used to optimize cases where the scale is known
// to be invariant (see: LayoutSVGContainer::UpdateSVGLayout and
// LayoutSVGRoot). The value 'Full' can be used in the general case when the
// scale change is unknown, or known to have changed.
enum class SVGTransformChange {
  kNone,
  kScaleInvariant,
  kFull,
};

// Helper for computing ("classifying") a change to a transform using the
// categories defined above.
class SVGTransformChangeDetector {
  STACK_ALLOCATED();

 public:
  explicit SVGTransformChangeDetector(const AffineTransform& previous)
      : previous_transform_(previous) {}

  SVGTransformChange ComputeChange(const AffineTransform& current) const;

 private:
  const AffineTransform previous_transform_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_TRANSFORM_HELPER_H_
