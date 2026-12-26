// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the layout of blocks shares with that of table cells and of positioned
// boxes.
//
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm_utils.h
// Upstream: third_party/blink/renderer/core/layout/block_layout_algorithm_utils.cc

#ifndef MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_UTILS_H_
#define MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_UTILS_H_

#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/style/writing_direction_mode.h"

namespace mitto {

class BlockBreakToken;
class BlockNode;
class BoxFragmentBuilder;
class ComputedStyle;
class ExclusionSpace;
struct BfcOffset;

// OOF-positioned nodes which were initially inline-level, however are in a
// block-level context, pretend they are in an inline-level context. E.g.
// they avoid floats, and respect text-align.
//
// This function calculates the inline-offset to avoid floats, and respect
// text-align.
LayoutUnit CalculateOutOfFlowStaticInlineLevelOffset(
    const ComputedStyle& container_style,
    const BfcOffset& origin_bfc_offset,
    const ExclusionSpace&,
    LayoutUnit child_available_inline_size);

// Final result of merging `align-content` value and `vertical-align` value.
// This is only for boxes with `display: block` and `display: table-cell`.
enum class BlockContentAlignment {
  kStart,
  kBaseline,
  kSafeCenter,
  kUnsafeCenter,
  kSafeEnd,
  kUnsafeEnd
};
BlockContentAlignment ComputeContentAlignmentForBlock(
    const ComputedStyle& style);
BlockContentAlignment ComputeContentAlignmentForTableCell(
    const ComputedStyle& style);

void AlignBlockContent(const ComputedStyle& style,
                       const BlockBreakToken* break_token,
                       LayoutUnit content_block_size,
                       BoxFragmentBuilder& builder);

// Returns the inline static position alignment edge for `oof_node`. If
// `should_swap_inline_axis` is true, that means that we are in an inline
// context, and the text direction is in RTL.
LogicalStaticPosition::InlineEdge InlineStaticPositionEdge(
    const BlockNode& oof_node,
    const ComputedStyle* justify_items_style,
    WritingDirectionMode parent_writing_direction,
    bool should_swap_inline_axis = false);

// Returns the block static position alignment edge for `oof_node`.
LogicalStaticPosition::BlockEdge BlockStaticPositionEdge(
    const BlockNode& oof_node,
    const ComputedStyle* align_items_style,
    WritingDirectionMode parent_writing_direction);

}  // namespace mitto

#endif  // MITTO_LAYOUT_BLOCK_LAYOUT_ALGORITHM_UTILS_H_
