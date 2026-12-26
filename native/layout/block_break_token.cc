// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/block_break_token.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/break_token_algorithm_data.h"

namespace mitto {

// static
const BlockBreakToken* BlockBreakToken::Create(BoxFragmentBuilder* builder) {
  return bindings::MakeGarbageCollected<BlockBreakToken>(PassKey(), builder);
}

// static
const BlockBreakToken* BlockBreakToken::CreateBreakBefore(
    LayoutInputNode node,
    bool is_forced_break) {
  return bindings::MakeGarbageCollected<BlockBreakToken>(PassKey(), node,
                                                         is_forced_break);
}

// static
const BlockBreakToken* BlockBreakToken::CreateRepeated(
    const BlockNode& node,
    unsigned sequence_number) {
  return bindings::MakeGarbageCollected<BlockBreakToken>(
      PassKey(), node, sequence_number, LayoutUnit(),
      /*is_at_block_end=*/false, /*is_actual_break=*/false);
}

// static
const BlockBreakToken* BlockBreakToken::CreateForBreakInRepeatedFragment(
    const BlockNode& node,
    unsigned sequence_number,
    LayoutUnit consumed_block_size,
    bool is_at_block_end) {
  return bindings::MakeGarbageCollected<BlockBreakToken>(
      PassKey(), node, sequence_number, consumed_block_size, is_at_block_end,
      /*is_actual_break=*/true);
}

BlockBreakToken::BlockBreakToken(PassKey, BoxFragmentBuilder* builder)
    : BreakToken(builder->node_),
      box_(builder->node_.GetLayoutBox()),
      data_(builder->break_token_data_),
      child_break_tokens_(builder->child_break_tokens_),
      consumed_block_size_(builder->consumed_block_size_),
      sequence_number_(builder->sequence_number_),
      is_caused_by_column_spanner_(builder->FoundColumnSpanner()),
      is_at_block_end_(builder->is_at_block_end_),
      has_seen_all_children_(builder->has_seen_all_children_),
      has_unpositioned_list_marker_(
          static_cast<bool>(builder->GetUnpositionedListMarker())) {}

BlockBreakToken::BlockBreakToken(PassKey,
                                 LayoutInputNode node,
                                 bool is_forced_break)
    : BreakToken(node),
      box_(node.GetLayoutBox()),
      is_break_before_(true),
      is_forced_break_(is_forced_break),
      has_unpositioned_list_marker_(node.IsListItem()) {}

BlockBreakToken::BlockBreakToken(PassKey,
                                 const BlockNode& node,
                                 unsigned sequence_number,
                                 LayoutUnit consumed_block_size,
                                 bool is_at_block_end,
                                 bool is_actual_break)
    : BreakToken(node),
      box_(node.GetLayoutBox()),
      consumed_block_size_(consumed_block_size),
      sequence_number_(sequence_number),
      is_at_block_end_(is_at_block_end),
      is_repeated_(!is_actual_break),
      is_repeated_actual_break_(is_actual_break) {}

bool BlockBreakToken::IsInParallelFlow() const {
  return IsAtBlockEnd();
}

void BlockBreakToken::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(box_);
  visitor->Trace(data_);
  visitor->Trace(child_break_tokens_);
  BreakToken::Trace(visitor);
}

}  // namespace mitto
