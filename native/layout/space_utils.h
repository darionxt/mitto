// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a parent works out for the constraint space of a child.
//
// Upstream: third_party/blink/renderer/core/layout/space_utils.h
// Upstream: third_party/blink/renderer/core/layout/space_utils.cc

#ifndef MITTO_LAYOUT_SPACE_UTILS_H_
#define MITTO_LAYOUT_SPACE_UTILS_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/layout_input_node.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

class BlockNode;
class ConstraintSpaceBuilder;
struct BfcOffset;

// Adjusts `offset` to the clearance line.
bool AdjustToClearance(LayoutUnit clearance_offset, BfcOffset* offset);

// Calculate and set the available inline fallback size for orthogonal flow
// children. This size will be used if it's not resolvable via other means.
void SetOrthogonalFallbackInlineSize(const ComputedStyle& parent_style,
                                     const LayoutInputNode child,
                                     ConstraintSpaceBuilder* builder);

inline void SetOrthogonalFallbackInlineSizeIfNeeded(
    const ComputedStyle& parent_style,
    const LayoutInputNode child,
    ConstraintSpaceBuilder* builder) {
  if (IsParallelWritingMode(parent_style.GetWritingMode(),
                            child.Style().GetWritingMode())) [[likely]] {
    return;
  }
  SetOrthogonalFallbackInlineSize(parent_style, child, builder);
}

// Only to be called if the child is in a writing-mode parallel with its
// container. Return true if an auto inline-size means that the child should be
// stretched (rather than being shrink-to-fit).
bool ShouldBlockContainerChildStretchAutoInlineSize(const BlockNode&);

}  // namespace mitto

#endif  // MITTO_LAYOUT_SPACE_UTILS_H_
