// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Blink's tests of the layout of grid containers. Blink checks a dump of the
// fragments, which is not here, so these check the places of the items' boxes,
// which are those of Blink's dumps. Blink's items have a letter or two of text,
// which waits for the layout of text, and none of them takes its size from
// it. Blink's tests of gap decorations and of use counters have nothing to
// check here.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_layout_algorithm_test.cc

#include "mitto/layout/grid/grid_layout_algorithm.h"

#include <stdint.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/grid/grid_area.h"
#include "mitto/layout/grid/grid_data.h"
#include "mitto/layout/grid/grid_item.h"
#include "mitto/layout/grid/grid_layout_utils.h"
#include "mitto/layout/grid/grid_sizing_tree.h"
#include "mitto/layout/grid/grid_track_collection.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_object_factory.h"
#include "mitto/layout/length_utils.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_grid_types.h"
#include "mitto/test/layout/box_tree_for_test.h"
#include "mitto/test/layout/geometry_for_test.h"
#include "mitto/test/style/test_cascade.h"
#include "mitto/test/unit_test.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

#define EXPECT_RANGE(expected_start, expected_count, range) \
  EXPECT_EQ(expected_start, range.start_line);              \
  EXPECT_EQ(expected_count, range.track_count);             \
  EXPECT_FALSE(range.IsCollapsed());

#define EXPECT_GRID_AREA(area, expected_column_start, expected_column_end, \
                         expected_row_start, expected_row_end)             \
  EXPECT_EQ(area.columns.StartLine(), expected_column_start);              \
  EXPECT_EQ(area.columns.EndLine(), expected_column_end);                  \
  EXPECT_EQ(area.rows.StartLine(), expected_row_start);                    \
  EXPECT_EQ(area.rows.EndLine(), expected_row_end);

// A box at the end of `parent`, for a new <div> whose style the cascade gives
// these declarations. It is a block unless they say otherwise, as an item of
// a grid is, since a style here has no parent to blockify it.
LayoutBox* AddBox(BoxTreeForTest& tree,
                  LayoutObject* parent,
                  std::string_view declarations) {
  const scoped_refptr<const ComputedStyle> style =
      TestStyle(base::StrCat({"display: block; ", declarations}));
  auto* const box =
      To<LayoutBox>(CreateLayoutObject(tree.CreateElement(u"div"), *style));
  box->SetStyle(style);
  parent->AddChild(box);
  return box;
}

// Where a positioned box goes with no insets, and which of its edges goes
// there, such as "210,160 end center".
std::string StaticPlace(const LayoutBox* box) {
  const LogicalStaticPosition& position = box->GetStaticPosition();
  constexpr auto kEdges =
      std::to_array<std::string_view>({"start", "center", "end"});
  return base::StrCat(
      {base::NumberToString(position.offset.inline_offset.ToDouble()), ",",
       base::NumberToString(position.offset.block_offset.ToDouble()), " ",
       kEdges[position.inline_edge], " ", kEdges[position.block_edge]});
}

// Blink's ConstructBlockLayoutTestConstraintSpace, which stretches an auto
// inline size, for a new formatting context.
ConstraintSpace SpaceOf(const LogicalSize& size) {
  ConstraintSpaceBuilder builder(
      WritingMode::kHorizontalTb,
      WritingDirectionMode(WritingMode::kHorizontalTb, TextDirection::kLtr),
      /*is_new_fc=*/true);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);
  builder.SetAvailableSize(size);
  builder.SetPercentageResolutionSize(size);
  return builder.ToConstraintSpace();
}

}  // namespace

// What Blink's fixture keeps of the sizing of a grid's tracks, before the
// algorithm lays out the items, which the grid's classes let it see.
class GridLayoutAlgorithmTest {
 public:
  // Sizes the tracks of `grid` in a space of `size`.
  GridLayoutAlgorithmTest(LayoutBox* grid, const LogicalSize& size) {
    const BlockNode node(grid);
    const ConstraintSpace space = SpaceOf(size);
    const FragmentGeometry fragment_geometry =
        CalculateInitialFragmentGeometry(space, node, /*break_token=*/nullptr);
    const GridLayoutAlgorithm algorithm({node, fragment_geometry, space});
    BuildGridGeometry(algorithm);
  }

  const GridRangeVector& Ranges(GridTrackSizingDirection track_direction) {
    return TrackCollection(track_direction).ranges_;
  }

  uint32_t GridItemCount() const {
    return static_cast<uint32_t>(grid_items_data_.size());
  }

  std::vector<LayoutUnit> GridItemsAvailableRowSize() const {
    std::vector<LayoutUnit> results;
    for (const auto& item_data : grid_items_data_) {
      results.push_back(item_data.available_row_size);
    }
    return results;
  }

  std::vector<GridArea> GridItemGridAreas() const {
    std::vector<GridArea> results;
    for (const auto& item_data : grid_items_data_) {
      results.push_back(item_data.resolved_position);
    }
    return results;
  }

  std::vector<uint32_t> GridItemsWithColumnSpanProperty(
      TrackSpanProperties::PropertyId property) const {
    std::vector<uint32_t> results;
    for (uint32_t i = 0; i < grid_items_data_.size(); ++i) {
      if (grid_items_data_[i].column_span_properties.HasProperty(property)) {
        results.push_back(i);
      }
    }
    return results;
  }

