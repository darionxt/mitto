// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Grows or shrinks the items of a line of a flexible box by their flex-grow
// or flex-shrink, within their minimum and maximum sizes.
//
// Upstream: third_party/blink/renderer/core/layout/flex/line_flexer.h
// Upstream: third_party/blink/renderer/core/layout/flex/line_flexer.cc

#ifndef MITTO_LAYOUT_FLEX_LINE_FLEXER_H_
#define MITTO_LAYOUT_FLEX_LINE_FLEXER_H_

#include "base/containers/span.h"
#include "base/memory/stack_allocated.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/flex/flex_item.h"

namespace mitto {

// Takes a span of FlexItems and resolves their main-axis content-size based on
// their flex-grow/flex-shrink properties.
class LineFlexer {
  STACK_ALLOCATED();

 public:
  LineFlexer(base::span<FlexItem> line_items,
             LayoutUnit main_axis_inner_size,
             LayoutUnit sum_hypothetical_main_size,
             LayoutUnit gap_between_items);

  void Run() {
    while (ResolveFlexibleLengths()) {
      continue;
    }
  }

 private:
  enum FlexerMode {
    kGrow,
    kShrink,
  };

  template <typename ShouldFreezeFunc>
  void FreezeItems(ShouldFreezeFunc should_freeze);

  bool ResolveFlexibleLengths();

  base::span<FlexItem> line_items_;
  const LayoutUnit main_axis_inner_size_;
  const LayoutUnit gap_between_items_;
  const FlexerMode mode_;

  double total_flex_factor_ = 0.0;

  LayoutUnit initial_free_space_;
  LayoutUnit free_space_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_LINE_FLEXER_H_
