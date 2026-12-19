// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A line of a flexible box, once its items have been flexed.
//
// Upstream: third_party/blink/renderer/core/layout/flex/flex_line.h

#ifndef MITTO_LAYOUT_FLEX_FLEX_LINE_H_
#define MITTO_LAYOUT_FLEX_FLEX_LINE_H_

#include <stdint.h>

#include <utility>
#include <vector>

#include "mitto/geometry/layout_unit.h"

namespace mitto {

// A flex-line post running the line-flexer.
//
// Blink also keeps the lines on the break token of a flexible box that a
// fragmentainer breaks, with what each item needs there. Here no flexible box
// is broken, so a line has the indices of its items alone, and no part of the
// heap.
struct FlexLine {
 public:
  // Out of line, as Chromium's style wants of a struct that holds a
  // vector.
  FlexLine(std::vector<uint32_t> item_indices,
           LayoutUnit main_axis_free_space,
           LayoutUnit line_cross_size,
           LayoutUnit major_baseline,
           LayoutUnit minor_baseline,
           unsigned main_axis_auto_margin_count);
  FlexLine(const FlexLine&);
  FlexLine& operator=(const FlexLine&);
  FlexLine(FlexLine&&);
  FlexLine& operator=(FlexLine&&);
  ~FlexLine();

  std::vector<uint32_t> item_indices;
  LayoutUnit main_axis_free_space;
  LayoutUnit line_cross_size;
  LayoutUnit major_baseline;
  LayoutUnit minor_baseline;
  unsigned main_axis_auto_margin_count;

  LayoutUnit cross_axis_offset;
};

// Flex-layout usually has exactly one line.
using FlexLineVector = std::vector<FlexLine>;

}  // namespace mitto

#endif  // MITTO_LAYOUT_FLEX_FLEX_LINE_H_
