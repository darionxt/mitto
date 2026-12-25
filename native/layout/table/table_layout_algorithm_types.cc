// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/table/table_layout_algorithm_types.h"

#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/length_utils.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

// Gathers css sizes. CSS values might be modified to enforce universal
// invariants: css_max_inline_size >= css_min_inline_size
// css_percentage_inline_size <= css_percentage_max_inline_size
void InlineSizesFromStyle(const ComputedStyle& style,
                          LayoutUnit inline_border_padding,
                          bool is_parallel,
                          std::optional<LayoutUnit>* inline_size,
                          std::optional<LayoutUnit>* min_inline_size,
                          std::optional<LayoutUnit>* max_inline_size,
                          std::optional<float>* percentage_inline_size) {
  const Length& length =
      is_parallel ? style.LogicalWidth() : style.LogicalHeight();
  const Length& min_length =
      is_parallel ? style.LogicalMinWidth() : style.LogicalMinHeight();
  const Length& max_length =
      is_parallel ? style.LogicalMaxWidth() : style.LogicalMaxHeight();
  const bool is_content_box = style.BoxSizing() == EBoxSizing::kContentBox;
  if (length.IsFixed()) {
    *inline_size = LayoutUnit(length.Pixels());
    if (is_content_box) {
      *inline_size = **inline_size + inline_border_padding;
    } else {
      *inline_size = std::max(**inline_size, inline_border_padding);
    }
  }
  if (min_length.IsFixed()) {
    *min_inline_size = LayoutUnit(min_length.Pixels());
    if (is_content_box) {
      *min_inline_size = **min_inline_size + inline_border_padding;
    } else {
      *min_inline_size = std::max(**min_inline_size, inline_border_padding);
    }
  }
  if (max_length.IsFixed()) {
    *max_inline_size = LayoutUnit(max_length.Pixels());
    if (is_content_box) {
      *max_inline_size = **max_inline_size + inline_border_padding;
    } else {
      *max_inline_size = std::max(**max_inline_size, inline_border_padding);
    }

    if (*min_inline_size) {
      *max_inline_size = std::max(**min_inline_size, **max_inline_size);
    }
  }
  if (length.IsPercent()) {
    *percentage_inline_size = length.Percent();
  } else if (length.IsCalculated() &&
             !length.GetCalculationValue().IsExpression()) {
    // crbug.com/1154376 Style engine should handle %+0px case automatically.
    const PixelsAndPercent pixels_and_percent = length.GetPixelsAndPercent();
    if (pixels_and_percent.pixels == 0.0f) {
      *percentage_inline_size = pixels_and_percent.percent;
    }
  }

  if (*percentage_inline_size && max_length.IsPercent()) {
    *percentage_inline_size =
        std::min(**percentage_inline_size, max_length.Percent());
  }
  if (*min_inline_size && *max_inline_size) {
    DCHECK_GE(**max_inline_size, **min_inline_size);
  }
}

}  // namespace

// Implements https://www.w3.org/TR/css-tables-3/#computing-cell-measures
// "outer min-content and outer max-content widths for colgroups"
TableTypes::Column TableTypes::CreateColumn(
    const ComputedStyle& style,
    std::optional<LayoutUnit> default_inline_size,
    bool is_table_fixed) {
  std::optional<LayoutUnit> inline_size;
  std::optional<LayoutUnit> min_inline_size;
  std::optional<LayoutUnit> max_inline_size;
  std::optional<float> percentage_inline_size;
  InlineSizesFromStyle(style, /*inline_border_padding=*/LayoutUnit(),
                       /*is_parallel=*/true, &inline_size, &min_inline_size,
                       &max_inline_size, &percentage_inline_size);
  if (!inline_size) {
    inline_size = default_inline_size;
  }
  if (min_inline_size && inline_size) {
    inline_size = std::max(*inline_size, *min_inline_size);
  }
  const bool is_constrained = inline_size.has_value();
  if (percentage_inline_size && *percentage_inline_size == 0.0f) {
    percentage_inline_size.reset();
  }
  const bool is_collapsed = style.Visibility() == EVisibility::kCollapse;
  const bool is_mergeable =
      !is_table_fixed && inline_size.value_or(LayoutUnit()) == LayoutUnit() &&
      percentage_inline_size.value_or(0.0f) == 0.0f;
  return Column{.min_inline_size = min_inline_size.value_or(LayoutUnit()),
                .max_inline_size = inline_size,
                .percent = percentage_inline_size,
                .percent_border_padding = LayoutUnit(),
                .is_constrained = is_constrained,
                .is_collapsed = is_collapsed,
                .is_table_fixed = is_table_fixed,
                .is_mergeable = is_mergeable};
}