  std::vector<uint32_t> GridItemsWithRowSpanProperty(
      TrackSpanProperties::PropertyId property) const {
    std::vector<uint32_t> results;
    for (uint32_t i = 0; i < grid_items_data_.size(); ++i) {
      if (grid_items_data_[i].row_span_properties.HasProperty(property)) {
        results.push_back(i);
      }
    }
    return results;
  }

  std::vector<LayoutUnit> BaseSizes(GridTrackSizingDirection track_direction) {
    const auto& collection = TrackCollection(track_direction);
    std::vector<LayoutUnit> base_sizes;
    for (auto set_iterator = collection.GetConstSetIterator();
         !set_iterator.IsAtEnd(); set_iterator.MoveToNextSet()) {
      base_sizes.push_back(set_iterator.CurrentSet().BaseSize());
    }
    return base_sizes;
  }

  std::vector<LayoutUnit> GrowthLimits(
      GridTrackSizingDirection track_direction) {
    const auto& collection = TrackCollection(track_direction);
    std::vector<LayoutUnit> growth_limits;
    for (auto set_iterator = collection.GetConstSetIterator();
         !set_iterator.IsAtEnd(); set_iterator.MoveToNextSet()) {
      growth_limits.push_back(set_iterator.CurrentSet().GrowthLimit());
    }
    return growth_limits;
  }

 private:
  struct GridItemCachedData {
    LayoutUnit available_row_size;
    TrackSpanProperties column_span_properties;
    TrackSpanProperties row_span_properties;
    GridArea resolved_position;
  };

  void BuildGridGeometry(const GridLayoutAlgorithm& algorithm) {
    auto grid_sizing_tree = BuildGridSizingTree<GridLayoutAlgorithm>(
        algorithm, algorithm.BuildGridLineResolver());
    algorithm.InitializeTrackSizes(&grid_sizing_tree);
    algorithm.CompleteTrackSizingAlgorithm(
        kForColumns, SizingConstraint::kLayout, &grid_sizing_tree);
    algorithm.CompleteTrackSizingAlgorithm(kForRows, SizingConstraint::kLayout,
                                           &grid_sizing_tree);

    layout_data_ = &grid_sizing_tree.LayoutData();
    for (const auto& grid_item : grid_sizing_tree.GetGridItems()) {
      GridItemCachedData item_data;
      item_data.available_row_size =
          grid_item.CalculateAvailableSize(layout_data_->Rows());
      item_data.column_span_properties = grid_item.column_span_properties;
      item_data.row_span_properties = grid_item.row_span_properties;
      item_data.resolved_position = grid_item.resolved_position;
      grid_items_data_.emplace_back(std::move(item_data));
    }
  }

  const GridSizingTrackCollection& TrackCollection(
      GridTrackSizingDirection track_direction) {
    const auto& track_collection = (track_direction == kForColumns)
                                       ? layout_data_->Columns()
                                       : layout_data_->Rows();
    return To<GridSizingTrackCollection>(track_collection);
  }

  std::vector<GridItemCachedData> grid_items_data_;
  cppgc::Persistent<GridLayoutData> layout_data_;
};

