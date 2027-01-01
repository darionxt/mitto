// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The positioned boxes in the columns of a multicol container. If a fragment
// has its containing block inside, such a box is not laid out there, as others
// are, but once it reaches the fragmentation context root, which has the
// columns to break it across.
//
// Upstream: third_party/blink/renderer/core/layout/oof_positioned_node.h
// Upstream: third_party/blink/renderer/core/layout/oof_positioned_node.cc

#ifndef MITTO_LAYOUT_OOF_NODE_FOR_FRAGMENTATION_H_
#define MITTO_LAYOUT_OOF_NODE_FOR_FRAGMENTATION_H_

#include <optional>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_offset.h"
#include "mitto/layout/geometry/static_position.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/oof_positioned_node.h"
#include "mitto/layout/physical_fragment.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// If an out-of-flow positioned element is inside a fragmentation context, it
// will be laid out once it reaches the fragmentation context root rather than
// once it reaches its containing block. A containing block holds the
// containing block information needed to place these OOF positioned nodes once
// they reach the fragmentation context root. See
// PhysicalOofNodeForFragmentation/LogicalOofNodeForFragmentation for more
// details.
template <typename OffsetType>
class OofContainingBlock {
  CPPGC_DISALLOW_NEW();

 public:
  OofContainingBlock() = default;
  OofContainingBlock(OffsetType offset,
                     OffsetType relative_offset,
                     const PhysicalFragment* fragment,
                     std::optional<LayoutUnit> clipped_container_block_offset,
                     bool is_inside_column_spanner)
      : offset_(offset),
        relative_offset_(relative_offset),
        fragment_(fragment),
        clipped_container_block_offset_(clipped_container_block_offset),
        is_inside_column_spanner_(is_inside_column_spanner) {}

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(fragment_); }

  OffsetType Offset() const { return offset_; }
  void IncreaseBlockOffset(LayoutUnit block_offset) {
    offset_.block_offset += block_offset;
  }
  void IncreaseInlineOffset(LayoutUnit inline_offset) {
    offset_.inline_offset += inline_offset;
  }
  OffsetType RelativeOffset() const { return relative_offset_; }
  const PhysicalFragment* Fragment() const { return fragment_.Get(); }
  std::optional<LayoutUnit> ClippedContainerBlockOffset() const {
    return clipped_container_block_offset_;
  }
  bool IsInsideColumnSpanner() const { return is_inside_column_spanner_; }

  // True if the containing block of an OOF is inside a clipped container inside
  // a fragmentation context.
  // For example: <multicol><clipped-overflow-container><relpos><abspos>
  bool IsFragmentedInsideClippedContainer() const {
    return clipped_container_block_offset_.has_value();
  }

 private:
  OffsetType offset_;
  // The relative offset is stored separately to ensure that it is applied after
  // fragmentation: https://www.w3.org/TR/css-break-3/#transforms.
  OffsetType relative_offset_;
  cppgc::Member<const PhysicalFragment> fragment_;
  // The distance to the innermost container that clips block overflow, if any.
  std::optional<LayoutUnit> clipped_container_block_offset_;
  // True if there is a column spanner between the containing block and the
  // multicol container (or if the containing block is a column spanner).
  bool is_inside_column_spanner_ = false;
};

// If an out-of-flow positioned element is inside a nested fragmentation
// context, it will be laid out once it reaches the outermost fragmentation
// context root. A multicol with pending OOFs is the inner multicol information
// needed to perform layout on the OOF descendants once they make their way to
// the outermost context.
template <typename OffsetType>
struct MulticolWithPendingOofs {
  CPPGC_DISALLOW_NEW();

 public:
  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(multicol);
    visitor->Trace(fixedpos_containing_block);
    visitor->Trace(fixedpos_inline_container);
  }

  cppgc::Member<LayoutBox> multicol;
  // If no fixedpos containing block was found, |multicol_offset| will be
  // relative to the outer fragmentation context root. Otherwise, it will be
  // relative to the fixedpos containing block.
  OffsetType multicol_offset;
  // If an OOF node in a nested fragmentation context has fixedpos descendants,
  // those descendants will not find their containing block if the containing
  // block lives inside an outer fragmentation context. Thus, we also need to
  // store information on the containing block and inline container for any
  // fixedpos descendants, if one exists.
  OofContainingBlock<OffsetType> fixedpos_containing_block;
  OofInlineContainer<OffsetType> fixedpos_inline_container;
};