// Implements https://www.w3.org/TR/css-tables-3/#computing-cell-measures
// "outer min-content and outer max-content widths for table cells"
// Note: this method calls BlockNode::ComputeMinMaxSizes.
TableTypes::CellInlineConstraint TableTypes::CreateCellInlineConstraint(
    const BlockNode& node,
    WritingDirectionMode table_writing_direction,
    bool is_fixed_layout,
    const BoxStrut& cell_border,
    const BoxStrut& cell_padding) {
  std::optional<LayoutUnit> css_inline_size;
  std::optional<LayoutUnit> css_min_inline_size;
  std::optional<LayoutUnit> css_max_inline_size;
  std::optional<float> css_percentage_inline_size;
  const ComputedStyle& style = node.Style();
  const WritingMode table_writing_mode =
      table_writing_direction.GetWritingMode();
  const bool is_parallel =
      IsParallelWritingMode(table_writing_mode, style.GetWritingMode());

  // Be lazy when determining the min/max sizes, as in some circumstances we
  // don't need to call this (relatively) expensive function.
  std::optional<MinMaxSizes> cached_min_max_sizes;
  auto min_max_sizes_func = [&]() -> MinMaxSizes {
    if (!cached_min_max_sizes) {
      const WritingDirectionMode cell_writing_direction =
          style.GetWritingDirection();
      ConstraintSpaceBuilder builder(table_writing_mode, cell_writing_direction,
                                     /*is_new_fc=*/true);
      builder.SetTableCellBorders(cell_border, cell_writing_direction,
                                  table_writing_direction);
      builder.SetIsTableCell(true);
      builder.SetCacheSlot(LayoutResultCacheSlot::kMeasure);
      if (!is_parallel) {
        // Only consider the ICB-size for the orthogonal fallback inline-size
        // (don't use the size of the containing-block).
        const PhysicalSize icb_size = node.InitialContainingBlockSize();
        builder.SetOrthogonalFallbackInlineSize(
            IsHorizontalWritingMode(table_writing_mode) ? icb_size.height
                                                        : icb_size.width);
      }
      builder.SetAvailableSize({kIndefiniteSize, kIndefiniteSize});
      const ConstraintSpace space = builder.ToConstraintSpace();

      cached_min_max_sizes =
          node.ComputeMinMaxSizes(table_writing_mode, SizeType::kIntrinsic,
                                  space, MinMaxSizesInput::Unconstrained())
              .sizes;
    }

    return *cached_min_max_sizes;
  };

  InlineSizesFromStyle(style, (cell_border + cell_padding).InlineSum(),
                       is_parallel, &css_inline_size, &css_min_inline_size,
                       &css_max_inline_size, &css_percentage_inline_size);

  // Compute the resolved min inline-size.
  LayoutUnit resolved_min_inline_size;
  if (!is_fixed_layout) {
    resolved_min_inline_size =
        std::max(min_max_sizes_func().min_size,
                 css_min_inline_size.value_or(LayoutUnit()));
    // https://quirks.spec.whatwg.org/#the-table-cell-nowrap-minimum-width-calculation-quirk
    const Element* const element = node.GetLayoutBox()->GetElement();
    const bool has_nowrap_attribute =
        element && element->FindAttribute(u"nowrap");
    if (css_inline_size && node.GetDocument().InQuirksMode() &&
        has_nowrap_attribute) {
      resolved_min_inline_size =
          std::max(resolved_min_inline_size, *css_inline_size);
    }
  }

  // Compute the resolved max inline-size.
  LayoutUnit content_max =
      css_inline_size.value_or(min_max_sizes_func().max_size);
  if (css_max_inline_size) {
    content_max = std::min(content_max, *css_max_inline_size);
    resolved_min_inline_size =
        std::min(resolved_min_inline_size, *css_max_inline_size);
  }
  const LayoutUnit resolved_max_inline_size =
      std::max(resolved_min_inline_size, content_max);

  const bool is_constrained = css_inline_size.has_value();

  DCHECK_LE(resolved_min_inline_size, resolved_max_inline_size);

  // Only fixed tables use border padding in percentage size computations.
  LayoutUnit percent_border_padding;
  if (is_fixed_layout && css_percentage_inline_size &&
      style.BoxSizing() == EBoxSizing::kContentBox) {
    percent_border_padding = (cell_border + cell_padding).InlineSum();
  }

  DCHECK_GE(resolved_max_inline_size, percent_border_padding);
  return CellInlineConstraint{.min_inline_size = resolved_min_inline_size,
                              .max_inline_size = resolved_max_inline_size,
                              .percent = css_percentage_inline_size,
                              .percent_border_padding = percent_border_padding,
                              .is_constrained = is_constrained};
}

