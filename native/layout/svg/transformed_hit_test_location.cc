// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/transformed_hit_test_location.cc

#include "mitto/layout/svg/transformed_hit_test_location.h"

#include "mitto/geometry/affine_transform.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"

namespace mitto {

TransformedHitTestLocation::TransformedHitTestLocation(
    const HitTestLocation& location,
    const AffineTransform& transform) {
  if (transform.IsIdentity()) {
    location_ = &location;
  } else if (transform.IsInvertible()) {
    Transform(location, transform.Inverse());
  }
}

TransformedHitTestLocation::TransformedHitTestLocation(
    const HitTestLocation& location,
    const AffineTransform& transform,
    InverseTag tag) {
  if (transform.IsIdentity()) {
    location_ = &location;
  } else {
    Transform(location, transform);
  }
}

TransformedHitTestLocation::~TransformedHitTestLocation() = default;

void TransformedHitTestLocation::Transform(const HitTestLocation& location,
                                           const AffineTransform& transform) {
  const gfx::PointF transformed_point =
      transform.MapPoint(location.TransformedPoint());
  if (location.IsRectBasedTest()) [[unlikely]] {
    storage_.emplace(transformed_point,
                     transform.MapQuad(location.TransformedRect()));
  } else {
    const gfx::RectF mapped_rect =
        transform.MapRect(gfx::RectF(location.BoundingBox()));
    if (mapped_rect.width() < 1 || mapped_rect.height() < 1) {
      // Specify |bounding_box| argument even if |location| is not rect-based.
      // Without it, HitTestLocation would have 1x1 bounding box, and it would
      // be mapped to NxN screen pixels if scaling factor is N.
      storage_.emplace(transformed_point,
                       PhysicalRect::EnclosingRect(mapped_rect));
    } else {
      storage_.emplace(transformed_point);
    }
  }
  location_ = &*storage_;
}

}  // namespace mitto