namespace {

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmAvailableRowSizes) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "display: grid; grid-gap: 10px; grid-template-columns: 100px;"
             "grid-template-rows: auto auto 100px 100px auto 100px");
  AddBox(tree, grid, "grid-row: 1/2");
  AddBox(tree, grid, "grid-row: 2/4");
  AddBox(tree, grid, "grid-row: 3/5");
  AddBox(tree, grid, "grid-row: 6/7");
  AddBox(tree, grid, "grid-row: 4/6");

  GridLayoutAlgorithmTest test(grid, LogicalSize(100, 100));
  EXPECT_EQ(
      test.GridItemsAvailableRowSize(),
      std::vector<LayoutUnit>({LayoutUnit(0), LayoutUnit(110), LayoutUnit(210),
                               LayoutUnit(100), LayoutUnit(110)}));
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmRanges) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "display: grid;"
             "grid-template-columns: repeat(2, 100px 100px 200px 200px);"
             "grid-template-rows: repeat(1000, 100px)");
  for (int i = 0; i < 4; ++i) {
    AddBox(tree, grid, "");
  }

  GridLayoutAlgorithmTest test(grid, LogicalSize(100, 100));
  EXPECT_EQ(test.GridItemCount(), 4U);

  const auto& row_ranges = test.Ranges(kForRows);
  EXPECT_EQ(2u, row_ranges.size());
  EXPECT_RANGE(0u, 1u, row_ranges[0]);
  EXPECT_RANGE(1u, 999u, row_ranges[1]);

  const auto& column_ranges = test.Ranges(kForColumns);
  EXPECT_EQ(5u, column_ranges.size());
  EXPECT_RANGE(0u, 1u, column_ranges[0]);
  EXPECT_RANGE(1u, 1u, column_ranges[1]);
  EXPECT_RANGE(2u, 1u, column_ranges[2]);
  EXPECT_RANGE(3u, 1u, column_ranges[3]);
  EXPECT_RANGE(4u, 4u, column_ranges[4]);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmRangesWithAutoRepeater) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(
      tree, &tree.View(),
      "display: grid;"
      "grid-template-columns: 5px repeat(auto-fit, 150px) repeat(3, 10px) "
      "10px 10px;"
      "grid-template-rows: repeat(20, 100px) 10px 10px");
  for (int i = 0; i < 4; ++i) {
    AddBox(tree, grid, "");
  }

  GridLayoutAlgorithmTest test(grid, LogicalSize(100, 100));
  EXPECT_EQ(test.GridItemCount(), 4U);

  const auto& row_ranges = test.Ranges(kForRows);
  EXPECT_EQ(4u, row_ranges.size());
  EXPECT_RANGE(0u, 1u, row_ranges[0]);
  EXPECT_RANGE(1u, 19u, row_ranges[1]);
  EXPECT_RANGE(20u, 1u, row_ranges[2]);
  EXPECT_RANGE(21u, 1u, row_ranges[3]);

  const auto& column_ranges = test.Ranges(kForColumns);
  EXPECT_EQ(7u, column_ranges.size());
  EXPECT_RANGE(0u, 1u, column_ranges[0]);
  EXPECT_RANGE(1u, 1u, column_ranges[1]);
  EXPECT_RANGE(2u, 1u, column_ranges[2]);
  EXPECT_RANGE(3u, 1u, column_ranges[3]);
  EXPECT_RANGE(4u, 1u, column_ranges[4]);
  EXPECT_RANGE(5u, 1u, column_ranges[5]);
  EXPECT_RANGE(6u, 1u, column_ranges[6]);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmRangesImplicit) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(tree, &tree.View(), "display: grid");
  AddBox(tree, grid, "grid-column: 1 / 2; grid-row: 1 / 2; width: 50px");
  AddBox(tree, grid, "grid-column: 2 / 3; grid-row: 1 / 2; width: 50px");
  AddBox(tree, grid, "grid-column: 1 / 2; grid-row: 2 / 3; width: 50px");
  AddBox(tree, grid, "grid-column: 2 / 5; grid-row: 2 / 3; width: 50px");

  GridLayoutAlgorithmTest test(grid, LogicalSize(100, 100));
  EXPECT_EQ(test.GridItemCount(), 4U);

  const auto& column_ranges = test.Ranges(kForColumns);
  EXPECT_EQ(3u, column_ranges.size());
  EXPECT_RANGE(0u, 1u, column_ranges[0]);
  EXPECT_RANGE(1u, 1u, column_ranges[1]);
  EXPECT_RANGE(2u, 2u, column_ranges[2]);

  const auto& row_ranges = test.Ranges(kForRows);
  EXPECT_EQ(2u, row_ranges.size());
  EXPECT_RANGE(0u, 1u, row_ranges[0]);
  EXPECT_RANGE(1u, 1u, row_ranges[1]);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmRangesImplicitAutoColumns) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(tree, &tree.View(), "display: grid");
  AddBox(tree, grid, "grid-row: 1 / 2; width: 50px");
  AddBox(tree, grid, "grid-row: 1 / 2; width: 50px");
  AddBox(tree, grid, "grid-row: 2 / 3; width: 50px");
  AddBox(tree, grid, "grid-row: 2 / 3; width: 50px");

  GridLayoutAlgorithmTest test(grid, LogicalSize(100, 100));
  EXPECT_EQ(test.GridItemCount(), 4U);

  const auto& column_ranges = test.Ranges(kForColumns);
  EXPECT_EQ(2u, column_ranges.size());
  EXPECT_RANGE(0u, 1u, column_ranges[0]);
  EXPECT_RANGE(1u, 1u, column_ranges[1]);

  const auto& row_ranges = test.Ranges(kForRows);
  EXPECT_EQ(2u, row_ranges.size());
  EXPECT_RANGE(0u, 1u, row_ranges[0]);
  EXPECT_RANGE(1u, 1u, row_ranges[1]);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmRangesImplicitAutoRows) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(tree, &tree.View(), "display: grid");
  AddBox(tree, grid, "grid-column: 1 / 2; width: 50px");
  AddBox(tree, grid, "grid-column: 2 / 3; width: 50px");
  AddBox(tree, grid, "grid-column: 1 / 2; width: 50px");
  AddBox(tree, grid, "grid-column: 2 / 5; width: 50px");

  GridLayoutAlgorithmTest test(grid, LogicalSize(100, 100));
  EXPECT_EQ(test.GridItemCount(), 4U);

  const auto& column_ranges = test.Ranges(kForColumns);
  EXPECT_EQ(3u, column_ranges.size());
  EXPECT_RANGE(0u, 1u, column_ranges[0]);
  EXPECT_RANGE(1u, 1u, column_ranges[1]);
  EXPECT_RANGE(2u, 2u, column_ranges[2]);

  const auto& row_ranges = test.Ranges(kForRows);
  EXPECT_EQ(2u, row_ranges.size());
  EXPECT_RANGE(0u, 1u, row_ranges[0]);
  EXPECT_RANGE(1u, 1u, row_ranges[1]);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmRangesImplicitMixed) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(tree, &tree.View(), "display: grid");
  AddBox(tree, grid, "grid-column: 2; grid-row: 1");
  for (int i = 0; i < 4; ++i) {
    AddBox(tree, grid, "");
  }

  GridLayoutAlgorithmTest test(grid, LogicalSize(100, 100));
  EXPECT_EQ(test.GridItemCount(), 5U);

  const auto& column_ranges = test.Ranges(kForColumns);
  EXPECT_EQ(2u, column_ranges.size());
  EXPECT_RANGE(0u, 1u, column_ranges[0]);
  EXPECT_RANGE(1u, 1u, column_ranges[1]);

  const auto& row_ranges = test.Ranges(kForRows);
  EXPECT_EQ(3u, row_ranges.size());
  EXPECT_RANGE(0u, 1u, row_ranges[0]);
  EXPECT_RANGE(1u, 1u, row_ranges[1]);
  EXPECT_RANGE(2u, 1u, row_ranges[2]);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmAutoGridPositions) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(
      tree, &tree.View(),
      "display: grid; width: 400px; height: 400px;"
      "grid-template-columns: 100px 100px; grid-template-rows: 100px 100px");
  AddBox(tree, grid,
         "width: 100px; height: 100px; grid-row: 2; grid-column: 2");
  AddBox(tree, grid, "width: 90px; height: 90px");
  AddBox(tree, grid, "width: 80px; height: 80px");
  AddBox(tree, grid, "width: 70px; height: 70px; grid-row: 1; grid-column: 1");

  GridLayoutAlgorithmTest test(grid, LogicalSize(500, 500));
  EXPECT_EQ(test.GridItemCount(), 4U);

  const std::vector<GridArea> grid_positions = test.GridItemGridAreas();
  ASSERT_EQ(grid_positions.size(), 4U);

  EXPECT_GRID_AREA(grid_positions[0], 1U, 2U, 1U, 2U);
  EXPECT_GRID_AREA(grid_positions[1], 1U, 2U, 0U, 1U);
  EXPECT_GRID_AREA(grid_positions[2], 0U, 1U, 1U, 2U);
  EXPECT_GRID_AREA(grid_positions[3], 0U, 1U, 0U, 1U);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmAutoDense) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(tree, &tree.View(),
                                 "display: grid; grid-auto-flow: dense;"
                                 "grid-template-columns: repeat(10, 40px);"
                                 "grid-template-rows: repeat(10, 40px)");
  constexpr std::string_view kItem =
      "border: 2px solid black; width: 100%; height: 100%; ";
  // a to g, then three with one line given, then six with none.
  for (const std::string_view placement : {
           "grid-column: 1 / 3; grid-row: 1 / 3",
           "grid-column: 4 / 8; grid-row: 1 / 4",
           "grid-column: 9 / 11; grid-row: 1 / 2",
           "grid-column: 1 / 3; grid-row: 4 / 6",
           "grid-column: 4 / 6; grid-row: 4 / 5",
           "grid-column: 7 / 10; grid-row: 5 / 6",
           "grid-column: 6 / 7; grid-row: 8 / 9",
           "grid-column: 6 / 8; grid-row-end: span 2",
           "grid-row: 4 / 5; grid-column-end: span 2",
           "grid-column: 6 / 7",
           "grid-column-end: span 5; grid-row-end: span 5",
           "grid-row-end: span 9",
           "grid-column-end: span 2; grid-row-end: span 3",
           "grid-row-end: span 5",
           "",
           "",
       }) {
    AddBox(tree, grid, base::StrCat({kItem, placement}));
  }

  GridLayoutAlgorithmTest test(grid, LogicalSize(500, 500));
  EXPECT_EQ(test.GridItemCount(), 16U);

  const std::vector<GridArea> grid_positions = test.GridItemGridAreas();
  ASSERT_EQ(grid_positions.size(), 16U);

  // Fixed placements: a-g.
  EXPECT_GRID_AREA(grid_positions[0], 0U, 2U, 0U, 2U);
  EXPECT_GRID_AREA(grid_positions[1], 3U, 7U, 0U, 3U);
  EXPECT_GRID_AREA(grid_positions[2], 8U, 10U, 0U, 1U);
  EXPECT_GRID_AREA(grid_positions[3], 0U, 2U, 3U, 5U);
  EXPECT_GRID_AREA(grid_positions[4], 3U, 5U, 3U, 4U);
  EXPECT_GRID_AREA(grid_positions[5], 6U, 9U, 4U, 5U);
  EXPECT_GRID_AREA(grid_positions[6], 5U, 6U, 7U, 8U);

  // Fixed on one dimension positions: h-j.
  EXPECT_GRID_AREA(grid_positions[7], 5U, 7U, 5U, 7U);
  EXPECT_GRID_AREA(grid_positions[8], 5U, 7U, 3U, 4U);
  EXPECT_GRID_AREA(grid_positions[9], 5U, 6U, 4U, 5U);

  // Auto on both dimensions positions: u-z.
  EXPECT_GRID_AREA(grid_positions[10], 0U, 5U, 5U, 10U);
  EXPECT_GRID_AREA(grid_positions[11], 9U, 10U, 1U, 10U);
  EXPECT_GRID_AREA(grid_positions[12], 7U, 9U, 1U, 4U);
  EXPECT_GRID_AREA(grid_positions[13], 2U, 3U, 0U, 5U);
  EXPECT_GRID_AREA(grid_positions[14], 7U, 8U, 0U, 1U);
  EXPECT_GRID_AREA(grid_positions[15], 0U, 1U, 2U, 3U);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmGridPositions) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "display: grid; height: 200px; grid-template-columns: 200px;"
             "grid-template-rows: repeat(6, 1fr)");
  AddBox(tree, grid, "");
  AddBox(tree, grid, "grid-row: -2 / 4");
  AddBox(tree, grid, "grid-row: span 2 / 7");

  GridLayoutAlgorithmTest test(grid, LogicalSize(500, 500));
  EXPECT_EQ(test.GridItemCount(), 3U);

  const auto& column_ranges = test.Ranges(kForColumns);
  EXPECT_EQ(2u, column_ranges.size());
  EXPECT_RANGE(0u, 1u, column_ranges[0]);
  EXPECT_RANGE(1u, 1u, column_ranges[1]);

  const auto& row_ranges = test.Ranges(kForRows);
  EXPECT_EQ(5u, row_ranges.size());
  EXPECT_RANGE(0u, 1u, row_ranges[0]);
  EXPECT_RANGE(1u, 2u, row_ranges[1]);
  EXPECT_RANGE(3u, 1u, row_ranges[2]);
  EXPECT_RANGE(4u, 1u, row_ranges[3]);
  EXPECT_RANGE(5u, 1u, row_ranges[4]);
}

