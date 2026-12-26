// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/selection_in_dom_tree.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/compare_positions.h"

namespace mitto {

EphemeralRange::EphemeralRange(const Position& start, const Position& end)
    : start_position_(start),
      end_position_(start.IsEquivalent(end) ? start : end) {
  if (start_position_.IsNull()) {
    DCHECK(end_position_.IsNull());
    return;
  }
  DCHECK(end_position_.IsNotNull());
  DCHECK(start_position_.IsValidFor(*start_position_.GetDocument()));
  DCHECK(end_position_.IsValidFor(*end_position_.GetDocument()));
  DCHECK_EQ(start_position_.GetDocument(), end_position_.GetDocument());
  DCHECK_LE(ComparePositions(start_position_, end_position_), 0);
}

SelectionInDomTree SelectionInDomTree::Collapsed(const Position& position) {
  return {position, position};
}

SelectionInDomTree SelectionInDomTree::FromBaseAndExtent(
    const Position& anchor,
    const Position& focus) {
  if (anchor.IsNull()) {
    return Collapsed(focus);
  }
  if (focus.IsNull()) {
    return Collapsed(anchor);
  }
  // SelectionTemplate::Builder::Extend().
  return anchor.IsEquivalent(focus) ? Collapsed(anchor)
                                    : SelectionInDomTree{anchor, focus};
}

bool SelectionInDomTree::IsAnchorFirst() const {
  // Position's operator<=(), which takes points of different trees as the
  // same.
  return anchor == focus || ComparePositions(anchor, focus) <= 0;
}

EphemeralRange SelectionInDomTree::ComputeRange() const {
  return IsAnchorFirst() ? EphemeralRange(anchor, focus)
                         : EphemeralRange(focus, anchor);
}

}  // namespace mitto
