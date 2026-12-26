// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where the layout of a box goes on in the next fragmentainer.
//
// Upstream: third_party/blink/renderer/core/layout/block_break_token.h
// Upstream: third_party/blink/renderer/core/layout/block_break_token.cc

#ifndef MITTO_LAYOUT_BLOCK_BREAK_TOKEN_H_
#define MITTO_LAYOUT_BLOCK_BREAK_TOKEN_H_

#include "base/check.h"
#include "base/containers/span.h"
#include "base/types/pass_key.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/break_token.h"
#include "mitto/layout/casting.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class BoxFragmentBuilder;
class BreakTokenAlgorithmData;
class LayoutBox;

// Represents a break token for a block node.
class BlockBreakToken final : public BreakToken {
 public:
  // Creates a break token for a node which did fragment, and can potentially
  // produce more fragments.
  //
  // The node is BlockNode, or any other LayoutInputNode that produces
  // anonymous box.
  static const BlockBreakToken* Create(BoxFragmentBuilder* builder);

  // Creates a break token for a node that needs to produce its first fragment
  // in a subsequent fragmentainer. In this case we create a break token for a
  // node that hasn't yet produced any fragments.
  static const BlockBreakToken* CreateBreakBefore(LayoutInputNode node,
                                                  bool is_forced_break);

  using PassKey = base::PassKey<BlockBreakToken>;
  BlockBreakToken(PassKey, BoxFragmentBuilder* builder);
  BlockBreakToken(PassKey, LayoutInputNode node, bool is_forced_break);

  // Represents the amount of block-size consumed by previous fragments.
  //
  // E.g. if the node specifies a block-size of 200px, and the previous
  // fragments generated for this box consumed 150px in total (which is what
  // this method would return then), there's 50px left to consume. The next
  // fragment will become 50px tall, assuming no additional fragmentation (if
  // the fragmentainer is shorter than 50px, for instance).
  LayoutUnit ConsumedBlockSize() const { return consumed_block_size_; }

  // Returns the block node associated with this break token.
  BlockNode InputNode() const { return BlockNode(box_.Get()); }

  // Data specific to the layout algorithm, if it has kept any.
  const BreakTokenAlgorithmData* TokenData() const { return data_.Get(); }

  // A unique identifier for a fragment that generates a break token. This is
  // unique within the generating layout input node. The break token of the
  // first fragment gets 0, then second 1, and so on. Note that we don't "count"
  // break tokens that aren't associated with a fragment (this happens when we
  // want a fragmentainer break before laying out the node). What the sequence
  // number is for such a break token is undefined.
  unsigned SequenceNumber() const {
    DCHECK(!IsBreakBefore());
    return sequence_number_;
  }

  // Return true if this is a break token that was produced without any
  // "preceding" fragment. This happens when we determine that the first
  // fragment for a node needs to be created in a later fragmentainer than the
  // one it was it was first encountered, due to block space shortage.
  bool IsBreakBefore() const { return is_break_before_; }

  bool IsForcedBreak() const { return is_forced_break_; }

  bool IsCausedByColumnSpanner() const { return is_caused_by_column_spanner_; }

  // Return true if all children have been "seen". When we have reached this
  // point, and resume layout in a fragmentainer, we should only process child
  // break tokens, if any, and not attempt to start laying out nodes that don't
  // have one (since all children are either finished, or have a break token).
  bool HasSeenAllChildren() const { return has_seen_all_children_; }

  // Return true if layout was past the block-end border edge of the node when
  // it fragmented. This typically means that something is overflowing the node,
  // and that establishes a parallel flow [1]. Subsequent content may be put
  // into the same fragmentainer as a fragment whose break token is in this
  // state, as long as it fits.
  //
  // [1] https://www.w3.org/TR/css-break-3/#parallel-flows
  //
  // <div style="columns:2; column-fill:auto; height:100px;">
  //   <div id="a" style="height:100px;">
  //     <div id="inner" style="height:200px;"></div>
  //   </div>
  //   <div id="b" style="margin-top:-30px; height:30px;"></div>
  // </div>
  //
  // #a and #b will be in the first column, while #inner will be in both the
  // first and second one. The important detail here is that we're at the end of
  // #a exactly at the bottom of the first column - even if #a broke inside
  // because of #child. This means that we have no space left as such, but we're
  // not ready to proceed to the next column. Anything that can fit at the
  // bottom of a column (either because it actually has 0 height, or e.g. a
  // negative top margin) will be put into that column, not the next.
  bool IsAtBlockEnd() const { return is_at_block_end_; }

  // True if earlier fragments could not position the list marker.
  bool HasUnpositionedListMarker() const {
    return has_unpositioned_list_marker_;
  }

  // The break tokens for children of the layout node.
  //
  // Each child we have visited previously in the block-flow layout algorithm
  // has an associated break token. This may be either finished (we should skip
  // this child) or unfinished (we should try and produce the next fragment for
  // this child).
  //
  // A child which we haven't visited yet doesn't have a break token here.
  base::span<const cppgc::Member<const BreakToken>> ChildBreakTokens() const {
    return child_break_tokens_.AsSpan();
  }

  // BreakToken:
  bool IsInParallelFlow() const override;
  void Trace(cppgc::Visitor* visitor) const override;

 private:
  const cppgc::Member<LayoutBox> box_;
  const cppgc::Member<const BreakTokenAlgorithmData> data_;
  const BreakTokenVector child_break_tokens_;
  const LayoutUnit consumed_block_size_;
  const unsigned sequence_number_ = 0;
  const bool is_break_before_ = false;
  const bool is_forced_break_ = false;
  const bool is_caused_by_column_spanner_ = false;
  const bool is_at_block_end_ = false;
  const bool has_seen_all_children_ = false;
  const bool has_unpositioned_list_marker_ = false;
};

template <>
struct DowncastTraits<BlockBreakToken> {
  static bool AllowFrom(const BreakToken& token) { return token.IsBlockType(); }
};

// Return true if the node is resumed after a break inside it.
inline bool IsBreakInside(const BlockBreakToken* token) {
  return token && !token->IsBreakBefore();
}

}  // namespace mitto

#endif  // MITTO_LAYOUT_BLOCK_BREAK_TOKEN_H_
