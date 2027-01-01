// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The layout of a table: the inline sizes of its columns, the block sizes of
// its rows and sections, and where these and the captions go. A table that is
// broken across fragmentainers may repeat its header and footer in each.
//
// Blink also keeps where the collapsed borders are, for painting, which is not
// done here.
//
// Upstream: third_party/blink/renderer/core/layout/table/table_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/table/table_layout_algorithm.cc

#ifndef MITTO_LAYOUT_TABLE_TABLE_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_TABLE_TABLE_LAYOUT_ALGORITHM_H_

#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_break_token.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/layout/table/table_column_location.h"
#include "mitto/layout/table/table_layout_algorithm_types.h"
#include "mitto/layout/table/table_node.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ConstraintSpace;
class TableBorders;

// A caption that is laid out, before it has its place. Blink nests it in
// TableLayoutAlgorithm, where HeapValueVector would ask for its default value
// before its member initializers are known.
struct TableCaptionResult {
  CPPGC_DISALLOW_NEW();

 public:
  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(node);
    visitor->Trace(layout_result);
  }

  BlockNode node = nullptr;
  cppgc::Member<const LayoutResult> layout_result;
  BoxStrut margins;
};

class TableLayoutAlgorithm
    : public LayoutAlgorithm<TableNode, BoxFragmentBuilder, BlockBreakToken> {
 public:
  explicit TableLayoutAlgorithm(const LayoutAlgorithmParams& params);

  // For LayoutAlgorithm::Relayout().
  void SetupRelayoutData(const TableLayoutAlgorithm& previous, RelayoutType);

  static LayoutUnit ComputeTableInlineSize(
      const TableNode& table,
      const ConstraintSpace& space,
      const BoxStrut& table_border_padding);

  LayoutUnit ComputeCaptionBlockSize();

  const LayoutResult* Layout();

  MinMaxSizesResult ComputeMinMaxSizes(const MinMaxSizesInput&);

 private:
  void ComputeRows(LayoutUnit table_grid_inline_size,
                   const TableGroupedChildren& grouped_children,
                   const std::vector<TableColumnLocation>& column_locations,
                   const TableBorders& table_borders,
                   const LogicalSize& border_spacing,
                   const BoxStrut& table_border_padding,
                   LayoutUnit captions_block_size,
                   TableTypes::Rows* rows,
                   TableTypes::CellBlockConstraints* cell_block_constraints,
                   TableTypes::Sections* sections,
                   LayoutUnit* minimal_table_grid_block_size);

  const LayoutResult* GenerateFragment(
      LayoutUnit table_inline_size,
      LayoutUnit minimal_table_grid_block_size,
      const TableGroupedChildren& grouped_children,
      const std::vector<TableColumnLocation>& column_locations,
      const TableTypes::Rows& rows,
      const TableTypes::CellBlockConstraints& cell_block_constraints,
      const TableTypes::Sections& sections,
      const HeapValueVector<TableCaptionResult>& captions,
      const TableBorders& table_borders,
      const LogicalSize& border_spacing);

  // The block-size of the sections before any is stretched, which is the same
  // for every fragment.
  LayoutUnit total_table_min_block_size_;

  // Set to true when we're re-laying out without repeating table headers and
  // footers, and without cloning the block-end decorations, because we have
  // found out that the table box ends in this fragment.
  bool is_known_to_be_last_table_box_ = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_TABLE_TABLE_LAYOUT_ALGORITHM_H_
