// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the lines of an item's area are, from its grid-row and grid-column
// and the grid's track lists, names and areas, a subgrid's parents' too. Grid
// lanes, which Chrome 157 lays out only behind a flag, are left out.
//
// Upstream: third_party/blink/renderer/core/layout/grid/grid_line_resolver.h
// Upstream: third_party/blink/renderer/core/layout/grid/grid_line_resolver.cc

#ifndef MITTO_LAYOUT_GRID_GRID_LINE_RESOLVER_H_
#define MITTO_LAYOUT_GRID_GRID_LINE_RESOLVER_H_

#include <stdint.h>

#include <optional>

#include "base/memory/scoped_refptr.h"
#include "mitto/layout/grid/grid_area.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/style_grid_types.h"

namespace mitto {

class GridNamedLineCollection;

// This is a utility class with all the code related to grid items positions
// resolution.
class GridLineResolver {
 public:
  GridLineResolver(const ComputedStyle& grid_style,
                   uint32_t column_auto_repetitions,
                   uint32_t row_auto_repetitions);

  // Subgrids need to map named lines from every parent grid. This constructor
  // should be used exclusively by subgrids to differentiate such scenario.
  GridLineResolver(const ComputedStyle& grid_style,
                   const GridLineResolver& parent_line_resolver,
                   GridArea subgrid_area,
                   uint32_t column_auto_repetitions,
                   uint32_t row_auto_repetitions);

  // Out of line, as Chromium's style wants of a class that holds maps.
  GridLineResolver(const GridLineResolver&);
  GridLineResolver& operator=(const GridLineResolver&);
  GridLineResolver(GridLineResolver&&);
  GridLineResolver& operator=(GridLineResolver&&);
  ~GridLineResolver();

  bool operator==(const GridLineResolver& other) const;

  uint32_t ExplicitGridColumnCount() const;

  uint32_t ExplicitGridRowCount() const;

  uint32_t ExplicitGridTrackCount(
      GridTrackSizingDirection track_direction) const;

  uint32_t AutoRepetitions(GridTrackSizingDirection track_direction) const;

  uint32_t AutoRepeatTrackCount(GridTrackSizingDirection track_direction) const;

  uint32_t SubgridSpanSize(GridTrackSizingDirection track_direction) const;

  bool HasStandaloneAxis(GridTrackSizingDirection track_direction) const;

  GridSpan ResolveGridPositionsFromStyle(
      const ComputedStyle& item_style,
      GridTrackSizingDirection track_direction) const;

  const NamedGridLinesMap& ImplicitNamedLinesMap(
      GridTrackSizingDirection track_direction) const;

  const NamedGridLinesMap& ExplicitNamedLinesMap(
      GridTrackSizingDirection track_direction) const;

  // Blink gives a pointer to the style's areas, which the style here holds as
  // the CSS parser's, so this gives a copy, or none.
  std::optional<NamedGridAreaMap> NamedAreasMap() const;

 private:
  const NamedGridLinesMap& AutoRepeatLineNamesMap(
      GridTrackSizingDirection track_direction) const;

  const mitto::ComputedGridTrackList& ComputedGridTrackList(
      GridTrackSizingDirection track_direction) const;

  GridSpan ResolveGridPositionAgainstOppositePosition(
      int opposite_line,
      const GridPosition& position,
      GridPositionSide side) const;

  GridSpan ResolveNamedGridLinePositionAgainstOppositePosition(
      int opposite_line,
      const GridPosition& position,
      GridPositionSide side) const;

  int ResolveGridPosition(const GridPosition& position,
                          GridPositionSide side) const;

  uint32_t ExplicitGridSizeForSide(GridPositionSide side) const;

  uint32_t LookAheadForNamedGridLine(
      int start,
      uint32_t number_of_lines,
      uint32_t grid_last_line,
      GridNamedLineCollection& lines_collection) const;

  int LookBackForNamedGridLine(int end,
                               uint32_t number_of_lines,
                               int grid_last_line,
                               GridNamedLineCollection& lines_collection) const;

  uint32_t SpanSizeFromPositions(const GridPosition& initial_position,
                                 const GridPosition& final_position) const;

  int ResolveNamedGridLinePosition(const GridPosition& position,
                                   GridPositionSide side) const;

  void InitialAndFinalPositionsFromStyle(
      const ComputedStyle& grid_item_style,
      GridTrackSizingDirection track_direction,
      GridPosition& initial_position,
      GridPosition& final_position) const;

  GridSpan DefiniteGridSpanWithNamedSpanAgainstOpposite(
      int opposite_line,
      const GridPosition& position,
      GridPositionSide side,
      int last_line,
      GridNamedLineCollection& lines_collection) const;

  bool IsSubgridded(GridTrackSizingDirection track_direction) const;

  // This doesn't create a cycle as ComputedStyle doesn't have any references to
  // layout-time objects.
  scoped_refptr<const ComputedStyle> style_;

  uint32_t column_auto_repetitions_{1};
  uint32_t row_auto_repetitions_{1};
  uint32_t subgridded_columns_span_size_{kNotFound};
  uint32_t subgridded_rows_span_size_{kNotFound};

  std::optional<NamedGridLinesMap>
      subgridded_columns_merged_explicit_grid_line_names_;
  std::optional<NamedGridLinesMap>
      subgridded_rows_merged_explicit_grid_line_names_;

  std::optional<NamedGridLinesMap>
      subgridded_columns_merged_implicit_grid_line_names_;
  std::optional<NamedGridLinesMap>
      subgridded_rows_merged_implicit_grid_line_names_;

  std::optional<NamedGridAreaMap> subgrid_merged_named_areas_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GRID_GRID_LINE_RESOLVER_H_
