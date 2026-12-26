// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Lays out one line of an inline formatting context: finds the room the floats
// leave, breaks the line, places its items and floats, aligns it and makes its
// line box.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_layout_algorithm.h
// Upstream: third_party/blink/renderer/core/layout/inline/inline_layout_algorithm.cc
// Upstream: third_party/blink/renderer/core/layout/layout_block_flow.cc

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

class ColumnSpannerPath;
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
// Blink's algorithm also fits text (`text-fit`) and places the initial letter,
// neither of which is laid out here yet.
class InlineLayoutAlgorithm final
    : public LayoutAlgorithm<InlineNode,
                             LineBoxFragmentBuilder,
                             InlineBreakToken> {
 public:
  InlineLayoutAlgorithm(InlineNode,
                        const ConstraintSpace&,
                        const InlineBreakToken*,
                        const ColumnSpannerPath*,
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
  friend class LineWidthsTest;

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
                            LayoutUnit ruby_block_start_adjust,
                            LineInfo*,
                            LogicalLineItems* line_box);
  LayoutUnit ApplyTextAlign(LineInfo*);
  // Compute the overflow of annotations, and tell it to the builder. Returns
  // how far the line goes down for them.
  LayoutUnit SetAnnotationOverflow(
      const LineInfo& line_info,
      const LogicalLineItems& line_box,
      const FontHeight& line_box_metrics,
      std::optional<FontHeight> annotation_font_height);
  // Trims the over and the under sides of the line for `text-box-trim`.
  void ApplyTextBoxTrim(LineInfo&, bool is_truncated);

  // Add any trailing clearance requested by a BR 'clear' attribute on the line.
  // Return true if this was successful (this also includes cases where there is
  // no clearance needed). Return false if the floats that we need to clear past
  // will be resumed in a subsequent fragmentainer.
  bool AddAnyClearanceAfterLine(const LineInfo&);

  InlineLayoutStateStack* box_states_;
  InlineChildLayoutContext* context_;
  const ColumnSpannerPath* column_spanner_path_;

  MarginStrut end_margin_strut_;

  // The number of lines until `-webkit-line-clamp` clamps, counting this one.
  std::optional<int> lines_until_clamp_;

  FontBaseline baseline_type_ = FontBaseline::kAlphabeticBaseline;

  const bool quirks_mode_;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_LAYOUT_ALGORITHM_H_
