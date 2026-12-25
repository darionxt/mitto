// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/grid/grid_baseline_accumulator.h"

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/grid/grid_item.h"
#include "mitto/layout/logical_box_fragment.h"

namespace mitto {

void GridBaselineAccumulator::Accumulate(const GridItemData& grid_item,
                                         const LogicalBoxFragment& fragment,
                                         const LayoutUnit block_offset,
                                         LayoutUnit item_stacking_position,
                                         bool item_moved_to_earlier_opening) {
  Accumulate(grid_item, fragment, block_offset);
}

std::optional<LayoutUnit> GridBaselineAccumulator::FirstBaseline() const {
  if (first_major_baseline_ &&
      first_major_baseline_->set_index == first_set_index_) {
    return first_major_baseline_->baseline;
  }
  if (first_minor_baseline_ &&
      first_minor_baseline_->set_index == first_set_index_) {
    return first_minor_baseline_->baseline;
  }
  if (first_fallback_baseline_) {
    return first_fallback_baseline_->baseline;
  }
  return std::nullopt;
}

std::optional<LayoutUnit> GridBaselineAccumulator::LastBaseline() const {
  if (last_minor_baseline_ &&
      last_minor_baseline_->set_index == last_set_index_) {
    return last_minor_baseline_->baseline;
  }
  if (last_major_baseline_ &&
      last_major_baseline_->set_index == last_set_index_) {
    return last_major_baseline_->baseline;
  }
  if (last_fallback_baseline_) {
    return last_fallback_baseline_->baseline;
  }
  return std::nullopt;
}

}  // namespace mitto
