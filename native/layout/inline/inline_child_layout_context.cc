// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_child_layout_context.h"

#include "base/check_op.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/layout/inline/logical_line_item.h"

namespace mitto {

InlineChildLayoutContext::InlineChildLayoutContext(
    const InlineNode& node,
    BoxFragmentBuilder* container_builder) {}

InlineChildLayoutContext::~InlineChildLayoutContext() = default;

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
