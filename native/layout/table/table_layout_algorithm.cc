// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_layout_algorithm.h"

#include <stddef.h>

#include <algorithm>
#include <optional>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/dcheck_is_on.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/layout/break_token_algorithm_data.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/disable_layout_side_effects_scope.h"
#include "mitto/layout/early_break.h"
#include "mitto/layout/fragmentation_utils.h"
#include "mitto/layout/geometry/box_sides.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/length_utils.h"
#include "mitto/layout/logical_box_fragment.h"
#include "mitto/layout/logical_fragment.h"
#include "mitto/layout/physical_box_fragment.h"
#include "mitto/layout/space_utils.h"
#include "mitto/layout/table/layout_table_column.h"
#include "mitto/layout/table/layout_table_column_visitor.h"
#include "mitto/layout/table/table_borders.h"
#include "mitto/layout/table/table_break_token_data.h"
#include "mitto/layout/table/table_child_iterator.h"
#include "mitto/layout/table/table_constraint_space_data.h"
#include "mitto/layout/table/table_fragment_data.h"
#include "mitto/layout/table/table_layout_utils.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/length.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

TableTypes::Caption ComputeCaptionConstraint(
    const ConstraintSpace& table_space,
    const ComputedStyle& table_style,
    const TableGroupedChildren& grouped_children,
    const MinMaxSizesInput& input) {
  // Caption inline size constraints.
  TableTypes::Caption caption_min_max;
  for (const BlockNode& caption : grouped_children.captions) {
    // Caption %-block-sizes are treated as auto, as there isn't a reasonable
    // block-size to resolve against.
    MinMaxConstraintSpaceBuilder builder(table_space, table_style, caption,
                                         /*is_new_fc=*/true);
    builder.SetAvailableBlockSize(kIndefiniteSize);
    const ConstraintSpace space = builder.ToConstraintSpace();

    MinMaxSizes min_max_sizes =
        ComputeMinAndMaxContentContribution(table_style, caption, space, input)
            .sizes;
    min_max_sizes += ComputeMarginsFor(space, caption.Style(),
                                       table_space.GetWritingDirection())
                         .InlineSum();
    caption_min_max.Encompass(min_max_sizes);
  }
  return caption_min_max;
}

TableTypes::Caption ComputeCaptionConstraint(
    const TableNode& table,
    const ConstraintSpace& table_space,
    const BoxStrut& table_border_padding,
    const TableGroupedChildren& grouped_children) {
  if (grouped_children.captions.empty()) {
    return TableTypes::Caption();
  }
  LayoutUnit available_inline_size = table_space.AvailableSize().inline_size;
  if (available_inline_size == kIndefiniteSize) {
    available_inline_size = LayoutUnit::Max();
  }
  if (table.Style().IsInShrinkToFitSubtree()) {
    const MinMaxSizes min_max = ComputeMinMaxInlineSizes(
        table_space, table, table_border_padding,
        /*auto_min_length=*/nullptr, [](SizeType) {
          return MinMaxSizesResult({kIndefiniteSize, kIndefiniteSize},
                                   /*depends_on_block_constraints=*/false);
        });
    available_inline_size =
        (min_max.ClampSizeToMinAndMax(available_inline_size) -
         table_border_padding.InlineSum())
            .ClampNegativeToZero();
  }
  return ComputeCaptionConstraint(
      table_space, table.Style(), grouped_children,
      MinMaxSizesInput::Constrained(available_inline_size));
}

ConstraintSpace CreateCaptionConstraintSpace(
    const ConstraintSpace& table_constraint_space,
    const ComputedStyle& table_style,
    const BlockNode& caption,
    LogicalSize available_size,
    std::optional<LayoutUnit> block_offset = std::nullopt) {
  ConstraintSpaceBuilder builder(table_constraint_space,
                                 caption.Style().GetWritingDirection(),
                                 /*is_new_fc=*/true);
  SetOrthogonalFallbackInlineSizeIfNeeded(table_style, caption, &builder);
  builder.SetAvailableSize(available_size);
  builder.SetPercentageResolutionSize(available_size);
  builder.SetInlineAutoBehavior(AutoSizeBehavior::kStretchImplicit);

  // If a block-offset is specified, it means that table captions are laid out
  // as part of normal table child layout (rather than in initial table
  // block-size calculation). That is normally only necessary if block
  // fragmentation is enabled, but may also occur if block fragmentation *was*
  // enabled for previous fragments, but is disabled for this fragment, because
  // of overflow clipping.
  if (block_offset && table_constraint_space.HasBlockFragmentation()) {
    SetupSpaceBuilderForFragmentation(
        table_constraint_space, caption,
        table_constraint_space.FragmentainerOffset() + *block_offset,
        table_constraint_space.FragmentainerBlockSize(),
        /*requires_content_before_breaking=*/false, &builder);
  }

  return builder.ToConstraintSpace();
}

TableCaptionResult LayoutCaption(
    const ConstraintSpace& table_constraint_space,
    const ComputedStyle& table_style,
    LayoutUnit table_inline_size,
    const ConstraintSpace& caption_constraint_space,
    const BlockNode& caption,
    BoxStrut margins,
    const BlockBreakToken* break_token = nullptr,
    const EarlyBreak* early_break = nullptr) {
  const LayoutResult* const layout_result =
      caption.Layout(caption_constraint_space, break_token, early_break);
  DCHECK_EQ(layout_result->Status(), LayoutResult::kSuccess);

  const LogicalFragment fragment(table_constraint_space.GetWritingDirection(),
                                 layout_result->GetPhysicalFragment());
  ResolveInlineAutoMargins(caption.Style(), table_style, table_inline_size,
                           fragment.InlineSize(), &margins);

  return {caption, layout_result, margins};
}

// Compute the margins of a caption as best as we can before layout (we need to
// lay out before we can resolve auto inline-margins). Remember that captions
// aren't actually inside the table, so its the *border-box* size of the table
// that matters here (not the content-box) when it comes to resolving
// percentages.
BoxStrut ComputeCaptionMargins(
    const ConstraintSpace& table_constraint_space,
    const BlockNode& caption,
    LayoutUnit table_border_box_inline_size,
    const BlockBreakToken* caption_break_token = nullptr) {
  BoxStrut margins =
      ComputeMarginsFor(caption.Style(), table_border_box_inline_size,
                        table_constraint_space.GetWritingDirection());
  AdjustMarginsForFragmentation(caption_break_token, &margins);
  return margins;
}

// Lays out the captions and adds their block sizes up. `captions` is null if
// that sum is all that is asked for.
void ComputeCaptionFragments(const BoxFragmentBuilder& table_builder,
                             const ComputedStyle& table_style,
                             const TableGroupedChildren& grouped_children,
                             HeapValueVector<TableCaptionResult>* captions,
                             LayoutUnit& captions_block_size) {
  const ConstraintSpace& table_constraint_space =
      table_builder.GetConstraintSpace();
  const LayoutUnit table_inline_size = table_builder.InlineSize();
  const LogicalSize available_size = {table_inline_size, kIndefiniteSize};
  for (const BlockNode& caption : grouped_children.captions) {
    const BoxStrut margins = ComputeCaptionMargins(table_constraint_space,
                                                   caption, table_inline_size);
    const ConstraintSpace caption_constraint_space =
        CreateCaptionConstraintSpace(table_constraint_space, table_style,
                                     caption, available_size);

    // If we are discarding the results (compute-only) and we are after layout
    // (|!NeedsLayout|), or if we are in block fragmentation, make sure not to
    // update the cached layout results. If we are block fragmented, a node may
    // generate multiple fragments, so make sure that we keep the fragments
    // generated and stored in the actual layout pass.
    std::optional<DisableLayoutSideEffectsScope> disable_side_effects;
    if ((!captions && !caption.GetLayoutBox()->NeedsLayout()) ||
        InvolvedInBlockFragmentation(table_builder)) {
      disable_side_effects.emplace();
    }

    const TableCaptionResult caption_result =
        LayoutCaption(table_constraint_space, table_style, table_inline_size,
                      caption_constraint_space, caption, margins);
    const LogicalFragment fragment(
        table_constraint_space.GetWritingDirection(),
        caption_result.layout_result->GetPhysicalFragment());
    captions_block_size +=
        fragment.BlockSize() + caption_result.margins.BlockSum();
    if (captions) {
      captions->push_back(caption_result);
    }
  }
}

