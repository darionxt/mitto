// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a caret goes at the boundary of two directions in a line.
//
// Upstream: third_party/blink/renderer/core/editing/bidi_adjustment.h

#ifndef MITTO_LAYOUT_INLINE_BIDI_ADJUSTMENT_H_
#define MITTO_LAYOUT_INLINE_BIDI_ADJUSTMENT_H_

#include <optional>

#include "base/memory/stack_allocated.h"
#include "mitto/layout/inline/inline_caret_position.h"

namespace mitto {

// Blink's BidiAdjustment::AdjustForInlineCaretPositionResolution() of a caret
// that is at one end of a text, or beside an atomic inline: the last step of
// ComputeInlineCaretPosition().
//
// Notation: |A| is the caret's box, uppercase letters are right-to-left, and
// "^" is the caret. In a left-to-right line "abc^DEF", which looks as "abcFED",
// the start of DEF is on its right. The caret goes to the end of abc instead.
InlineCaretPosition AdjustForInlineCaretPositionResolution(
    const InlineCaretPosition& caret_position);

// Blink's BidiAdjustment::AdjustForHitTest() of a caret that is at one end of a
// text, or beside an atomic inline: the last step from a point in a line to a
// position. In a left-to-right line "DEF", which looks as "FED", the left edge
// is the end of the text. The caret goes to its start instead.
InlineCaretPosition AdjustForHitTest(const InlineCaretPosition& caret_position);

// An end of a range that goes to another caret.
struct AdjustedRangeEnd {
  STACK_ALLOCATED();

 public:
  bool is_anchor;
  InlineCaretPosition position;
};

// Blink's BidiAdjustment::AdjustForRangeSelection() of the carets at the two
// ends of a range that the mouse makes, either of which may be null: which end,
// if any, goes to the other side of a run of text, so that what is selected
// matches the way of the mouse. In a left-to-right line "abc DEF ghi", which
// looks as "abc FED ghi", a drag from between "abc" and "FED" into "FED"
// selects from the end of DEF, which is what shows there.
std::optional<AdjustedRangeEnd> AdjustForRangeSelection(
    const InlineCaretPosition& anchor,
    const InlineCaretPosition& focus);

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_BIDI_ADJUSTMENT_H_
