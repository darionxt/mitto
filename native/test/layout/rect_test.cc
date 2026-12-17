// Copyright 2019 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of sizes and rects, which are Blink's.
//
// Upstream: third_party/blink/renderer/platform/geometry/physical_size_test.cc
// Upstream: third_party/blink/renderer/core/layout/geometry/physical_rect_test.cc
// Upstream: third_party/blink/renderer/core/layout/geometry/logical_rect_test.cc

#include <limits>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/rect.h"

namespace mitto {

namespace {

TEST(PhysicalSizeTest, MultipleFloat) {
  EXPECT_EQ(PhysicalSize(100, 7), PhysicalSize(200, 14) * 0.5f);
  EXPECT_EQ(PhysicalSize(-100, -7), PhysicalSize(200, 14) * -0.5f);
  EXPECT_EQ(PhysicalSize(0, 0),
            PhysicalSize(200, 14) * std::numeric_limits<float>::quiet_NaN());
}

TEST(PhysicalSizeTest, ExpandedTo) {
  EXPECT_EQ(PhysicalSize(13, 7), PhysicalSize(13, 1).ExpandedTo({10, 7}));
  EXPECT_EQ(PhysicalSize(17, 1), PhysicalSize(13, 1).ExpandedTo({17, 1}));
}

TEST(PhysicalSizeTest, ShrunkTo) {
  EXPECT_EQ(PhysicalSize(10, 1), PhysicalSize(13, 1).ShrunkTo({10, 7}));
  EXPECT_EQ(PhysicalSize(13, -1), PhysicalSize(13, 1).ShrunkTo({14, -1}));
}

TEST(PhysicalSizeTest, FitToAspectRatioShrink) {
  PhysicalSize aspect_ratio(50000, 40000);
  EXPECT_EQ(PhysicalSize(1250, 1000),
            PhysicalSize(2000, 1000)
                .FitToAspectRatio(aspect_ratio, kAspectRatioFitShrink));
  EXPECT_EQ(PhysicalSize(1000, 800),
            PhysicalSize(1000, 2000)
                .FitToAspectRatio(aspect_ratio, kAspectRatioFitShrink));

  PhysicalSize aspect_ratio2(1140, 696);
  PhysicalSize ref_size(
      LayoutUnit(350),
      LayoutUnit(350).MulDiv(aspect_ratio2.height, aspect_ratio2.width));
  EXPECT_EQ(ref_size,
            ref_size.FitToAspectRatio(aspect_ratio2, kAspectRatioFitShrink));
}

TEST(PhysicalSizeTest, FitToAspectRatioGrow) {
  PhysicalSize aspect_ratio(50000, 40000);
  EXPECT_EQ(PhysicalSize(2000, 1600),
            PhysicalSize(2000, 1000)
                .FitToAspectRatio(aspect_ratio, kAspectRatioFitGrow));
  EXPECT_EQ(PhysicalSize(2500, 2000),
            PhysicalSize(1000, 2000)
                .FitToAspectRatio(aspect_ratio, kAspectRatioFitGrow));

  PhysicalSize aspect_ratio2(1140, 696);
  PhysicalSize ref_size(
      LayoutUnit(350),
      LayoutUnit(350).MulDiv(aspect_ratio2.height, aspect_ratio2.width));
  EXPECT_EQ(ref_size,
            ref_size.FitToAspectRatio(aspect_ratio2, kAspectRatioFitGrow));
}

TEST(PhysicalRectTest, AddOffset) {
  EXPECT_EQ(PhysicalRect(1, 2, 3, 4) + PhysicalOffset(5, 6),
            PhysicalRect(6, 8, 3, 4));
}

struct PhysicalOffsetRectUniteTestData {
  const char* test_case;
  PhysicalRect a;
  PhysicalRect b;
  PhysicalRect expected;
} physical_offset_rect_unite_test_data[] = {
    {"all_empty", {}, {}, {}},
    {"a empty", {}, {1, 2, 3, 4}, {1, 2, 3, 4}},
    {"b empty", {1, 2, 3, 4}, {}, {1, 2, 3, 4}},
    {"a larger", {100, 50, 300, 200}, {200, 50, 200, 200}, {100, 50, 300, 200}},
    {"b larger", {200, 50, 200, 200}, {100, 50, 300, 200}, {100, 50, 300, 200}},
    {"saturated width",
     {-1000, 0, 200, 200},
     {33554402, 500, 30, 100},
     {0, 0, 99999999, 600}},
    {"saturated height",
     {0, -1000, 200, 200},
     {0, 33554402, 100, 30},
     {0, 0, 200, 99999999}},
};

TEST(PhysicalRectTest, Unite) {
  for (const PhysicalOffsetRectUniteTestData& data :
       physical_offset_rect_unite_test_data) {
    SCOPED_TRACE(data.test_case);
    PhysicalRect actual = data.a;
    actual.Unite(data.b);
    auto expected = data.expected;
    EXPECT_EQ(expected, actual);
  }
}

TEST(PhysicalRectTest, SquaredDistanceTo) {
  PhysicalRect rect(0, 0, 200, 200);
  EXPECT_EQ(200, rect.SquaredDistanceTo(PhysicalOffset(-10, -10)))
      << "over the top-left corner";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(0, 0)))
      << "on the top-left corner";
  EXPECT_EQ(100, rect.SquaredDistanceTo(PhysicalOffset(10, -10)))
      << "over the top edge";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(10, 0)))
      << "on the top edge";
  EXPECT_EQ(200, rect.SquaredDistanceTo(PhysicalOffset(210, -10)))
      << "over the top-right corner";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(200, 0)))
      << "on the top-right corner";
  EXPECT_EQ(100, rect.SquaredDistanceTo(PhysicalOffset(210, 10)))
      << "over the right edge";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(200, 10)))
      << "on the right edge";
  EXPECT_EQ(200, rect.SquaredDistanceTo(PhysicalOffset(210, 210)))
      << "over the bottom-right corner";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(200, 200)))
      << "on the bottom-right corner";
  EXPECT_EQ(10000, rect.SquaredDistanceTo(PhysicalOffset(100, 300)))
      << "over the bottom edge";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(100, 200)))
      << "on the bottom edge";
  EXPECT_EQ(401, rect.SquaredDistanceTo(PhysicalOffset(-20, 201)))
      << "over the bottom-left corner";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(0, 200)))
      << "on the bottom-left corner";
  EXPECT_EQ(9, rect.SquaredDistanceTo(PhysicalOffset(-3, 100)))
      << "over the left edge";
  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(0, 3)))
      << "on the left edge";

  EXPECT_EQ(0, rect.SquaredDistanceTo(PhysicalOffset(10, 190))) << "contained";

  // Huge size
  rect = PhysicalRect(LayoutUnit(500), LayoutUnit(), LayoutUnit::Max(),
                      LayoutUnit());
  EXPECT_TRUE(rect.SquaredDistanceTo(PhysicalOffset(10, 0)) > 0);

  // Negative size
  rect = PhysicalRect(LayoutUnit(500), LayoutUnit(), LayoutUnit(-100),
                      LayoutUnit());
  EXPECT_EQ(1, rect.SquaredDistanceTo(PhysicalOffset(501, 0)));
}

