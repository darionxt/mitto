// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout of a table tells its sections, rows and cells of its grid.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_constraint_space_data.h

#ifndef MITTO_LAYOUT_TABLE_TABLE_CONSTRAINT_SPACE_DATA_H_
#define MITTO_LAYOUT_TABLE_TABLE_CONSTRAINT_SPACE_DATA_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "base/memory/ref_counted.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/table/table_column_location.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

// The same TableConstraintSpaceData object gets passed on the constraint
// space to all rows and sections within a single table. It contains all the
// geometry information needed to layout sections/rows/cells. This is different
// from most other algorithms, where the constraint space data is not shared.
class TableConstraintSpaceData
    : public base::RefCounted<TableConstraintSpaceData> {
 public:
  // |Section| holds the row index information used to map between table and
  // section row indexes.
  struct Section {
    bool MaySkipLayout(const Section& other) const {
      // We don't compare |start_row_index| as this is allowed to change.
      return row_count == other.row_count;
    }

    size_t start_row_index;  // First section row in table grid.
    size_t row_count;
  };

  // Data needed by row layout algorithm.
  struct Row {
    bool MaySkipLayout(const Row& other) const {
      // We don't compare |start_cell_index| as this is allowed to change.
      return block_size == other.block_size && cell_count == other.cell_count &&
             baseline == other.baseline && is_collapsed == other.is_collapsed;
    }

    LayoutUnit block_size;
    size_t start_cell_index;
    size_t cell_count;
    std::optional<LayoutUnit> baseline;
    bool is_collapsed;
  };

  // Data needed to layout a single cell.
  struct Cell {
    bool operator==(const Cell& other) const = default;

    // Size of borders drawn on the inside of the border box.
    BoxStrut borders;
    // Size of the cell. Need this for cells that span multiple rows.
    LayoutUnit rowspan_block_size;
    size_t start_column;
    bool is_initial_block_size_indefinite;
    bool has_descendant_that_depends_on_percentage_block_size;
  };

  TableConstraintSpaceData();
  TableConstraintSpaceData(const TableConstraintSpaceData&) = delete;
  TableConstraintSpaceData& operator=(const TableConstraintSpaceData&) = delete;

  bool IsTableSpecificDataEqual(const TableConstraintSpaceData& other) const;

  bool MaySkipRowLayout(const TableConstraintSpaceData& other,
                        size_t new_row_index,
                        size_t old_row_index) const;

  bool MaySkipSectionLayout(const TableConstraintSpaceData& other,
                            size_t new_section_index,
                            size_t old_section_index) const;

  std::vector<TableColumnLocation> column_locations;
  std::vector<Section> sections;
  std::vector<Row> rows;
  std::vector<Cell> cells;
  WritingDirectionMode table_writing_direction =
      WritingDirectionMode(WritingMode::kHorizontalTb, TextDirection::kLtr);
  LogicalSize table_border_spacing;

  // If the block-size of the table is specified (not 'auto').
  bool is_table_block_size_specified = false;
  bool has_collapsed_borders = false;

 private:
  friend class base::RefCounted<TableConstraintSpaceData>;
  ~TableConstraintSpaceData();
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_CONSTRAINT_SPACE_DATA_H_
