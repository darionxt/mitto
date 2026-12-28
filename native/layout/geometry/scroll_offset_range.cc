// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/scroll_offset_range.h
// Upstream: third_party/blink/renderer/core/layout/geometry/scroll_offset_range.cc

#include "mitto/layout/geometry/scroll_offset_range.h"

namespace mitto {

namespace {

std::optional<LayoutUnit> Negate(const std::optional<LayoutUnit>& bound) {
  return bound ? std::optional<LayoutUnit>(-*bound) : std::nullopt;
}

}  // namespace

bool PhysicalScrollRange::Contains(const PhysicalOffset& offset) const {
  return (!x_min || offset.left >= *x_min) &&
         (!x_max || offset.left <= *x_max) &&
         (!y_min || offset.top >= *y_min) && (!y_max || offset.top <= *y_max);
}

void PhysicalScrollRange::Move(const PhysicalOffset& offset) {
  if (x_min) {
    *x_min += offset.left;
  }
  if (x_max) {
    *x_max += offset.left;
  }
  if (y_min) {
    *y_min += offset.top;
  }
  if (y_max) {
    *y_max += offset.top;
  }
}

PhysicalScrollRange LogicalScrollRange::ToPhysical(
    WritingDirectionMode mode) const {
  // What faces away from the axis has its bounds the other way round.
  const bool is_inline_flipped =
      mode.IsHorizontal() ? mode.IsFlippedX() : mode.IsFlippedY();
  const std::optional<LayoutUnit> inline_low =
      is_inline_flipped ? Negate(inline_max) : inline_min;
  const std::optional<LayoutUnit> inline_high =
      is_inline_flipped ? Negate(inline_min) : inline_max;
  if (mode.IsHorizontal()) {
    return {.x_min = inline_low,
            .x_max = inline_high,
            .y_min = block_min,
            .y_max = block_max};
  }
  const bool is_block_flipped = mode.IsFlippedX();
  return {.x_min = is_block_flipped ? Negate(block_max) : block_min,
          .x_max = is_block_flipped ? Negate(block_min) : block_max,
          .y_min = inline_low,
          .y_max = inline_high};
}

}  // namespace mitto