LayoutUnit ComputeUndistributableTableSpace(
    const TableTypes::Columns& column_constraints,
    LayoutUnit inline_table_border_padding,
    LayoutUnit inline_border_spacing) {
  unsigned inline_space_count = 2;
  bool is_first_column = true;
  for (const TableTypes::Column& column : column_constraints.data) {
    if (!column.is_mergeable) {
      if (is_first_column) {
        is_first_column = false;
      } else {
        inline_space_count++;
      }
    }
  }

  return inline_table_border_padding +
         inline_space_count * inline_border_spacing;
}

// Empty table sizes have been a source of many inconsistencies
// between browsers.
LayoutUnit ComputeEmptyTableInlineSize(
    const ConstraintSpace& space,
    const ComputedStyle& table_style,
    LayoutUnit assignable_table_inline_size,
    LayoutUnit undistributable_space,
    const TableTypes::Caption& caption_constraint,
    const BoxStrut& table_border_padding,
    bool has_collapsed_borders) {
  // If table has a css inline size, use that.
  // TODO(https://crbug.com/313072): Should these IsAuto calls handle
  // intrinsic sizing keywords or calc-size() differently, e.g., by using
  // HasAutoOrContentOrIntrinsic rather than just HasAuto?
  if (space.IsFixedInlineSize() || space.IsInlineAutoBehaviorStretch() ||
      !table_style.LogicalWidth().IsAuto() ||
      !table_style.LogicalMinWidth().IsAuto()) {
    return assignable_table_inline_size + undistributable_space;
  }
  // If there is a caption, it defines table wrapper inline size.
  if (caption_constraint.min_size) {
    return std::max(caption_constraint.min_size,
                    table_border_padding.InlineSum());
  }
  // Table is defined by its border/padding.
  if (has_collapsed_borders) {
    return LayoutUnit();
  }

  return assignable_table_inline_size + table_border_padding.InlineSum();
}

// standard: https://www.w3.org/TR/css-tables-3/#computing-the-table-width
LayoutUnit ComputeAssignableTableInlineSize(
    const TableNode& table,
    const ConstraintSpace& space,
    const TableTypes::Columns& column_constraints,
    const TableTypes::Caption& caption_constraint,
    LayoutUnit undistributable_space,
    const BoxStrut& table_border_padding,
    bool is_fixed_layout) {
  if (space.IsFixedInlineSize()) {
    return (space.AvailableSize().inline_size - undistributable_space)
        .ClampNegativeToZero();
  }

  const MinMaxSizes grid_min_max = ComputeGridInlineMinMax(
      table, column_constraints, undistributable_space, is_fixed_layout,
      /*is_layout_pass=*/true);

  // Standard: "used width of the table".
  LayoutUnit used_table_inline_size = ComputeUsedInlineSizeForTableFragment(
      space, table, table_border_padding, grid_min_max);

  // |ComputeUsedInlineSizeForTableFragment| returns a value >= GRIDMIN because
  // of the |grid_min_max| parameter above.
  DCHECK_GE(used_table_inline_size, grid_min_max.min_size);

  // Don't allow the inline-size to go below the caption min-size.
  used_table_inline_size =
      std::max(used_table_inline_size, caption_constraint.min_size);

  // Standard: The assignable table width is the "used width of the table"
  // minus the total horizontal border spacing.
  const LayoutUnit assignable_table_inline_size =
      used_table_inline_size - undistributable_space;
  DCHECK_GE(assignable_table_inline_size, LayoutUnit());

  return assignable_table_inline_size;
}

// If |shrink_collapsed| is true, collapsed columns have zero width.
void ComputeLocationsFromColumns(
    const TableTypes::Columns& column_constraints,
    const std::vector<LayoutUnit>& column_sizes,
    LayoutUnit inline_border_spacing,
    bool shrink_collapsed,
    std::vector<TableColumnLocation>* column_locations,
    bool* has_collapsed_columns) {
  *has_collapsed_columns = false;
  column_locations->resize(column_constraints.data.size());
  bool is_first_non_collapsed_column = true;
  LayoutUnit column_offset = inline_border_spacing;
  for (size_t i = 0; i < column_constraints.data.size(); ++i) {
    TableColumnLocation& column_location = (*column_locations)[i];
    const TableTypes::Column& column_constraint = column_constraints.data[i];
    *has_collapsed_columns |= column_constraint.is_collapsed;
    // Empty mergeable columns are treated as collapsed.
    const bool is_empty_mergeable =
        column_constraint.is_mergeable &&
        (column_sizes[i] == kIndefiniteSize || column_sizes[i] == LayoutUnit());
    if (is_empty_mergeable ||
        (shrink_collapsed && column_constraint.is_collapsed)) {
      column_location.offset = column_offset;
      column_location.size = LayoutUnit();
      column_location.is_collapsed = true;
    } else {
      if (is_first_non_collapsed_column) {
        is_first_non_collapsed_column = false;
      } else {
        column_offset += inline_border_spacing;
      }
      column_location.offset = column_offset;
      column_location.size =
          column_sizes[i] != kIndefiniteSize ? column_sizes[i] : LayoutUnit();
      column_location.is_collapsed = false;
      column_offset += column_location.size;
    }
  }
}

scoped_refptr<const TableConstraintSpaceData> CreateConstraintSpaceData(
    const ComputedStyle& style,
    const std::vector<TableColumnLocation>& column_locations,
    const TableTypes::Sections& sections,
    const TableTypes::Rows& rows,
    const TableTypes::CellBlockConstraints& cell_block_constraints,
    const LogicalSize& border_spacing) {
  // TODO(https://crbug.com/313072): These should probably use
  // HasAutoOrContentOrIntrinsic rather than just HasAuto.
  const bool is_table_block_size_specified = !style.LogicalHeight().HasAuto();
  auto data = base::MakeRefCounted<TableConstraintSpaceData>();
  data->table_writing_direction = style.GetWritingDirection();
  data->table_border_spacing = border_spacing;
  data->is_table_block_size_specified = is_table_block_size_specified;
  data->has_collapsed_borders =
      style.BorderCollapse() == EBorderCollapse::kCollapse;
  data->column_locations = column_locations;

  data->sections.reserve(sections.size());
  for (const TableTypes::Section& section : sections) {
    data->sections.push_back({section.start_row, section.row_count});
  }
  data->rows.reserve(rows.size());
  for (const TableTypes::Row& row : rows) {
    data->rows.push_back({row.block_size, row.start_cell_index, row.cell_count,
                          row.baseline, row.is_collapsed});
  }
  data->cells.reserve(cell_block_constraints.size());
  // Traversing from section is necessary to limit cell's rowspan to the
  // section. The cell does not know what section it is in.
  for (const TableTypes::Section& section : sections) {
    for (size_t row_index = section.start_row;
         row_index < section.start_row + section.row_count; ++row_index) {
      const TableTypes::Row& row = rows[row_index];
      for (size_t cell_index = row.start_cell_index;
           cell_index < row.start_cell_index + row.cell_count; ++cell_index) {
        const TableTypes::CellBlockConstraint& cell_block_constraint =
            cell_block_constraints[cell_index];
        const auto [cell_block_size, is_initial_block_size_indefinite] =
            ComputeCellBlockSize(cell_block_constraint, rows, row_index,
                                 border_spacing, is_table_block_size_specified);

        const LayoutUnit rowspan_block_size =
            cell_block_constraint.effective_rowspan > 1 ? cell_block_size
                                                        : kIndefiniteSize;

        data->cells.push_back(
            {cell_block_constraint.borders, rowspan_block_size,
             cell_block_constraint.column_index,
             is_initial_block_size_indefinite,
             cell_block_constraint
                 .has_descendant_that_depends_on_percentage_block_size});
      }
    }
  }
  return data;
}

