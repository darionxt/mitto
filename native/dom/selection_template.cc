// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/selection_template.h"

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/editing_strategy.h"

namespace mitto {

template <typename Strategy>
EphemeralRangeTemplate<Strategy>::EphemeralRangeTemplate(
    const PositionTemplate<Strategy>& start,
    const PositionTemplate<Strategy>& end)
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

template <typename Strategy>
SelectionTemplate<Strategy> SelectionTemplate<Strategy>::Collapsed(
    const PositionTemplate<Strategy>& position,
    TextAffinity affinity) {
  if (position.IsNull()) {
    return SelectionTemplate();
  }
  return {position, position, affinity};
}

template <typename Strategy>
SelectionTemplate<Strategy> SelectionTemplate<Strategy>::FromBaseAndExtent(
    const PositionTemplate<Strategy>& anchor,
    const PositionTemplate<Strategy>& focus,
    TextAffinity affinity) {
  if (anchor.IsNull()) {
    return Collapsed(focus, affinity);
  }
  if (focus.IsNull()) {
    return Collapsed(anchor, affinity);
  }
  // SelectionTemplate::Builder::Extend().
  return anchor.IsEquivalent(focus)
             ? Collapsed(anchor, affinity)
             : SelectionTemplate{anchor, focus, affinity};
}

template <typename Strategy>
bool SelectionTemplate<Strategy>::IsAnchorFirst() const {
  // Position's operator<=(), which takes points of different trees as the
  // same.
  return anchor == focus || ComparePositions(anchor, focus) <= 0;
}

template <typename Strategy>
EphemeralRangeTemplate<Strategy> SelectionTemplate<Strategy>::ComputeRange()
    const {
  return IsAnchorFirst() ? EphemeralRangeTemplate<Strategy>(anchor, focus)
                         : EphemeralRangeTemplate<Strategy>(focus, anchor);
}

SelectionInFlatTree ToSelectionInFlatTree(const SelectionInDomTree& selection) {
  const auto connected_position = [](const Position& position) {
    const PositionInFlatTree in_flat_tree = ToPositionInFlatTree(position);
    return in_flat_tree.IsConnected() ? in_flat_tree : PositionInFlatTree();
  };
  return SelectionInFlatTree::FromBaseAndExtent(
      connected_position(selection.anchor), connected_position(selection.focus),
      selection.affinity);
}

SelectionInDomTree ToSelectionInDomTree(const SelectionInFlatTree& selection) {
  return SelectionInDomTree::FromBaseAndExtent(
      ToPositionInDomTree(selection.anchor),
      ToPositionInDomTree(selection.focus), selection.affinity);
}

template class EphemeralRangeTemplate<EditingStrategy>;
template class EphemeralRangeTemplate<EditingInFlatTreeStrategy>;
template struct SelectionTemplate<EditingStrategy>;
template struct SelectionTemplate<EditingInFlatTreeStrategy>;

}  // namespace mitto
