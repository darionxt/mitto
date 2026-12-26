// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The piece of a line that a caret stands at, by Blink's caret resolution: a
// text or an atomic inline.
//
// Two pieces may meet where the caret is, and on a line of both directions they
// may be far apart. The position's affinity then says whether the caret is at
// the end of one line or the start of the next, and the piece is one of the
// line's own direction, if one of the two is.
//
// Blink also resolves a position before or after an inline box, which nothing
// here asks for yet.
//
// Upstream: third_party/blink/renderer/core/layout/inline/inline_caret_position.h

#ifndef MITTO_LAYOUT_INLINE_INLINE_CARET_POSITION_H_
#define MITTO_LAYOUT_INLINE_INLINE_CARET_POSITION_H_

#include <stdint.h>

#include <optional>

#include "base/memory/stack_allocated.h"
#include "mitto/dom/editing_forward.h"
#include "mitto/layout/inline/inline_cursor.h"

namespace mitto {

class LayoutBlockFlow;

enum class InlineCaretPositionType : uint8_t {
  kBeforeBox,
  kAfterBox,
  kAtTextOffset,
};

struct InlineCaretPosition {
  STACK_ALLOCATED();

 public:
  bool IsNotNull() const { return cursor.IsNotNull(); }
  bool IsNull() const { return cursor.IsNull(); }

  InlineCursor cursor;
  InlineCaretPositionType position_type = InlineCaretPositionType::kBeforeBox;
  // The offset in the text of the block, for kAtTextOffset.
  uint32_t text_offset = 0;
};

// Null where `position` is neither in a text nor beside an atomic inline, or
// where no line holds that. The layout is up to date.
InlineCaretPosition ComputeInlineCaretPosition(
    const PositionWithAffinity& position);

// NGInlineFormattingContextOf(): the block whose lines hold the text that
// `position` is in or the atomic inline that it is beside, or null.
const LayoutBlockFlow* InlineFormattingContextOf(const Position& position);
// How far into the text of that block `position` is, or none where the lines
// do not hold it.
std::optional<uint32_t> TextContentOffsetOf(const Position& position);

}  // namespace mitto

#endif  // MITTO_LAYOUT_INLINE_INLINE_CARET_POSITION_H_