// Columns do not generate fragments. The geometry of a column is what scripts
// read of its element, and is stored in TableColumnGeometry.
class ColumnGeometriesBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  explicit ColumnGeometriesBuilder(
      const std::vector<TableColumnLocation>& column_locations)
      : column_locations_(column_locations) {}

  void VisitCol(const LayoutInputNode& col,
                size_t start_column_index,
                size_t span) {
    const size_t end_column_index = start_column_index + span - 1;
    DCHECK_LE(end_column_index, column_locations_.size() - 1);
    LayoutTableColumn* const column = To<LayoutTableColumn>(col.GetLayoutBox());
    column->SetColumnIndex(column_geometries_.size());
    column_geometries_.push_back(
        {column,
         column_locations_[start_column_index].offset -
             column_locations_[0].offset,
         column_locations_[end_column_index].offset +
             column_locations_[end_column_index].size -
             column_locations_[start_column_index].offset});
  }

  void EnterColgroup(const LayoutInputNode& colgroup,
                     size_t start_column_index) {}

  void LeaveColgroup(const LayoutInputNode& colgroup,
                     size_t start_column_index,
                     size_t span,
                     bool has_children) {
    if (span != 0) {
      VisitCol(colgroup, start_column_index, span);
    }
  }

  HeapValueVector<TableColumnGeometry> TakeColumnGeometries() {
    return std::move(column_geometries_);
  }

 private:
  const std::vector<TableColumnLocation>& column_locations_;
  HeapValueVector<TableColumnGeometry> column_geometries_;
};

LayoutUnit ComputeTableSizeFromColumns(
    const std::vector<TableColumnLocation>& column_locations,
    const BoxStrut& table_border_padding,
    const LogicalSize& border_spacing) {
  return column_locations.back().offset + column_locations.back().size +
         table_border_padding.InlineSum() + border_spacing.inline_size;
}

// Border-box block extent of what CSS calls the "table box" [1]
// (i.e. everything except for captions).
//
// [1] https://www.w3.org/TR/CSS22/tables.html#model
struct TableBoxExtent {
  LayoutUnit start;
  LayoutUnit end;
};

// Call when beginning layout of the table box (typically right before laying
// out the first section).
TableBoxExtent BeginTableBoxLayout(
    LayoutUnit block_start_border_edge,
    LayoutUnit table_border_padding_block_start) {
  return {block_start_border_edge,
          block_start_border_edge + table_border_padding_block_start};
}

// Call when done with layout of the table box (typically right after having
// laid out the last table section).
LayoutUnit EndTableBoxLayout(LayoutUnit table_border_padding_block_end,
                             LayoutUnit border_spacing_after_last_section,
                             LayoutUnit minimal_table_grid_block_size,
                             TableBoxExtent* extent,
                             LayoutUnit* grid_block_size_inflation) {
  DCHECK_LE(extent->start, extent->end);
  extent->end +=
      border_spacing_after_last_section + table_border_padding_block_end;
  const LayoutUnit sections_total_size = extent->end - extent->start;
  const LayoutUnit grid_block_size =
      std::max(sections_total_size, minimal_table_grid_block_size);
  extent->end = extent->start + grid_block_size;

  // Record how much minimal_table_grid_block_size inflated the grid
  // block-size. This should be excluded from intrinsic block-size.
  *grid_block_size_inflation = grid_block_size - sections_total_size;

  return extent->end;
}

}  // namespace

TableLayoutAlgorithm::TableLayoutAlgorithm(const LayoutAlgorithmParams& params)
    : LayoutAlgorithm(params) {}

// static
LayoutUnit TableLayoutAlgorithm::ComputeTableInlineSize(
    const TableNode& table,
    const ConstraintSpace& space,
    const BoxStrut& table_border_padding) {
  const bool is_fixed_layout = table.Style().IsFixedTableLayout();

  const LogicalSize border_spacing = TableBorderSpacing(table.Style());
  const TableGroupedChildren grouped_children(table);

  // Compute min/max inline constraints.
  const scoped_refptr<const TableTypes::Columns> column_constraints =
      table.GetColumnConstraints(grouped_children);

  const TableTypes::Caption caption_constraint = ComputeCaptionConstraint(
      table, space, table_border_padding, grouped_children);

  const LayoutUnit undistributable_space = ComputeUndistributableTableSpace(
      *column_constraints, table_border_padding.InlineSum(),
      border_spacing.inline_size);

  const LayoutUnit assignable_table_inline_size =
      ComputeAssignableTableInlineSize(
          table, space, *column_constraints, caption_constraint,
          undistributable_space, table_border_padding, is_fixed_layout);
  if (column_constraints->data.empty()) {
    return ComputeEmptyTableInlineSize(
        space, table.Style(), assignable_table_inline_size,
        undistributable_space, caption_constraint, table_border_padding,
        table.GetTableBorders()->IsCollapsed());
  }

  const std::vector<LayoutUnit> column_sizes =
      SynchronizeAssignableTableInlineSizeAndColumns(
          assignable_table_inline_size, is_fixed_layout, *column_constraints);

  // Final inline size must depend on column locations, because columns can be
  // hidden.
  std::vector<TableColumnLocation> column_locations;
  bool has_collapsed_columns;
  ComputeLocationsFromColumns(
      *column_constraints, column_sizes, border_spacing.inline_size,
      /*shrink_collapsed=*/true, &column_locations, &has_collapsed_columns);
  return std::max(ComputeTableSizeFromColumns(
                      column_locations, table_border_padding, border_spacing),
                  caption_constraint.min_size);
}

LayoutUnit TableLayoutAlgorithm::ComputeCaptionBlockSize() {
  const TableGroupedChildren grouped_children(Node());
  LayoutUnit captions_block_size;
  ComputeCaptionFragments(container_builder_, Style(), grouped_children,
                          /*captions=*/nullptr, captions_block_size);
  return captions_block_size;
}

void TableLayoutAlgorithm::SetupRelayoutData(
    const TableLayoutAlgorithm& previous,
    RelayoutType relayout_type) {
  LayoutAlgorithm::SetupRelayoutData(previous, relayout_type);
  is_known_to_be_last_table_box_ = relayout_type == kRelayoutAsLastTableBox ||
                                   previous.is_known_to_be_last_table_box_;
}

