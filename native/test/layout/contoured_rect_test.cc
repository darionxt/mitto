// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Which quads a rect with corners that need not be round has a part of. Blink
// tests this through what it paints.

#include "mitto/geometry/contoured_rect.h"

#include "mitto/geometry/float_rounded_rect.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/quad_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

gfx::QuadF QuadAt(float x, float y) {
  return gfx::QuadF(gfx::RectF(x, y, 1, 1));
}

// On the diagonal from the top left corner.
gfx::QuadF QuadAt(float place) {
  return QuadAt(place, place);
}

FloatRoundedRect RoundedRect(const gfx::RectF& rect, float radius) {
  const gfx::SizeF size(radius, radius);
  return FloatRoundedRect(rect, {.top_left = size,
                                 .top_right = size,
                                 .bottom_left = size,
                                 .bottom_right = size});
}

ContouredRect::CornerCurvature Uniform(float curvature) {
  return {.top_left = curvature,
          .top_right = curvature,
          .bottom_left = curvature,
          .bottom_right = curvature};
}

// 100px wide and high, with corners of 50px.
ContouredRect Outer(float curvature) {
  return ContouredRect(RoundedRect(gfx::RectF(0, 0, 100, 100), 50),
                       Uniform(curvature));
}

// The inside of borders of 10px of that.
ContouredRect Inner(float curvature) {
  ContouredRect rect(RoundedRect(gfx::RectF(10, 10, 80, 80), 40),
                     Uniform(curvature));
  rect.SetOriginRect(Outer(curvature).AsRoundedRect());
  return rect;
}

}  // namespace

TEST(ContouredRectTest, IntersectsQuad) {
  // From 0,50 to 50,0.
  EXPECT_FALSE(Outer(1).IntersectsQuad(QuadAt(24)));
  EXPECT_TRUE(Outer(1).IntersectsQuad(QuadAt(24.25f)));
  // The circle around 50,50 is at 14.64 there, and the one around 0,0, which
  // the corner is scooped out by, at 35.36.
  EXPECT_FALSE(Outer(2).IntersectsQuad(QuadAt(13.5f)));
  EXPECT_TRUE(Outer(2).IntersectsQuad(QuadAt(13.75f)));
  EXPECT_FALSE(Outer(0.5f).IntersectsQuad(QuadAt(34.25f)));
  EXPECT_TRUE(Outer(0.5f).IntersectsQuad(QuadAt(34.5f)));
  // The squircle is at 7.96, and the curve that goes in as far at 42.04.
  EXPECT_FALSE(Outer(4).IntersectsQuad(QuadAt(6.75f)));
  EXPECT_TRUE(Outer(4).IntersectsQuad(QuadAt(7.25f)));
  EXPECT_FALSE(Outer(0.25f).IntersectsQuad(QuadAt(40.75f)));
  EXPECT_TRUE(Outer(0.25f).IntersectsQuad(QuadAt(41.25f)));

  // A line that goes down by 1/16.384px for each pixel, and so is up to 0.023px
  // above the bottom of this one.
  const ContouredRect shallow(
      FloatRoundedRect(gfx::RectF(0, 0, 100, 100),
                       {.top_left = gfx::SizeF(64, 3.90625f)}),
      Uniform(1));
  EXPECT_TRUE(shallow.IntersectsQuad(QuadAt(47, 0)));
  EXPECT_FALSE(shallow.IntersectsQuad(QuadAt(46, 0)));

  // Straight corners, which are all of the rect, and the ones that are cut out
  // of it, up to its middle.
  constexpr float kStraight = ContouredRect::CornerCurvature::kStraight;
  constexpr float kNotch = ContouredRect::CornerCurvature::kNotch;
  EXPECT_TRUE(Outer(kStraight).IntersectsQuad(QuadAt(0)));
  EXPECT_FALSE(Outer(kStraight).IntersectsQuad(QuadAt(-1)));
  EXPECT_FALSE(Outer(kNotch).IntersectsQuad(QuadAt(30)));
  // A notch is drawn as a curve, at 39.97, as 1 / kNotch is a little less than
  // kStraight.
  const ContouredRect notched(RoundedRect(gfx::RectF(0, 0, 100, 100), 40),
                              Uniform(kNotch));
  EXPECT_FALSE(notched.IntersectsQuad(QuadAt(38.75f)));
  EXPECT_TRUE(notched.IntersectsQuad(QuadAt(39.25f)));
}

TEST(ContouredRectTest, IntersectsQuadInsideBorders) {
  // The line of the bevel is 10px from the one outside, from 64.14,0.
  EXPECT_FALSE(Inner(1).IntersectsQuad(QuadAt(31)));
  EXPECT_TRUE(Inner(1).IntersectsQuad(QuadAt(31.25f)));
  // The circle that the corner is scooped out by has a radius of 60px, and so
  // is at 42.43.
  EXPECT_FALSE(Inner(0.5f).IntersectsQuad(QuadAt(41.25f)));
  EXPECT_TRUE(Inner(0.5f).IntersectsQuad(QuadAt(41.75f)));
  // The lines of two corners meet at 14.14,50.
  EXPECT_FALSE(Inner(1).IntersectsQuad(QuadAt(12.5f, 49.5f)));
  EXPECT_TRUE(Inner(1).IntersectsQuad(QuadAt(13.5f, 49.5f)));
  EXPECT_TRUE(Inner(1).IntersectsQuad(QuadAt(50)));

  // The edges of the rect, between smaller corners.
  ContouredRect small(RoundedRect(gfx::RectF(10, 10, 80, 80), 10), Uniform(1));
  small.SetOriginRect(RoundedRect(gfx::RectF(0, 0, 100, 100), 20));
  EXPECT_FALSE(small.IntersectsQuad(QuadAt(8.5f, 50)));
  EXPECT_TRUE(small.IntersectsQuad(QuadAt(9.5f, 50)));

  // Borders that are as wide as the corner leave no radius inside, but the line
  // is as far from the one outside there too, from 120.71,0.
  ContouredRect wide(FloatRoundedRect(gfx::RectF(50, 50, 100, 100)),
                     Uniform(1));
  wide.SetOriginRect(RoundedRect(gfx::RectF(0, 0, 200, 200), 50));
  EXPECT_FALSE(wide.IntersectsQuad(QuadAt(59.25f)));
  EXPECT_TRUE(wide.IntersectsQuad(QuadAt(59.5f)));
}

}  // namespace mitto
