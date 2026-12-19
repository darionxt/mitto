// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the lines of a block share while the block is laid out.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_child_layout_context.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_child_layout_context.cc

#ifndef MITTO_LAYOUT_INLINE_INLINE_CHILD_LAYOUT_CONTEXT_H_
#define MITTO_LAYOUT_INLINE_INLINE_CHILD_LAYOUT_CONTEXT_H_

#include <optional>

#include "base/memory/raw_ptr.h"
#include "mitto/layout/inline/fragment_items_builder.h"

#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/line_info.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class BoxFragmentBuilder;
class LogicalLineItems;

// The block makes one, and gives it to InlineNode::Layout() for every line, so
// that a line can take what the previous line left: the open inline boxes,
// and the buffers it lays its items out in.
//
// Blink's context also scores the line breaks of `text-wrap: pretty`, keeps
// the break tokens of parallel flows and measures the scale of `text-fit`;
// none of those is laid out here yet.
class InlineChildLayoutContext {
  CPPGC_STACK_ALLOCATED();

 public:
  InlineChildLayoutContext(const InlineNode& node,
                           BoxFragmentBuilder* container_builder);
  InlineChildLayoutContext(const InlineChildLayoutContext&) = delete;
  InlineChildLayoutContext& operator=(const InlineChildLayoutContext&) = delete;
  ~InlineChildLayoutContext();

  LineInfo& GetLineInfo() { return line_info_; }

  FragmentItemsBuilder* ItemsBuilder() { return &items_builder_; }

  // Acquire/release temporary |LogicalLineItems|.
  LogicalLineItems& AcquireTempLogicalLineItems();
  void ReleaseTempLogicalLineItems(LogicalLineItems&);

  // Returns the box states in this context if it exists and it can be used to
  // create a line starting from |items[item_index}|, otherwise returns
  // |nullptr|.
  //
  // To determine this, callers must call |SetItemIndex| to set the end of the
  // current line.
  bool HasBoxStates() const { return box_states_.has_value(); }
  InlineLayoutStateStack* BoxStates() { return &*box_states_; }
  InlineLayoutStateStack* ResetBoxStates() { return &box_states_.emplace(); }
  InlineLayoutStateStack* BoxStatesIfValidForItemIndex(const InlineItems& items,
                                                       uint32_t item_index);
  void SetItemIndex(const InlineItems& items, uint32_t item_index) {
    items_ = &items;
    item_index_ = item_index;
  }

 private:
  const raw_ptr<BoxFragmentBuilder> container_builder_;
  FragmentItemsBuilder items_builder_;
  LineInfo line_info_;

  LogicalLineItems* temp_logical_line_items_ = nullptr;

  std::optional<InlineLayoutStateStack> box_states_;

  // The items and the index of the next line. Used to determine if
  // |box_states_| can be used to create the next line.
  const InlineItems* items_ = nullptr;
  uint32_t item_index_ = 0;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_CHILD_LAYOUT_CONTEXT_H_
