// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A float before it has its place, with what decides it.
//
// Upstream: third_party/blink/renderer/core/layout/unpositioned_float.h

#ifndef MITTO_LAYOUT_UNPOSITIONED_FLOAT_H_
#define MITTO_LAYOUT_UNPOSITIONED_FLOAT_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/geometry/bfc_offset.h"
#include "mitto/layout/geometry/box_strut.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class BlockBreakToken;
class LayoutResult;

struct UnpositionedFloat final {
  CPPGC_STACK_ALLOCATED();

 public:
  UnpositionedFloat(BlockNode node,
                    const BlockBreakToken* token,
                    const LogicalSize& available_size,
                    const LogicalSize& percentage_size,
                    const BfcOffset& origin_bfc_offset,
                    const ConstraintSpace& parent_space,
                    const ComputedStyle& parent_style,
                    LayoutUnit fragmentainer_block_size,
                    LayoutUnit fragmentainer_block_offset)
      : node(node),
        token(token),
        available_size(available_size),
        percentage_size(percentage_size),
        origin_bfc_offset(origin_bfc_offset),
        parent_space(parent_space),
        parent_style(parent_style),
        fragmentainer_block_size(fragmentainer_block_size),
        fragmentainer_block_offset(fragmentainer_block_offset) {}

  BlockNode node;
  const BlockBreakToken* token = nullptr;

  const LogicalSize available_size;
  const LogicalSize percentage_size;
  const BfcOffset origin_bfc_offset;
  const ConstraintSpace& parent_space;
  const ComputedStyle& parent_style;
  LayoutUnit fragmentainer_block_size;
  LayoutUnit fragmentainer_block_offset;

  // layout_result and margins are used as a cache when measuring the
  // inline_size of a float in an inline context.
  const LayoutResult* layout_result = nullptr;
  BoxStrut margins;

  // They take the direction of the containing block.
  bool IsLineLeft(TextDirection direction) const {
    return node.Style().Floating(direction) == EFloat::kLeft;
  }
  bool IsLineRight(TextDirection direction) const {
    return node.Style().Floating(direction) == EFloat::kRight;
  }
  EClear ClearType(TextDirection direction) const {
    return node.Style().Clear(direction);
  }

  // Same as mitto::FragmentainerSpaceLeft(), but with a different signature.
  LayoutUnit FragmentainerSpaceLeft() const {
    const LayoutUnit space =
        fragmentainer_block_size - fragmentainer_block_offset;
    return space.ClampNegativeToZero();
  }

  // Same as mitto::FragmentainerOffsetAtBfc(), but with a different signature.
  LayoutUnit FragmentainerOffsetAtBfc() const {
    return fragmentainer_block_offset - parent_space.ExpectedBfcBlockOffset();
  }
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_UNPOSITIONED_FLOAT_H_