TEST(GridLayoutAlgorithmTest, GridLayoutAlgorithmResolveFixedTrackSizes) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "width: 100px; height: 200px; display: grid;"
             "grid-template-columns: 25px repeat(3, 20px) minmax(15px, 10%);"
             "grid-template-rows: minmax(0px, 100px) 25% repeat(2, minmax(10%, "
             "35px))");

  GridLayoutAlgorithmTest test(grid,
                               LogicalSize(LayoutUnit(100), kIndefiniteSize));

  EXPECT_EQ(test.BaseSizes(kForColumns),
            std::vector<LayoutUnit>(
                {LayoutUnit(25), LayoutUnit(60), LayoutUnit(15)}));
  EXPECT_EQ(test.GrowthLimits(kForColumns),
            std::vector<LayoutUnit>(
                {LayoutUnit(25), LayoutUnit(60), LayoutUnit(15)}));

  EXPECT_EQ(test.BaseSizes(kForRows),
            std::vector<LayoutUnit>(
                {LayoutUnit(80), LayoutUnit(50), LayoutUnit(70)}));
  EXPECT_EQ(test.GrowthLimits(kForRows),
            std::vector<LayoutUnit>(
                {LayoutUnit(100), LayoutUnit(50), LayoutUnit(70)}));
}

