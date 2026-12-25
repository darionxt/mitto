// Copyright (C) 2011 Apple Inc.  All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The point and quad of a hit test as they map through the transforms of
// layers that preserve 3D, which flatten only where a layer that does not
// ends them. Transforms come from the boxes' styles here, as there are no
// paint property trees.
//
// Upstream: third_party/blink/renderer/core/paint/hit_testing_transform_state.h
// Upstream: third_party/blink/renderer/core/paint/hit_testing_transform_state.cc

#ifndef MITTO_LAYOUT_HIT_TESTING_TRANSFORM_STATE_H_
#define MITTO_LAYOUT_HIT_TESTING_TRANSFORM_STATE_H_

#include <optional>

#include "mitto/geometry/infinite_int_rect.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/geometry/vector2d_f.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

// Transforms (or the inverse) of the hit test location in the coordinate space
// of a layer that has been flattened, to the coordinate space of a descendant
// layer that preserves 3D.
class HitTestingTransformState {
  CPPGC_STACK_ALLOCATED();

 public:
  HitTestingTransformState(const gfx::PointF& p,
                           const gfx::QuadF& quad,
                           const PhysicalRect& area)
      : last_planar_point_(p),
        last_planar_quad_(quad),
        last_planar_area_(area != PhysicalRect(InfiniteIntRect())
                              ? std::make_optional(gfx::QuadF(gfx::RectF(area)))
                              : std::nullopt) {}

  HitTestingTransformState(const HitTestingTransformState&) = default;
  HitTestingTransformState& operator=(const HitTestingTransformState&) =
      default;

  void Translate(const gfx::Vector2dF&);
  void ApplyTransform(const gfx::Transform&);

  gfx::PointF MappedPoint() const;
  gfx::QuadF MappedQuad() const;
  PhysicalRect BoundsOfMappedQuad() const;
  PhysicalRect BoundsOfMappedArea() const;
  void Flatten();

  const gfx::Transform AccumulatedTransform() const {
    return accumulated_transform_;
  }

 private:
  PhysicalRect BoundsOfMappedQuadInternal(const gfx::QuadF&) const;

  gfx::PointF last_planar_point_;
  gfx::QuadF last_planar_quad_;
  std::optional<gfx::QuadF> last_planar_area_;
  gfx::Transform accumulated_transform_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_HIT_TESTING_TRANSFORM_STATE_H_