const LayoutResult* TableLayoutAlgorithm::Layout() {
  if (is_known_to_be_last_table_box_) {
    // This is the last table box fragment. Shouldn't reserve space for cloned
    // block-end box decorations.
    container_builder_.SetShouldCloneBoxEndDecorations(false);
    // And since this is the last table box fragment, be sure *not* to break
    // before any trailing decorations (even if that would cause it to overflow
    // the fragmentainer).
    container_builder_.SetShouldPreventBreakBeforeBlockEndDecorations(true);
  }

  const bool is_fixed_layout = Style().IsFixedTableLayout();
  const LogicalSize border_spacing = TableBorderSpacing(Style());
  const TableGroupedChildren grouped_children(Node());
  const TableBorders* const table_borders = Node().GetTableBorders();
  DCHECK(table_borders);
  const BoxStrut border_padding = container_builder_.BorderPadding();

  // Algorithm:
  // - Compute inline constraints.
  // - Redistribute assignble table inline size to inline constraints.
  // - Compute column locations.
  // - Compute row block sizes.
  // - Generate fragment.
  const scoped_refptr<const TableTypes::Columns> column_constraints =
      Node().GetColumnConstraints(grouped_children);
  const TableTypes::Caption caption_constraint = ComputeCaptionConstraint(
      Node(), GetConstraintSpace(), border_padding, grouped_children);
  // Compute assignable table inline size.
  // Standard: https://www.w3.org/TR/css-tables-3/#width-distribution
  const LayoutUnit undistributable_space = ComputeUndistributableTableSpace(
      *column_constraints, border_padding.InlineSum(),
      border_spacing.inline_size);

  const LayoutUnit assignable_table_inline_size =
      ComputeAssignableTableInlineSize(
          Node(), GetConstraintSpace(), *column_constraints, caption_constraint,
          undistributable_space, border_padding, is_fixed_layout);

  // Distribute assignable table width.
  const std::vector<LayoutUnit> column_sizes =
      SynchronizeAssignableTableInlineSizeAndColumns(
          assignable_table_inline_size, is_fixed_layout, *column_constraints);

  std::vector<TableColumnLocation> column_locations;
  bool has_collapsed_columns;
  ComputeLocationsFromColumns(
      *column_constraints, column_sizes, border_spacing.inline_size,
      /*shrink_collapsed=*/false, &column_locations, &has_collapsed_columns);

  LayoutUnit table_inline_size_before_collapse;
  const bool is_grid_empty = column_locations.empty();
  if (is_grid_empty) {
    table_inline_size_before_collapse = ComputeEmptyTableInlineSize(
        GetConstraintSpace(), Style(), assignable_table_inline_size,
        undistributable_space, caption_constraint, border_padding,
        table_borders->IsCollapsed());
  } else {
    table_inline_size_before_collapse = ComputeTableSizeFromColumns(
        column_locations, border_padding, border_spacing);
  }

  // Before we can determine the block-size of the sections/rows, we need to
  // layout all of our captions.
  //
  // The block-size taken by the captions, *subtracts* from the available
  // block-size given to the table-grid.
  HeapValueVector<TableCaptionResult> captions;
  LayoutUnit captions_block_size;
  ComputeCaptionFragments(container_builder_, Style(), grouped_children,
                          &captions, captions_block_size);

  TableTypes::Rows rows;
  TableTypes::CellBlockConstraints cell_block_constraints;
  TableTypes::Sections sections;
  LayoutUnit minimal_table_grid_block_size;
  ComputeRows(table_inline_size_before_collapse - border_padding.InlineSum(),
              grouped_children, column_locations, *table_borders,
              border_spacing, border_padding, captions_block_size, &rows,
              &cell_block_constraints, &sections,
              &minimal_table_grid_block_size);

  if (has_collapsed_columns) {
    ComputeLocationsFromColumns(
        *column_constraints, column_sizes, border_spacing.inline_size,
        /*shrink_collapsed=*/true, &column_locations, &has_collapsed_columns);
  }
#if DCHECK_IS_ON()
  // To avoid number rounding issues, instead of comparing sizes
  // equality, we check whether sizes differ in less than a pixel.
  if (!has_collapsed_columns) {
    // Columns define table whose inline size equals InitialFragmentGeometry.
    DCHECK_LT(
        (table_inline_size_before_collapse - container_builder_.InlineSize())
            .Abs(),
        LayoutUnit(1));
  } else {
    const LayoutUnit table_inline_size =
        std::max(ComputeTableSizeFromColumns(column_locations, border_padding,
                                             border_spacing),
                 caption_constraint.min_size);
    if (GetConstraintSpace().IsFixedInlineSize()) {
      // Collapsed columns + fixed inline size: columns define table whose
      // inline size is less or equal InitialFragmentGeometry.
      DCHECK_LE(table_inline_size, container_builder_.InlineSize());
    } else {
      DCHECK_LT((table_inline_size - container_builder_.InlineSize()).Abs(),
                LayoutUnit(1));
    }
  }
#endif

  const LayoutResult* const result = GenerateFragment(
      container_builder_.InlineSize(), minimal_table_grid_block_size,
      grouped_children, column_locations, rows, cell_block_constraints,
      sections, captions, *table_borders,
      is_grid_empty ? LogicalSize() : border_spacing);

  if (result->Status() == LayoutResult::kNeedsRelayoutAsLastTableBox) {
    DCHECK(!is_known_to_be_last_table_box_);
    return Relayout<TableLayoutAlgorithm>(kRelayoutAsLastTableBox);
  }
  if (result->Status() == LayoutResult::kNeedsEarlierBreak) {
    // We shouldn't insert early-breaks when we're relaying out as the last
    // table-box fragment. That should take place *first*.
    DCHECK(!is_known_to_be_last_table_box_);
    return RelayoutAndBreakEarlier<TableLayoutAlgorithm>(
        *result->GetEarlyBreak());
  }
  return result;
}

MinMaxSizesResult TableLayoutAlgorithm::ComputeMinMaxSizes(
    const MinMaxSizesInput& input) {
  const bool is_fixed_layout = Style().IsFixedTableLayout();

  const LogicalSize border_spacing = TableBorderSpacing(Style());
  const BoxStrut border_padding = container_builder_.BorderPadding();
  const TableGroupedChildren grouped_children(Node());

  const scoped_refptr<const TableTypes::Columns> column_constraints =
      Node().GetColumnConstraints(grouped_children);
  const TableTypes::Caption caption_constraint = ComputeCaptionConstraint(
      GetConstraintSpace(), Style(), grouped_children, input);

  const LayoutUnit undistributable_space = ComputeUndistributableTableSpace(
      *column_constraints, border_padding.InlineSum(),
      border_spacing.inline_size);

  const MinMaxSizes grid_min_max = ComputeGridInlineMinMax(
      Node(), *column_constraints, undistributable_space, is_fixed_layout,
      /*is_layout_pass=*/false);

  MinMaxSizes min_max{
      std::max(grid_min_max.min_size, caption_constraint.min_size),
      std::max(grid_min_max.max_size, caption_constraint.min_size)};

  if (is_fixed_layout && Style().LogicalWidth().HasPercent()) {
    min_max.max_size = TableTypes::kTableMaxInlineSize;
  }
  DCHECK_LE(min_max.min_size, min_max.max_size);
  return MinMaxSizesResult(min_max, /*depends_on_block_constraints=*/false);
}

void TableLayoutAlgorithm::ComputeRows(
    LayoutUnit table_grid_inline_size,
    const TableGroupedChildren& grouped_children,
    const std::vector<TableColumnLocation>& column_locations,
    const TableBorders& table_borders,
    const LogicalSize& border_spacing,
    const BoxStrut& table_border_padding,
    LayoutUnit captions_block_size,
    TableTypes::Rows* rows,
    TableTypes::CellBlockConstraints* cell_block_constraints,
    TableTypes::Sections* sections,
    LayoutUnit* minimal_table_grid_block_size) {
  DCHECK(rows->empty());
  DCHECK(cell_block_constraints->empty());

  const TableBreakTokenData* table_break_data = nullptr;
  if (GetBreakToken()) {
    table_break_data =
        DynamicTo<TableBreakTokenData>(GetBreakToken()->TokenData());
  }
  if (table_break_data) {
    DCHECK(IsBreakInside(GetBreakToken()));
    *rows = table_break_data->rows;
    *cell_block_constraints = table_break_data->cell_block_constraints;
    *sections = table_break_data->sections;
    total_table_min_block_size_ = table_break_data->total_table_min_block_size;
  } else {
    DCHECK_EQ(total_table_min_block_size_, LayoutUnit());
    const bool is_table_block_size_specified =
        !Style().LogicalHeight().IsAuto();
    size_t section_index = 0;
    for (auto it = grouped_children.begin(); it != grouped_children.end();
         ++it) {
      ComputeSectionMinimumRowBlockSizes(
          *it, table_grid_inline_size, is_table_block_size_specified,
          column_locations, table_borders, border_spacing.block_size,
          section_index++, it.TreatAsTBody(), sections, rows,
          cell_block_constraints);
      total_table_min_block_size_ += sections->back().block_size;
    }
  }

  const ConstraintSpace& space = GetConstraintSpace();

  LayoutUnit css_table_block_size;
  if (space.IsInitialBlockSizeIndefinite() && !space.IsFixedBlockSize()) {
    // We get here when a flexbox wants to use the table's intrinsic height as
    // an input to the flex algorithm.
    css_table_block_size = kIndefiniteSize;
  } else {
    // If we can correctly resolve our min-block-size we want to distribute
    // sections/rows into this space. Pass a definite intrinsic block-size into
    // |ComputeBlockSizeForFragment| to force it to resolve.
    //
    // NOTE: We use `ResolveMainBlockLength` for resolving `min_length` so that
    // it will resolve to `kIndefiniteSize` if unresolvable.
    const Length& min_length = Style().LogicalMinHeight();
    const LayoutUnit intrinsic_block_size =
        min_length.HasAuto() ||
                ResolveMainBlockLength(space, Style(), table_border_padding,
                                       min_length, /*auto_length=*/nullptr,
                                       kIndefiniteSize) == kIndefiniteSize
            ? kIndefiniteSize
            : table_border_padding.BlockSum();

    LayoutUnit override_available_block_size = kIndefiniteSize;
    if (space.AvailableSize().block_size != kIndefiniteSize) {
      override_available_block_size =
          (space.AvailableSize().block_size - captions_block_size)
              .ClampNegativeToZero();
    }

    css_table_block_size = ComputeBlockSizeForFragment(
        space, Node(), table_border_padding, intrinsic_block_size,
        table_grid_inline_size, override_available_block_size);
  }
  // In quirks mode, empty tables ignore any specified block-size.
  const bool is_empty_quirks_mode_table =
      Node().GetDocument().InQuirksMode() &&
      grouped_children.begin() == grouped_children.end();

  // Redistribute CSS table block size if necessary.
  if (css_table_block_size != kIndefiniteSize && !is_empty_quirks_mode_table) {
    *minimal_table_grid_block_size = css_table_block_size;
    const LayoutUnit distributable_block_size = std::max(
        LayoutUnit(), css_table_block_size - table_border_padding.BlockSum());
    if (distributable_block_size > total_table_min_block_size_) {
      DistributeTableBlockSizeToSections(
          border_spacing.block_size, distributable_block_size, sections, rows);
    }
  }

  for (TableTypes::Row& row : *rows) {
    if (!row.is_collapsed) {
      continue;
    }

    // Collapsed rows get zero block-size, and shrink the minimum table size.
    // TODO(ikilpatrick): As written |minimal_table_grid_block_size| can go
    // negative. Investigate.
    if (*minimal_table_grid_block_size != LayoutUnit()) {
      *minimal_table_grid_block_size -= row.block_size;
      if (rows->size() > 1) {
        *minimal_table_grid_block_size -= border_spacing.block_size;
      }
    }
    row.block_size = LayoutUnit();
  }
}