TEST(GridLayoutAlgorithmTest,
     GridLayoutAlgorithmDetermineGridItemsSpanningIntrinsicOrFlexTracks) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "display: grid;"
             "grid-template-columns: repeat(2, min-content 1fr 2px 3px);"
             "grid-template-rows: max-content 1fr 50px fit-content(100px)");
  AddBox(tree, grid, "grid-column: 4 / 6; grid-row: -3 / -2");
  AddBox(tree, grid, "grid-column: 6 / 8; grid-row: -2 / -1");
  AddBox(tree, grid, "grid-column: 3 / 5; grid-row: -4 / -3");
  AddBox(tree, grid, "grid-column: 8 / 11; grid-row: -5 / -4");

  GridLayoutAlgorithmTest test(grid,
                               LogicalSize(LayoutUnit(100), kIndefiniteSize));

  EXPECT_EQ(test.GridItemsWithColumnSpanProperty(
                TrackSpanProperties::kHasIntrinsicTrack),
            std::vector<uint32_t>({0, 1, 3}));
  EXPECT_EQ(test.GridItemsWithColumnSpanProperty(
                TrackSpanProperties::kHasFlexibleTrack),
            std::vector<uint32_t>({1}));

  EXPECT_EQ(test.GridItemsWithRowSpanProperty(
                TrackSpanProperties::kHasIntrinsicTrack),
            std::vector<uint32_t>({1, 2, 3}));
  EXPECT_EQ(
      test.GridItemsWithRowSpanProperty(TrackSpanProperties::kHasFlexibleTrack),
      std::vector<uint32_t>({2}));
}

TEST(GridLayoutAlgorithmTest, FixedSizePositioning) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(
      tree, &tree.View(),
      "display: grid; width: 200px; height: 200px;"
      "grid-template-columns: 100px 100px; grid-template-rows: 100px 100px");
  HeapValueVector<cppgc::Member<LayoutBox>> items;
  for (int i = 0; i < 4; ++i) {
    items.push_back(AddBox(tree, grid, "width: 100px; height: 100px"));
  }
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "200x200@0,0");
  EXPECT_EQ(Place(items[0]), "100x100@0,0");
  EXPECT_EQ(Place(items[1]), "100x100@100,0");
  EXPECT_EQ(Place(items[2]), "100x100@0,100");
  EXPECT_EQ(Place(items[3]), "100x100@100,100");
}

