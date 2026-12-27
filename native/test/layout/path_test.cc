// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Paths, which motion paths follow and clip-path clips to: Blink's case, with
// lines for its curves, and ours of the points along a path, where its shapes
// start and what is inside it and its stroke.
//
// Upstream: third_party/blink/renderer/platform/geometry/path_test.cc

#include "mitto/geometry/path.h"

#include <cmath>
#include <string>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/geometry/affine_transform.h"
#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/geometry/path_builder.h"
#include "mitto/geometry/stroke_data.h"
#include "mitto/test/unit_test.h"
#include "third_party/skia/include/core/SkMatrix.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkPathTypes.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/vector2d_f.h"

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

TEST(PathTest, WhatIsInsideByAnotherFillType) {
  PathBuilder builder;
  builder.AddRect(gfx::RectF(0, 0, 100, 100))
      .AddRect(gfx::RectF(25, 25, 50, 50));
  const Path path = builder.Finalize();
  EXPECT_TRUE(path.Contains(gfx::PointF(50, 50), SkPathFillType::kWinding));
  EXPECT_FALSE(path.Contains(gfx::PointF(50, 50), SkPathFillType::kEvenOdd));
  EXPECT_TRUE(path.Contains(gfx::PointF(10, 10), SkPathFillType::kEvenOdd));

  const gfx::QuadF inner(gfx::RectF(40, 40, 20, 20));
  EXPECT_TRUE(path.Intersects(inner, SkPathFillType::kWinding));
  EXPECT_FALSE(path.Intersects(inner, SkPathFillType::kEvenOdd));
}

TEST(PathTest, WhatIsInAStroke) {
  PathBuilder builder;
  builder.MoveTo(gfx::PointF(10, 10))
      .LineTo(gfx::PointF(110, 10))
      .LineTo(gfx::PointF(110, 60));
  const Path path = builder.Finalize();
  const auto contains = [&path](const StrokeData& stroke, float x, float y) {
    return path.StrokeContains(gfx::PointF(x, y), stroke, AffineTransform());
  };

  StrokeData stroke;
  stroke.thickness = 10;
  EXPECT_TRUE(contains(stroke, 50, 14));
  EXPECT_FALSE(contains(stroke, 50, 16));
  EXPECT_FALSE(contains(stroke, 6, 10));
  // The corner of the miter.
  EXPECT_TRUE(contains(stroke, 114, 6));

  stroke.line_cap = SkPaint::kSquare_Cap;
  stroke.line_join = SkPaint::kBevel_Join;
  EXPECT_TRUE(contains(stroke, 6, 10));
  EXPECT_FALSE(contains(stroke, 114, 6));

  // A dash of 20 and a gap of 10, from 5 past the start of the dash.
  stroke.line_cap = SkPaint::kButt_Cap;
  stroke.SetLineDash({20, 10}, 5);
  EXPECT_TRUE(contains(stroke, 24, 10));
  EXPECT_FALSE(contains(stroke, 26, 10));
  EXPECT_FALSE(contains(stroke, 34, 10));
  EXPECT_TRUE(contains(stroke, 36, 10));
}

