// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a box is in its block formatting context.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/bfc_offset.h

#ifndef MITTO_LAYOUT_GEOMETRY_BFC_OFFSET_H_
#define MITTO_LAYOUT_GEOMETRY_BFC_OFFSET_H_

#include <tuple>

#include "mitto/geometry/layout_unit.h"

namespace mitto {

struct BfcDelta {
  BfcDelta() = default;
  BfcDelta(LayoutUnit line_offset_delta, LayoutUnit block_offset_delta)
      : line_offset_delta(line_offset_delta),
        block_offset_delta(block_offset_delta) {}

  LayoutUnit line_offset_delta;
  LayoutUnit block_offset_delta;
};

// BfcOffset is the position of a rect (typically a fragment) relative to
// a block formatting context (BFC). BFCs are agnostic to text direction, and
// uses line_offset instead of inline_offset.
//
// Care must be taken when converting this to a LogicalOffset to respect the
// text direction.
struct BfcOffset {
  BfcOffset() = default;
  BfcOffset(LayoutUnit line_offset, LayoutUnit block_offset)
      : line_offset(line_offset), block_offset(block_offset) {}

  LayoutUnit line_offset;
  LayoutUnit block_offset;

  BfcOffset& operator+=(const BfcDelta& delta) {
    *this = *this + delta;
    return *this;
  }

  BfcOffset operator+(const BfcDelta& delta) {
    return {line_offset + delta.line_offset_delta,
            block_offset + delta.block_offset_delta};
  }

  bool operator==(const BfcOffset& other) const {
    return std::tie(other.line_offset, other.block_offset) ==
           std::tie(line_offset, block_offset);
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_BFC_OFFSET_H_