TEST(GridLayoutAlgorithmTest, FixedSizePositioningAutoRows) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "display: grid; width: 200px; height: 200px;"
             "grid-auto-columns: 100px; grid-auto-rows: 100px");
  LayoutBox* const first = AddBox(tree, grid, "width: 100px; height: 100px");
  LayoutBox* const second =
      AddBox(tree, grid, "width: 100px; height: 100px; grid-column: 2");
  LayoutBox* const third = AddBox(tree, grid, "width: 100px; height: 100px");
  LayoutBox* const fourth = AddBox(tree, grid, "width: 100px; height: 100px");
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "200x200@0,0");
  EXPECT_EQ(Place(first), "100x100@0,0");
  EXPECT_EQ(Place(second), "100x100@100,0");
  EXPECT_EQ(Place(third), "100x100@0,100");
  EXPECT_EQ(Place(fourth), "100x100@100,100");
}

TEST(GridLayoutAlgorithmTest, SpecifiedPositionsOutOfOrder) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(
      tree, &tree.View(),
      "display: grid; width: 400px; height: 400px;"
      "grid-template-columns: 100px 100px; grid-template-rows: 100px 100px");
  LayoutBox* const first = AddBox(
      tree, grid, "width: 100px; height: 100px; grid-row: 2; grid-column: 2");
  LayoutBox* const second = AddBox(
      tree, grid, "width: 90px; height: 90px; grid-row: 1; grid-column: 1");
  LayoutBox* const third = AddBox(
      tree, grid, "width: 80px; height: 80px; grid-row: 1; grid-column: 2");
  LayoutBox* const fourth = AddBox(
      tree, grid, "width: 70px; height: 70px; grid-row: 2; grid-column: 1");
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "400x400@0,0");
  EXPECT_EQ(Place(first), "100x100@100,100");
  EXPECT_EQ(Place(second), "90x90@0,0");
  EXPECT_EQ(Place(third), "80x80@100,0");
  EXPECT_EQ(Place(fourth), "70x70@0,100");
}

TEST(GridLayoutAlgorithmTest, GridWithGap) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(
      tree, &tree.View(),
      "display: grid; width: 200px; height: 200px;"
      "grid-template-columns: 100px 100px; grid-template-rows: 100px 100px;"
      "grid-gap: 10px");
  HeapValueVector<cppgc::Member<LayoutBox>> items;
  for (int i = 0; i < 4; ++i) {
    items.push_back(AddBox(tree, grid, "width: 100px; height: 100px"));
  }
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "200x200@0,0");
  EXPECT_EQ(Place(items[0]), "100x100@0,0");
  EXPECT_EQ(Place(items[1]), "100x100@110,0");
  EXPECT_EQ(Place(items[2]), "100x100@0,110");
  EXPECT_EQ(Place(items[3]), "100x100@110,110");
}

TEST(GridLayoutAlgorithmTest, GridWithPercentGap) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "display: grid; width: 100px; height: 50px; grid-column-gap: 50%;"
             "grid-row-gap: 75%; grid-template-columns: 100px 200px;"
             "grid-template-rows: 100px 100px");
  HeapValueVector<cppgc::Member<LayoutBox>> items;
  for (int i = 0; i < 2; ++i) {
    items.push_back(AddBox(tree, grid, "width: 100px; height: 100px"));
    items.push_back(AddBox(tree, grid, "width: 200px; height: 100px"));
  }
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "100x50@0,0");
  EXPECT_EQ(Place(items[0]), "100x100@0,0");
  EXPECT_EQ(Place(items[1]), "200x100@150,0");
  EXPECT_EQ(Place(items[2]), "100x100@0,137.5");
  EXPECT_EQ(Place(items[3]), "200x100@150,137.5");
}

TEST(GridLayoutAlgorithmTest, AutoSizedGridWithGap) {
  BoxTreeForTest tree;
  LayoutBox* const grid =
      AddBox(tree, &tree.View(),
             "display: grid; width: auto; height: auto; grid-column-gap: 50px;"
             "grid-row-gap: 75px; grid-template-columns: 100px 200px;"
             "grid-template-rows: 100px 100px");
  HeapValueVector<cppgc::Member<LayoutBox>> items;
  for (int i = 0; i < 2; ++i) {
    items.push_back(AddBox(tree, grid, "width: 100px; height: 100px"));
    items.push_back(AddBox(tree, grid, "width: 200px; height: 100px"));
  }
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "1000x275@0,0");
  EXPECT_EQ(Place(items[0]), "100x100@0,0");
  EXPECT_EQ(Place(items[1]), "200x100@150,0");
  EXPECT_EQ(Place(items[2]), "100x100@0,175");
  EXPECT_EQ(Place(items[3]), "200x100@150,175");
}

// A percentage of the height is none of the height that the tracks give, and
// then it is of that height.
TEST(GridLayoutAlgorithmTest, AutoSizedGridWithPercentageGap) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(tree, &tree.View(),
                                 "display: grid; width: auto; height: auto;"
                                 "grid-template-columns: 100px 100px 100px;"
                                 "grid-template-rows: 100px 100px; gap: 5%");
  HeapValueVector<cppgc::Member<LayoutBox>> items;
  for (int i = 0; i < 6; ++i) {
    items.push_back(AddBox(tree, grid, ""));
  }
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "1000x200@0,0");
  EXPECT_EQ(Place(items[0]), "100x100@0,0");
  EXPECT_EQ(Place(items[1]), "100x100@150,0");
  EXPECT_EQ(Place(items[2]), "100x100@300,0");
  EXPECT_EQ(Place(items[3]), "100x100@0,110");
  EXPECT_EQ(Place(items[4]), "100x100@150,110");
  EXPECT_EQ(Place(items[5]), "100x100@300,110");
}