TableTypes::Section TableTypes::CreateSection(const LayoutInputNode& section,
                                              size_t start_row,
                                              size_t row_count,
                                              LayoutUnit block_size,
                                              bool treat_as_tbody) {
  const Length& section_css_block_size = section.Style().LogicalHeight();
  // TODO(crbug.com/1105272): Decide what to do with |Length::IsCalculated()|.
  const bool is_constrained =
      section_css_block_size.IsFixed() || section_css_block_size.IsPercent();
  std::optional<float> percent;
  if (section_css_block_size.IsPercent()) {
    percent = section_css_block_size.Percent();
  }
  return Section{.start_row = start_row,
                 .row_count = row_count,
                 .block_size = block_size,
                 .percent = percent,
                 .is_constrained = is_constrained,
                 .is_tbody = treat_as_tbody,
                 .needs_redistribution = false};
}

void TableTypes::CellInlineConstraint::Encompass(
    const TableTypes::CellInlineConstraint& other) {
  // Standard says:
  // "A column is constrained if any of the cells spanning only that column has
  // a computed width that is not "auto", and is not a percentage. This means
  // that <td width=50></td><td max-width=100> would be treated with constrained
  // column with width of 100.
  if (other.min_inline_size > min_inline_size) {
    min_inline_size = other.min_inline_size;
  }
  if (is_constrained == other.is_constrained) {
    max_inline_size = std::max(max_inline_size, other.max_inline_size);
  } else if (is_constrained) {
    max_inline_size = std::max(max_inline_size, other.min_inline_size);
  } else {
    DCHECK(other.is_constrained);
    max_inline_size = std::max(min_inline_size, other.max_inline_size);
  }
  is_constrained = is_constrained || other.is_constrained;
  if (other.percent > percent) {
    percent = other.percent;
    percent_border_padding = other.percent_border_padding;
  }
}

void TableTypes::Column::Encompass(
    const std::optional<TableTypes::CellInlineConstraint>& cell) {
  if (!cell) {
    return;
  }

  // Constrained columns in fixed tables take precedence over cells.
  if (is_constrained && is_table_fixed) {
    return;
  }
  if (!is_table_fixed) {
    is_mergeable = false;
  }
  if (min_inline_size) {
    if (min_inline_size < cell->min_inline_size) {
      min_inline_size = cell->min_inline_size;
    }
    if (is_constrained) {
      if (cell->is_constrained) {
        max_inline_size = std::max(*max_inline_size, cell->max_inline_size);
      } else {
        max_inline_size = std::max(*max_inline_size, cell->min_inline_size);
      }
    } else {  // !is_constrained
      max_inline_size = std::max(max_inline_size.value_or(LayoutUnit()),
                                 cell->max_inline_size);
    }
  } else {
    min_inline_size = cell->min_inline_size;
    max_inline_size = cell->max_inline_size;
  }
  if (min_inline_size && max_inline_size) {
    max_inline_size = std::max(*min_inline_size, *max_inline_size);
  }

  if (cell->percent > percent) {
    percent = cell->percent;
    percent_border_padding = cell->percent_border_padding;
  }
  is_constrained |= cell->is_constrained;
}

bool TableTypes::RowspanCell::operator<(
    const TableTypes::RowspanCell& rhs) const {
  // Returns true if a |RowspanCell| is completely contained within another
  // |RowspanCell|.
  auto is_enclosed = [](const TableTypes::RowspanCell& c1,
                        const TableTypes::RowspanCell& c2) {
    return (c1.start_row >= c2.start_row) &&
           (c1.start_row + c1.effective_rowspan) <=
               (c2.start_row + c2.effective_rowspan);
  };

  // If cells span the same rows, the bigger cell is distributed first.
  if (start_row == rhs.start_row &&
      effective_rowspan == rhs.effective_rowspan) {
    return min_block_size > rhs.min_block_size;
  }

  // If one cell is fully enclosed by another, the inner cell wins.
  if (is_enclosed(*this, rhs)) {
    return true;
  }
  if (is_enclosed(rhs, *this)) {
    return false;
  }
  // Lowest row wins.
  return start_row < rhs.start_row;
}

