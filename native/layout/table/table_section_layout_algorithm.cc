// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_section_layout_algorithm.h"

#include <stddef.h>

#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_child_iterator.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/early_break.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/table/table_constraint_space_data.h"

namespace mitto {

TableSectionLayoutAlgorithm::TableSectionLayoutAlgorithm(
    const LayoutAlgorithmParams& params)
    : LayoutAlgorithm(params) {}

// Generated fragment structure:
// +-----section--------------+
// |       vspacing           |
// |  +--------------------+  |
// |  |      row           |  |
// |  +--------------------+  |
// |       vspacing           |
// |  +--------------------+  |
// |  |      row           |  |
// |  +--------------------+  |
// |       vspacing           |
// +--------------------------+
const LayoutResult* TableSectionLayoutAlgorithm::Layout() {
  const ConstraintSpace& constraint_space = GetConstraintSpace();
  const TableConstraintSpaceData& table_data = *constraint_space.TableData();
  const TableConstraintSpaceData::Section& section =
      table_data.sections[constraint_space.TableSectionIndex()];
  const LogicalSize available_size = {container_builder_.InlineSize(),
                                      kIndefiniteSize};
  DCHECK_EQ(table_data.table_writing_direction.GetWritingMode(),
            constraint_space.GetWritingMode());

  std::optional<LayoutUnit> first_baseline;
  std::optional<LayoutUnit> last_baseline;
  LogicalOffset offset;
  LayoutUnit intrinsic_block_size;
  bool is_first_non_collapsed_row = true;

  BlockChildIterator child_iterator(Node().FirstChild(), GetBreakToken(),
                                    /*calculate_child_idx=*/true);
  for (auto entry = child_iterator.NextChild();
       BlockNode row = To<BlockNode>(entry.block_node);
       entry = child_iterator.NextChild()) {
    const auto* const row_break_token = To<BlockBreakToken>(entry.token);
    const size_t row_index = section.start_row_index + *entry.index;
    DCHECK_LT(row_index, section.start_row_index + section.row_count);
    const bool is_row_collapsed = table_data.rows[row_index].is_collapsed;

    if (early_break_ && IsEarlyBreakTarget(*early_break_, container_builder_,
                                           row)) [[unlikely]] {
      container_builder_.AddBreakBeforeChild(row, kBreakAppealPerfect,
                                             /*is_forced_break=*/false);
      break;
    }

    if (!is_first_non_collapsed_row && !is_row_collapsed) {
      offset.block_offset += table_data.table_border_spacing.block_size;
    }

    ConstraintSpaceBuilder row_space_builder(constraint_space,
                                             table_data.table_writing_direction,
                                             /*is_new_fc=*/true);
    row_space_builder.SetAvailableSize(available_size);
    row_space_builder.SetPercentageResolutionSize(available_size);
    row_space_builder.SetIsFixedInlineSize(true);
    row_space_builder.SetTableRowData(&table_data, row_index);

    if (constraint_space.HasBlockFragmentation()) {
      SetupSpaceBuilderForFragmentation(
          container_builder_, row, offset.block_offset, &row_space_builder);
    }

    const LayoutResult* const row_result =
        row.Layout(row_space_builder.ToConstraintSpace(), row_break_token);

    if (constraint_space.HasBlockFragmentation()) {
      const LayoutUnit fragmentainer_block_offset =
          FragmentainerOffsetForChildren() + offset.block_offset;
      const BreakStatus break_status =
          BreakBeforeChildIfNeeded(row, *row_result, fragmentainer_block_offset,
                                   !is_first_non_collapsed_row);
      if (break_status == BreakStatus::kNeedsEarlierBreak) {
        return RelayoutAndBreakEarlier<TableSectionLayoutAlgorithm>(
            container_builder_.GetEarlyBreak());
      }
      if (break_status == BreakStatus::kBrokeBefore) {
        break;
      }
      DCHECK_EQ(break_status, BreakStatus::kContinue);
    }

    const auto& physical_fragment =
        To<PhysicalBoxFragment>(row_result->GetPhysicalFragment());
    const LogicalBoxFragment fragment(table_data.table_writing_direction,
                                      physical_fragment);

    // TODO(crbug.com/736093): Due to inconsistent writing-direction of
    // table-parts these DCHECKs may fail. When the above bug is fixed use the
    // logical fragment instead of the physical.
    DCHECK(fragment.FirstBaseline());
    DCHECK(fragment.LastBaseline());
    if (!first_baseline) {
      first_baseline = offset.block_offset + *physical_fragment.FirstBaseline();
    }
    last_baseline = offset.block_offset + *physical_fragment.LastBaseline();

    container_builder_.AddResult(*row_result, offset);
    offset.block_offset += fragment.BlockSize();
    is_first_non_collapsed_row &= is_row_collapsed;
    intrinsic_block_size = offset.block_offset;

    if (container_builder_.HasInflowChildBreakInside()) {
      break;
    }
  }

  if (!child_iterator.NextChild().block_node) {
    container_builder_.SetHasSeenAllChildren();
  }

  LayoutUnit block_size;
  if (constraint_space.IsFixedBlockSize()) {
    // A fixed block-size should only occur for a section without children.
    DCHECK_EQ(section.row_count, 0u);
    block_size = constraint_space.AvailableSize().block_size;
  } else {
    block_size = offset.block_offset;
    if (GetBreakToken()) {
      block_size += GetBreakToken()->ConsumedBlockSize();
    }
  }
  container_builder_.SetFragmentsTotalBlockSize(block_size);
  container_builder_.SetIntrinsicBlockSize(intrinsic_block_size);

  if (first_baseline) {
    container_builder_.SetFirstBaseline(*first_baseline);
  }
  if (last_baseline) {
    container_builder_.SetLastBaseline(*last_baseline);
  }
  container_builder_.SetIsTablePart();

  if (InvolvedInBlockFragmentation(container_builder_)) [[unlikely]] {
    const BreakStatus status = FinishFragmentation(&container_builder_);
    DCHECK_EQ(status, BreakStatus::kContinue);
  }

  container_builder_.HandleOofsAndSpecialDescendants();
  return container_builder_.ToBoxFragment();
}

}  // namespace mitto
