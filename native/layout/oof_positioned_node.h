// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A positioned box on the way from where it stands in the tree to its
// containing block, which lays it out: the box and its static position.
//
// Upstream: third_party/blink/renderer/core/layout/oof_positioned_node.h
// Upstream: third_party/blink/renderer/core/layout/oof_positioned_node.cc

#ifndef MITTO_LAYOUT_OOF_POSITIONED_NODE_H_
#define MITTO_LAYOUT_OOF_POSITIONED_NODE_H_

#include "base/check.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/layout_inline.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class WritingModeConverter;

// An out-of-flow positioned node which hasn't bubbled up to its containing
// block yet.
//
// The hypothetical static position [1] is needed for it to be placed correctly
// in its containing block.
//
// It is templatized, as it needs both a logical (inside layout algorithms) and
// physical (stored/persisted in physical fragments for bubbling up the tree)
// representation.
//
// [1] https://www.w3.org/TR/CSS22/visudet.html#abs-non-replaced-width
template <typename OffsetType, typename StaticPositionType>
class OofPositionedNode {
 public:
  OofPositionedNode() = default;
  OofPositionedNode(const BlockNode& node,
                    const StaticPositionType& static_position,
                    const LayoutInline* inline_container = nullptr)
      : box_(node.GetLayoutBox()),
        static_position_(static_position),
        inline_container_(inline_container) {
    DCHECK(node.IsBlock());
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(box_);
    visitor->Trace(inline_container_);
  }

  BlockNode Node() const { return BlockNode(box_.Get()); }
  const StaticPositionType& StaticPosition() const { return static_position_; }

  // The containing block for an out-of-flow positioned element if the
  // containing block is a non-atomic inline. It is the continuation root (i.e.
  // the first LayoutInline in the continuation chain for the same node) if
  // continuations are involved.
  const LayoutInline* InlineContainer() const {
    return inline_container_.Get();
  }
  void SetInlineContainer(const LayoutInline* inline_container) {
    inline_container_ = inline_container;
  }

  void SetStaticPositionOffset(OffsetType offset) {
    static_position_.offset = offset;
  }
  void IncreaseStaticPositionOffset(OffsetType increase) {
    static_position_.offset += increase;
  }

 private:
  cppgc::Member<LayoutBox> box_;
  StaticPositionType static_position_;
  cppgc::Member<const LayoutInline> inline_container_;
};

using PhysicalOofPositionedNode =
    OofPositionedNode<PhysicalOffset, PhysicalStaticPosition>;
using LogicalOofPositionedNode =
    OofPositionedNode<LogicalOffset, LogicalStaticPosition>;

PhysicalOofPositionedNode LogicalOofPositionedNodeToPhysical(
    const LogicalOofPositionedNode& logical,
    const WritingModeConverter& converter);
LogicalOofPositionedNode PhysicalOofPositionedNodeToLogical(
    const PhysicalOofPositionedNode& physical,
    const WritingModeConverter& converter);

}  // namespace mitto

#endif  // MITTO_LAYOUT_OOF_POSITIONED_NODE_H_