TableGroupedChildren::TableGroupedChildren(const BlockNode& table)
    : header(nullptr), footer(nullptr) {
  for (LayoutInputNode child = table.FirstChild(); child;
       child = child.NextSibling()) {
    const BlockNode block_child = To<BlockNode>(child);
    if (block_child.IsTableCaption()) {
      captions.push_back(block_child);
      continue;
    }
    switch (child.Style().Display()) {
      case EDisplay::kTableColumn:
      case EDisplay::kTableColumnGroup:
        columns.push_back(block_child);
        break;
      case EDisplay::kTableHeaderGroup:
        if (!header) {
          header = block_child;
        } else {
          bodies.push_back(block_child);
        }
        break;
      case EDisplay::kTableRowGroup:
        bodies.push_back(block_child);
        break;
      case EDisplay::kTableFooterGroup:
        if (!footer) {
          footer = block_child;
        } else {
          bodies.push_back(block_child);
        }
        break;
      default:
        NOTREACHED() << "unexpected table child";
    }
  }
}

TableGroupedChildren::~TableGroupedChildren() = default;

TableGroupedChildrenIterator TableGroupedChildren::begin() const {
  return TableGroupedChildrenIterator(*this);
}

TableGroupedChildrenIterator TableGroupedChildren::end() const {
  return TableGroupedChildrenIterator(*this, /*is_end=*/true);
}

TableGroupedChildrenIterator::TableGroupedChildrenIterator(
    const TableGroupedChildren& grouped_children,
    bool is_end)
    : grouped_children_(grouped_children) {
  if (is_end) {
    current_section_ = kEnd;
    return;
  }
  current_section_ = kNone;
  AdvanceForwardToNonEmptySection();
}

TableGroupedChildrenIterator& TableGroupedChildrenIterator::operator++() {
  switch (current_section_) {
    case kHead:
    case kFoot:
      AdvanceForwardToNonEmptySection();
      break;
    case kBody:
      ++position_;
      if (position_ == grouped_children_.bodies.size()) {
        AdvanceForwardToNonEmptySection();
      }
      break;
    case kEnd:
      break;
    case kNone:
      NOTREACHED();
  }
  return *this;
}

TableGroupedChildrenIterator& TableGroupedChildrenIterator::operator--() {
  switch (current_section_) {
    case kHead:
    case kFoot:
      AdvanceBackwardToNonEmptySection();
      break;
    case kBody:
      if (position_ == 0) {
        AdvanceBackwardToNonEmptySection();
      } else {
        --position_;
      }
      break;
    case kEnd:
      AdvanceBackwardToNonEmptySection();
      break;
    case kNone:
      NOTREACHED();
  }
  return *this;
}

BlockNode TableGroupedChildrenIterator::operator*() const {
  switch (current_section_) {
    case kHead:
      return grouped_children_.header;
    case kFoot:
      return grouped_children_.footer;
    case kBody:
      return (*body_vector_)[position_];
    case kEnd:
    case kNone:
      NOTREACHED();
  }
}

bool TableGroupedChildrenIterator::operator==(
    const TableGroupedChildrenIterator& rhs) const {
  if (current_section_ != rhs.current_section_) {
    return false;
  }
  if (current_section_ == kBody) {
    return rhs.body_vector_ == body_vector_ && rhs.position_ == position_;
  }
  return true;
}

void TableGroupedChildrenIterator::AdvanceForwardToNonEmptySection() {
  switch (current_section_) {
    case kNone:
      current_section_ = kHead;
      if (!grouped_children_.header) {
        AdvanceForwardToNonEmptySection();
      }
      break;
    case kHead:
      current_section_ = kBody;
      body_vector_ = &grouped_children_.bodies;
      position_ = 0;
      if (body_vector_->empty()) {
        AdvanceForwardToNonEmptySection();
      }
      break;
    case kBody:
      current_section_ = kFoot;
      if (!grouped_children_.footer) {
        AdvanceForwardToNonEmptySection();
      }
      break;
    case kFoot:
      current_section_ = kEnd;
      break;
    case kEnd:
      NOTREACHED();
  }
}

void TableGroupedChildrenIterator::AdvanceBackwardToNonEmptySection() {
  switch (current_section_) {
    case kNone:
      NOTREACHED();
    case kHead:
      current_section_ = kNone;
      break;
    case kBody:
      current_section_ = kHead;
      if (!grouped_children_.header) {
        AdvanceBackwardToNonEmptySection();
      }
      break;
    case kFoot:
      current_section_ = kBody;
      body_vector_ = &grouped_children_.bodies;
      if (body_vector_->empty()) {
        AdvanceBackwardToNonEmptySection();
      } else {
        position_ = body_vector_->size() - 1;
      }
      break;
    case kEnd:
      current_section_ = kFoot;
      if (!grouped_children_.footer) {
        AdvanceBackwardToNonEmptySection();
      }
      break;
  }
}

}  // namespace mitto
