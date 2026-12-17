// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How large a box is along the lines and across them.
//
// Upstream: third_party/blink/renderer/core/layout/geometry/logical_size.h

#ifndef MITTO_LAYOUT_GEOMETRY_LOGICAL_SIZE_H_
#define MITTO_LAYOUT_GEOMETRY_LOGICAL_SIZE_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

struct LogicalOffset;

// LogicalSize is the size of rect (typically a fragment) in the logical
// coordinate system.
struct LogicalSize {
  constexpr LogicalSize() = default;
  constexpr LogicalSize(LayoutUnit inline_size, LayoutUnit block_size)
      : inline_size(inline_size), block_size(block_size) {}

  // This is deleted to avoid unwanted lossy conversion from float or double to
  // LayoutUnit or int. Use explicit LayoutUnit constructor for each parameter
  // instead.
  LogicalSize(double, double) = delete;

  // For tests, which define it in test/layout/geometry_for_test.h. constexpr
  // lets the compiler find a use outside of them.
  constexpr LogicalSize(int inline_size, int block_size);

  // Use ToPhysicalSize to convert to a physical size.

  LayoutUnit inline_size;
  LayoutUnit block_size;

  constexpr bool operator==(const LogicalSize& other) const = default;

  LogicalSize operator*(float scale) const {
    return LogicalSize(LayoutUnit(inline_size * scale),
                       LayoutUnit(block_size * scale));
  }

  constexpr bool IsEmpty() const {
    return inline_size == LayoutUnit() || block_size == LayoutUnit();
  }

  void Expand(LayoutUnit inline_offset, LayoutUnit block_offset) {
    inline_size += inline_offset;
    block_size += block_offset;
  }

  void Shrink(LayoutUnit inline_offset, LayoutUnit block_offset) {
    inline_size -= inline_offset;
    block_size -= block_offset;
  }

  LogicalSize ClampNegativeToZero() const {
    return LogicalSize(inline_size.ClampNegativeToZero(),
                       block_size.ClampNegativeToZero());
  }

  LogicalSize ClampIndefiniteToZero() const {
    return LogicalSize(inline_size.ClampIndefiniteToZero(),
                       block_size.ClampIndefiniteToZero());
  }
};

inline constexpr LogicalSize kIndefiniteLogicalSize(kIndefiniteSize,
                                                    kIndefiniteSize);

inline LogicalSize operator-(const LogicalSize& a, const BoxStrut& b) {
  return {a.inline_size - b.InlineSum(), a.block_size - b.BlockSum()};
}

inline LogicalSize& operator-=(LogicalSize& a, const BoxStrut& b) {
  a.inline_size -= b.InlineSum();
  a.block_size -= b.BlockSum();
  return a;
}

inline LogicalSize operator+(const LogicalSize& a, const BoxStrut& b) {
  return {a.inline_size + b.InlineSum(), a.block_size + b.BlockSum()};
}

inline LogicalOffset operator+(const LogicalOffset& offset,
                               const LogicalSize& size) {
  return {offset.inline_offset + size.inline_size,
          offset.block_offset + size.block_size};
}

inline LogicalOffset& operator+=(LogicalOffset& offset,
                                 const LogicalSize& size) {
  offset = offset + size;
  return offset;
}

inline LogicalSize ToLogicalSize(PhysicalSize size, WritingMode mode) {
  return IsHorizontalWritingMode(mode) ? LogicalSize(size.width, size.height)
                                       : LogicalSize(size.height, size.width);
}

inline PhysicalSize ToPhysicalSize(LogicalSize size, WritingMode mode) {
  return IsHorizontalWritingMode(mode)
             ? PhysicalSize(size.inline_size, size.block_size)
             : PhysicalSize(size.block_size, size.inline_size);
}

// LogicalDelta resolves the ambiguity of subtractions.
//
// "offset - offset" is ambiguous because both of below are true:
//   offset + offset = offset
//   offset + size = offset
//
// LogicalDelta resolves this ambiguity by allowing implicit conversions both
// to LogicalOffset and to LogicalSize.
struct LogicalDelta : public LogicalSize {
 public:
  using LogicalSize::LogicalSize;
  constexpr operator LogicalOffset() const { return {inline_size, block_size}; }
};

inline LogicalDelta operator-(const LogicalOffset& a, const LogicalOffset& b) {
  return {a.inline_offset - b.inline_offset, a.block_offset - b.block_offset};
}

}  // namespace mitto

#endif  // MITTO_LAYOUT_GEOMETRY_LOGICAL_SIZE_H_
