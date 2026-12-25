// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a line takes of a ruby column: a line of the base's items, and one of
// each annotation's.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_item_result_ruby_column.h

#ifndef MITTO_LAYOUT_INLINE_INLINE_ITEM_RESULT_RUBY_COLUMN_H_
#define MITTO_LAYOUT_INLINE_INLINE_ITEM_RESULT_RUBY_COLUMN_H_

#include <vector>

#include "mitto/css/computed_style_base_constants.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/layout/inline/inline_break_token.h"
#include "mitto/layout/inline/line_info.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

// A data specific to InlineItemResults with InlineItem::kOpenRubyColumn type.
struct InlineItemResultRubyColumn final
    : public cppgc::GarbageCollected<InlineItemResultRubyColumn> {
  InlineItemResultRubyColumn();
  InlineItemResultRubyColumn(const InlineItemResultRubyColumn&) = delete;
  InlineItemResultRubyColumn& operator=(const InlineItemResultRubyColumn&) =
      delete;
  ~InlineItemResultRubyColumn();

  void Trace(cppgc::Visitor* visitor) const;

  // A LineInfo for the base level.
  LineInfo base_line;

  // A list of annotation level LineInfo.  [0] is the outermost one.
  HeapValueVector<LineInfo> annotation_line_list;

  // A list of ruby-position values.  The size of this list must be same as
  // annotation_line_list.
  std::vector<RubyPosition> position_list;

  // This is true if a ruby column is split into multiple segments by line
  // breaking, and this InlineItemResult represents the second or later
  // segment.
  bool is_continuation = false;

  // Break tokens at the start and the end of this ruby column.
  // They are used only in LineBreaker to help rewinding.
  cppgc::Member<const RubyBreakTokenData> start_ruby_break_token;
  cppgc::Member<const RubyBreakTokenData> end_ruby_break_token;

  // Spacing amount on the right of the last glyph. This is set on justify
  // a line, and consumed on applying ruby-align to an annotation.
  LayoutUnit last_base_glyph_spacing;

  // An end overhang size to avoid overlapping annotations with the next ruby
  // column. Only used for `ruby-overhang: spaces`.
  LayoutUnit end_overhang;
};

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_ITEM_RESULT_RUBY_COLUMN_H_
