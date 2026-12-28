// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/scroll_offset_range.h
// Upstream: third_party/blink/renderer/core/layout/geometry/scroll_offset_range.cc

#ifndef MITTO_LAYOUT_GEOMETRY_SCROLL_OFFSET_RANGE_H_
#define MITTO_LAYOUT_GEOMETRY_SCROLL_OFFSET_RANGE_H_

#include <optional>

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

// Represents a range of scroll translation offsets that can be applied to a box
// in both axes. A missing value means an unbounded range in that direction.
struct PhysicalScrollRange {
  bool Contains(const PhysicalOffset& offset) const;
  void Move(const PhysicalOffset& offset);

  bool operator==(const PhysicalScrollRange&) const = default;

  std::optional<LayoutUnit> x_min;
  std::optional<LayoutUnit> x_max;
  std::optional<LayoutUnit> y_min;
  std::optional<LayoutUnit> y_max;
};

// Similar to PhysicalScrollRange, but using the logical axes of the box.
struct LogicalScrollRange {
  PhysicalScrollRange ToPhysical(WritingDirectionMode mode) const;

  std::optional<LayoutUnit> inline_min;
  std::optional<LayoutUnit> inline_max;
  std::optional<LayoutUnit> block_min;
  std::optional<LayoutUnit> block_max;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_SCROLL_OFFSET_RANGE_H_
