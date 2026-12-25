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
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/break_token.h"
#include "mitto/layout/inline/fragment_items_builder.h"
#include "mitto/layout/inline/inline_box_state.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/line_info.h"
#include "mitto/layout/inline/line_info_list.h"
#include "mitto/layout/inline/score_line_break_context.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class BoxFragmentBuilder;
class InlineBreakToken;
class LogicalLineItems;

// The block makes one, and gives it to InlineNode::Layout() for every line, so
// that a line can take what the previous line left: the open inline boxes,
// and the buffers it lays its items out in.
//
// Blink's context also measures the scale of `text-fit`, which is not laid out
// here yet.
class InlineChildLayoutContext {
  CPPGC_STACK_ALLOCATED();

 public:
  InlineChildLayoutContext(const InlineChildLayoutContext&) = delete;
  InlineChildLayoutContext& operator=(const InlineChildLayoutContext&) = delete;
  ~InlineChildLayoutContext();

  FragmentItemsBuilder* ItemsBuilder() { return &items_builder_; }

  ScoreLineBreakContext* GetScoreLineBreakContext() const {
    return score_line_break_context_;
  }

  // The `LineInfo` for the line after `break_token`: one the score line
  // breaker broke ahead, then `is_cached_out` is true, or one to break.
  LineInfo& GetLineInfo(const InlineBreakToken* break_token,
                        bool& is_cached_out);

  // Break tokens of the floats and the blocks in inlines that broke in the
  // line, which the block that holds it goes on with in the next fragmentainer.
  const HeapValueVector<cppgc::Member<const BreakToken>>&
  ParallelFlowBreakTokens() const {
    return parallel_flow_break_tokens_;
  }
  void ClearParallelFlowBreakTokens() { parallel_flow_break_tokens_.clear(); }
  void PropagateParallelFlowBreakToken(const BreakToken* token) {
    parallel_flow_break_tokens_.push_back(token);
  }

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

  const std::optional<LayoutUnit>& BalancedAvailableWidth() const {
    return balanced_available_width_;
  }
  void SetBalancedAvailableWidth(std::optional<LayoutUnit> value) {
    balanced_available_width_ = value;
  }

 protected:
  InlineChildLayoutContext(const InlineNode& node,
                           BoxFragmentBuilder* container_builder,
                           LineInfo* line_info);
  InlineChildLayoutContext(const InlineNode& node,
                           BoxFragmentBuilder* container_builder,
                           ScoreLineBreakContext* score_line_break_context);

 private:
  const raw_ptr<BoxFragmentBuilder> container_builder_;
  FragmentItemsBuilder items_builder_;
  LineInfo* line_info_ = nullptr;
  ScoreLineBreakContext* score_line_break_context_ = nullptr;

  LogicalLineItems* temp_logical_line_items_ = nullptr;

  std::optional<InlineLayoutStateStack> box_states_;

  // The items and the index of the next line. Used to determine if
  // |box_states_| can be used to create the next line.
  const InlineItems* items_ = nullptr;
  uint32_t item_index_ = 0;

  // Used by `ParagraphLineBreaker`.
  std::optional<LayoutUnit> balanced_available_width_;

  HeapValueVector<cppgc::Member<const BreakToken>> parallel_flow_break_tokens_;
};

// A subclass of `InlineChildLayoutContext` for when the algorithm requires
// only one `LineInfo`.
class SimpleInlineChildLayoutContext : public InlineChildLayoutContext {
 public:
  SimpleInlineChildLayoutContext(const InlineNode& node,
                                 BoxFragmentBuilder* container_builder);
  ~SimpleInlineChildLayoutContext();

 private:
  LineInfo line_info_storage_;
};

// A subclass of `InlineChildLayoutContext` for when the algorithm requires
// `ScoreLineBreakContext`.
template <uint32_t max_lines>
class OptimalInlineChildLayoutContext : public InlineChildLayoutContext {
 public:
  OptimalInlineChildLayoutContext(const InlineNode& node,
                                  BoxFragmentBuilder* container_builder)
      : InlineChildLayoutContext(node,
                                 container_builder,
                                 &score_line_break_context_instance_) {}

 private:
  ScoreLineBreakContextOf<max_lines> score_line_break_context_instance_;
};

inline LineInfo& InlineChildLayoutContext::GetLineInfo(
    const InlineBreakToken* break_token,
    bool& is_cached_out) {
  DCHECK(!is_cached_out);
  if (line_info_) {
    return *line_info_;
  }
  DCHECK(score_line_break_context_);
  return score_line_break_context_->GetLineInfoList().Get(break_token,
                                                          is_cached_out);
}

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_CHILD_LAYOUT_CONTEXT_H_
