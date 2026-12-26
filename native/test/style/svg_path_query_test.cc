// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The points along a path, as Blink works them out for <path>.
//
// Upstream: third_party/blink/renderer/core/svg/svg_path_query_test.cc

#include "mitto/style/svg_path_query.h"

#include <cmath>

#include "mitto/css/svg_path.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"

namespace mitto {

namespace {

bool IsNear(const gfx::PointF& a, const gfx::PointF& b) {
  constexpr float kTolerance = 0.0005f;
  return std::abs(a.x() - b.x()) <= kTolerance &&
         std::abs(a.y() - b.y()) <= kTolerance;
}

}  // namespace

TEST(SvgPathQueryTest, PointAtLength_ArcDecomposedToMultipleCubics) {
  const SvgPath path =
      *ParseSvgPath(u"M56.2,66.2a174.8,174.8,0,1,0,276.0,-2.0");

  constexpr float kStep = 7.80249691f;
  EXPECT_TRUE(IsNear(PointAtLengthOf(path, 0), gfx::PointF(56.200f, 66.200f)));
  EXPECT_TRUE(
      IsNear(PointAtLengthOf(path, kStep), gfx::PointF(51.594f, 72.497f)));
  EXPECT_TRUE(
      IsNear(PointAtLengthOf(path, 2 * kStep), gfx::PointF(47.270f, 78.991f)));
  EXPECT_TRUE(
      IsNear(PointAtLengthOf(path, 3 * kStep), gfx::PointF(43.239f, 85.671f)));
}

}  // namespace mitto
