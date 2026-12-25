// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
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

#include "mitto/dom/visible_selection.h"

#include "mitto/dom/compare_positions.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_adjuster.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

namespace {

// `selection` with each end where a caret may stand, collapsed at the only one
// that has such a place, or none.
template <typename Strategy>
SelectionTemplate<Strategy> CanonicalizeSelection(
    const SelectionTemplate<Strategy>& selection) {
  if (selection.IsNone()) {
    return SelectionTemplate<Strategy>();
  }
  const PositionTemplate<Strategy> anchor =
      CreateVisiblePosition(selection.anchor, selection.affinity).GetPosition();
  if (selection.IsCaret()) {
    return SelectionTemplate<Strategy>::Collapsed(anchor);
  }
  return SelectionTemplate<Strategy>::FromBaseAndExtent(
      anchor,
      CreateVisiblePosition(selection.focus, selection.affinity).GetPosition());
}

template <typename Strategy>
SelectionTemplate<Strategy> ComputeVisibleSelection(
    const SelectionTemplate<Strategy>& passed_selection) {
  const SelectionTemplate<Strategy> canonicalized_selection =
      CanonicalizeSelection(passed_selection);
  if (canonicalized_selection.IsNone()) {
    return SelectionTemplate<Strategy>();
  }
  // Blink's step for the granularity leaves one of characters as it is, but
  // collapses a range whose ends are the same point of the tree.
  const SelectionTemplate<Strategy> granularity_adjusted_selection =
      ComparePositions(canonicalized_selection.anchor,
                       canonicalized_selection.focus) == 0
          ? SelectionTemplate<Strategy>::Collapsed(
                canonicalized_selection.anchor)
          : canonicalized_selection;
  SelectionTemplate<Strategy> editing_adjusted_selection =
      AdjustSelectionToAvoidCrossingEditingBoundaries(
          AdjustSelectionToAvoidCrossingShadowBoundaries(
              granularity_adjusted_selection));
  editing_adjusted_selection.affinity = passed_selection.affinity;
  return AdjustSelectionType(editing_adjusted_selection);
}

template <typename Strategy>
EphemeralRangeTemplate<Strategy> NormalizeRange(
    const EphemeralRangeTemplate<Strategy>& range) {
  // TODO(yosin) We should not call `ParentAnchoredEquivalent()`, it is
  // redundant.
  const PositionTemplate<Strategy> normalized_start =
      MostForwardCaretPosition(range.StartPosition())
          .ParentAnchoredEquivalent();
  const PositionTemplate<Strategy> normalized_end =
      MostBackwardCaretPosition(range.EndPosition()).ParentAnchoredEquivalent();
  // The order of the positions of `start` and `end` can be swapped after
  // upstream/downstream. e.g. editing/pasteboard/copy-display-none.html
  if (ComparePositions(normalized_start, normalized_end) > 0) {
    return EphemeralRangeTemplate<Strategy>(normalized_end, normalized_start);
  }
  return EphemeralRangeTemplate<Strategy>(normalized_start, normalized_end);
}

}  // namespace

template <typename Strategy>
VisibleSelectionTemplate<Strategy>::VisibleSelectionTemplate(
    const SelectionTemplate<Strategy>& selection)
    : selection_(ComputeVisibleSelection(selection)),
      anchor_is_first_(selection_.IsAnchorFirst()) {}

template <typename Strategy>
PositionWithAffinityTemplate<Strategy>
VisibleSelectionTemplate<Strategy>::VisibleStart() const {
  return CreateVisiblePosition(
      Start(), IsRange() ? TextAffinity::kDownstream : selection_.affinity);
}

template <typename Strategy>
PositionWithAffinityTemplate<Strategy>
VisibleSelectionTemplate<Strategy>::VisibleEnd() const {
  return CreateVisiblePosition(
      End(), IsRange() ? TextAffinity::kUpstream : selection_.affinity);
}

template <typename Strategy>
PositionWithAffinityTemplate<Strategy>
VisibleSelectionTemplate<Strategy>::VisibleFocus() const {
  if (IsCaret()) {
    return CreateVisiblePosition(Focus(), selection_.affinity);
  }
  return CreateVisiblePosition(Focus(), IsAnchorFirst()
                                            ? TextAffinity::kDownstream
                                            : TextAffinity::kUpstream);
}

template <typename Strategy>
EphemeralRangeTemplate<Strategy>
VisibleSelectionTemplate<Strategy>::ToNormalizedEphemeralRange() const {
  if (IsNone()) {
    return EphemeralRangeTemplate<Strategy>();
  }
  if (IsCaret()) {
    // If the selection is a caret, move the range start upstream. This
    // helps us match the conventions of text editors tested, which make
    // style determinations based on the character before the caret, if any.
    const PositionTemplate<Strategy> start =
        MostBackwardCaretPosition(Start()).ParentAnchoredEquivalent();
    return EphemeralRangeTemplate<Strategy>(start, start);
  }
  // If the selection is a range, select the minimum range that encompasses
  // the selection. Again, this is to match the conventions of text editors
  // tested, which make style determinations based on the first character of
  // the selection. For instance, this operation helps to make sure that the
  // "X" selected below is the only thing selected. The range should not be
  // allowed to "leak" out to the end of the previous text node, or to the
  // beginning of the next text node, each of which has a different style.
  //
  // On a treasure map, <b>X</b> marks the spot.
  //                       ^ selected
  //
  return NormalizeRange(selection_.ComputeRange());
}

template <typename Strategy>
const Element* VisibleSelectionTemplate<Strategy>::RootEditableElement() const {
  return RootEditableElementOf(Start());
}

EphemeralRange FirstEphemeralRangeOf(const VisibleSelection& selection) {
  if (selection.IsNone()) {
    return EphemeralRange();
  }
  return EphemeralRange(selection.Start().ParentAnchoredEquivalent(),
                        selection.End().ParentAnchoredEquivalent());
}

template class VisibleSelectionTemplate<EditingStrategy>;
template class VisibleSelectionTemplate<EditingInFlatTreeStrategy>;

}  // namespace mitto
