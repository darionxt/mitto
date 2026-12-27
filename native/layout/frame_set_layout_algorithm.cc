// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/frame_set_layout_algorithm.h"

#include <math.h>
#include <stdint.h>

#include <algorithm>
#include <optional>

#include "base/check.h"
#include "base/check_op.h"
#include "base/numerics/checked_math.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/dom/html_dimension.h"
#include "mitto/dom/html_frame_set_element.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/constraint_space_builder.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/layout/layout_result.h"
#include "mitto/layout/length_utils.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

LayoutUnit IntLayoutUnit(double value) {
  if (value >= LayoutUnit::kIntMax) {
    return LayoutUnit(LayoutUnit::kIntMax);
  }
  if (value <= LayoutUnit::kIntMin) {
    return LayoutUnit(LayoutUnit::kIntMin);
  }
  return LayoutUnit(floor(value));
}

LayoutUnit AdjustSizeToRemainingSize(LayoutUnit current,
                                     LayoutUnit remaining,
                                     int64_t total) {
  base::CheckedNumeric<int64_t> product = current.ToInt();
  product *= remaining.ToInt();
  product /= total;
  return LayoutUnit(base::checked_cast<int>(product.ValueOrDie()));
}

}  // namespace

FrameSetLayoutAlgorithm::FrameSetLayoutAlgorithm(
    const LayoutAlgorithmParams& params)
    : LayoutAlgorithm(params) {}

const LayoutResult* FrameSetLayoutAlgorithm::Layout() {
  const auto& frame_set = static_cast<const HTMLFrameSetElement&>(
      *Node().GetLayoutBox()->GetElement());
  const LayoutUnit border_thickness(frame_set.Border(Style()));
  const PhysicalSize size = ToPhysicalSize(
      container_builder_.Size(), GetConstraintSpace().GetWritingMode());
  const size_t row_count = frame_set.TotalRows();
  const size_t column_count = frame_set.TotalColumns();
  LayoutChildren(LayoutAxis(row_count, frame_set.RowLengths(),
                            size.height - static_cast<int>(row_count - 1) *
                                              border_thickness),
                 LayoutAxis(column_count, frame_set.ColumnLengths(),
                            size.width - static_cast<int>(column_count - 1) *
                                             border_thickness),
                 border_thickness);
  return container_builder_.ToBoxFragment();
}

MinMaxSizesResult FrameSetLayoutAlgorithm::ComputeMinMaxSizes(
    const MinMaxSizesInput&) {
  MinMaxSizes sizes;
  const ConstraintSpace& space = GetConstraintSpace();
  // A flex container takes no less than the border and the padding, though the
  // layout ignores both. BorderPadding() is without them.
  sizes += (ComputeBorders(space, Node()) + ComputePadding(space, Style()))
               .InlineSum();
  return MinMaxSizesResult(sizes, /*depends_on_block_constraints=*/false);
}