TEST(PathTest, OddNumberOfDashes) {
  PathBuilder builder;
  builder.MoveTo(gfx::PointF(0, 0)).LineTo(gfx::PointF(100, 0));
  const Path path = builder.Finalize();
  StrokeData stroke;
  stroke.thickness = 2;
  // 10 and a gap of 5, 20 and a gap of 10, 5 and a gap of 20.
  stroke.SetLineDash({10, 5, 20}, 0);
  std::string dashes;
  for (int x = 2; x < 80; x += 5) {
    dashes += path.StrokeContains(gfx::PointF(x, 0), stroke, AffineTransform())
                  ? '-'
                  : ' ';
  }
  EXPECT_EQ(dashes, "-- ----  -    --");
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

// The quads are of 1x1, as those of hit tests are, and where it matters their
// centers are outside the path.
TEST(PathTest, IntersectsQuad) {
  const auto quad_at = [](float x, float y) {
    return gfx::QuadF(gfx::RectF(x, y, 1, 1));
  };

  const Path rect = Path::MakeRect(gfx::RectF(0, 0, 10, 10));
  EXPECT_TRUE(rect.Intersects(quad_at(5, 5)));
  EXPECT_TRUE(rect.Intersects(quad_at(9.75f, 5)));
  EXPECT_TRUE(rect.Intersects(quad_at(9.75f, 9.75f)));
  EXPECT_FALSE(rect.Intersects(quad_at(20, 5)));
  // It touches a side or a corner alone, from outside and from inside.
  EXPECT_FALSE(rect.Intersects(quad_at(10, 5)));
  EXPECT_FALSE(rect.Intersects(quad_at(10, 10)));
  EXPECT_TRUE(rect.Intersects(quad_at(9, 9)));

  // The path is in the quad.
  EXPECT_TRUE(Path::MakeEllipse(gfx::PointF(0.25f, 0.25f), 0.125f, 0.125f)
                  .Intersects(quad_at(0, 0)));
  EXPECT_FALSE(Path().Intersects(quad_at(0, 0)));

  // A hole, which the other fill type does not have.
  PathBuilder builder;
  builder.SetFillType(SkPathFillType::kEvenOdd)
      .AddRect(gfx::RectF(0, 0, 100, 100))
      .AddRect(gfx::RectF(25, 25, 50, 50));
  const Path even_odd = builder.Finalize();
  EXPECT_FALSE(even_odd.Intersects(quad_at(50, 50)));
  EXPECT_FALSE(even_odd.Intersects(quad_at(25, 50)));
  EXPECT_TRUE(even_odd.Intersects(quad_at(24.75f, 50)));
  builder.SetFillType(SkPathFillType::kWinding)
      .AddRect(gfx::RectF(0, 0, 100, 100))
      .AddRect(gfx::RectF(25, 25, 50, 50));
  EXPECT_TRUE(builder.Finalize().Intersects(quad_at(50, 50)));
}

TEST(PathTest, IntersectsQuadAtSlopesAndCurves) {
  const auto quad_at = [](float x, float y) {
    return gfx::QuadF(gfx::RectF(x, y, 1, 1));
  };

  // Under the line from corner to corner, which closes the path.
  PathBuilder builder;
  builder.MoveTo(gfx::PointF(0, 100))
      .LineTo(gfx::PointF(100, 100))
      .LineTo(gfx::PointF(100, 0));
  const Path triangle = builder.Finalize();
  EXPECT_TRUE(triangle.Intersects(quad_at(48.75f, 50)));
  EXPECT_FALSE(triangle.Intersects(quad_at(48, 50)));

  // The circle is at 85.36,85.36 there.
  const Path circle = Path::MakeEllipse(gfx::PointF(50, 50), 50, 50);
  EXPECT_TRUE(circle.Intersects(quad_at(85.25f, 85.25f)));
  EXPECT_FALSE(circle.Intersects(quad_at(85.5f, 85.5f)));

  // The curve goes down to 50,75.
  builder.MoveTo(gfx::PointF(0, 0))
      .CubicTo(gfx::PointF(0, 100), gfx::PointF(100, 100), gfx::PointF(100, 0))
      .Close();
  const Path cubic = builder.Finalize();
  EXPECT_TRUE(cubic.Intersects(quad_at(49.5f, 74.75f)));
  EXPECT_FALSE(cubic.Intersects(quad_at(49.5f, 75.25f)));
  // And this one to 50,50.
  builder.MoveTo(gfx::PointF(0, 0))
      .QuadTo(gfx::PointF(50, 100), gfx::PointF(100, 0))
      .Close();
  const Path quadratic = builder.Finalize();
  EXPECT_TRUE(quadratic.Intersects(quad_at(49.5f, 49.75f)));
  EXPECT_FALSE(quadratic.Intersects(quad_at(49.5f, 50.25f)));

  // The circle goes through 30000,40000, and a corner of the first pixel is
  // 0.25px inside of it.
  const Path large = Path::MakeEllipse(gfx::PointF(), 50000, 50000);
  EXPECT_TRUE(large.Intersects(quad_at(29999.75f, 39999.875f)));
  EXPECT_FALSE(large.Intersects(quad_at(30000.25f, 40000.125f)));

  // Neither of these has an area, though the second one goes beyond its end and
  // comes back.
  const gfx::QuadF thin(gfx::RectF(0, 0, 1000000, 1));
  builder.MoveTo(gfx::PointF(0, 0))
      .QuadTo(gfx::PointF(0, 0), gfx::PointF(1000000, 0))
      .Close();
  EXPECT_FALSE(builder.Finalize().Intersects(thin));
  builder.MoveTo(gfx::PointF(0, 0.25f))
      .CubicTo(gfx::PointF(3000000, 0.25f), gfx::PointF(1000000, 0.25f),
               gfx::PointF(1000000, 0.25f))
      .Close();
  EXPECT_FALSE(builder.Finalize().Intersects(thin));

  // A path without an area has nothing in common with anything.
  builder.MoveTo(gfx::PointF(0, 50)).LineTo(gfx::PointF(100, 50)).Close();
  EXPECT_FALSE(builder.Finalize().Intersects(quad_at(50, 49.75f)));
}

TEST(PathTest, IntersectsTransformedQuad) {
  const Path rect = Path::MakeRect(gfx::RectF(0, 0, 100, 100));
  // On its corner, with the sides in either order.
  const gfx::PointF top(50, -1.75f);
  const gfx::PointF right(51, -0.75f);
  const gfx::PointF bottom(50, 0.25f);
  const gfx::PointF left(49, -0.75f);
  EXPECT_TRUE(rect.Intersects(gfx::QuadF(top, right, bottom, left)));
  EXPECT_TRUE(rect.Intersects(gfx::QuadF(top, left, bottom, right)));
  gfx::QuadF touching(top, right, bottom, left);
  touching += gfx::Vector2dF(0, -0.25f);
  EXPECT_FALSE(rect.Intersects(touching));

  // With two corners at one point, as a projection leaves them that has both
  // behind the viewer.
  gfx::QuadF triangle(gfx::PointF(100, 50), gfx::PointF(100, 50),
                      gfx::PointF(110, 60), gfx::PointF(100, 70));
  EXPECT_FALSE(rect.Intersects(triangle));
  triangle += gfx::Vector2dF(-1, 0);
  EXPECT_TRUE(rect.Intersects(triangle));
  triangle += gfx::Vector2dF(-50, 0);
  EXPECT_TRUE(rect.Intersects(triangle));

  // Or at different ones. The rect has all of what is up to 10px from the near
  // side, which is a large part of the pixel, but not of the quad.
  constexpr float kFar = 1 << 23;
  gfx::QuadF at_horizon(gfx::PointF(-kFar, kFar), gfx::PointF(kFar, kFar),
                        gfx::PointF(60, 90), gfx::PointF(40, 90));
  EXPECT_TRUE(rect.Intersects(at_horizon));
  at_horizon += gfx::Vector2dF(0, 10);
  EXPECT_FALSE(rect.Intersects(at_horizon));

  // Of a box that is scaled up, and down.
  EXPECT_TRUE(
      rect.Intersects(gfx::QuadF(gfx::RectF(99.996f, 50, 0.01f, 0.01f))));
  EXPECT_FALSE(rect.Intersects(gfx::QuadF(gfx::RectF(100, 50, 0.01f, 0.01f))));
  EXPECT_TRUE(rect.Intersects(gfx::QuadF(gfx::RectF(-900, -900, 1000, 1000))));
  // The floats of its far corners have no digits for the small rect.
  EXPECT_TRUE(Path::MakeRect(gfx::RectF(-0.015625f, 0, 0.0078125f, 1))
                  .Intersects(gfx::QuadF(gfx::RectF(-1000000, 0, 1000000, 1))));
  // One without an area.
  EXPECT_FALSE(rect.Intersects(gfx::QuadF(gfx::RectF(50, 50, 0, 1))));
}

TEST(PathTest, IntersectsQuadOutsideClipOuts) {
  const auto quad_at = [](float x, float y) {
    return gfx::QuadF(gfx::RectF(x, y, 1, 1));
  };
  const Path rect = Path::MakeRect(gfx::RectF(0, 10, 100, 90));

  const Path left_half[] = {Path::MakeRect(gfx::RectF(-10, 0, 60, 120))};
  EXPECT_TRUE(rect.Intersects(quad_at(60, 50), left_half));
  EXPECT_FALSE(rect.Intersects(quad_at(20, 50), left_half));
  EXPECT_FALSE(rect.Intersects(quad_at(49, 50), left_half));
  EXPECT_TRUE(rect.Intersects(quad_at(49.25f, 50), left_half));
  EXPECT_FALSE(rect.Intersects(quad_at(60, 5), left_half));
  // Only a corner of the quad is in the rect and right of the clip-out, so not
  // the middle of what it has of either edge.
  EXPECT_TRUE(rect.Intersects(quad_at(49.25f, 9.25f), left_half));
  EXPECT_FALSE(rect.Intersects(quad_at(49.25f, 9), left_half));

  // The same between two clip-outs, which cross.
  const Path but_bottom_right[] = {
      Path::MakeRect(gfx::RectF(-10, 0, 60, 120)),
      Path::MakeRect(gfx::RectF(-10, 0, 120, 50)),
  };
  EXPECT_TRUE(rect.Intersects(quad_at(49.25f, 49.25f), but_bottom_right));
  EXPECT_FALSE(rect.Intersects(quad_at(49, 49), but_bottom_right));
  EXPECT_TRUE(rect.Intersects(quad_at(60, 60), but_bottom_right));

  // Far from 0,0, where the next float is 1/128 away. The rect ends at the
  // quad's left side, or 1/64px right of it, and the clip-out is next to it.
  const Path clip_out[] = {
      Path::MakeRect(gfx::RectF(65536.0078125f, 0, 10, 10))};
  EXPECT_FALSE(Path::MakeRect(gfx::RectF(65526, 0, 10, 10))
                   .Intersects(quad_at(65536, 5), clip_out));
  EXPECT_TRUE(Path::MakeRect(gfx::RectF(65526, 0, 10.015625f, 10))
                  .Intersects(quad_at(65536, 5), clip_out));

  const Path all[] = {Path::MakeRect(gfx::RectF(-10, 0, 120, 120))};
  EXPECT_FALSE(rect.Intersects(quad_at(50, 50), all));
  EXPECT_FALSE(rect.Intersects(quad_at(99.5f, 99.5f), all));
}

}  // namespace mitto
