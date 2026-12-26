// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Rotations in space, how one goes over into another, and what two do together.
//
// Upstream: third_party/blink/renderer/platform/transforms/rotation.h

#ifndef MITTO_STYLE_ROTATION_H_
#define MITTO_STYLE_ROTATION_H_

#include "ui/gfx/geometry/vector3d_f.h"

namespace mitto {

struct Rotation {
  // Of any length. One of none does not turn, and goes over into a rotation
  // around any other axis.
  gfx::Vector3dF axis;
  // In degrees.
  double angle = 0;
};

// The rotation at `progress` of the way from `from` to `to`: by the angle
// where they have an axis in common, or else on the shortest way.
Rotation Slerp(const Rotation& from, const Rotation& to, double progress);

// `a` and then `b`.
Rotation AddRotations(const Rotation& a, const Rotation& b);

}  // namespace mitto

#endif  // MITTO_STYLE_ROTATION_H_
