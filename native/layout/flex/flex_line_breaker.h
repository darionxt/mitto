// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Breaks the items of a flexible box into lines: greedily, or, with
// `flex-wrap: balance`, into lines that leave about as much room each.
//
// Upstream: third_party/blink/renderer/core/layout/flex/flex_line_breaker.h
// Upstream: third_party/blink/renderer/core/layout/flex/flex_line_breaker.cc

#ifndef MITTO_LAYOUT_FLEX_FLEX_LINE_BREAKER_H_
#define MITTO_LAYOUT_FLEX_FLEX_LINE_BREAKER_H_

#include <stdint.h>

#include <optional>
#include <vector>

#include "base/containers/span.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/flex/flex_item.h"

namespace mitto {

// Represents the items within a flex-line after line-breaking has occurred.
struct InitialFlexLine {
 public:
  InitialFlexLine(uint32_t count, LayoutUnit sum_hypothetical_main_size)
      : count(count), sum_hypothetical_main_size(sum_hypothetical_main_size) {}

  uint32_t count;
  LayoutUnit sum_hypothetical_main_size;
};

// The result of running the flex line-breaker.
struct FlexLineBreakerResult {
  std::vector<InitialFlexLine> flex_lines;
  LayoutUnit max_sum_hypothetical_main_size;
};

FlexLineBreakerResult BalanceBreakFlexItemsIntoLines(
    base::span<FlexItem> all_items,
    LayoutUnit line_break_size,
    LayoutUnit gap_between_items,
    uint32_t min_line_count);
FlexLineBreakerResult GreedyBreakFlexItemsIntoLines(
    base::span<FlexItem> all_items,
    LayoutUnit line_break_size,
    LayoutUnit gap_between_items,
    bool is_multi_line);

inline FlexLineBreakerResult BreakFlexItemsIntoLines(
    base::span<FlexItem> all_items,
    LayoutUnit line_break_size,
    LayoutUnit gap_between_items,
    bool is_multi_line,
    std::optional<uint32_t> balance_min_line_count) {
  if (all_items.empty()) {
    return FlexLineBreakerResult();
  }

  if (balance_min_line_count) {
    return BalanceBreakFlexItemsIntoLines(
        all_items, line_break_size, gap_between_items, *balance_min_line_count);
  }

  return GreedyBreakFlexItemsIntoLines(all_items, line_break_size,
                                       gap_between_items, is_multi_line);
}

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_FLEX_LINE_BREAKER_H_
