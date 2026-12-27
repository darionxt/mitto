// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the scrolls of a snap container end, as Chromium has them for the same
// areas.
//
// Upstream: cc/input/scroll_snap_data_unittest.cc

#include "mitto/layout/scroll_snap_data.h"

#include <memory>
#include <string>
#include <vector>

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/layout/snap_selection_strategy.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_scroll_types.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/vector2d_f.h"

namespace mitto {

namespace {

constexpr ScrollSnapAlign kStart = {.block = SnapAlignment::kStart,
                                    .inline_ = SnapAlignment::kStart};
constexpr ScrollSnapAlign kCenter = {.block = SnapAlignment::kCenter,
                                     .inline_ = SnapAlignment::kCenter};
constexpr ScrollSnapAlign kEnd = {.block = SnapAlignment::kEnd,
                                  .inline_ = SnapAlignment::kEnd};
constexpr ScrollSnapAlign kStartOnX = {.block = SnapAlignment::kNone,
                                       .inline_ = SnapAlignment::kStart};
constexpr ScrollSnapAlign kStartOnY = {.block = SnapAlignment::kStart,
                                       .inline_ = SnapAlignment::kNone};

struct AreaOptions {
  bool must_snap = false;
  bool has_focus_within = false;
  size_t parent_offset = 0;
};

SnapAreaData Area(SnapAreaId id,
                  const ScrollSnapAlign& align,
                  const gfx::RectF& rect,
                  const AreaOptions& options = {}) {
  return {.align = align,
          .rect = rect,
          .must_snap = options.must_snap,
          .has_focus_within = options.has_focus_within,
          .id = id,
          .parent_offset = options.parent_offset};
}

SnapContainerData Container(
    SnapAxis axis,
    const gfx::RectF& rect,
    const gfx::PointF& max_position,
    const std::vector<SnapAreaData>& areas,
    SnapStrictness strictness = SnapStrictness::kMandatory) {
  SnapContainerData container(
      {.is_none = false, .axis = axis, .strictness = strictness});
  container.set_rect(rect);
  container.set_max_position(max_position);
  for (const SnapAreaData& area : areas) {
    container.AddSnapArea(area);
  }
  return container;
}

// Where a scroll by `strategy` ends and the areas that it snaps to along each
// axis, such as "aligned 90,140 to 10,10", with 0 for none.
std::string Snap(const SnapContainerData& container,
                 const std::unique_ptr<SnapSelectionStrategy>& strategy) {
  const SnapPositionData result = container.FindSnapPosition(*strategy);
  const std::string targets =
      base::StrCat({" to ", base::NumberToString(result.target_ids.x), ",",
                    base::NumberToString(result.target_ids.y)});
  if (result.type == SnapPositionData::Type::kNone) {
    return base::StrCat({"none", targets});
  }
  return base::StrCat({result.type == SnapPositionData::Type::kAligned
                           ? "aligned "
                           : "covered ",
                       base::NumberToString(result.position.x()), ",",
                       base::NumberToString(result.position.y()), targets});
}

std::string SnapToEnd(const SnapContainerData& container,
                      float x,
                      float y,
                      bool scrolled_x = true,
                      bool scrolled_y = true) {
  return Snap(container, SnapSelectionStrategy::CreateForEndPosition(
                             gfx::PointF(x, y), scrolled_x, scrolled_y));
}

std::string SnapBy(const SnapContainerData& container,
                   const gfx::PointF& position,
                   const gfx::Vector2dF& displacement) {
  return Snap(container, SnapSelectionStrategy::CreateForDisplacement(
                             position, displacement));
}

std::string SnapAfterStep(const SnapContainerData& container,
                          const gfx::PointF& position,
                          const gfx::Vector2dF& step) {
  return Snap(container,
              SnapSelectionStrategy::CreateForDirection(position, step));
}

std::string SnapAfterPage(const SnapContainerData& container,
                          const gfx::PointF& position,
                          const gfx::Vector2dF& displacement,
                          const gfx::Size& page_size) {
  return Snap(container, SnapSelectionStrategy::CreateForPageScroll(
                             position, displacement, page_size));
}

std::string SnapToTargets(SnapContainerData& container,
                          const TargetSnapAreaIds& targets,
                          float x = 0,
                          float y = 0) {
  container.set_target_ids(targets);
  return Snap(container,
              SnapSelectionStrategy::CreateForTargetElement(gfx::PointF(x, y)));
}

TEST(ScrollSnapDataTest, Alignments) {
  const gfx::PointF max_position(600, 800);
  const gfx::RectF area(100, 150, 100, 100);
  EXPECT_EQ(SnapToEnd(Container(SnapAxis::kBoth, gfx::RectF(10, 10, 200, 300),
                                max_position, {Area(10, kStart, area)}),
                      0, 0),
            "aligned 90,140 to 10,10");
  EXPECT_EQ(SnapToEnd(Container(SnapAxis::kBoth, gfx::RectF(10, 10, 200, 300),
                                max_position, {Area(10, kCenter, area)}),
                      0, 0),
            "aligned 40,40 to 10,10");
  EXPECT_EQ(
      SnapToEnd(
          Container(SnapAxis::kBoth, gfx::RectF(10, 10, 200, 200), max_position,
                    {Area(10, kEnd, gfx::RectF(150, 200, 100, 100))}),
          0, 0),
      "aligned 40,90 to 10,10");
}

TEST(ScrollSnapDataTest, PositionOutOfReach) {
  // Aligning to start on x would lead the scroll offset larger than max, and
  // aligning to end on y would lead the scroll offset smaller than zero. So we
  // expect these are clamped.
  EXPECT_EQ(SnapToEnd(Container(SnapAxis::kBoth, gfx::RectF(0, 0, 200, 200),
                                gfx::PointF(100, 100),
                                {Area(10,
                                      {.block = SnapAlignment::kEnd,
                                       .inline_ = SnapAlignment::kStart},
                                      gfx::RectF(200, 0, 100, 100))}),
                      50, 50),
            "aligned 100,0 to 10,10");
}

TEST(ScrollSnapDataTest, NearestAreaOfEachAxis) {
  const SnapContainerData container = Container(
      SnapAxis::kBoth, gfx::RectF(0, 0, 200, 200), gfx::PointF(600, 800),
      {Area(10, kStartOnX, gfx::RectF(80, 0, 150, 150)),
       Area(20, kStartOnY, gfx::RectF(0, 70, 150, 150)),
       Area(30, kStart, gfx::RectF(50, 150, 150, 150))});
  EXPECT_EQ(SnapToEnd(container, 100, 100), "aligned 80,70 to 10,20");
  EXPECT_EQ(SnapToEnd(container, 40, 120), "aligned 50,150 to 30,30");
}

TEST(ScrollSnapDataTest, AreasAtOnePlace) {
  const gfx::RectF snapport(0, 0, 300, 300);
  // The first of two siblings.
  EXPECT_EQ(
      SnapToEnd(Container(SnapAxis::kY, snapport, gfx::PointF(0, 800),
                          {Area(10, kStart, gfx::RectF(0, 100, 200, 100)),
                           Area(20, kStart, gfx::RectF(0, 100, 100, 100))}),
                0, 100, /*scrolled_x=*/false),
      "aligned 0,100 to 0,10");
  // The innermost of those in one another.
  EXPECT_EQ(
      SnapToEnd(
          Container(
              SnapAxis::kY, snapport, gfx::PointF(0, 800),
              {Area(10, kStart, gfx::RectF(0, 100, 200, 100)),
               Area(15, {}, gfx::RectF(0, 100, 175, 100), {.parent_offset = 1}),
               Area(20, {}, gfx::RectF(0, 100, 150, 100), {.parent_offset = 2}),
               Area(30, kStart, gfx::RectF(0, 100, 100, 100),
                    {.parent_offset = 1})}),
          0, 100, /*scrolled_x=*/false),
      "aligned 0,100 to 0,30");
}

TEST(ScrollSnapDataTest, ParentsCrossTheAxes) {
  const SnapContainerData container = Container(
      SnapAxis::kBoth, gfx::RectF(0, 0, 300, 300), gfx::PointF(800, 800),
      {Area(10, kStart, gfx::RectF(100, 100, 200, 200)),
       Area(20, kStartOnX, gfx::RectF(100, 100, 150, 150),
            {.parent_offset = 1}),
       Area(30, kStart, gfx::RectF(100, 100, 100, 100), {.parent_offset = 1})});
  EXPECT_EQ(SnapToEnd(container, 100, 100, /*scrolled_x=*/true,
                      /*scrolled_y=*/false),
            "aligned 100,100 to 30,0");
  EXPECT_EQ(SnapToEnd(container, 100, 100, /*scrolled_x=*/false,
                      /*scrolled_y=*/true),
            "aligned 100,100 to 0,30");
}

TEST(ScrollSnapDataTest, OneAreaForBothAxes) {
  const gfx::RectF snapport(0, 0, 300, 300);
  const gfx::PointF max_position(800, 800);
  // By the order in the tree rather than by which one is in the other.
  EXPECT_EQ(
      SnapToEnd(Container(SnapAxis::kBoth, snapport, max_position,
                          {Area(10, kStartOnX, gfx::RectF(100, 100, 100, 100)),
                           Area(20, kStart, gfx::RectF(100, 100, 200, 200)),
                           Area(30, kStart, gfx::RectF(100, 100, 50, 50))}),
                100, 100),
      "aligned 100,100 to 20,20");
  // Before the first one of each axis.
  EXPECT_EQ(
      SnapToEnd(Container(SnapAxis::kBoth, snapport, max_position,
                          {Area(10, kStart, gfx::RectF(100, 300, 100, 100)),
                           Area(20, kStart, gfx::RectF(300, 100, 100, 100)),
                           Area(30, kStart, gfx::RectF(100, 100, 100, 100))}),
                100, 100),
      "aligned 100,100 to 30,30");
}

TEST(ScrollSnapDataTest, AxisThatDoesNotScroll) {
  EXPECT_EQ(
      SnapToEnd(Container(SnapAxis::kBoth, gfx::RectF(0, 0, 200, 200),
                          gfx::PointF(600, 800),
                          {Area(10, kStartOnX, gfx::RectF(80, 0, 150, 150)),
                           Area(20, kStartOnY, gfx::RectF(0, 70, 150, 150))}),
                100, 100, /*scrolled_x=*/true, /*scrolled_y=*/false),
      "aligned 80,100 to 10,0");
}

TEST(ScrollSnapDataTest, AreasThatDoNotShow) {
  const gfx::RectF snapport(0, 0, 200, 200);
  const gfx::PointF max_position(600, 800);
  EXPECT_EQ(
      SnapToEnd(
          Container(SnapAxis::kBoth, snapport, max_position,
                    {Area(10, kStartOnX, gfx::RectF(300, 400, 100, 100)),
                     Area(20, kStartOnY, gfx::RectF(400, 300, 100, 100))}),
          0, 0),
      "none to 0,0");
  // Both the areas are currently visible. However, if we snap to them on x and
  // y independently, none is visible after snapping. So we only snap on the
  // axis that has a closer snap point first. After that, we look for another
  // snap point on y axis which does not conflict with the snap point on x.
  EXPECT_EQ(
      SnapToEnd(Container(SnapAxis::kBoth, snapport, max_position,
                          {Area(10, kStartOnX, gfx::RectF(150, 0, 100, 100)),
                           Area(20, kStartOnY, gfx::RectF(0, 180, 100, 100)),
                           Area(30, kStartOnY, gfx::RectF(250, 80, 100, 100))}),
                0, 0),
      "aligned 150,80 to 10,30");
}

TEST(ScrollSnapDataTest, ProximityRange) {
  SnapContainerData container = Container(
      SnapAxis::kBoth, gfx::RectF(0, 0, 200, 200), gfx::PointF(600, 800),
      {Area(10, kStart, gfx::RectF(80, 160, 100, 100))});
  container.set_proximity_range(gfx::PointF(50, 50));
  // The snap position on x, 80, is within the proximity range of [50, 150].
  // However, the snap position on y, 160, is outside the proximity range of
  // [50, 150], so we should only snap on x.
  EXPECT_EQ(SnapToEnd(container, 100, 100), "aligned 80,100 to 10,0");
}

TEST(ScrollSnapDataTest, NothingInTheDirection) {
  const auto container = [](SnapStrictness strictness) {
    return Container(
        SnapAxis::kBoth, gfx::RectF(0, 0, 200, 200), gfx::PointF(2000, 2000),
        {Area(10, kStart, gfx::RectF(600, 0, 100, 100))}, strictness);
  };
  const gfx::Vector2dF step(5, 0);
  const gfx::Vector2dF displacement(15, 15);
  // A mandatory one stays at the snap position that it is at, or goes back to
  // the last one.
  const SnapContainerData mandatory = container(SnapStrictness::kMandatory);
  EXPECT_EQ(SnapAfterStep(mandatory, gfx::PointF(600, 0), step),
            "aligned 600,0 to 10,0");
  EXPECT_EQ(SnapBy(mandatory, gfx::PointF(600, 0), displacement),
            "aligned 600,0 to 10,10");
  EXPECT_EQ(SnapAfterStep(mandatory, gfx::PointF(650, 0), step),
            "aligned 600,0 to 10,0");
  EXPECT_EQ(SnapBy(mandatory, gfx::PointF(650, 10), displacement),
            "aligned 600,0 to 10,10");

  const SnapContainerData proximity = container(SnapStrictness::kProximity);
  EXPECT_EQ(SnapAfterStep(proximity, gfx::PointF(600, 0), step), "none to 0,0");
  EXPECT_EQ(SnapBy(proximity, gfx::PointF(600, 0), displacement),
            "none to 0,0");
  EXPECT_EQ(SnapAfterStep(proximity, gfx::PointF(650, 0), step), "none to 0,0");
  EXPECT_EQ(SnapBy(proximity, gfx::PointF(650, 10), displacement),
            "none to 0,0");
}

TEST(ScrollSnapDataTest, AStepFromAPositionWithFractions) {
  const SnapContainerData container =
      Container(SnapAxis::kX, gfx::RectF(0, 0, 200, 300), gfx::PointF(600, 800),
                {Area(10, kStart, gfx::RectF(100.5, 0, 1, 1)),
                 Area(20, kStart, gfx::RectF(200, 0, 1, 1))});
  const auto snap = [&](float x, bool uses_fractional_offsets) {
    return Snap(container, SnapSelectionStrategy::CreateForDirection(
                               gfx::PointF(x, 0), gfx::Vector2dF(5, 0),
                               SnapSelectionStrategy::StopAlwaysFilter::kIgnore,
                               uses_fractional_offsets));
  };
  // The main thread's position 100 may be that of the first area.
  EXPECT_EQ(snap(100, false), "aligned 200,0 to 20,0");
  EXPECT_EQ(snap(100, true), "aligned 100.5,0 to 10,0");
  EXPECT_EQ(snap(100.5, true), "aligned 200,0 to 20,0");
}

TEST(ScrollSnapDataTest, ScrollByAPage) {
  // An area at each of `tops`, whose number is the place in the list.
  const auto container = [](const std::vector<float>& tops) {
    std::vector<SnapAreaData> areas;
    for (const float top : tops) {
      areas.push_back(
          Area(areas.size() + 1, kStart, gfx::RectF(0, top, 100, 10)));
    }
    return Container(SnapAxis::kY, gfx::RectF(0, 0, 200, 200),
                     gfx::PointF(0, 2000), areas);
  };
  const gfx::Size page_size(200, 200);
  const gfx::Vector2dF down(0, 175);
  // The nearest one to the end of the step, but none that is further than a
  // page or nearer than 40% of one if another is between.
  EXPECT_EQ(SnapAfterPage(container({0, 100, 150, 190, 210}), gfx::PointF(),
                          down, page_size),
            "aligned 0,190 to 0,4");
  EXPECT_EQ(
      SnapAfterPage(container({0, 85, 201}), gfx::PointF(), down, page_size),
      "aligned 0,85 to 0,2");
  EXPECT_EQ(
      SnapAfterPage(container({0, 79, 400}), gfx::PointF(), down, page_size),
      "aligned 0,79 to 0,2");
  EXPECT_EQ(
      SnapAfterPage(container({0, 79, 220}), gfx::PointF(), down, page_size),
      "aligned 0,220 to 0,3");
  EXPECT_EQ(SnapAfterPage(container({0, 500}), gfx::PointF(), down, page_size),
            "aligned 0,500 to 0,2");
  EXPECT_EQ(SnapAfterPage(container({0, 300, 420, 500}), gfx::PointF(0, 500),
                          gfx::Vector2dF(0, -175), page_size),
            "aligned 0,300 to 0,2");
  // Nothing is on the way.
  EXPECT_EQ(
      SnapAfterPage(container({0, 500}), gfx::PointF(0, 500), down, page_size),
      "aligned 0,500 to 0,2");
}

TEST(ScrollSnapDataTest, AreaToStopAt) {
  const gfx::RectF snapport(0, 0, 200, 200);
  // Even though the last two are closer to the target position of the scroll,
  // the first one, which is closer to the start, shouldn't be passed.
  EXPECT_EQ(SnapBy(Container(SnapAxis::kBoth, snapport, gfx::PointF(2000, 2000),
                             {Area(10, kStart, gfx::RectF(200, 0, 100, 100),
                                   {.must_snap = true}),
                              Area(20, kStart, gfx::RectF(400, 0, 100, 100),
                                   {.must_snap = true}),
                              Area(30, kStart, gfx::RectF(600, 0, 100, 100))}),
                   gfx::PointF(), gfx::Vector2dF(600, 0)),
            "aligned 200,0 to 10,0");
  // The scroll would end where the second one covers the snapport.
  EXPECT_EQ(SnapBy(Container(SnapAxis::kBoth, snapport, gfx::PointF(600, 800),
                             {Area(10, kStart, gfx::RectF(100, 0, 100, 100),
                                   {.must_snap = true}),
                              Area(20, kStart, gfx::RectF(250, 0, 600, 600))}),
                   gfx::PointF(), gfx::Vector2dF(300, 0)),
            "aligned 100,0 to 10,0");
  // The area is the other way. Since the container is mandatory, we should go
  // back to it.
  EXPECT_EQ(SnapBy(Container(SnapAxis::kBoth, gfx::RectF(0, 0, 200, 300),
                             gfx::PointF(600, 800),
                             {Area(10, kStart, gfx::RectF(100, 0, 100, 100),
                                   {.must_snap = true})}),
                   gfx::PointF(150, 0), gfx::Vector2dF(200, 0)),
            "aligned 100,0 to 10,0");
  // A step always chooses the first snap position, regardless of its
  // scroll-snap-stop value.
  EXPECT_EQ(SnapAfterStep(Container(SnapAxis::kBoth, gfx::RectF(0, 0, 200, 300),
                                    gfx::PointF(600, 800),
                                    {Area(10, kStart, gfx::RectF(100, 0, 1, 1)),
                                     Area(20, kStart, gfx::RectF(120, 0, 1, 1),
                                          {.must_snap = true})}),
                          gfx::PointF(90, 0), gfx::Vector2dF(50, 0)),
            "aligned 100,0 to 10,0");
}

TEST(ScrollSnapDataTest, AreasThatItIsSnappedTo) {
  const gfx::RectF snapport(0, 0, 200, 300);
  const gfx::PointF max_position(600, 800);
  // Along the axis that has none, the nearest one counts.
  SnapContainerData on_x =
      Container(SnapAxis::kBoth, snapport, max_position,
                {Area(10, kStart, gfx::RectF(100, 0, 1, 1)),
                 Area(20, kStart, gfx::RectF(200, 100, 1, 1)),
                 Area(30, kStart, gfx::RectF(300, 50, 1, 1))});
  EXPECT_EQ(SnapToTargets(on_x, {.x = 20}), "aligned 200,50 to 20,30");
  SnapContainerData on_y =
      Container(SnapAxis::kBoth, snapport, max_position,
                {Area(10, kStart, gfx::RectF(0, 100, 1, 1)),
                 Area(20, kStart, gfx::RectF(100, 200, 1, 1)),
                 Area(30, kStart, gfx::RectF(50, 300, 1, 1))});
  EXPECT_EQ(SnapToTargets(on_y, {.y = 20}), "aligned 50,200 to 30,20");

  // Both, as they show together, though another area is closer.
  SnapContainerData both =
      Container(SnapAxis::kBoth, gfx::RectF(0, 0, 300, 300), max_position,
                {Area(10, kStart, gfx::RectF(100, 200, 1, 1)),
                 Area(20, kStart, gfx::RectF(200, 100, 1, 1)),
                 Area(30, kStart, gfx::RectF(0, 0, 1, 1))});
  EXPECT_EQ(SnapToTargets(both, {.x = 10, .y = 20}),
            "aligned 100,100 to 10,20");
  // The one in the block axis, and then the closest area that shows with it.
  SnapContainerData apart =
      Container(SnapAxis::kBoth, gfx::RectF(0, 0, 300, 300), max_position,
                {Area(10, kStart, gfx::RectF(100, 500, 1, 1)),
                 Area(20, kStart, gfx::RectF(500, 100, 1, 1)),
                 Area(30, kStart, gfx::RectF(350, 350, 1, 1))});
  EXPECT_EQ(SnapToTargets(apart, {.x = 10, .y = 20}, 10, 0),
            "aligned 350,100 to 30,20");
}

// Two areas line up with the start, of which the second one has the focus. A
// layout that moves that one has the container follow it.
TEST(ScrollSnapDataTest, AreaWithTheFocus) {
  const auto snaps = [](SnapAxis axis, const gfx::RectF& before,
                        const gfx::RectF& after) {
    const auto container = [axis](const gfx::RectF& focused) {
      return Container(axis, gfx::RectF(0, 0, 300, 300), gfx::PointF(600, 800),
                       {Area(10, kStart, gfx::RectF(0, 0, 100, 100)),
                        Area(20, kStart, focused, {.has_focus_within = true})});
    };
    const auto strategy =
        SnapSelectionStrategy::CreateForTargetElement(gfx::PointF());
    const SnapPositionData first =
        container(before).FindSnapPosition(*strategy);
    EXPECT_EQ(first.position, gfx::PointF());
    SnapContainerData moved = container(after);
    moved.set_target_ids(first.target_ids);
    return moved.FindSnapPosition(*strategy).position.ToString();
  };
  EXPECT_EQ(snaps(SnapAxis::kX, gfx::RectF(0, 100, 100, 100),
                  gfx::RectF(100, 0, 100, 100)),
            gfx::PointF(100, 0).ToString());
  EXPECT_EQ(snaps(SnapAxis::kY, gfx::RectF(100, 0, 100, 100),
                  gfx::RectF(0, 100, 100, 100)),
            gfx::PointF(0, 100).ToString());
  EXPECT_EQ(snaps(SnapAxis::kBoth, gfx::RectF(0, 0, 100, 100),
                  gfx::RectF(200, 100, 100, 100)),
            gfx::PointF(200, 100).ToString());
}

TEST(ScrollSnapDataTest, AreaThatCoversTheSnapport) {
  const SnapContainerData container =
      Container(SnapAxis::kY, gfx::RectF(0, 0, 200, 200), gfx::PointF(0, 2000),
                {Area(10, kStart, gfx::RectF(0, 50, 200, 1000))});
  EXPECT_EQ(SnapBy(container, gfx::PointF(0, 100), gfx::Vector2dF(0, 300)),
            "covered 0,400 to 0,10");
  EXPECT_EQ(SnapBy(container, gfx::PointF(0, 100), gfx::Vector2dF(0, -100)),
            "aligned 0,50 to 0,10");
}

TEST(ScrollSnapDataTest, AreasInOneThatCoversTheSnapport) {
  const SnapContainerData start =
      Container(SnapAxis::kY, gfx::RectF(0, 0, 200, 200), gfx::PointF(0, 4800),
                {Area(10, kStart, gfx::RectF(0, 50, 200, 4900)),
                 Area(20, kStart, gfx::RectF(0, 2000, 200, 300)),
                 Area(30, kStart, gfx::RectF(0, 2300, 200, 300))});
  const auto snap_y = [&start](float position, float delta) {
    return SnapBy(start, gfx::PointF(0, position), gfx::Vector2dF(0, delta));
  };
  EXPECT_EQ(snap_y(100, 300), "covered 0,400 to 0,10");
  EXPECT_EQ(snap_y(100, -100), "aligned 0,50 to 0,10");
  // Snap to the end of the range that dodges the first small one.
  EXPECT_EQ(snap_y(1600, 290), "covered 0,1800 to 0,10");
  // Snap to it.
  EXPECT_EQ(snap_y(1600, 310), "aligned 0,2000 to 0,20");
  // Snap up, out of it.
  EXPECT_EQ(snap_y(2000, -150), "covered 0,1800 to 0,10");
  // Snap to the second small one.
  EXPECT_EQ(snap_y(1600, 601), "aligned 0,2300 to 0,30");
  // Scroll inside it.
  EXPECT_EQ(snap_y(2300, 50), "covered 0,2350 to 0,30");
  // Snap out of it.
  EXPECT_EQ(snap_y(2301, 200), "covered 0,2600 to 0,10");
  // Snap up into it.
  EXPECT_EQ(snap_y(2700, -300), "covered 0,2400 to 0,30");

  const SnapContainerData end =
      Container(SnapAxis::kX, gfx::RectF(0, 0, 200, 200), gfx::PointF(4800, 0),
                {Area(10, kEnd, gfx::RectF(0, 0, 5000, 200)),
                 Area(20, kStart, gfx::RectF(100, 0, 300, 200)),
                 Area(30, kStart, gfx::RectF(500, 0, 300, 200))});
  const auto snap_x = [&end](float position, float delta) {
    return SnapBy(end, gfx::PointF(position, 0), gfx::Vector2dF(delta, 0));
  };
  // Scroll into the first small one, and snap to its start.
  EXPECT_EQ(snap_x(300, -150), "covered 150,0 to 20,0");
  EXPECT_EQ(snap_x(300, -225), "aligned 100,0 to 20,0");
  // Snap to the space between the two, and to that before the first one, which
  // should be reachable regardless of the big one being aligned to its end.
  EXPECT_EQ(snap_x(200, 75), "aligned 300,0 to 10,0");
  EXPECT_EQ(snap_x(300, -275), "aligned 0,0 to 10,0");
}

}  // namespace

}  // namespace mitto
