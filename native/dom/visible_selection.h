// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// The selection as a user sees it: with both ends where a caret may stand, in
// one shadow tree and one editing host. Blink's VisibleSelection, made with
// the granularity of a character.
//
// Upstream: third_party/blink/renderer/core/editing/visible_selection.h
// Upstream: third_party/blink/renderer/core/editing/visible_selection.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc

#ifndef MITTO_DOM_VISIBLE_SELECTION_H_
#define MITTO_DOM_VISIBLE_SELECTION_H_

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Element;

template <typename Strategy>
class VisibleSelectionTemplate {
  CPPGC_STACK_ALLOCATED();

 public:
  // None.
  VisibleSelectionTemplate() = default;
  // CreateVisibleSelection() of `selection`, whose document's layout must be
  // up to date. None where neither end has a place for a caret.
  explicit VisibleSelectionTemplate(
      const SelectionTemplate<Strategy>& selection);

  const PositionTemplate<Strategy>& Anchor() const { return selection_.anchor; }
  const PositionTemplate<Strategy>& Focus() const { return selection_.focus; }
  const PositionTemplate<Strategy>& Start() const {
    return anchor_is_first_ ? Anchor() : Focus();
  }
  const PositionTemplate<Strategy>& End() const {
    return anchor_is_first_ ? Focus() : Anchor();
  }
  bool IsAnchorFirst() const { return anchor_is_first_; }
  const SelectionTemplate<Strategy>& AsSelection() const { return selection_; }
  bool IsNone() const { return selection_.IsNone(); }
  bool IsCaret() const { return selection_.IsCaret(); }
  bool IsRange() const { return selection_.IsRange(); }

  // Where a caret at each end stands (visible_position.h). At a line break, a
  // range's ends are on the lines that hold some of it, but the focus is on the
  // other one.
  PositionWithAffinityTemplate<Strategy> VisibleStart() const;
  PositionWithAffinityTemplate<Strategy> VisibleEnd() const;
  PositionWithAffinityTemplate<Strategy> VisibleFocus() const;

  // The least range that holds the selection, or for a caret the place after
  // the character before it, or null for none.
  EphemeralRangeTemplate<Strategy> ToNormalizedEphemeralRange() const;

  // The editing host that the start is in, or null.
  const Element* RootEditableElement() const;

 private:
  SelectionTemplate<Strategy> selection_;
  bool anchor_is_first_ = true;
};

// `selection`'s ends as a range of the DOM has them, or null for none.
EphemeralRange FirstEphemeralRangeOf(const VisibleSelection& selection);

extern template class VisibleSelectionTemplate<EditingStrategy>;
extern template class VisibleSelectionTemplate<EditingInFlatTreeStrategy>;

}  // namespace mitto

#endif  // MITTO_DOM_VISIBLE_SELECTION_H_