TEST(PhysicalRectTest, InclusiveIntersect) {
  PhysicalRect rect(11, 12, 0, 0);
  EXPECT_TRUE(rect.InclusiveIntersect(PhysicalRect(11, 12, 13, 14)));
  EXPECT_EQ(rect, PhysicalRect(11, 12, 0, 0));

  rect = PhysicalRect(11, 12, 13, 14);
  EXPECT_TRUE(rect.InclusiveIntersect(PhysicalRect(24, 8, 0, 7)));
  EXPECT_EQ(rect, PhysicalRect(24, 12, 0, 3));

  rect = PhysicalRect(11, 12, 13, 14);
  EXPECT_TRUE(rect.InclusiveIntersect(PhysicalRect(9, 15, 4, 0)));
  EXPECT_EQ(rect, PhysicalRect(11, 15, 2, 0));

  rect = PhysicalRect(11, 12, 0, 14);
  EXPECT_FALSE(rect.InclusiveIntersect(PhysicalRect(12, 13, 15, 16)));
  EXPECT_EQ(rect, PhysicalRect());
}

TEST(PhysicalRectTest, IntersectsInclusively) {
  PhysicalRect a(11, 12, 0, 0);
  PhysicalRect b(11, 12, 13, 14);
  // An empty rect can have inclusive intersection.
  EXPECT_TRUE(a.IntersectsInclusively(b));
  EXPECT_TRUE(b.IntersectsInclusively(a));

  a = PhysicalRect(11, 12, 13, 14);
  b = PhysicalRect(24, 8, 0, 7);
  // Intersecting left side is sufficient for inclusive intersection.
  EXPECT_TRUE(a.IntersectsInclusively(b));
  EXPECT_TRUE(b.IntersectsInclusively(a));

  a = PhysicalRect(11, 12, 13, 14);
  b = PhysicalRect(0, 26, 13, 8);
  // Intersecting bottom side is sufficient for inclusive intersection.
  EXPECT_TRUE(a.IntersectsInclusively(b));
  EXPECT_TRUE(b.IntersectsInclusively(a));

  a = PhysicalRect(11, 12, 0, 0);
  b = PhysicalRect(11, 12, 0, 0);
  // Two empty rects can intersect inclusively.
  EXPECT_TRUE(a.IntersectsInclusively(b));
  EXPECT_TRUE(b.IntersectsInclusively(a));

  a = PhysicalRect(10, 10, 10, 10);
  b = PhysicalRect(20, 20, 10, 10);
  // Two rects can intersect inclusively at a single point.
  EXPECT_TRUE(a.IntersectsInclusively(b));
  EXPECT_TRUE(b.IntersectsInclusively(a));

  a = PhysicalRect(11, 12, 0, 0);
  b = PhysicalRect(20, 21, 0, 0);
  // Two empty rects that do not touch do not intersect.
  EXPECT_FALSE(a.IntersectsInclusively(b));
  EXPECT_FALSE(b.IntersectsInclusively(a));

  a = PhysicalRect(11, 12, 5, 5);
  b = PhysicalRect(20, 21, 0, 0);
  // A rect that does not touch a point does not intersect.
  EXPECT_FALSE(a.IntersectsInclusively(b));
  EXPECT_FALSE(b.IntersectsInclusively(a));
}