// Generated fragment structure
// +---- table wrapper fragment ----+
// |     top caption fragments      |
// |     table border/padding       |
// |       block_spacing            |
// |         section                |
// |       block_spacing            |
// |         section                |
// |       block_spacing            |
// |     table border/padding       |
// |     bottom caption fragments   |
// +--------------------------------+
const LayoutResult* TableLayoutAlgorithm::GenerateFragment(
    LayoutUnit table_inline_size,
    LayoutUnit minimal_table_grid_block_size,
    const TableGroupedChildren& grouped_children,
    const std::vector<TableColumnLocation>& column_locations,
    const TableTypes::Rows& rows,
    const TableTypes::CellBlockConstraints& cell_block_constraints,
    const TableTypes::Sections& sections,
    const HeapValueVector<TableCaptionResult>& captions,
    const TableBorders& table_borders,
    const LogicalSize& border_spacing) {
  const TableBreakTokenData* incoming_table_break_data = nullptr;
  LogicalBoxSides border_padding_sides_to_include;
  const ConstraintSpace& constraint_space = GetConstraintSpace();
  const LayoutUnit fragmentainer_space_at_start =
      FragmentainerSpaceLeftForChildren();
  LayoutUnit previously_consumed_block_size;
  LayoutUnit previously_consumed_table_box_block_size;

  // border-spacing that is to be added before the first table section (if any)
  // in this fragment. We will omit this when resuming table box layout in a
  // subsequent fragment.
  LayoutUnit border_spacing_before_first_section = border_spacing.block_size;

  bool is_past_table_box = false;
  if (GetBreakToken()) {
    previously_consumed_block_size = GetBreakToken()->ConsumedBlockSize();
    incoming_table_break_data =
        DynamicTo<TableBreakTokenData>(GetBreakToken()->TokenData());
    if (incoming_table_break_data) {
      previously_consumed_table_box_block_size =
          incoming_table_break_data->consumed_table_box_block_size;
      minimal_table_grid_block_size -= previously_consumed_table_box_block_size;
      is_past_table_box = incoming_table_break_data->is_past_table_box;
      if (incoming_table_break_data->has_entered_table_box) {
        // The block-start border won't be in this fragment when resuming in the
        // slicing box decoration break model (and also not in the cloning
        // model, if we're already past the table box (and just dealing with
        // bottom captions, essentially)).
        if (Style().BoxDecorationBreak() == EBoxDecorationBreak::kSlice ||
            is_past_table_box) {
          border_padding_sides_to_include.block_start = false;
        }
        border_spacing_before_first_section = LayoutUnit();
      }
      if (is_past_table_box) {
        border_padding_sides_to_include.block_end = false;
      }
    }
  }

  const WritingDirectionMode table_writing_direction =
      Style().GetWritingDirection();
  const scoped_refptr<const TableConstraintSpaceData> constraint_space_data =
      CreateConstraintSpaceData(Style(), column_locations, sections, rows,
                                cell_block_constraints, border_spacing);
  const BoxStrut border_padding = container_builder_.BorderScrollbarPadding();
  const bool has_collapsed_borders = table_borders.IsCollapsed();

  // The current layout position.
  LayoutUnit child_block_offset;

  // border-spacing to add after the last table section in this fragment. We may
  // want to omit it in some cases, in which case it will be set to 0.
  LayoutUnit border_spacing_after_last_section;

  bool has_container_separation = false;

  // We have already laid out the captions, in order to calculate the table grid
  // size. We can re-use these results now, unless we're in block fragmentation.
  // In that case we need to lay them out again now, so that they fragment and
  // resume properly.
  const bool is_fragmented = InvolvedInBlockFragmentation(container_builder_);

  auto add_captions = [&](ECaptionSide side) {
    if (is_fragmented) {
      return;
    }
    for (const TableCaptionResult& caption : captions) {
      if (caption.node.Style().CaptionSide() != side) {
        continue;
      }
      child_block_offset += caption.margins.block_start;
      container_builder_.AddResult(
          *caption.layout_result,
          LogicalOffset(caption.margins.inline_start, child_block_offset),
          caption.margins);
      child_block_offset +=
          LogicalFragment(table_writing_direction,
                          caption.layout_result->GetPhysicalFragment())
              .BlockSize() +
          caption.margins.block_end;
    }
  };

  add_captions(ECaptionSide::kTop);

  // Section setup.
  const LayoutUnit section_available_inline_size =
      (table_inline_size - border_padding.InlineSum() -
       border_spacing.inline_size * 2)
          .ClampNegativeToZero();

  enum class SectionRepeatMode { kNotRepeated, kMayRepeatAgain, kRepeatedLast };

  auto create_section_constraint_space =
      [&](const BlockNode& section, LayoutUnit fragmentainer_block_offset,
          size_t section_index, LayoutUnit reserved_space,
          SectionRepeatMode repeat_mode) {
        ConstraintSpaceBuilder section_space_builder(
            constraint_space, table_writing_direction, /*is_new_fc=*/true);

        LogicalSize available_size = {section_available_inline_size,
                                      kIndefiniteSize};

        // Sections without rows can receive redistributed height from the
        // table.
        if (constraint_space_data->sections[section_index].row_count == 0) {
          section_space_builder.SetIsFixedBlockSize(true);
          available_size.block_size = sections[section_index].block_size;
        }

        section_space_builder.SetAvailableSize(available_size);
        section_space_builder.SetIsFixedInlineSize(true);
        section_space_builder.SetPercentageResolutionSize(
            {section_available_inline_size, kIndefiniteSize});
        section_space_builder.SetTableSectionData(constraint_space_data,
                                                  section_index);

        if (repeat_mode != SectionRepeatMode::kNotRepeated) {
          section_space_builder.SetShouldRepeat(
              repeat_mode == SectionRepeatMode::kMayRepeatAgain);
          section_space_builder.SetIsInsideRepeatableContent(true);
          section_space_builder.SetShouldPropagateChildBreakValues(false);
        } else if (constraint_space.HasBlockFragmentation()) {
          // Note that, with fragmentainer_block_offset, we pretend that any
          // repeated table header isn't there (since it doesn't really
          // participate in block fragmentation anyway), so that the
          // block-offset right after such a header will be at 0, as far as
          // block fragmentation is concerned. This way the fragmentation engine
          // will refuse to insert a break before having made some content
          // progress (even if the first piece of content doesn't fit).
          SetupSpaceBuilderForFragmentation(container_builder_, section,
                                            fragmentainer_block_offset,
                                            &section_space_builder);

          // Reserve space for any repeated header / footer.
          if (constraint_space.HasKnownFragmentainerBlockSize()) {
            section_space_builder.ReserveSpaceInFragmentainer(reserved_space);
          }
        }
        return section_space_builder.ToConstraintSpace();
      };

  auto block_start_border_padding = [&]() {
    return border_padding_sides_to_include.block_start
               ? border_padding.block_start
               : LayoutUnit();
  };

  const LayoutUnit section_inline_offset =
      border_padding.inline_start + border_spacing.inline_size;

  std::optional<TableBoxExtent> table_box_extent;
  std::optional<LayoutUnit> first_baseline;
  std::optional<LayoutUnit> last_baseline;

  bool has_repeated_header = false;
  bool has_pending_repeated_footer = false;
  LayoutUnit repeated_footer_block_size;

  // Before fragmented layout we need to go through the table's children, to
  // look for repeatable headers and footers. This is especially important for
  // footers, since we need to reserve space for it after any preceding
  // non-repeated sections (typically tbody). We'll only repeat headers /
  // footers if we're not already inside repeatable content, though.
  // Furthermore, we cannot repeat content if side-effects are disabled, as that
  // machinery depends on updating and reading the physical fragments vector of
  // the LayoutBox.
  if (is_fragmented && !constraint_space.IsInsideRepeatableContent() &&
      !DisableLayoutSideEffectsScope::IsDisabled() &&
      (grouped_children.header || grouped_children.footer)) {
    const LayoutUnit max_section_block_size =
        constraint_space.FragmentainerBlockSize() / 4;
    TableChildIterator child_iterator(grouped_children, GetBreakToken());
    for (auto entry = child_iterator.NextChild(); entry;
         entry = child_iterator.NextChild()) {
      const BlockNode child = entry.GetNode();
      if (child != grouped_children.header &&
          child != grouped_children.footer) {
        continue;
      }

      const BlockBreakToken* const child_break_token = entry.GetBreakToken();
      // If we've already broken inside the section, it's not going to repeat,
      // but rather perform regular fragmentation.
      if (IsBreakInside(child_break_token)) {
        continue;
      }

      const LayoutUnit block_size =
          sections[entry.GetSectionIndex()].block_size;

      // Unless we have already decided to repeat in a previous fragment, check
      // if the block-size of the section is acceptable.
      if (!child_break_token || !child_break_token->IsRepeated()) {
        DCHECK(!child_break_token || child_break_token->IsBreakBefore());

        // If this isn't the first fragment for the table box, and the section
        // didn't repeat in the previous fragment, it doesn't make sense to
        // start repeating now. If this is a header, we may already have
        // finished (non-repeated) layout. If this is a footer, we have already
        // laid out at least one fragment without it.
        if (incoming_table_break_data &&
            incoming_table_break_data->has_entered_table_box) {
          continue;
        }

        // Headers and footers may be repeated if their block-size is one
        // quarter or less than that of the fragmentainer, AND 'break-inside'
        // has an applicable avoid* value. Being repeated means that the section
        // is monolithic, and nothing inside can break.
        //
        // See https://www.w3.org/TR/css-tables-3/#repeated-headers
        //
        // We will never make the decision to start repeating if we're in an
        // initial column balancing pass (we have no idea about the block-size
        // of the fragmentainer, so that would be impossible), but we will
        // continue repeating if we previously decided to do so in a previous
        // layout pass, for a previous fragment.
        if (!constraint_space.HasKnownFragmentainerBlockSize() ||
            block_size > max_section_block_size ||
            !IsAvoidBreakValue(constraint_space, child.Style().BreakInside())) {
          continue;
        }
      }

      if (child == grouped_children.header) {
        has_repeated_header = true;
      } else {
        has_pending_repeated_footer = true;

        // We need to reserve space for the repeated footer at the end of the
        // fragmentainer.
        repeated_footer_block_size =
            block_size + border_spacing.block_size +
            (has_collapsed_borders ? border_padding.block_end : LayoutUnit());
      }
    }
  }

  bool has_entered_non_repeated_section = false;
  LayoutUnit grid_block_size_inflation;
  LayoutUnit repeated_header_block_size;
  bool broke_inside = false;
  bool has_ended_table_box_layout = false;
  TableChildIterator child_iterator(grouped_children, GetBreakToken());
  // Generate section fragments; and also caption fragments, if we need to
  // regenerate them (block fragmentation).
  for (auto entry = child_iterator.NextChild(); entry;
       entry = child_iterator.NextChild()) {
    const BlockNode child = entry.GetNode();
    DCHECK(child.IsTableCaption() || child.IsTableSection());

    const EarlyBreak* early_break_in_child = nullptr;
    if (early_break_) [[unlikely]] {
      if (IsEarlyBreakTarget(*early_break_, container_builder_, child)) {
        container_builder_.AddBreakBeforeChild(child, kBreakAppealPerfect,
                                               /*is_forced_break=*/false);
        broke_inside = true;
        if (child == grouped_children.footer) {
          has_pending_repeated_footer = false;
        }
        break;
      }
      early_break_in_child = EnterEarlyBreakInChild(child, *early_break_);
    }

    const BlockBreakToken* const child_break_token = entry.GetBreakToken();
    const LayoutResult* child_result;
    std::optional<LayoutUnit> offset_before_repeated_header;
    LayoutUnit child_inline_offset;

    // Captions allow margins.
    LayoutUnit child_block_start_margin;
    LayoutUnit child_block_end_margin;

    std::optional<TableBoxExtent> new_table_box_extent;
    bool is_repeated_section = false;

    if (child.IsTableCaption()) {
      if (!is_fragmented) {
        continue;
      }
      if (child.Style().CaptionSide() == ECaptionSide::kBottom &&
          !is_past_table_box) {
        DCHECK(!has_ended_table_box_layout);
        // We found the first bottom caption, which means that we're done with
        // all the sections (if any). We need to calculate the grid size now, so
        // that we set the block-offset for the caption correctly.
        if (!table_box_extent) {
          // There was no section to kick off "table box" extent calculation. Do
          // it now.
          table_box_extent = BeginTableBoxLayout(child_block_offset,
                                                 block_start_border_padding());
        }

        child_block_offset = EndTableBoxLayout(
            border_padding.block_end, border_spacing_after_last_section,
            minimal_table_grid_block_size, &*table_box_extent,
            &grid_block_size_inflation);
        has_ended_table_box_layout = true;

        // We're done with the table box if it fits inside the fragmentainer.
        is_past_table_box =
            !constraint_space.HasKnownFragmentainerBlockSize() ||
            table_box_extent->end <= fragmentainer_space_at_start;
      }

      const LogicalSize available_size(container_builder_.InlineSize(),
                                       kIndefiniteSize);
      const BoxStrut margins = ComputeCaptionMargins(
          constraint_space, child, container_builder_.InlineSize(),
          child_break_token);
      child_block_start_margin = margins.block_start;
      child_block_end_margin = margins.block_end;

      const ConstraintSpace child_space = CreateCaptionConstraintSpace(
          constraint_space, Style(), child, available_size,
          child_block_offset + child_block_start_margin);
      const TableCaptionResult caption = LayoutCaption(
          constraint_space, Style(), container_builder_.InlineSize(),
          child_space, child, margins, child_break_token, early_break_in_child);
      child_result = caption.layout_result;
      child_inline_offset = caption.margins.inline_start;

      // Captions don't need to worry about repeated sections.
      repeated_header_block_size = LayoutUnit();
    } else {
      LayoutUnit collapsible_border_spacing;
      if (table_box_extent) {
        // This is not the first section. Just add border-spacing.
        collapsible_border_spacing = border_spacing.block_size;
      } else {
        // Entering the first section in this fragment. This is where the "table
        // box" starts.
        new_table_box_extent = BeginTableBoxLayout(
            child_block_offset, block_start_border_padding());
        child_block_offset += block_start_border_padding();

        // We need to lay the section out before we can tell whether it should
        // be preceded by border-spacing (if there is nothing inside, it should
        // be omitted).
        collapsible_border_spacing = border_spacing_before_first_section;
      }

      const LayoutUnit offset_for_childless_section = child_block_offset;

      bool may_repeat_again = false;
      if (child == grouped_children.header) {
        if (has_repeated_header) {
          is_repeated_section = true;
          // Unless we've already been at the end, we cannot tell whether this
          // is the last time the header will repeat. We will tentatively have
          // to make it repeatable. If this turns out to be wrong, because we
          // reach the end in this fragment, we need to abort and relayout.
          may_repeat_again = !is_known_to_be_last_table_box_;

          // We need to measure the block-size of the repeated header, because
          // this is something we have to subtract from available fragmentainer
          // block-size, AND fragmentainer block-offset, when laying out
          // non-repeated content (i.e. regular sections).
          offset_before_repeated_header = child_block_offset;

          // A header will share its collapsed border with the block-start of
          // the table. However when repeated it will draw the whole border
          // itself. We need to reserve additional space at the block-start for
          // this additional border space.
          if (has_collapsed_borders &&
              !border_padding_sides_to_include.block_start) {
            child_block_offset += border_padding.block_start;
          }
        }
      } else if (child == grouped_children.footer) {
        if (has_pending_repeated_footer) {
          is_repeated_section = true;
          // For footers it's easier, though. Since we got all the way to the
          // footer during layout, this means that this will be the last time
          // the footer is repeated. We can finish it right away, unless we have
          // a repeated header as well (which means that we're going to
          // relayout).
          has_pending_repeated_footer = false;
          may_repeat_again =
              !is_known_to_be_last_table_box_ && has_repeated_header;
        }
      }

      child_block_offset += collapsible_border_spacing;

      SectionRepeatMode repeat_mode = SectionRepeatMode::kNotRepeated;
      LayoutUnit reserved_space;
      if (is_repeated_section) {
        repeat_mode = may_repeat_again ? SectionRepeatMode::kMayRepeatAgain
                                       : SectionRepeatMode::kRepeatedLast;
      } else {
        reserved_space =
            repeated_header_block_size + repeated_footer_block_size;
      }

      const ConstraintSpace child_space = create_section_constraint_space(
          child, child_block_offset - repeated_header_block_size,
          entry.GetSectionIndex(), reserved_space, repeat_mode);
      if (is_repeated_section) {
        child_result =
            child.LayoutRepeatableRoot(child_space, child_break_token);
      } else {
        child_result =
            child.Layout(child_space, child_break_token, early_break_in_child);
      }
      child_inline_offset = section_inline_offset;

      border_spacing_after_last_section = border_spacing.block_size;
      if (To<PhysicalBoxFragment>(child_result->GetPhysicalFragment())
              .HasDescendantsForTablePart()) {
        // We want to add border-spacing after this section, but not if the
        // current fragment is past the block-end of the section. This might
        // happen if there are overflowing descendants, and this section should
        // just create an zero-sized fragment.
        if (child_break_token && child_break_token->IsAtBlockEnd()) {
          border_spacing_after_last_section = LayoutUnit();
        }
      } else {
        // There were no children inside. Omit the border-spacing previously
        // added. Note that we should ideally re-lay out now if we're
        // block-fragmented and ran out of space (the section may have had a
        // non-zero block-size, for instance), since that would mean that we've
        // used less space than actually turned out to be available. However,
        // nobody will probably notice, and besides, our "empty section
        // handling" isn't identical to other engines anyway.
        child_block_offset = offset_for_childless_section;
      }
    }

    if (constraint_space.HasBlockFragmentation() &&
        (!child_break_token || !is_repeated_section)) {
      const LayoutUnit fragmentainer_block_offset =
          FragmentainerOffsetForChildren() + child_block_start_margin +
          child_block_offset - repeated_header_block_size;
      const BreakStatus break_status = BreakBeforeChildIfNeeded(
          child, *child_result, fragmentainer_block_offset,
          has_container_separation);
      if (break_status == BreakStatus::kNeedsEarlierBreak) {
        return container_builder_.Abort(LayoutResult::kNeedsEarlierBreak);
      }
      if (break_status == BreakStatus::kBrokeBefore) {
        broke_inside = true;
        break;
      }
      DCHECK_EQ(break_status, BreakStatus::kContinue);
    }

    const LogicalBoxFragment fragment(
        table_writing_direction,
        To<PhysicalBoxFragment>(child_result->GetPhysicalFragment()));
    if (child.IsTableSection()) {
      if (!is_repeated_section) {
        has_entered_non_repeated_section = true;
      }
      if (!first_baseline) {
        if (const std::optional<LayoutUnit> section_first_baseline =
                fragment.FirstBaseline()) {
          first_baseline = child_block_offset + *section_first_baseline;
        }
      }
      if (const std::optional<LayoutUnit> section_last_baseline =
              fragment.LastBaseline()) {
        last_baseline = child_block_offset + *section_last_baseline;
      }
    }

    child_block_offset += child_block_start_margin;
    container_builder_.AddResult(
        *child_result, LogicalOffset(child_inline_offset, child_block_offset));
    child_block_offset += fragment.BlockSize() + child_block_end_margin;

    if (child.IsTableSection()) {
      if (offset_before_repeated_header) {
        repeated_header_block_size = child_block_offset -
                                     *offset_before_repeated_header +
                                     border_spacing.block_size;
      }

      if (new_table_box_extent) {
        // The first section was added successfully. We're officially inside the
        // table box!
        DCHECK(!table_box_extent);
        table_box_extent = new_table_box_extent;
      }
      // Update the "table box" extent, now that we're past one section.
      table_box_extent->end = child_block_offset;
    } else if (child.Style().CaptionSide() == ECaptionSide::kBottom) {
      // We've successfully added bottom caption content, so we're past the
      // table box.
      is_past_table_box = true;
    }

    if (constraint_space.HasBlockFragmentation()) {
      if (!has_container_separation) {
        has_container_separation = !is_repeated_section;
      }
      if (container_builder_.HasInflowChildBreakInside()) {
        broke_inside = true;
        break;
      }
    }
  }

  if (!table_box_extent && !is_past_table_box && !broke_inside) {
    // We're not past the table box, we didn't break inside, but there was no
    // section to kick off "table box" extent calculation. Do it now.
    table_box_extent =
        BeginTableBoxLayout(child_block_offset, block_start_border_padding());
  }

  const bool table_box_will_continue =
      table_box_extent && !is_past_table_box && broke_inside;

  if (has_pending_repeated_footer && table_box_extent) {
    DCHECK(table_box_will_continue);
    // We broke before we got to the footer. Add it now. Before doing that,
    // though, also insert break tokens for the sections that we didn't get to
    // (if any), so that things will be resumed correctly when laying out the
    // next table fragment (inserting a break token for the repeated footer
    // alone would make the table child iterator skip any preceding sections).
    auto entry = child_iterator.NextChild();
    for (; entry && entry.GetNode() != grouped_children.footer;
         entry = child_iterator.NextChild()) {
      container_builder_.AddBreakToken(BlockBreakToken::CreateBreakBefore(
          entry.GetNode(), /*is_forced_break=*/false));
    }
    DCHECK(entry.GetNode() == grouped_children.footer);

    // The only case where we should allow a break before a repeatable section
    // is when we haven't processed a non-repeated section yet (a regular TBODY,
    // for instance). In all other cases we should make sure that the footer
    // fits, by forcefully making room for it, if necessary. Our implementation
    // requires that once we've started repeating a section, it needs to be
    // present in *every* subsequent table fragment that contains parts of the
    // table box (i.e. non-captions).
    LayoutUnit footer_block_offset = child_block_offset;
    if (has_entered_non_repeated_section) {
      const LayoutUnit footer_offset_at_end =
          FragmentainerCapacityForChildren() -
          constraint_space.FragmentainerOffset() - repeated_footer_block_size;
      footer_block_offset = std::min(footer_block_offset, footer_offset_at_end);
    }

    const LogicalOffset offset(section_inline_offset, footer_block_offset);
    const ConstraintSpace child_space = create_section_constraint_space(
        grouped_children.footer, offset.block_offset, entry.GetSectionIndex(),
        /*reserved_space=*/LayoutUnit(), SectionRepeatMode::kMayRepeatAgain);
    const LayoutResult* const result =
        grouped_children.footer.LayoutRepeatableRoot(child_space,
                                                     entry.GetBreakToken());

    const LayoutUnit fragmentainer_block_offset =
        FragmentainerOffsetForChildren() + offset.block_offset;
    bool needs_break_before = false;
    if (!entry.GetBreakToken() || entry.GetBreakToken()->IsBreakBefore()) {
      // Although there are rules that make sure that a footer normally fits (it
      // should only be a quarter of the fragmentainer's block-size), if the
      // table box starts near the end of the fragmentainer, we may still run
      // out of space before a repeatable footer. So insert a break if
      // necessary.
      needs_break_before = !::mitto::MovePastBreakpoint(
          constraint_space, grouped_children.footer, *result,
          fragmentainer_block_offset, FragmentainerCapacityForChildren(),
          kBreakAppealLastResort, /*builder=*/nullptr);
    }
    if (needs_break_before) {
      BreakBeforeChild(
          grouped_children.footer, result, fragmentainer_block_offset,
          FragmentainerCapacityForChildren(), kBreakAppealLastResort,
          /*is_forced_break=*/false, &container_builder_);
    } else {
      container_builder_.AddResult(*result, offset);
    }
  }

  if (!child_iterator.NextChild()) {
    container_builder_.SetHasSeenAllChildren();
  }

  if (table_box_extent && !is_past_table_box) {
    // If we had (any) break inside, we don't need end border-spacing, and
    // should be at-least the fragmentainer size (if definite).
    if (broke_inside) {
      if (constraint_space.HasKnownFragmentainerBlockSize()) {
        table_box_extent->end =
            std::max(table_box_extent->end, fragmentainer_space_at_start);
      }
      border_spacing_after_last_section = LayoutUnit();
    } else if (constraint_space.HasKnownFragmentainerBlockSize()) {
      // Truncate trailing border-spacing to fit within the fragmentainer.
      const LayoutUnit new_border_spacing_after_last_section =
          std::min(border_spacing_after_last_section,
                   fragmentainer_space_at_start - child_block_offset -
                       border_padding.block_end)
              .ClampNegativeToZero();
      if (border_spacing_after_last_section !=
          new_border_spacing_after_last_section) {
        container_builder_.SetIsTruncatedByFragmentationLine();
        border_spacing_after_last_section =
            new_border_spacing_after_last_section;
      }
    }

    if (!has_ended_table_box_layout) {
      child_block_offset = EndTableBoxLayout(
          border_padding.block_end, border_spacing_after_last_section,
          minimal_table_grid_block_size, &*table_box_extent,
          &grid_block_size_inflation);
      has_ended_table_box_layout = true;

      if (!broke_inside) {
        // If the table box fits inside the fragmentainer, we're past it.
        is_past_table_box =
            !constraint_space.HasKnownFragmentainerBlockSize() ||
            table_box_extent->end <= fragmentainer_space_at_start;
      }
    }
  }

  if (!table_box_extent) {
    border_padding_sides_to_include.block_start = false;
  }
  if (!is_past_table_box &&
      (!container_builder_.ShouldCloneBoxEndDecorations() ||
       !table_box_extent)) {
    border_padding_sides_to_include.block_end = false;
  }

  add_captions(ECaptionSide::kBottom);

  LayoutUnit block_size = child_block_offset.ClampNegativeToZero();
  // Blink checks this for every table. Captions that take away from its size,
  // as their margins are negative and larger than they are, break it. Chrome's
  // release builds, which have no such checks, go on with a negative intrinsic
  // block-size, which nothing reads of a table that is inflated.
  DCHECK(block_size >= grid_block_size_inflation ||
         child_block_offset < table_box_extent->end - table_box_extent->start);

  LayoutUnit intrinsic_block_size = block_size - grid_block_size_inflation;
  if (!has_ended_table_box_layout && !is_past_table_box) {
    // Include block-end border/padding/border-spacing when setting the
    // block-size. Even if we're positive at this point that we're going to
    // break inside, the fragmentation machinery expects this to be part of the
    // block-size. The reason is that the algorithms themselves don't really
    // know enough to tell for sure that we're *not* going to break inside. In
    // order for FinishFragmentation() to make that decision correctly, add
    // this, if it hasn't already been added.
    const LayoutUnit table_block_end_fluff =
        border_padding.block_end + border_spacing_after_last_section;
    intrinsic_block_size += table_block_end_fluff;
    block_size += table_block_end_fluff;
  }
  container_builder_.SetIntrinsicBlockSize(intrinsic_block_size);

  block_size += previously_consumed_block_size;
  if (constraint_space.IsFixedBlockSize()) {
    block_size = constraint_space.AvailableSize().block_size;
    if (constraint_space.MinBlockSizeShouldEncompassIntrinsicSize()) {
      block_size = std::max(
          block_size, previously_consumed_block_size + intrinsic_block_size);
    }
  }
  container_builder_.SetFragmentsTotalBlockSize(block_size);

  if (first_baseline) {
    container_builder_.SetFirstBaseline(*first_baseline);
  }
  if (last_baseline) {
    container_builder_.SetLastBaseline(*last_baseline);
  }
  container_builder_.SetIsTablePart();

  if (is_fragmented) [[unlikely]] {
    const BreakStatus status = FinishFragmentation(&container_builder_);
    if (status == BreakStatus::kNeedsEarlierBreak) {
      return container_builder_.Abort(LayoutResult::kNeedsEarlierBreak);
    }
    DCHECK_EQ(status, BreakStatus::kContinue);

    // Which side to include is normally handled by FinishFragmentation(), but
    // that function doesn't know about table weirdness (table captions flow
    // before and after table borders and padding).
    container_builder_.SetSidesToInclude(border_padding_sides_to_include);

    // Finishing fragmentation may have shrunk the fragment size. Reflect such
    // changes in the table box extent, so that we set the correct grid
    // block-size further below.
    if (table_box_extent) {
      table_box_extent->end = std::min(table_box_extent->end,
                                       container_builder_.FragmentBlockSize());
    }
  }

  LogicalRect table_grid_rect;
  if (table_box_extent) {
    table_grid_rect = LogicalRect(
        LayoutUnit(), table_box_extent->start, container_builder_.InlineSize(),
        table_box_extent->end - table_box_extent->start);
  }

  bool has_entered_table_box = false;
  if (is_fragmented) {
    has_entered_table_box =
        table_box_extent || (incoming_table_break_data &&
                             incoming_table_break_data->has_entered_table_box);
    container_builder_.SetBreakTokenData(
        bindings::MakeGarbageCollected<TableBreakTokenData>(
            rows, cell_block_constraints, sections, total_table_min_block_size_,
            previously_consumed_table_box_block_size +
                table_grid_rect.size.block_size,
            has_entered_table_box, is_past_table_box));
  }

  ColumnGeometriesBuilder geometry_builder(column_locations);
  VisitLayoutTableColumn(grouped_children.columns, column_locations.size(),
                         &geometry_builder);
  container_builder_.SetTableFragmentData(
      bindings::MakeGarbageCollected<TableFragmentData>(
          table_grid_rect,
          /*has_collapsed_borders=*/!table_borders.IsEmpty(),
          geometry_builder.TakeColumnGeometries()));

  container_builder_.HandleOofsAndSpecialDescendants();

  if ((has_repeated_header ||
       container_builder_.ShouldCloneBoxEndDecorations()) &&
      has_entered_table_box && !table_box_will_continue &&
      !is_known_to_be_last_table_box_) {
    // The table's border box ends in this fragment. We started off without
    // knowing this (unlike for all other box types, we cannot know this
    // up-front for tables). There are two things that may have become incorrect
    // because of this, so that we need to relayout with the new information in
    // mind:
    //
    // 1. Repeated table headers. We have already laid out the header in a
    // repeatable manner, with an outgoing "repeat" break token, but it's not
    // going to repeat anymore, so the break token needs to go away.
    //
    // 2. Cloned block-end box decorations. Cloned block-end box decorations
    // reduce available fragmentainer space available, to prevent child content
    // from overlapping with this area. Since the border box ends here, we
    // shouldn't have reserved space for this.
    return container_builder_.Abort(LayoutResult::kNeedsRelayoutAsLastTableBox);
  }

  return container_builder_.ToBoxFragment();
}

}  // namespace mitto
