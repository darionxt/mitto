// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/flex/flex_item.h"

namespace mitto {

FlexItem::FlexItem() = default;

FlexItem::FlexItem(BlockNode block_node,
                   uint32_t item_index,
                   float flex_grow,
                   float flex_shrink,
                   LayoutUnit base_content_size,
                   MinMaxSizes main_axis_min_max_sizes,
                   LayoutUnit main_axis_border_padding,
                   std::optional<LayoutUnit> max_content_contribution,
                   PhysicalBoxStrut initial_margins,
                   BoxStrut initial_scrollbars,
                   uint8_t main_axis_auto_margin_count,
                   ItemPosition alignment,
                   WritingMode baseline_writing_mode,
                   BaselineGroup baseline_group,
                   bool is_initial_block_size_indefinite,
                   bool is_used_flex_basis_indefinite,
                   bool depends_on_min_max_sizes,
                   bool is_horizontal_flow)
    : block_node(block_node),
      item_index(item_index),
      flex_grow(flex_grow),
      flex_shrink(flex_shrink),
      base_content_size(base_content_size),
      hypothetical_content_size(
          main_axis_min_max_sizes.ClampSizeToMinAndMax(base_content_size)),
      main_axis_min_max_sizes(main_axis_min_max_sizes),
      main_axis_border_padding(main_axis_border_padding),
      max_content_contribution(max_content_contribution),
      initial_margins(initial_margins),
      initial_scrollbars(initial_scrollbars),
      main_axis_auto_margin_count(main_axis_auto_margin_count),
      alignment(alignment),
      baseline_writing_direction({baseline_writing_mode, TextDirection::kLtr}),
      baseline_group(baseline_group),
      is_initial_block_size_indefinite(is_initial_block_size_indefinite),
      is_used_flex_basis_indefinite(is_used_flex_basis_indefinite),
      depends_on_min_max_sizes(depends_on_min_max_sizes),
      is_horizontal_flow(is_horizontal_flow),
      // Set all items to their hypothetical size initially.
      flexed_content_size(hypothetical_content_size) {}

FlexItem::FlexItem(const FlexItem&) = default;

FlexItem& FlexItem::operator=(const FlexItem&) = default;

}  // namespace mitto
