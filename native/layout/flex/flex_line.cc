// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/flex/flex_line.h"

#include <stdint.h>

#include <utility>
#include <vector>

namespace mitto {

FlexLine::FlexLine(std::vector<uint32_t> item_indices,
                   LayoutUnit main_axis_free_space,
                   LayoutUnit line_cross_size,
                   LayoutUnit major_baseline,
                   LayoutUnit minor_baseline,
                   unsigned main_axis_auto_margin_count)
    : item_indices(std::move(item_indices)),
      main_axis_free_space(main_axis_free_space),
      line_cross_size(line_cross_size),
      major_baseline(major_baseline),
      minor_baseline(minor_baseline),
      main_axis_auto_margin_count(main_axis_auto_margin_count) {}

FlexLine::FlexLine(const FlexLine&) = default;

FlexLine& FlexLine::operator=(const FlexLine&) = default;

FlexLine::FlexLine(FlexLine&&) = default;

FlexLine& FlexLine::operator=(FlexLine&&) = default;

FlexLine::~FlexLine() = default;

}  // namespace mitto
