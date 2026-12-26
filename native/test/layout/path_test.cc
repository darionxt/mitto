// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Paths, which motion paths follow and clip-path clips to: Blink's case, with
// lines for its curves, and ours of the points along a path, where its shapes
// start and what is inside it.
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
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPathTypes.h"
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

TEST(PathTest, WhatIsInside) {
  // Two squares, one in the other, both clockwise.
  const auto add_squares = [](PathBuilder& builder) {
    builder.AddRect(gfx::RectF(0, 0, 100, 100))
        .AddRect(gfx::RectF(25, 25, 50, 50));
  };
  PathBuilder winding;
  add_squares(winding);
  EXPECT_TRUE(winding.Finalize().Contains(gfx::PointF(50, 50)));

  PathBuilder even_odd;
  even_odd.SetFillType(SkPathFillType::kEvenOdd);
  add_squares(even_odd);
  even_odd.Transform(SkMatrix::Translate(200, 0).preScale(2, 2));
  const Path path = even_odd.Finalize();
  EXPECT_TRUE(path.Contains(gfx::PointF(210, 10)));
  EXPECT_FALSE(path.Contains(gfx::PointF(300, 100)));
  EXPECT_FALSE(path.Contains(gfx::PointF(10, 10)));
  EXPECT_FALSE(path.Contains(gfx::PointF(NAN, 10)));
}

TEST(PathTest, Curves) {
  PathBuilder builder;
  builder.MoveTo(gfx::PointF(0, 0))
      .QuadTo(gfx::PointF(100, 0), gfx::PointF(100, 100))
      .Close();
  // Its middle is at 75,25, over the line back.
  const Path quad = builder.Finalize();
  EXPECT_TRUE(quad.Contains(gfx::PointF(70, 30)));
  EXPECT_FALSE(quad.Contains(gfx::PointF(80, 20)));

  // A half circle over the line, clockwise, and one under it.
  builder.MoveTo(gfx::PointF(0, 50))
      .ArcTo(gfx::PointF(100, 50), 50, 50, 0, /*large_arc=*/false,
             /*sweep=*/true)
      .Close();
  const Path above = builder.Finalize();
  EXPECT_TRUE(above.Contains(gfx::PointF(50, 10)));
  EXPECT_FALSE(above.Contains(gfx::PointF(50, 90)));
  builder.MoveTo(gfx::PointF(0, 50))
      .ArcTo(gfx::PointF(100, 50), 50, 50, 0, /*large_arc=*/false,
             /*sweep=*/false)
      .Close();
  EXPECT_TRUE(builder.Finalize().Contains(gfx::PointF(50, 90)));

  builder.MoveTo(gfx::PointF(0, 0))
      .CubicTo(gfx::PointF(0, 100), gfx::PointF(100, 100), gfx::PointF(100, 0))
      .Close();
  const Path cubic = builder.Finalize();
  EXPECT_TRUE(cubic.Contains(gfx::PointF(50, 70)));
  EXPECT_FALSE(cubic.Contains(gfx::PointF(50, 80)));
}

}  // namespace mitto