TEST(PhysicalRectTest, ToEnclosingRect) {
  LayoutUnit small;
  small.SetRawValue(1);
  PhysicalRect small_dimensions_rect(LayoutUnit(42.5f), LayoutUnit(84.5f),
                                     small, small);
  EXPECT_EQ(gfx::Rect(42, 84, 1, 1), ToEnclosingRect(small_dimensions_rect));

  PhysicalRect integral_rect(100, 150, 200, 350);
  EXPECT_EQ(gfx::Rect(100, 150, 200, 350), ToEnclosingRect(integral_rect));

  PhysicalRect fractional_pos_rect(LayoutUnit(100.6f), LayoutUnit(150.8f),
                                   LayoutUnit(200), LayoutUnit(350));
  EXPECT_EQ(gfx::Rect(100, 150, 201, 351),
            ToEnclosingRect(fractional_pos_rect));

  PhysicalRect fractional_dimensions_rect(
      LayoutUnit(100), LayoutUnit(150), LayoutUnit(200.6f), LayoutUnit(350.4f));
  EXPECT_EQ(gfx::Rect(100, 150, 201, 351),
            ToEnclosingRect(fractional_dimensions_rect));

  PhysicalRect fractional_both_rect1(LayoutUnit(100.6f), LayoutUnit(150.8f),
                                     LayoutUnit(200.4f), LayoutUnit(350.2f));
  EXPECT_EQ(gfx::Rect(100, 150, 201, 351),
            ToEnclosingRect(fractional_both_rect1));

  PhysicalRect fractional_both_rect2(LayoutUnit(100.5f), LayoutUnit(150.7f),
                                     LayoutUnit(200.3f), LayoutUnit(350.3f));
  EXPECT_EQ(gfx::Rect(100, 150, 201, 351),
            ToEnclosingRect(fractional_both_rect2));

  PhysicalRect fractional_both_rect3(LayoutUnit(100.3f), LayoutUnit(150.2f),
                                     LayoutUnit(200.8f), LayoutUnit(350.9f));
  EXPECT_EQ(gfx::Rect(100, 150, 202, 352),
            ToEnclosingRect(fractional_both_rect3));

  PhysicalRect fractional_negpos_rect1(LayoutUnit(-100.4f), LayoutUnit(-150.8f),
                                       LayoutUnit(200), LayoutUnit(350));
  EXPECT_EQ(gfx::Rect(-101, -151, 201, 351),
            ToEnclosingRect(fractional_negpos_rect1));

  PhysicalRect fractional_negpos_rect2(LayoutUnit(-100.5f), LayoutUnit(-150.7f),
                                       LayoutUnit(199.4f), LayoutUnit(350.3f));
  EXPECT_EQ(gfx::Rect(-101, -151, 200, 351),
            ToEnclosingRect(fractional_negpos_rect2));

  PhysicalRect fractional_negpos_rect3(LayoutUnit(-100.3f), LayoutUnit(-150.2f),
                                       LayoutUnit(199.6f), LayoutUnit(350.3f));
  EXPECT_EQ(gfx::Rect(-101, -151, 201, 352),
            ToEnclosingRect(fractional_negpos_rect3));
}

