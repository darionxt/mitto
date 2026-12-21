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
// A point, a quad or a transform carried across the coordinate spaces of
// boxes, as Blink's TransformState carries them for its mappings: offsets
// add up until a transform comes, which maps what is carried or, for
// preserve-3d, multiplies into the transform carried along.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/transform_state.h
// Upstream: third_party/blink/renderer/core/layout/geometry/transform_state.cc

#ifndef MITTO_LAYOUT_GEOMETRY_TRANSFORM_STATE_H_
#define MITTO_LAYOUT_GEOMETRY_TRANSFORM_STATE_H_

#include <memory>

#include "base/check.h"
#include "mitto/geometry/physical_offset.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/transform.h"

namespace mitto {

class TransformState {
 public:
  enum TransformDirection {
    kApplyTransformDirection,
    kUnapplyInverseTransformDirection
  };
  enum TransformAccumulation { kFlattenTransform, kAccumulateTransform };

  TransformState(TransformDirection mapping_direction,
                 const gfx::PointF& p,
                 const gfx::QuadF& quad)
      : last_planar_point_(p),
        last_planar_quad_(quad),
        force_accumulating_transform_(false),
        map_point_(true),
        map_quad_(true),
        direction_(mapping_direction) {}

  TransformState(TransformDirection mapping_direction, const gfx::PointF& p)
      : last_planar_point_(p),
        force_accumulating_transform_(false),
        map_point_(true),
        map_quad_(false),
        direction_(mapping_direction) {}

  TransformState(TransformDirection mapping_direction, const gfx::QuadF& quad)
      : last_planar_quad_(quad),
        force_accumulating_transform_(false),
        map_point_(false),
        map_quad_(true),
        direction_(mapping_direction) {}

  // Accumulate a transform but don't map any points directly.
  explicit TransformState(TransformDirection mapping_direction)
      : accumulated_transform_(std::make_unique<gfx::Transform>()),
        force_accumulating_transform_(true),
        map_point_(false),
        map_quad_(false),
        direction_(mapping_direction) {}

  TransformState(const TransformState& other) { *this = other; }
  TransformState& operator=(const TransformState&);

  // Note: this overrides the quad and ignores any accumulatedOffset.
  // If it's desired to include the offset, call flatten() first.
  void SetQuad(const gfx::QuadF& quad) {
    DCHECK(!accumulated_transform_ || accumulated_transform_->IsIdentity());
    // FIXME: this assumes that the quad being added is in the coordinate system
    // of the current state.  This breaks if we're simultaneously mapping a
    // point.  https://bugs.webkit.org/show_bug.cgi?id=106680
    DCHECK(!map_point_);
    accumulated_offset_ = PhysicalOffset();
    last_planar_quad_ = quad;
  }

  void Move(const PhysicalOffset& offset,
            TransformAccumulation accumulate = kFlattenTransform);
  void ApplyTransform(const gfx::Transform& transform_from_container,
                      TransformAccumulation = kFlattenTransform);
  void Flatten();

  // Return the coords of the point or quad in the last flattened layer
  gfx::PointF LastPlanarPoint() const { return last_planar_point_; }
  gfx::QuadF LastPlanarQuad() const { return last_planar_quad_; }

  // Return the point or quad mapped through the current transform
  PhysicalOffset MappedPoint() const;
  gfx::QuadF MappedQuad() const;

  // Return the accumulated transform.
  const gfx::Transform& AccumulatedTransform() const;

  TransformDirection Direction() const { return direction_; }

 private:
  void TranslateTransform(const PhysicalOffset&);
  void TranslateMappedCoordinates(const PhysicalOffset&);
  void FlattenWithTransform(const gfx::Transform&);
  void ApplyAccumulatedOffset();

  gfx::PointF last_planar_point_;
  gfx::QuadF last_planar_quad_;

  // We only allocate the transform if we need to
  std::unique_ptr<gfx::Transform> accumulated_transform_;
  PhysicalOffset accumulated_offset_;
  bool force_accumulating_transform_;
  bool map_point_, map_quad_;
  TransformDirection direction_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_TRANSFORM_STATE_H_
