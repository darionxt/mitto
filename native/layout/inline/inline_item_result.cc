// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/inline/inline_item_result.h"

#include "base/check_op.h"
#include "mitto/layout/inline/inline_item_result_ruby_column.h"
#include "mitto/layout/layout_result.h"

namespace mitto {

InlineItemResult::InlineItemResult() = default;

InlineItemResult::InlineItemResult(const InlineItem& item,
                                   uint32_t index,
                                   const TextOffsetRange& text_offset,
                                   bool break_anywhere_if_overflow,
                                   bool should_create_line_box,
                                   bool has_unpositioned_floats)
    : item(&item),
      item_index(index),
      text_offset(text_offset),
      break_anywhere_if_overflow(break_anywhere_if_overflow),
      should_create_line_box(should_create_line_box),
      has_unpositioned_floats(has_unpositioned_floats) {}

InlineItemResult::InlineItemResult(const InlineItemResult&) = default;

InlineItemResult& InlineItemResult::operator=(const InlineItemResult&) =
    default;

InlineItemResult::~InlineItemResult() = default;

void InlineItemResult::ShapeHyphen() {
  DCHECK(!hyphen);
  DCHECK(item);
  hyphen.Shape(item->Style());
}

#if DCHECK_IS_ON()
void InlineItemResult::CheckConsistency(bool allow_null_shape_result) const {
  DCHECK(item);
  text_offset.AssertValid();
  DCHECK_GE(text_offset.start, item->StartOffset());
  // InlineItemResult for kOpenRubyColumn contains multiple InlineItem
  // instances. text_offset.end and item->EndOffset() are different.
  if (item->Type() == InlineItem::kOpenRubyColumn) {
    return;
  }
  DCHECK_LE(text_offset.end, item->EndOffset());
  if (item->Type() == InlineItem::kText) {
    if (!Length()) {
      // Empty text item should not have a `shape_result`.
      DCHECK(!shape_result);
      return;
    }
    if (allow_null_shape_result && !shape_result) {
      return;
    }
    DCHECK(shape_result);
    DCHECK_EQ(Length(), shape_result->data.NumCharacters());
    DCHECK_EQ(StartOffset(), shape_result->data.StartIndex());
    DCHECK_EQ(EndOffset(), shape_result->data.EndIndex());
  }
}
#endif

void InlineItemResult::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(item);
  visitor->Trace(layout_result);
  visitor->Trace(ruby_column);
  visitor->Trace(positioned_float);
}

}  // namespace mitto
