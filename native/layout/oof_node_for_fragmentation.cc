// Copyright 2019 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/oof_node_for_fragmentation.h"

#include "mitto/geometry/physical_size.h"
#include "mitto/layout/geometry/writing_mode_converter.h"

namespace mitto {

PhysicalOofNodeForFragmentation::PhysicalOofNodeForFragmentation() {
  is_for_fragmentation_ = true;
}

PhysicalOofNodeForFragmentation::PhysicalOofNodeForFragmentation(
    const BlockNode& node,
    const PhysicalStaticPosition& static_position,
    bool requires_content_before_breaking,
    const OofInlineContainer<PhysicalOffset>& inline_container,
    const OofContainingBlock<PhysicalOffset>& containing_block,
    const OofContainingBlock<PhysicalOffset>& fixedpos_containing_block,
    const OofInlineContainer<PhysicalOffset>& fixedpos_inline_container)
    : PhysicalOofPositionedNode(node,
                                static_position,
                                requires_content_before_breaking,
                                inline_container),
      containing_block(containing_block),
      fixedpos_containing_block(fixedpos_containing_block),
      fixedpos_inline_container(fixedpos_inline_container) {
  is_for_fragmentation_ = true;
}

void PhysicalOofNodeForFragmentation::Trace(cppgc::Visitor* visitor) const {
  PhysicalOofPositionedNode::Trace(visitor);
  visitor->Trace(containing_block);
  visitor->Trace(fixedpos_containing_block);
  visitor->Trace(fixedpos_inline_container);
}

LogicalOofNodeForFragmentation::LogicalOofNodeForFragmentation() {
  is_for_fragmentation_ = true;
}

LogicalOofNodeForFragmentation::LogicalOofNodeForFragmentation(
    const LogicalOofPositionedNode& oof_node)
    : LogicalOofPositionedNode(oof_node) {
  is_for_fragmentation_ = true;
}

LogicalOofNodeForFragmentation::LogicalOofNodeForFragmentation(
    const BlockNode& node,
    const LogicalStaticPosition& static_position,
    bool requires_content_before_breaking,
    const OofInlineContainer<LogicalOffset>& inline_container,
    const OofContainingBlock<LogicalOffset>& containing_block,
    const OofContainingBlock<LogicalOffset>& fixedpos_containing_block,
    const OofInlineContainer<LogicalOffset>& fixedpos_inline_container)
    : LogicalOofPositionedNode(node,
                               static_position,
                               requires_content_before_breaking,
                               inline_container),
      containing_block(containing_block),
      fixedpos_containing_block(fixedpos_containing_block),
      fixedpos_inline_container(fixedpos_inline_container) {
  is_for_fragmentation_ = true;
}

void LogicalOofNodeForFragmentation::Trace(cppgc::Visitor* visitor) const {
  LogicalOofPositionedNode::Trace(visitor);
  visitor->Trace(containing_block);
  visitor->Trace(fixedpos_containing_block);
  visitor->Trace(fixedpos_inline_container);
}

FragmentedOofData::FragmentedOofData() = default;

PhysicalOffset RelativeInsetToPhysical(LogicalOffset relative_inset,
                                       WritingDirectionMode writing_direction) {
  return relative_inset.ConvertToPhysical(writing_direction, PhysicalSize(),
                                          PhysicalSize());
}

LogicalOffset RelativeInsetToLogical(PhysicalOffset relative_inset,
                                     WritingDirectionMode writing_direction) {
  return WritingModeConverter(writing_direction, PhysicalSize())
      .ToLogical(relative_inset, PhysicalSize());
}

}  // namespace mitto