// When fragmentation comes into play, we no longer place a positioned-node as
// soon as it reaches its containing block. Instead, we continue to bubble the
// positioned node up until it reaches the fragmentation context root. There, it
// will get placed and properly fragmented.
//
// In addition to the static position, we also needs the containing block
// fragment to be placed correctly within the fragmentation context root. In
// addition, the containing block offset is needed to compute the start offset
// and the initial fragmentainer of an out-of-flow positioned-node.
//
// If an OOF node in a fragmentation context has fixedpos descendants, those
// descendants will not find their containing block if the containing block
// lives inside the fragmentation context root. Thus, we also need to store
// information on the containing block and inline container for any fixedpos
// descendants, if one exists.
struct CPPGC_PLUGIN_IGNORE(
    "Its lists name this type, so its own Trace() runs, not its base's.")
    PhysicalOofNodeForFragmentation final : public PhysicalOofPositionedNode {
  PhysicalOofNodeForFragmentation();
  PhysicalOofNodeForFragmentation(
      const BlockNode& node,
      const PhysicalStaticPosition& static_position,
      bool requires_content_before_breaking,
      const OofInlineContainer<PhysicalOffset>& inline_container,
      const OofContainingBlock<PhysicalOffset>& containing_block,
      const OofContainingBlock<PhysicalOffset>& fixedpos_containing_block,
      const OofInlineContainer<PhysicalOffset>& fixedpos_inline_container);

  void Trace(cppgc::Visitor* visitor) const;

  OofContainingBlock<PhysicalOffset> containing_block;
  OofContainingBlock<PhysicalOffset> fixedpos_containing_block;
  OofInlineContainer<PhysicalOffset> fixedpos_inline_container;
};

// The logical version of the above. It is used within a an algorithm pass
// (within an |FragmentBuilder|), and its logical coordinate system is wrt. the
// container builder's writing-mode.
struct CPPGC_PLUGIN_IGNORE(
    "Its lists name this type, so its own Trace() runs, not its base's.")
    LogicalOofNodeForFragmentation final : public LogicalOofPositionedNode {
  LogicalOofNodeForFragmentation();
  explicit LogicalOofNodeForFragmentation(const LogicalOofPositionedNode&);
  LogicalOofNodeForFragmentation(
      const BlockNode& node,
      const LogicalStaticPosition& static_position,
      bool requires_content_before_breaking,
      const OofInlineContainer<LogicalOffset>& inline_container,
      const OofContainingBlock<LogicalOffset>& containing_block,
      const OofContainingBlock<LogicalOffset>& fixedpos_containing_block,
      const OofInlineContainer<LogicalOffset>& fixedpos_inline_container);

  // The box that CSS says contains it, which may be an inline one.
  const LayoutObject* CssContainingBlock() const { return box_->Container(); }

  void Trace(cppgc::Visitor* visitor) const;

  OofContainingBlock<LogicalOffset> containing_block;
  OofContainingBlock<LogicalOffset> fixedpos_containing_block;
  OofInlineContainer<LogicalOffset> fixedpos_inline_container;
};

template <>
struct DowncastTraits<LogicalOofNodeForFragmentation> {
  static bool AllowFrom(const LogicalOofPositionedNode& oof_node) {
    return oof_node.IsForFragmentation();
  }
};

// What a fragment inside of columns has of these boxes for the fragments around
// it.
class FragmentedOofData final
    : public cppgc::GarbageCollected<FragmentedOofData> {
 public:
  FragmentedOofData();

  static bool HasOutOfFlowPositionedFragmentainerDescendants(
      const PhysicalFragment& fragment) {
    const FragmentedOofData* const oof_data = fragment.GetFragmentedOofData();
    return oof_data &&
           !oof_data->oof_positioned_fragmentainer_descendants.empty();
  }

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(oof_positioned_fragmentainer_descendants);
    visitor->Trace(multicols_with_pending_oofs);
  }

  HeapValueVector<PhysicalOofNodeForFragmentation>
      oof_positioned_fragmentainer_descendants;
  // Each multicol container once.
  HeapValueVector<MulticolWithPendingOofs<PhysicalOffset>>
      multicols_with_pending_oofs;
};

PhysicalOffset RelativeInsetToPhysical(LogicalOffset relative_inset,
                                       WritingDirectionMode writing_direction);
LogicalOffset RelativeInsetToLogical(PhysicalOffset relative_inset,
                                     WritingDirectionMode writing_direction);

}  // namespace mitto

#endif  // MITTO_LAYOUT_OOF_NODE_FOR_FRAGMENTATION_H_