TEST(GridLayoutAlgorithmTest, ItemsSizeWithGap) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(
      tree, &tree.View(),
      "display: grid; width: 340px; height: 100px;"
      "grid-template-columns: 100px 100px 100px; grid-template-rows: 100px;"
      "column-gap: 20px");
  LayoutBox* const first =
      AddBox(tree, grid,
             "width: 100%; height: 100%; grid-row: 1 / 2; grid-column: 1 / 2");
  LayoutBox* const second =
      AddBox(tree, grid,
             "width: 100%; height: 100%; grid-row: 1 / 2; grid-column: 2 / 3");
  LayoutBox* const third =
      AddBox(tree, grid,
             "width: 100%; height: 100%; grid-row: 1 / 2; grid-column: 3 / 4");
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "340x100@0,0");
  EXPECT_EQ(Place(first), "100x100@0,0");
  EXPECT_EQ(Place(second), "100x100@120,0");
  EXPECT_EQ(Place(third), "100x100@240,0");
}

// The places are those of Blink's dump. The static ones are ours.
TEST(GridLayoutAlgorithmTest, PositionedOutOfFlowItems) {
  BoxTreeForTest tree;
  LayoutBox* const grid = AddBox(
      tree, &tree.View(),
      "display: grid; grid: 100px 100px 100px / 100px 100px 100px;"
      "width: 300px; height: auto; padding: 5px; border: 5px solid black;"
      "position: relative");
  constexpr std::string_view kAbsolute =
      "position: absolute; width: 50px; height: 50px; ";
  const auto add_absolute = [&](LayoutObject* parent,
                                std::string_view declarations) {
    return AddBox(tree, parent, base::StrCat({kAbsolute, declarations}));
  };
  LayoutBox* const first = add_absolute(
      grid,
      "grid-column-start: 2; grid-column-end: 3; grid-row-start: 2;"
      "grid-row-end: 3; align-self: center; justify-self: end");
  LayoutBox* const second = add_absolute(
      grid,
      "grid-column-start: auto; grid-column-end: 2; grid-row-start: 3;"
      "grid-row-end: auto; bottom: 30px");
  LayoutBox* const third = add_absolute(grid, "left: 200px");
  LayoutBox* const fourth =
      add_absolute(grid, "grid-column-start: 5; grid-column-end: 6");
  LayoutBox* const fifth = add_absolute(
      grid,
      "grid-column-start: auto; grid-column-end: 1; grid-row-start: 2;"
      "grid-row-end: 3");
  LayoutBox* const sixth = add_absolute(
      grid,
      "grid-column-start: 4; grid-column-end: auto; grid-row-start: 2;"
      "grid-row-end: 3");
  LayoutBox* const seventh =
      add_absolute(grid, "grid-column: -5 / 1; grid-row: 3 / -1");
  HeapValueVector<cppgc::Member<LayoutBox>> items;
  items.push_back(AddBox(tree, grid, ""));
  LayoutBox* const in_item =
      add_absolute(items.back(), "grid-column: 3; grid-row: 3");
  items.push_back(AddBox(tree, grid, ""));
  LayoutBox* const in_item_with_insets = add_absolute(
      items.back(), "grid-column: 3; grid-row: 3; left: 0; top: 0");
  for (int i = 0; i < 7; ++i) {
    items.push_back(AddBox(tree, grid, ""));
  }
  LayOut(grid, 1000);
  EXPECT_EQ(Place(grid), "320x320@0,0");
  for (int i = 0; i < 9; ++i) {
    SCOPED_TRACE(base::StrCat({"item ", base::NumberToString(i)}));
    EXPECT_EQ(Place(items[i]),
              base::StrCat({"100x100@", base::NumberToString(10 + i % 3 * 100),
                            ",", base::NumberToString(10 + i / 3 * 100)}));
  }
  // Blink places it at 160,135: its end and middle go to those of its area.
  EXPECT_EQ(StaticPlace(first), "210,160 end center");
  EXPECT_EQ(Place(first), "50x50@160,135");
  // At 5,235, which its bottom moves.
  EXPECT_EQ(StaticPlace(second), "5,210 start start");
  EXPECT_EQ(Place(second), "50x50@5,235");
  // At 205,5, which its left moves.
  EXPECT_EQ(StaticPlace(third), "5,5 start start");
  EXPECT_EQ(Place(third), "50x50@205,5");
  // Lines that the grid does not have are auto.
  EXPECT_EQ(StaticPlace(fourth), "5,5 start start");
  EXPECT_EQ(Place(fourth), "50x50@5,5");
  EXPECT_EQ(StaticPlace(fifth), "5,110 start start");
  EXPECT_EQ(Place(fifth), "50x50@5,110");
  EXPECT_EQ(StaticPlace(sixth), "310,110 start start");
  EXPECT_EQ(Place(sixth), "50x50@310,110");
  EXPECT_EQ(StaticPlace(seventh), "5,210 start start");
  EXPECT_EQ(Place(seventh), "50x50@5,210");
  // Without insets it stays where its item has it. Insets are of the area.
  EXPECT_EQ(Place(in_item), "50x50@10,10");
  EXPECT_EQ(Place(in_item_with_insets), "50x50@210,210");
}

