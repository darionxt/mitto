// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An item of a flexible box, with the sizes that the flex layout algorithm
// works out for it before it lays it out.
//
// Upstream: third_party/blink/renderer/core/layout/flex/flex_item.h

#ifndef MITTO_LAYOUT_FLEX_FLEX_ITEM_H_
#define MITTO_LAYOUT_FLEX_FLEX_ITEM_H_

#include <stdint.h>

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/baseline_utils.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/min_max_sizes.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// Used within the LineFlexer, indicates if this item is in a min/max
// violation state, or frozen.
enum class FlexerState { kNone, kMinViolation, kMaxViolation, kFrozen };

// Unlike Blink's, the fields can be assigned to, and an item can be made with
// none of them, as a HeapValueVector holds the items.
struct FlexItem {
 public:
  // Out of line, as Chromium's style wants of a struct with this many
  // fields.
  FlexItem();
  FlexItem(BlockNode block_node,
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
           bool is_horizontal_flow);
  FlexItem(const FlexItem&);
  FlexItem& operator=(const FlexItem&);

  LayoutUnit HypotheticalMainAxisMarginBoxSize() const {
    return hypothetical_content_size + main_axis_border_padding +
           MainAxisMarginExtent();
  }

  LayoutUnit FlexBaseMarginBoxSize() const {
    return base_content_size + main_axis_border_padding +
           MainAxisMarginExtent();
  }

  LayoutUnit FlexedBorderBoxSize() const {
    return flexed_content_size + main_axis_border_padding;
  }

  LayoutUnit FlexedMarginBoxSize() const {
    return flexed_content_size + main_axis_border_padding +
           MainAxisMarginExtent();
  }

  LayoutUnit MainAxisMarginExtent() const {
    return is_horizontal_flow ? initial_margins.HorizontalSum()
                              : initial_margins.VerticalSum();
  }
  LayoutUnit CrossAxisMarginExtent() const {
    return is_horizontal_flow ? initial_margins.VerticalSum()
                              : initial_margins.HorizontalSum();
  }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(block_node); }

  BlockNode block_node = nullptr;
  uint32_t item_index = 0;

  float flex_grow = 0;
  float flex_shrink = 0;

  // Base size including the scrollbar, but not border/padding.
  LayoutUnit base_content_size;

  LayoutUnit hypothetical_content_size;

  // Resolved min/max size properties, not including border/padding.
  MinMaxSizes main_axis_min_max_sizes;

  LayoutUnit main_axis_border_padding;

  std::optional<LayoutUnit> max_content_contribution;

  // Margins without auto-margins applied.
  PhysicalBoxStrut initial_margins;

  // Scrollbar state at the beginning of running flex layout, so it can be
  // compared to the final state.
  BoxStrut initial_scrollbars;

  uint8_t main_axis_auto_margin_count = 0;

  ItemPosition alignment = ItemPosition::kStretch;
  WritingDirectionMode baseline_writing_direction{WritingMode::kHorizontalTb,
                                                  TextDirection::kLtr};
  BaselineGroup baseline_group = BaselineGroup::kMajor;

  bool is_initial_block_size_indefinite = false;
  bool is_used_flex_basis_indefinite = false;
  bool depends_on_min_max_sizes = false;
  bool is_horizontal_flow = false;

  // Fields mutated within the line-flexer.
  double free_space_fraction = 0.0;
  FlexerState state = FlexerState::kNone;
  LayoutUnit flexed_content_size;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_FLEX_ITEM_H_
