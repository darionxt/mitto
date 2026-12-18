// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How far `position: relative` moves a box.
//
// Upstream: third_party/blink/renderer/core/layout/relative_utils.h
// Upstream: third_party/blink/renderer/core/layout/relative_utils.cc

#ifndef MITTO_LAYOUT_RELATIVE_UTILS_H_
#define MITTO_LAYOUT_RELATIVE_UTILS_H_

#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class ComputedStyle;
class ConstraintSpace;
class PhysicalBoxFragment;

// Implements relative positioning:
// https://www.w3.org/TR/css-position-3/#rel-pos
// Returns the relative position offset as defined by |child_style|.
LogicalOffset ComputeRelativeOffset(
    const ComputedStyle& child_style,
    WritingDirectionMode container_writing_direction,
    const LogicalSize& available_size);

LogicalOffset ComputeRelativeOffsetForBoxFragment(
    const PhysicalBoxFragment& fragment,
    WritingDirectionMode container_writing_direction,
    const LogicalSize& available_size);

LogicalOffset ComputeRelativeOffsetForInline(const ConstraintSpace& space,
                                             const ComputedStyle& child_style);

LogicalOffset ComputeRelativeOffsetForOOFInInline(
    const ConstraintSpace& space,
    const ComputedStyle& child_style);

}  // namespace mitto

#endif  // MITTO_LAYOUT_RELATIVE_UTILS_H_
