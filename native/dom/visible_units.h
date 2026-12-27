// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Where a caret may stand. Several positions of the DOM's tree look the same
// on the page, and at others nothing shows, so editing takes each position to
// the one of its place that is its canonical one, a candidate, by the layout,
// which must be up to date.
//
// Each is for positions of the DOM's tree and of the flat tree. The nearest
// places are found in the flat tree for both, and one of the DOM's tree is then
// kept in the shadow tree of the position it was asked for.
//
// Upstream: third_party/blink/renderer/core/editing/visible_units.h
// Upstream: third_party/blink/renderer/core/editing/visible_units.cc
// Upstream: third_party/blink/renderer/core/editing/editing_boundary.h

#ifndef MITTO_DOM_VISIBLE_UNITS_H_
#define MITTO_DOM_VISIBLE_UNITS_H_

#include <stdint.h>

#include "mitto/dom/editing_forward.h"

namespace mitto {

class LayoutObject;

// Whether a caret goes from what is editable to what is not, or back.
enum class EditingBoundaryCrossingRule : uint8_t {
  kCanCross,
  kCannotCross,
  // It goes past what is not editable to the next that is.
  kCanSkipOver,
};

// The first and the last position that look the same as `position`: next to a
// text's character that shows, before or after a node whose content editing
// ignores, or in an empty block. Neither leaves the block that `position` is
// in, its writing mode or its shadow tree. They are `position` itself, or one
// near it, where nothing shows. Blink's upstream() and downstream().
Position MostBackwardCaretPosition(
    const Position& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
PositionInFlatTree MostBackwardCaretPosition(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
Position MostForwardCaretPosition(
    const Position& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
PositionInFlatTree MostForwardCaretPosition(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);

// Whether a caret may stand at `position`, which is then a candidate. In the
// document's own tree none does inside a `select` or an `option`.
bool IsVisuallyEquivalentCandidate(const Position& position);
bool IsVisuallyEquivalentCandidate(const PositionInFlatTree& position);

// Whether something in the box shows that is of a node and has a height, and
// that a caret may then be beside.
bool HasRenderedNonAnonymousDescendantsWithHeight(
    const LayoutObject& layout_object);

// The candidate that stands for `position`: the first of its place, or else
// the nearest one past or before it, in the same block and the same editing
// host if there is one. Null where the nearest ones are in another host, and
// inside a `select` or an `option` in the document's own tree. This is where
// Blink's VisiblePosition is.
Position CanonicalPositionOf(const Position& position);
PositionInFlatTree CanonicalPositionOf(const PositionInFlatTree& position);

}  // namespace mitto

#endif  // MITTO_DOM_VISIBLE_UNITS_H_
