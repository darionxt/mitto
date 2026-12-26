// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a caret goes at the boundary of two directions in a line.
//
// Upstream: third_party/blink/renderer/core/editing/bidi_adjustment.h

#ifndef MITTO_LAYOUT_INLINE_BIDI_ADJUSTMENT_H_
#define MITTO_LAYOUT_INLINE_BIDI_ADJUSTMENT_H_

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

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_BIDI_ADJUSTMENT_H_