TEST(PhysicalRectTest, EdgesOnPixelBoundaries) {
  EXPECT_TRUE(PhysicalRect().EdgesOnPixelBoundaries());
  EXPECT_TRUE(PhysicalRect(1, 1, 1, 1).EdgesOnPixelBoundaries());
  EXPECT_TRUE(PhysicalRect(1, -1, 1, 1).EdgesOnPixelBoundaries());
  EXPECT_TRUE(PhysicalRect(-1, 10, 10, 0).EdgesOnPixelBoundaries());
  EXPECT_TRUE(PhysicalRect(-5, -7, 10, 7).EdgesOnPixelBoundaries());
  EXPECT_TRUE(PhysicalRect(10, 5, -2, -3).EdgesOnPixelBoundaries());
  EXPECT_TRUE(PhysicalRect(LayoutUnit(1.0f), LayoutUnit(5), LayoutUnit(10),
                           LayoutUnit(3))
                  .EdgesOnPixelBoundaries());

  EXPECT_FALSE(PhysicalRect(LayoutUnit(9.3f), LayoutUnit(5), LayoutUnit(10),
                            LayoutUnit(3))
                   .EdgesOnPixelBoundaries());
  EXPECT_FALSE(PhysicalRect(LayoutUnit(0.5f), LayoutUnit(5), LayoutUnit(10),
                            LayoutUnit(3))
                   .EdgesOnPixelBoundaries());
  EXPECT_FALSE(PhysicalRect(LayoutUnit(-0.5f), LayoutUnit(-5), LayoutUnit(10),
                            LayoutUnit(3))
                   .EdgesOnPixelBoundaries());
  EXPECT_FALSE(PhysicalRect(LayoutUnit(-0.5f), LayoutUnit(-2), LayoutUnit(10),
                            LayoutUnit(3))
                   .EdgesOnPixelBoundaries());
  EXPECT_FALSE(PhysicalRect(LayoutUnit(-0.5f), LayoutUnit(5.1f), LayoutUnit(10),
                            LayoutUnit(3))
                   .EdgesOnPixelBoundaries());
  EXPECT_FALSE(PhysicalRect(LayoutUnit(3), LayoutUnit(5.1f), LayoutUnit(10),
                            LayoutUnit(3))
                   .EdgesOnPixelBoundaries());
  EXPECT_FALSE(PhysicalRect(LayoutUnit(3), LayoutUnit(5), LayoutUnit(10.2f),
                            LayoutUnit(3))
                   .EdgesOnPixelBoundaries());
  EXPECT_FALSE(PhysicalRect(LayoutUnit(3), LayoutUnit(5), LayoutUnit(10),
                            LayoutUnit(0.3f))
                   .EdgesOnPixelBoundaries());
}

