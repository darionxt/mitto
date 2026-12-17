// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The constructors that make geometry of whole pixels, which only tests have.
//
// Upstream: third_party/blink/renderer/core/testing/core_unit_test_helper.h

#ifndef MITTO_TEST_LAYOUT_GEOMETRY_FOR_TEST_H_
#define MITTO_TEST_LAYOUT_GEOMETRY_FOR_TEST_H_

#include "mitto/geometry/physical_offset.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/physical_rect.h"

namespace mitto {

template <typename ValueType>
constexpr PhysicalFixedOffset<ValueType>::PhysicalFixedOffset(int left, int top)
    : left(left), top(top) {}

constexpr PhysicalSize::PhysicalSize(int width, int height)
    : width(width), height(height) {}

constexpr PhysicalRect::PhysicalRect(int left, int top, int width, int height)
    : offset(left, top), size(width, height) {}

constexpr LogicalOffset::LogicalOffset(int inline_offset, int block_offset)
    : inline_offset(inline_offset), block_offset(block_offset) {}

constexpr LogicalSize::LogicalSize(int inline_size, int block_size)
    : inline_size(inline_size), block_size(block_size) {}

constexpr LogicalRect::LogicalRect(int inline_offset,
                                   int block_offset,
                                   int inline_size,
                                   int block_size)
    : offset(inline_offset, block_offset), size(inline_size, block_size) {}

}  // namespace mitto

#endif  // MITTO_TEST_LAYOUT_GEOMETRY_FOR_TEST_H_
