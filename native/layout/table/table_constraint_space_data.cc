// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_constraint_space_data.h"

#include "base/check_op.h"

namespace mitto {

TableConstraintSpaceData::TableConstraintSpaceData() = default;

TableConstraintSpaceData::~TableConstraintSpaceData() = default;

bool TableConstraintSpaceData::IsTableSpecificDataEqual(
    const TableConstraintSpaceData& other) const {
  return column_locations == other.column_locations &&
         table_writing_direction == other.table_writing_direction &&
         table_border_spacing == other.table_border_spacing &&
         is_table_block_size_specified == other.is_table_block_size_specified &&
         has_collapsed_borders == other.has_collapsed_borders;
}

bool TableConstraintSpaceData::MaySkipRowLayout(
    const TableConstraintSpaceData& other,
    size_t new_row_index,
    size_t old_row_index) const {
  DCHECK_LT(new_row_index, rows.size());
  DCHECK_LT(old_row_index, other.rows.size());

  const Row& new_row = rows[new_row_index];
  const Row& old_row = other.rows[old_row_index];
  if (!new_row.MaySkipLayout(old_row)) {
    return false;
  }

  DCHECK_EQ(new_row.cell_count, old_row.cell_count);

  for (size_t i = 0; i < new_row.cell_count; ++i) {
    if (cells[new_row.start_cell_index + i] !=
        other.cells[old_row.start_cell_index + i]) {
      return false;
    }
  }

  return true;
}

bool TableConstraintSpaceData::MaySkipSectionLayout(
    const TableConstraintSpaceData& other,
    size_t new_section_index,
    size_t old_section_index) const {
  DCHECK_LT(new_section_index, sections.size());
  DCHECK_LT(old_section_index, other.sections.size());

  const Section& new_section = sections[new_section_index];
  const Section& old_section = other.sections[old_section_index];
  if (!new_section.MaySkipLayout(old_section)) {
    return false;
  }

  DCHECK_EQ(new_section.row_count, old_section.row_count);

  // Collapsed-border painting has a dependency on the row-index.
  DCHECK_EQ(has_collapsed_borders, other.has_collapsed_borders);
  if (has_collapsed_borders &&
      new_section.start_row_index != old_section.start_row_index) {
    return false;
  }

  for (size_t i = 0; i < new_section.row_count; ++i) {
    if (!MaySkipRowLayout(other, new_section.start_row_index + i,
                          old_section.start_row_index + i)) {
      return false;
    }
  }

  return true;
}

}  // namespace mitto
