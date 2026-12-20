// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_child_layout_context.h"

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/box_fragment_builder.h"
#include "mitto/layout/constraint_space.h"
#include "mitto/layout/inline/logical_line_item.h"

namespace mitto {

namespace {

// Return true if we're inside a fragmentainer with known block-size (i.e. not
// if we're in an initial column balancing pass, in which case the fragmentainer
// block-size would be unconstrained). This information will be used to
// determine whether it's reasonable to pre-allocate a buffer for all the
// estimated fragment items inside the node.
bool IsBlockFragmented(const BoxFragmentBuilder& fragment_builder) {
  const ConstraintSpace& space = fragment_builder.GetConstraintSpace();
  return space.HasBlockFragmentation() &&
         space.HasKnownFragmentainerBlockSize();
}

}  // namespace

InlineChildLayoutContext::InlineChildLayoutContext(
    const InlineNode& node,
    BoxFragmentBuilder* container_builder,
    LineInfo* line_info)
    : container_builder_(container_builder),
      items_builder_(node,
                     container_builder->GetWritingDirection(),
                     IsBlockFragmented(*container_builder)),
      line_info_(line_info) {
  container_builder->SetItemsBuilder(ItemsBuilder());
}

InlineChildLayoutContext::InlineChildLayoutContext(
    const InlineNode& node,
    BoxFragmentBuilder* container_builder,
    ScoreLineBreakContext* score_line_break_context)
    : container_builder_(container_builder),
      items_builder_(node,
                     container_builder->GetWritingDirection(),
                     IsBlockFragmented(*container_builder)),
      score_line_break_context_(score_line_break_context) {
  container_builder->SetItemsBuilder(ItemsBuilder());
}

InlineChildLayoutContext::~InlineChildLayoutContext() {
  container_builder_->SetItemsBuilder(nullptr);
}

SimpleInlineChildLayoutContext::SimpleInlineChildLayoutContext(
    const InlineNode& node,
    BoxFragmentBuilder* container_builder)
    : InlineChildLayoutContext(node, container_builder, &line_info_storage_) {}

SimpleInlineChildLayoutContext::~SimpleInlineChildLayoutContext() = default;

LogicalLineItems& InlineChildLayoutContext::AcquireTempLogicalLineItems() {
  if (LogicalLineItems* line_items = temp_logical_line_items_) {
    temp_logical_line_items_ = nullptr;
    DCHECK_EQ(line_items->size(), 0u);
    return *line_items;
  }
  return *bindings::MakeGarbageCollected<LogicalLineItems>();
}

void InlineChildLayoutContext::ReleaseTempLogicalLineItems(
    LogicalLineItems& line_items) {
  line_items.clear();
  temp_logical_line_items_ = &line_items;
}

InlineLayoutStateStack* InlineChildLayoutContext::BoxStatesIfValidForItemIndex(
    const InlineItems& items,
    uint32_t item_index) {
  if (box_states_.has_value() && items_ == &items &&
      item_index_ == item_index) {
    return &*box_states_;
  }
  return nullptr;
}

}  // namespace mitto
