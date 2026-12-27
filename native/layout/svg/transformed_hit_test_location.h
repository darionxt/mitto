// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/svg/transformed_hit_test_location.h
// Upstream: third_party/blink/renderer/core/layout/svg/transformed_hit_test_location.cc

#ifndef MITTO_LAYOUT_SVG_TRANSFORMED_HIT_TEST_LOCATION_H_
#define MITTO_LAYOUT_SVG_TRANSFORMED_HIT_TEST_LOCATION_H_

#include <optional>

#include "base/check.h"
#include "base/memory/stack_allocated.h"
#include "mitto/layout/hit_test_location.h"

namespace mitto {

class AffineTransform;

// Helper class handling the application of a AffineTransform to a
// HitTestLocation - producing a new, transformed, HitTestLocation if needed.
//
// Encapsulates logic to avoid creating/copying the HitTestLocation for example
// if the AffineTransform is the identity.
class TransformedHitTestLocation {
  STACK_ALLOCATED();

 public:
  // The AffineTransform passed is expected to be the "forward"
  // transform. The inverse will computed and applied (as needed.)
  //
  // If the transform is singular, the bool operator will return
  // false, in which case the object cannot (must not) be used.
  TransformedHitTestLocation(const HitTestLocation& location,
                             const AffineTransform& transform);

  // The AffineTransform passed will be applied without computing the inverse.
  enum InverseTag { kDontComputeInverse };
  TransformedHitTestLocation(const HitTestLocation& location,
                             const AffineTransform& transform,
                             InverseTag tag);
  TransformedHitTestLocation(const TransformedHitTestLocation&) = delete;
  TransformedHitTestLocation& operator=(const TransformedHitTestLocation&) =
      delete;
  ~TransformedHitTestLocation();

  const HitTestLocation* operator->() const {
    DCHECK(location_);
    return location_;
  }
  const HitTestLocation& operator*() const {
    DCHECK(location_);
    return *location_;
  }
  explicit operator bool() const { return location_; }

 private:
  void Transform(const HitTestLocation& location,
                 const AffineTransform& transform);

  std::optional<HitTestLocation> storage_;
  // The location that was given, that in `storage_`, or null.
  const HitTestLocation* location_ = nullptr;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_SVG_TRANSFORMED_HIT_TEST_LOCATION_H_
