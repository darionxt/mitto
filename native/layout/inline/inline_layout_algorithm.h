// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Lays out one line of an inline formatting context: finds the room the floats
// leave, breaks the line, places its items and floats, aligns it and makes its
// line box.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_layout_algorithm.cc

#ifndef MITTO_LAYOUT_INLINE_INLINE_LAYOUT_ALGORITHM_H_
#define MITTO_LAYOUT_INLINE_INLINE_LAYOUT_ALGORITHM_H_

#include <optional>

#include "mitto/fonts/font_baseline.h"
#include "mitto/fonts/font_height.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/geometry/margin_strut.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/inline_node.h"
#include "mitto/layout/inline/line_box_fragment_builder.h"
#include "mitto/layout/layout_algorithm.h"
#include "mitto/layout/positioned_float.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class ExclusionSpace;
class InlineChildLayoutContext;
class InlineItem;
class InlineLayoutStateStack;
class LayoutObject;
class LeadingFloats;
class LineInfo;
class LogicalLineContainer;
class LogicalLineItems;
struct InlineItemResult;
struct LineLayoutOpportunity;

// A class for laying out an inline formatting context, i.e. a block with inline
// children.
//
// This class determines the position of InlineItem and build line boxes.
//
// Uses LineBreaker to find InlineItems to form a line.
//
// Blink's algorithm also balances lines (`text-wrap: balance`), scores them
// (`text-wrap: pretty`), fits text (`text-fit`), places ruby annotations and
// the initial letter, and breaks floats across fragmentainers; none of those is
// laid out here yet.
class InlineLayoutAlgorithm final
    : public LayoutAlgorithm<InlineNode,
                             LineBoxFragmentBuilder,
                             InlineBreakToken> {
 public:
  InlineLayoutAlgorithm(InlineNode,
                        const ConstraintSpace&,
                        const InlineBreakToken*,
                        InlineChildLayoutContext* context);
  ~InlineLayoutAlgorithm();

  void CreateLine(const LineLayoutOpportunity&,
                  LineInfo*,
                  LogicalLineContainer* line_container);

  const LayoutResult* Layout();

  void PlaceBlockInInline(const InlineItem&,
                          InlineItemResult*,
                          LogicalLineItems* line_box);

 private:
  enum class LineClampState {
    kShow,
    // The line is the last one that `-webkit-line-clamp` shows, and gets an
    // ellipsis.
    kLineClampEllipsis,
    // The line overflows its block of `text-overflow: ellipsis`.
    kTextOverflowEllipsis,
  };
  LineClampState GetLineClampState(const LineInfo*) const;

  void PositionLeadingFloats(ExclusionSpace&, LeadingFloats&);
  PositionedFloat PositionFloat(LayoutUnit origin_block_bfc_offset,
                                LayoutObject* floating_object,
                                ExclusionSpace*);

  void PrepareBoxStates(const LineInfo&, const InlineBreakToken*);

  void PlaceOutOfFlowObjects(const LineInfo&,
                             const FontHeight&,
                             LogicalLineItems* line_box);
  void PlaceFloatingObjects(const FontHeight&,
                            const LineLayoutOpportunity&,
                            LineInfo*,
                            LogicalLineItems* line_box);
  LayoutUnit ApplyTextAlign(LineInfo*);
  // Trims the over and the under sides of the line for `text-box-trim`.
  void ApplyTextBoxTrim(const LineInfo&, bool is_truncated);

  void AddAnyClearanceAfterLine(const LineInfo&);

  InlineLayoutStateStack* box_states_;
  InlineChildLayoutContext* context_;

  MarginStrut end_margin_strut_;

  // The number of lines until `-webkit-line-clamp` clamps, counting this one.
  std::optional<int> lines_until_clamp_;

  FontBaseline baseline_type_ = FontBaseline::kAlphabeticBaseline;

  const bool quirks_mode_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_LAYOUT_ALGORITHM_H_
