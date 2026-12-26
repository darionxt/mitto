// Copyright 2024 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Places the items of a broken line in the line, one after another in the
// logical order, and puts them in the visual order of bidi.
//
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_builder.h
// Upstream: third_party/blink/renderer/core/layout/inline/logical_line_builder.cc

#ifndef MITTO_LAYOUT_INLINE_LOGICAL_LINE_BUILDER_H_
#define MITTO_LAYOUT_INLINE_LOGICAL_LINE_BUILDER_H_

#include <stdint.h>

#include <optional>

#include "base/memory/raw_ptr.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/fonts/font_baseline.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/inline/inline_item_result.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/text/text_direction.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class ConstraintSpace;
class InlineBreakToken;
struct InlineBoxState;
class InlineChildLayoutContext;
class InlineItem;
class InlineLayoutAlgorithm;
class InlineLayoutStateStack;
class LineInfo;
class LogicalLineItems;
struct LogicalRubyColumn;

// Blink's builder also places the initial letter box and the ellipsis of a
// clamped line, which no item here is yet.
class LogicalLineBuilder {
  CPPGC_STACK_ALLOCATED();

 public:
  LogicalLineBuilder(InlineNode node,
                     const ConstraintSpace& constraint_space,
                     const InlineBreakToken* break_token,
                     InlineLayoutStateStack* state_stack,
                     InlineChildLayoutContext* context);
  LogicalLineBuilder(const LogicalLineBuilder&) = delete;
  LogicalLineBuilder& operator=(const LogicalLineBuilder&) = delete;
  ~LogicalLineBuilder();

  // Create box states for tags that are not closed yet.
  void RebuildBoxStates(const LineInfo& line_info,
                        uint32_t start_item_index,
                        uint32_t end_item_index);

  // Converts the items of `line_info` into `line_box`, in the visual order.
  // `main_line_helper` places a block in an inline, and is null if the line is
  // for ruby annotations.
  void CreateLine(LineInfo* line_info,
                  LogicalLineItems* line_box,
                  InlineLayoutAlgorithm* main_line_helper);

  bool HasOutOfFlowPositionedItems() const {
    return has_out_of_flow_positioned_items_;
  }
  bool HasFloatingItems() const { return has_floating_items_; }
  bool HasRelativePositionedItems() const {
    return has_relative_positioned_items_;
  }

 private:
  InlineBoxState* HandleItemResults(const LineInfo& line_info,
                                    InlineItemResults& line_items,
                                    LogicalLineItems* line_box,
                                    InlineLayoutAlgorithm* main_line_helper,
                                    InlineBoxState* box);
  InlineBoxState* HandleOpenTag(const InlineItem&,
                                const InlineItemResult&,
                                LogicalLineItems*);
  InlineBoxState* HandleCloseTag(const InlineItem&,
                                 const InlineItemResult&,
                                 LogicalLineItems* line_box,
                                 InlineBoxState*);

  void PlaceControlItem(const InlineItem&,
                        std::u16string_view text_content,
                        InlineItemResult*,
                        LogicalLineItems* line_box,
                        InlineBoxState*);
  void PlaceListMarker(const InlineItem&);
  void PlaceHyphen(const InlineItemResult&,
                   LayoutUnit hyphen_inline_size,
                   LogicalLineItems* line_box,
                   InlineBoxState*);
  InlineBoxState* PlaceAtomicInline(const InlineItem&,
                                    InlineItemResult*,
                                    LogicalLineItems* line_box);
  void PlaceLayoutResult(InlineItemResult*,
                         LogicalLineItems* line_box,
                         InlineBoxState*,
                         LayoutUnit inline_offset = LayoutUnit());
  InlineBoxState* PlaceRubyColumn(const LineInfo& line_info,
                                  InlineItemResult& item_result,
                                  LogicalLineItems& line_box,
                                  InlineBoxState* box);
  void PlaceRubyAnnotation(InlineItemResult& item_result,
                           std::optional<LayoutUnit> line_available_size,
                           uint32_t index,
                           LineInfo& annotation_line,
                           LogicalRubyColumn& logical_column);

  void BidiReorder(
      TextDirection base_direction,
      LogicalLineItems* line_box,
      HeapValueVector<cppgc::Member<LogicalRubyColumn>>& column_list);

  InlineNode node_;
  const ConstraintSpace& constraint_space_;
  const InlineBreakToken* break_token_;
  InlineLayoutStateStack* box_states_;
  InlineChildLayoutContext* context_;

  const FontBaseline baseline_type_;
  const bool quirks_mode_ : 1;
  bool has_out_of_flow_positioned_items_ : 1 = false;
  bool has_floating_items_ : 1 = false;
  bool has_relative_positioned_items_ : 1 = false;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_LOGICAL_LINE_BUILDER_H_