std::vector<LayoutUnit> FrameSetLayoutAlgorithm::LayoutAxis(
    size_t count,
    const std::vector<HtmlDimension>& grid,
    LayoutUnit available_length) const {
  DCHECK_GT(count, 0u);
  available_length = LayoutUnit(available_length.ToInt()).ClampNegativeToZero();
  std::vector<LayoutUnit> sizes(count);

  if (grid.empty()) {
    sizes[0] = available_length;
    return sizes;
  }

  std::vector<size_t> fixed_indices;
  std::vector<size_t> percent_indices;
  std::vector<size_t> relative_indices;
  for (size_t i = 0; i < count; ++i) {
    switch (grid[i].kind) {
      case HtmlDimension::Kind::kAbsolute:
        fixed_indices.push_back(i);
        break;
      case HtmlDimension::Kind::kPercentage:
        percent_indices.push_back(i);
        break;
      case HtmlDimension::Kind::kRelative:
        relative_indices.push_back(i);
        break;
    }
  }

  int64_t total_relative = 0;
  int64_t total_fixed = 0;
  int64_t total_percent = 0;

  const float effective_zoom = Style().EffectiveZoom();

  for (const size_t i : fixed_indices) {
    sizes[i] =
        IntLayoutUnit(grid[i].value * effective_zoom).ClampNegativeToZero();
    DCHECK(sizes[i].IsInteger());
    total_fixed += sizes[i].ToInt();
  }

  for (const size_t i : percent_indices) {
    sizes[i] = IntLayoutUnit(grid[i].value * available_length / 100.0)
                   .ClampNegativeToZero();
    DCHECK(sizes[i].IsInteger());
    total_percent += sizes[i].ToInt();
  }

  // 0* counts as 1*.
  for (const size_t i : relative_indices) {
    total_relative += base::saturated_cast<int>(std::max(grid[i].value, 1.0));
  }

  LayoutUnit remaining_length = available_length;

  // The fixed ones come first. Where they do not fit, they share what there is
  // by their sizes.
  if (total_fixed > remaining_length.ToInt()) {
    const LayoutUnit remaining_fixed = remaining_length;
    for (const size_t i : fixed_indices) {
      sizes[i] =
          AdjustSizeToRemainingSize(sizes[i], remaining_fixed, total_fixed);
      remaining_length -= sizes[i];
    }
  } else {
    remaining_length -= LayoutUnit(total_fixed);
  }

  // The percentages come next, and share alike: three columns of 75% are
  // 100px wide each where 300px are left.
  if (total_percent > remaining_length.ToInt()) {
    const LayoutUnit remaining_percent = remaining_length;
    for (const size_t i : percent_indices) {
      sizes[i] =
          AdjustSizeToRemainingSize(sizes[i], remaining_percent, total_percent);
      remaining_length -= sizes[i];
    }
  } else {
    remaining_length -= LayoutUnit(total_percent);
  }

  // The relative ones share the rest, the last with what the division leaves:
  // *,*,* of 100px are 33px, 33px and 34px.
  if (!relative_indices.empty()) {
    const int64_t remaining_relative = remaining_length.ToInt();
    for (const size_t i : relative_indices) {
      sizes[i] = IntLayoutUnit(
          (base::saturated_cast<int>(std::max(grid[i].value, 1.)) *
           remaining_relative) /
          total_relative);
      remaining_length -= sizes[i];
    }
    sizes[relative_indices.back()] += remaining_length;
    remaining_length = LayoutUnit();
  }

  // What is still left goes to the percentages by their sizes, or else to the
  // fixed ones: 25%,25% are 50px each where there are 100px.
  if (remaining_length) {
    if (!percent_indices.empty() && total_percent) {
      const LayoutUnit remaining_percent = remaining_length;
      for (const size_t i : percent_indices) {
        const LayoutUnit change = AdjustSizeToRemainingSize(
            sizes[i], remaining_percent, total_percent);
        sizes[i] += change;
        remaining_length -= change;
      }
    } else if (total_fixed) {
      const LayoutUnit remaining_fixed = remaining_length;
      for (const size_t i : fixed_indices) {
        const LayoutUnit change =
            AdjustSizeToRemainingSize(sizes[i], remaining_fixed, total_fixed);
        sizes[i] += change;
        remaining_length -= change;
      }
    }
  }

  // The remainder of these divisions goes to all of a kind alike.
  if (remaining_length) {
    const std::vector<size_t>& indices =
        percent_indices.empty() ? fixed_indices : percent_indices;
    const LayoutUnit remaining = remaining_length;
    for (const size_t i : indices) {
      const LayoutUnit change(
          (remaining / static_cast<int>(indices.size())).ToInt());
      sizes[i] += change;
      remaining_length -= change;
    }
  }

  // And what no division can give away, to the last of all.
  sizes[count - 1] += remaining_length;
  return sizes;
}

void FrameSetLayoutAlgorithm::LayoutChildren(
    const std::vector<LayoutUnit>& row_sizes,
    const std::vector<LayoutUnit>& column_sizes,
    LayoutUnit border_thickness) {
  PhysicalOffset position;
  LayoutInputNode child = Node().FirstChild();
  for (const LayoutUnit row_size : row_sizes) {
    position.left = LayoutUnit();
    for (const LayoutUnit column_size : column_sizes) {
      if (!child) {
        return;
      }
      LayoutChild(To<BlockNode>(child), position,
                  PhysicalSize(column_size, row_size));
      child = child.NextSibling();
      position.left += column_size + border_thickness;
    }
    position.top += row_size + border_thickness;
  }
  // Those that have no cell get a fragment too, of no size, as each box is to
  // have one.
  for (; child; child = child.NextSibling()) {
    LayoutChild(To<BlockNode>(child), PhysicalOffset(), PhysicalSize());
  }
}

void FrameSetLayoutAlgorithm::LayoutChild(const BlockNode& child,
                                          const PhysicalOffset& position,
                                          const PhysicalSize& child_size) {
  const PhysicalSize frame_set_size = ToPhysicalSize(
      container_builder_.Size(), GetConstraintSpace().GetWritingMode());
  const WritingDirectionMode container_direction =
      Style().GetWritingDirection();
  ConstraintSpaceBuilder space_builder(container_direction.GetWritingMode(),
                                       child.Style().GetWritingDirection(),
                                       /*is_new_fc=*/true);
  space_builder.SetAvailableSize(
      ToLogicalSize(child_size, container_direction.GetWritingMode()));
  space_builder.SetIsFixedInlineSize(true);
  space_builder.SetIsFixedBlockSize(true);
  const LayoutResult* const result =
      child.Layout(space_builder.ToConstraintSpace());
  container_builder_.AddResult(
      *result, WritingModeConverter(container_direction, frame_set_size)
                   .ToLogical(position, child_size));
}

}  // namespace mitto
