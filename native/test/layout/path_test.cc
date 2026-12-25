// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Paths, which motion paths follow: Blink's case, with lines for its curves,
// and ours of the points along a path and where its shapes start.
//
// Upstream: third_party/blink/renderer/platform/geometry/path_test.cc

#include "mitto/geometry/path.h"

#include <cmath>
#include <string>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

// To 1/100, as Skia measures curves in steps.
std::string Rounded(float value) {
  const double rounded = std::round(value * 100) / 100;
  return base::NumberToString(rounded == 0 ? 0 : rounded);
}

std::string Rounded(const gfx::PointF& point) {
  return base::StrCat({Rounded(point.x()), ",", Rounded(point.y())});
}

std::string Rounded(const PointAndTangent& point_and_tangent) {
  return base::StrCat({Rounded(point_and_tangent.point), " ",
                       Rounded(point_and_tangent.tangent_in_degrees)});
}

}  // namespace

TEST(PathTest, PointAtEndOfPath) {
  PathBuilder builder;
  builder.MoveTo(gfx::PointF(70, -48))
      .LineTo(gfx::PointF(230, 166))
      .MoveTo(gfx::PointF(230, 166))
      .LineTo(gfx::PointF(460, 470));
  const Path path = builder.Finalize();

  PointAndTangent point_and_tangent =
      path.PointAndNormalAtLength(path.length());
  EXPECT_EQ(Rounded(point_and_tangent.point), "460,470");
}

TEST(PathTest, PointsAlongARect) {
  const Path path = Path::MakeRect(gfx::RectF(10, 20, 200, 100));
  EXPECT_TRUE(path.IsClosed());
  EXPECT_EQ(Rounded(path.length()), "600");
  // From the upper left corner, clockwise.
  EXPECT_EQ(Rounded(path.PointAndNormalAtLength(0)), "10,20 0");
  EXPECT_EQ(Rounded(path.PointAndNormalAtLength(50)), "60,20 0");
  EXPECT_EQ(Rounded(path.PointAndNormalAtLength(250)), "210,70 90");
  EXPECT_EQ(Rounded(path.PointAndNormalAtLength(350)), "160,120 180");
  EXPECT_EQ(Rounded(path.PointAtLength(350)), "160,120");
  // Past the end, the first point, unturned.
  EXPECT_EQ(Rounded(path.PointAndNormalAtLength(700)), "10,20 0");
  EXPECT_EQ(path.BoundingRect(), gfx::RectF(10, 20, 200, 100));
}

TEST(PathTest, WhereShapesStart) {
  // A rounded rect at its upper left corner after the radius, clockwise.
  FloatRoundedRect rounded_rect(gfx::RectF(0, 0, 100, 50),
                                {.top_left = gfx::SizeF(10, 10)});
  const Path rounded = Path::MakeRoundedRect(rounded_rect);
  EXPECT_EQ(Rounded(rounded.PointAndNormalAtLength(0)), "10,0 0");

  // An ellipse at 3 o'clock, clockwise.
  const Path ellipse = Path::MakeEllipse(gfx::PointF(50, 50), 20, 10);
  EXPECT_EQ(Rounded(ellipse.PointAndNormalAtLength(0)), "70,50 90");

  const Path empty;
  EXPECT_TRUE(empty.IsEmpty());
  EXPECT_EQ(empty.length(), 0.0f);
}

}  // namespace mitto