TEST(PhysicalRectTest, ExpandEdgesToPixelBoundaries) {
  LayoutUnit small;
  small.SetRawValue(1);
  PhysicalRect small_dimensions_rect(LayoutUnit(42.5f), LayoutUnit(84.5f),
                                     small, small);
  small_dimensions_rect.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(42, 84, 1, 1), small_dimensions_rect);

  PhysicalRect integral_rect(100, 150, 200, 350);
  integral_rect.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(100, 150, 200, 350), integral_rect);

  PhysicalRect fractional_pos_rect(LayoutUnit(100.6f), LayoutUnit(150.8f),
                                   LayoutUnit(200), LayoutUnit(350));
  fractional_pos_rect.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(100, 150, 201, 351), fractional_pos_rect);

  PhysicalRect fractional_dimensions_rect(
      LayoutUnit(100), LayoutUnit(150), LayoutUnit(200.6f), LayoutUnit(350.4f));
  fractional_dimensions_rect.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(100, 150, 201, 351), fractional_dimensions_rect);

  PhysicalRect fractional_both_rect1(LayoutUnit(100.6f), LayoutUnit(150.8f),
                                     LayoutUnit(200.4f), LayoutUnit(350.2f));
  fractional_both_rect1.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(100, 150, 201, 351), fractional_both_rect1);

  PhysicalRect fractional_both_rect2(LayoutUnit(100.5f), LayoutUnit(150.7f),
                                     LayoutUnit(200.3f), LayoutUnit(350.3f));
  fractional_both_rect2.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(100, 150, 201, 351), fractional_both_rect2);

  PhysicalRect fractional_both_rect3(LayoutUnit(100.3f), LayoutUnit(150.2f),
                                     LayoutUnit(200.8f), LayoutUnit(350.9f));
  fractional_both_rect3.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(100, 150, 202, 352), fractional_both_rect3);

  PhysicalRect fractional_negpos_rect1(LayoutUnit(-100.4f), LayoutUnit(-150.8f),
                                       LayoutUnit(200), LayoutUnit(350));
  fractional_negpos_rect1.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(-101, -151, 201, 351), fractional_negpos_rect1);

  PhysicalRect fractional_negpos_rect2(LayoutUnit(-100.5f), LayoutUnit(-150.7f),
                                       LayoutUnit(199.4f), LayoutUnit(350.3f));
  fractional_negpos_rect2.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(-101, -151, 200, 351), fractional_negpos_rect2);

  PhysicalRect fractional_negpos_rect3(LayoutUnit(-100.3f), LayoutUnit(-150.2f),
                                       LayoutUnit(199.6f), LayoutUnit(350.3f));
  fractional_negpos_rect3.ExpandEdgesToPixelBoundaries();
  EXPECT_EQ(PhysicalRect(-101, -151, 201, 352), fractional_negpos_rect3);
}

TEST(LogicalRectTest, AddOffset) {
  EXPECT_EQ(LogicalRect(1, 2, 3, 4) + LogicalOffset(5, 6),
            LogicalRect(6, 8, 3, 4));
}

struct LogicalRectUniteTestData {
  const char* test_case;
  LogicalRect a;
  LogicalRect b;
  LogicalRect expected;
} logical_rect_unite_test_data[] = {
    {"empty", {}, {}, {}},
    {"a empty", {}, {1, 2, 3, 4}, {1, 2, 3, 4}},
    {"b empty", {1, 2, 3, 4}, {}, {1, 2, 3, 4}},
    {"a larger", {100, 50, 300, 200}, {200, 50, 200, 200}, {100, 50, 300, 200}},
    {"b larger", {200, 50, 200, 200}, {100, 50, 300, 200}, {100, 50, 300, 200}},
    {"saturated width",
     {-1000, 0, 200, 200},
     {33554402, 500, 30, 100},
     {0, 0, 99999999, 600}},
    {"saturated height",
     {0, -1000, 200, 200},
     {0, 33554402, 100, 30},
     {0, 0, 200, 99999999}},
};

TEST(LogicalRectTest, Unite) {
  for (const LogicalRectUniteTestData& data : logical_rect_unite_test_data) {
    SCOPED_TRACE(data.test_case);
    LogicalRect actual = data.a;
    actual.Unite(data.b);

    LogicalRect expected = data.expected;
    EXPECT_EQ(expected, actual);
  }
}

}  // namespace

}  // namespace mitto