// Blink's NGGridAxisType, of mitto's flag for a subgrid's axis.
TEST(GridLayoutAlgorithmTest, NGGridAxisType) {
  const scoped_refptr<const ComputedStyle> grid_style =
      TestStyle("display: grid");
  const scoped_refptr<const ComputedStyle> subgrid_style = TestStyle(
      "grid-template-columns: subgrid; grid-template-rows: subgrid [a]");

  EXPECT_FALSE(grid_style->GridTemplateColumns().is_subgrid);
  EXPECT_FALSE(grid_style->GridTemplateRows().is_subgrid);
  EXPECT_TRUE(subgrid_style->GridTemplateColumns().is_subgrid);
  EXPECT_TRUE(subgrid_style->GridTemplateRows().is_subgrid);
}

TEST(GridLayoutAlgorithmTest, SubgridLineNameList) {
  const scoped_refptr<const ComputedStyle> subgrid_style = TestStyle(
      "grid-template-columns: subgrid; grid-template-rows: subgrid [a] [b] "
      "[c]");
  const ComputedGridTrackList& computed_grid_column_track_list =
      subgrid_style->GridTemplateColumns();
  const ComputedGridTrackList& computed_grid_row_track_list =
      subgrid_style->GridTemplateRows();

  EXPECT_TRUE(computed_grid_column_track_list.is_subgrid);
  EXPECT_TRUE(computed_grid_row_track_list.is_subgrid);

  EXPECT_TRUE(computed_grid_column_track_list.ordered_named_lines.empty());

  const OrderedNamedGridLines& ordered_named_grid_row_lines =
      computed_grid_row_track_list.ordered_named_lines;
  EXPECT_EQ(ordered_named_grid_row_lines.size(), 3u);

  const std::vector<NamedGridLine> row_named_lines = {
      NamedGridLine{u"a"}, NamedGridLine{u"b"}, NamedGridLine{u"c"}};
  for (size_t i = 0; i < 3; ++i) {
    ASSERT_TRUE(ordered_named_grid_row_lines.contains(i));
    EXPECT_TRUE(ordered_named_grid_row_lines.at(i)[0] == row_named_lines[i]);
  }
}

TEST(GridLayoutAlgorithmTest, SubgridLineNameListWithRepeaters) {
  const scoped_refptr<const ComputedStyle> subgrid_style = TestStyle(
      "grid-template-columns: subgrid [a] repeat(auto-fill, [b] [c]) [d];"
      "grid-template-rows: subgrid [a] repeat(2, [b] [c]) [d]");
  const ComputedGridTrackList& computed_grid_column_track_list =
      subgrid_style->GridTemplateColumns();
  const ComputedGridTrackList& computed_grid_row_track_list =
      subgrid_style->GridTemplateRows();

  EXPECT_TRUE(computed_grid_column_track_list.is_subgrid);
  EXPECT_TRUE(computed_grid_row_track_list.is_subgrid);

  const OrderedNamedGridLines& ordered_named_grid_column_lines =
      computed_grid_column_track_list.ordered_named_lines;
  const OrderedNamedGridLines& auto_repeat_ordered_named_grid_column_lines =
      computed_grid_column_track_list.auto_repeat_ordered_named_lines;

  EXPECT_EQ(ordered_named_grid_column_lines.size(), 2u);
  EXPECT_EQ(auto_repeat_ordered_named_grid_column_lines.size(), 2u);

  const std::vector<NamedGridLine> column_named_lines = {
      NamedGridLine{u"a"}, NamedGridLine{u"b"}, NamedGridLine{u"c"},
      NamedGridLine{u"d"}};

  ASSERT_TRUE(ordered_named_grid_column_lines.contains(0));
  EXPECT_TRUE(ordered_named_grid_column_lines.at(0)[0] ==
              column_named_lines[0]);
  ASSERT_TRUE(ordered_named_grid_column_lines.contains(2));
  EXPECT_TRUE(ordered_named_grid_column_lines.at(2)[0] ==
              column_named_lines[3]);
  for (size_t i = 0; i < 2; ++i) {
    ASSERT_TRUE(auto_repeat_ordered_named_grid_column_lines.contains(i));
    EXPECT_TRUE(auto_repeat_ordered_named_grid_column_lines.at(i)[0] ==
                column_named_lines[i + 1]);
  }

  const OrderedNamedGridLines& ordered_named_grid_row_lines =
      computed_grid_row_track_list.ordered_named_lines;
  EXPECT_EQ(ordered_named_grid_row_lines.size(), 6u);

  const std::vector<NamedGridLine> row_named_lines = {
      NamedGridLine{u"a"},
      NamedGridLine{u"b", /*is_in_repeat=*/true, /*is_first_repeat=*/true},
      NamedGridLine{u"c", /*is_in_repeat=*/true, /*is_first_repeat=*/true},
      NamedGridLine{u"b", /*is_in_repeat=*/true},
      NamedGridLine{u"c", /*is_in_repeat=*/true},
      NamedGridLine{u"d"}};

  for (size_t i = 0; i < 6; ++i) {
    ASSERT_TRUE(ordered_named_grid_row_lines.contains(i));
    EXPECT_TRUE(ordered_named_grid_row_lines.at(i)[0] == row_named_lines[i]);
  }
}

}  // namespace

}  // namespace mitto
