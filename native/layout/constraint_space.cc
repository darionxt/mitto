// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/constraint_space.h"

#include <utility>
#include <variant>

#include "base/check.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/values_equivalent.h"

namespace mitto {

namespace {

// Whether both hold what a cached result may depend on alike, where a space
// without data of a kind has the initial ones.
template <typename Data>
bool MaySkipLayoutFor(const Data* data, const Data* other) {
  const Data initial;
  return (data ? *data : initial).MaySkipLayout(other ? *other : initial);
}

// The same for the rows and sections of tables, which have no initial data: a
// space with it is like none without it.
template <typename Data>
bool MaySkipTableLayoutFor(const Data* data, const Data* other) {
  if (!data || !other) {
    return !data && !other;
  }
  return data->MaySkipLayout(*other);
}

}  // namespace

ConstraintSpace::ConstraintSpace(WritingDirectionMode writing_direction)
    : available_size_(kIndefiniteSize, kIndefiniteSize),
      percentage_size_(kIndefiniteSize, kIndefiniteSize),
      bitfields_(writing_direction) {}

ConstraintSpace::ConstraintSpace(const ConstraintSpace& other) = default;
ConstraintSpace::ConstraintSpace(ConstraintSpace&& other) = default;
ConstraintSpace::~ConstraintSpace() = default;

ConstraintSpace::Bitfields::Bitfields(WritingDirectionMode writing_direction)
    : writing_mode(static_cast<unsigned>(writing_direction.GetWritingMode())),
      direction(static_cast<unsigned>(writing_direction.Direction())) {}
ConstraintSpace::Bitfields::Bitfields(const Bitfields& other) = default;

ConstraintSpace::SharedRareData::SharedRareData() = default;
ConstraintSpace::SharedRareData::SharedRareData(const SharedRareData& other)
    : RareData(other) {}
ConstraintSpace::SharedRareData::~SharedRareData() = default;

const ConstraintSpace& ConstraintSpace::CloneForBlockInInlineIfNeeded(
    std::optional<ConstraintSpace>& space) const {
  if (!ShouldTextBoxTrimNodeEnd()) {
    DCHECK(!ShouldForceTextBoxTrimEnd());
    return *this;
  }
  // A block-in-inline always has following lines, though it could be empty.
  // `ShouldTextBoxTrimEnd()` shouldn't trim the end if it's not the last
  // inflow child. See `CreateConstraintSpaceForChild()`.
  //
  // If all following lines are empty, which in turn makes it the last
  // *non-empty* inflow child, `RelayoutForTextBoxTrimEnd()` should run the
  // layout again with `ShouldForceTextBoxTrimEnd()` set.
  auto rare_data = base::MakeRefCounted<SharedRareData>(*rare_data_);
  if (ShouldForceTextBoxTrimEnd()) {
    rare_data->should_force_text_box_trim_end = false;
  } else {
    rare_data->should_text_box_trim_node_end = false;
    rare_data->should_text_box_trim_fragmentainer_end = false;
  }
  space.emplace(*this);
  space->rare_data_ = std::move(rare_data);
  return *space;
}

ConstraintSpace ConstraintSpace::CloneWithoutFragmentation() const {
  DCHECK(HasBlockFragmentation());
  auto rare_data = base::MakeRefCounted<SharedRareData>(*rare_data_);
  rare_data->block_direction_fragmentation_type = kFragmentNone;
  rare_data->is_block_fragmentation_forced_off = true;
  ConstraintSpace space(*this);
  space.rare_data_ = std::move(rare_data);
  return space;
}

void ConstraintSpace::ReplaceTableRowData(
    const TableConstraintSpaceData& table_data,
    size_t row_index) {
  const auto* const old_row = rare_data_->Get<RareData::TableRowData>();
  DCHECK(old_row);
  DCHECK(table_data.IsTableSpecificDataEqual(*old_row->table_data));
  DCHECK(table_data.MaySkipRowLayout(*old_row->table_data, row_index,
                                     old_row->row_index));
  auto rare_data = base::MakeRefCounted<SharedRareData>(*rare_data_);
  auto& row = rare_data->Ensure<RareData::TableRowData>();
  row.table_data = &table_data;
  row.row_index = row_index;
  rare_data_ = std::move(rare_data);
}

bool ConstraintSpace::RareData::MaySkipLayout(const RareData& other) const {
  return replaced_child_percentage_resolution_block_size ==
             other.replaced_child_percentage_resolution_block_size &&
         is_pushed_by_floats == other.is_pushed_by_floats &&
         is_restricted_block_size_table_cell ==
             other.is_restricted_block_size_table_cell &&
         hide_table_cell_if_empty == other.hide_table_cell_if_empty &&
         block_direction_fragmentation_type ==
             other.block_direction_fragmentation_type &&
         is_block_fragmentation_forced_off ==
             other.is_block_fragmentation_forced_off &&
         requires_content_before_breaking ==
             other.requires_content_before_breaking &&
         is_inside_balanced_columns == other.is_inside_balanced_columns &&
         should_ignore_forced_breaks == other.should_ignore_forced_breaks &&
         is_in_column_bfc == other.is_in_column_bfc &&
         is_past_break == other.is_past_break &&
         min_break_appeal == other.min_break_appeal &&
         propagate_child_break_values == other.propagate_child_break_values &&
         should_repeat == other.should_repeat &&
         is_inside_repeatable_content == other.is_inside_repeatable_content &&
         is_inside_break_avoid == other.is_inside_break_avoid &&
         should_text_box_trim_node_start ==
             other.should_text_box_trim_node_start &&
         should_text_box_trim_node_end == other.should_text_box_trim_node_end &&
         should_text_box_trim_fragmentainer_start ==
             other.should_text_box_trim_fragmentainer_start &&
         should_text_box_trim_fragmentainer_end ==
             other.should_text_box_trim_fragmentainer_end &&
         should_force_text_box_trim_end ==
             other.should_force_text_box_trim_end &&
         should_text_box_trim_inside_when_line_clamp ==
             other.should_text_box_trim_inside_when_line_clamp &&
         should_force_margin_trim_end == other.should_force_margin_trim_end &&
         base::ValuesEquivalent(grid_layout_subtree.get(),
                                other.grid_layout_subtree.get()) &&
         MaySkipLayoutFor(Get<BlockData>(), other.Get<BlockData>()) &&
         MaySkipLayoutFor(Get<TableCellData>(), other.Get<TableCellData>()) &&
         std::holds_alternative<TableCellData>(data) ==
             std::holds_alternative<TableCellData>(other.data) &&
         MaySkipTableLayoutFor(Get<TableRowData>(),
                               other.Get<TableRowData>()) &&
         MaySkipTableLayoutFor(Get<TableSectionData>(),
                               other.Get<TableSectionData>());
}

}  // namespace mitto
