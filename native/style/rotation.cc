// Copyright (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/platform/transforms/rotation.cc

#include "mitto/style/rotation.h"

#include <cmath>
#include <optional>

#include "base/numerics/angle_conversions.h"
#include "mitto/style/blend.h"
#include "ui/gfx/geometry/quaternion.h"
#include "ui/gfx/geometry/vector3d_f.h"

namespace mitto {

namespace {

constexpr double kEpsilon = 1e-4;

// The angles of two rotations around the same axis.
struct CommonAxis {
  gfx::Vector3dF axis = {0, 0, 1};
  double angle_a = 0;
  double angle_b = 0;
};

gfx::Vector3dF NormalizeAxis(const gfx::Vector3dF& axis) {
  gfx::Vector3dF normalized;
  // One without a length has no angle, and so its direction does not matter.
  return axis.GetNormalized(&normalized) ? normalized : gfx::Vector3dF(0, 0, 1);
}

// Rotation::GetCommonAxis()
std::optional<CommonAxis> CommonAxisOf(const Rotation& a, const Rotation& b) {
  // The axis of a rotation by no angle still shows in what comes out, unless
  // the other one has an angle, and so a missing axis counts first.
  bool is_a_zero = a.axis.IsZero();
  bool is_b_zero = b.axis.IsZero();
  if (!is_a_zero && !is_b_zero) {
    is_a_zero = std::abs(a.angle) < kEpsilon;
    is_b_zero = std::abs(b.angle) < kEpsilon;
  }
  if (is_a_zero && is_b_zero) {
    return CommonAxis();
  }
  if (is_a_zero) {
    return CommonAxis{.axis = NormalizeAxis(b.axis), .angle_b = b.angle};
  }
  if (is_b_zero) {
    return CommonAxis{.axis = NormalizeAxis(a.axis), .angle_a = a.angle};
  }

  const double dot = gfx::DotProduct(a.axis, b.axis);
  if (dot < 0) {
    return std::nullopt;
  }
  const double error = std::abs(
      1 - (dot * dot) / (a.axis.LengthSquared() * b.axis.LengthSquared()));
  if (error > kEpsilon) {
    return std::nullopt;
  }
  return CommonAxis{
      .axis = NormalizeAxis(a.axis), .angle_a = a.angle, .angle_b = b.angle};
}

gfx::Quaternion QuaternionOf(const Rotation& rotation) {
  return gfx::Quaternion::FromAxisAngle(rotation.axis.x(), rotation.axis.y(),
                                        rotation.axis.z(),
                                        base::DegToRad(rotation.angle));
}

Rotation RotationOf(const gfx::Quaternion& quaternion) {
  return {.axis = NormalizeAxis(
              gfx::Vector3dF(quaternion.x(), quaternion.y(), quaternion.z())),
          .angle = base::RadToDeg(2 * std::acos(quaternion.w()))};
}

}  // namespace

Rotation Slerp(const Rotation& from, const Rotation& to, double progress) {
  if (const std::optional<CommonAxis> common = CommonAxisOf(from, to)) {
    return {.axis = common->axis,
            .angle = Blend(common->angle_a, common->angle_b, progress)};
  }
  return RotationOf(QuaternionOf(from).Slerp(QuaternionOf(to), progress));
}

Rotation AddRotations(const Rotation& a, const Rotation& b) {
  if (const std::optional<CommonAxis> common = CommonAxisOf(a, b)) {
    return {.axis = common->axis, .angle = common->angle_a + common->angle_b};
  }
  const gfx::Quaternion both = QuaternionOf(a) * QuaternionOf(b);
  // The other of the two that turn the same way has the smaller angle.
  return RotationOf(both.w() < 0 ? both.flip() : both);
}

}  // namespace mitto
