// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Where a unit of a page's text ends, as a word: the text that a line may hold
// at once, which is that of a block with inline children up to a block in it,
// is one string for a finder to look in, and past its end comes the next
// block's.
//
// The string is CaretText() (text_iterator.h). A text control's is one by
// itself, which a finder that starts in it does not leave, and one that starts
// outside goes past the control, as Blink's TextOffsetMapping has it.
//
// Upstream: third_party/blink/renderer/core/editing/text_segments.h
// Upstream: third_party/blink/renderer/core/editing/text_segments.cc
// Upstream: third_party/blink/renderer/core/editing/text_offset_mapping.h

#ifndef MITTO_DOM_TEXT_SEGMENTS_H_
#define MITTO_DOM_TEXT_SEGMENTS_H_

#include <stddef.h>

#include <optional>
#include <string_view>

#include "base/functional/function_ref.h"
#include "mitto/dom/editing_forward.h"
#include "mitto/dom/text_iterator.h"

namespace mitto {

class LayoutBlockFlow;

// A place in a string: before or after the character at `offset`, which may be
// the length for the end.
struct TextBoundary {
  size_t offset;
  CharacterSide side;
};

// Finds a boundary in `text`, from `offset` on, or gives none to be called
// again with the text of the next block and its start, or its end for a walk
// back.
using TextBoundaryFinder =
    base::FunctionRef<std::optional<TextBoundary>(std::u16string_view text,
                                                  size_t offset)>;

// The first boundary that `finder` finds from `position` on or back, or else
// the end of the last text or the start of the first. The position is not null,
// and the layout is up to date.
PositionInFlatTree FindTextBoundaryForward(const PositionInFlatTree& position,
                                           TextBoundaryFinder finder);
PositionInFlatTree FindTextBoundaryBackward(const PositionInFlatTree& position,
                                            TextBoundaryFinder finder);

// The block that holds the text at `position` or else the next text after it,
// around the inline blocks that the text goes on past, or null. Positions whose
// blocks are the same have the same InlineContents in Blink.
const LayoutBlockFlow* InlineContentsBlockOf(
    const PositionInFlatTree& position);

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_SEGMENTS_H_
