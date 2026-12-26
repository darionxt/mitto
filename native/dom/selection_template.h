// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A selection and a range as pairs of positions, Blink's SelectionTemplate and
// EphemeralRangeTemplate, which live on the stack. Their tree is the
// strategy's: the DOM's for SelectionInDomTree and EphemeralRange, and the flat
// tree for SelectionInFlatTree and EphemeralRangeInFlatTree.
//
// Upstream: third_party/blink/renderer/core/editing/selection_template.h
// Upstream: third_party/blink/renderer/core/editing/selection_template.cc
// Upstream: third_party/blink/renderer/core/editing/ephemeral_range.h
// Upstream: third_party/blink/renderer/core/editing/ephemeral_range.cc

#ifndef MITTO_DOM_SELECTION_TEMPLATE_H_
#define MITTO_DOM_SELECTION_TEMPLATE_H_

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/position.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

// A start and an end, which is not before it, or both null for no range.
template <typename Strategy>
class EphemeralRangeTemplate {
  CPPGC_STACK_ALLOCATED();

 public:
  EphemeralRangeTemplate() = default;
  // An `end` that is the same point as `start` becomes `start`.
  EphemeralRangeTemplate(const PositionTemplate<Strategy>& start,
                         const PositionTemplate<Strategy>& end);

  const PositionTemplate<Strategy>& StartPosition() const {
    return start_position_;
  }
  const PositionTemplate<Strategy>& EndPosition() const {
    return end_position_;
  }
  bool IsNull() const { return start_position_.IsNull(); }
  bool IsCollapsed() const { return start_position_ == end_position_; }

 private:
  PositionTemplate<Strategy> start_position_;
  PositionTemplate<Strategy> end_position_;
};

// An anchor and a focus, or both null for none. The affinity says on which line
// a caret is that is where a line breaks, and stays the default for a range.
template <typename Strategy>
struct SelectionTemplate {
  CPPGC_STACK_ALLOCATED();

 public:
  // A selection collapsed at `position`, or none for null.
  static SelectionTemplate Collapsed(
      const PositionTemplate<Strategy>& position,
      TextAffinity affinity = TextAffinity::kDefault);
  // SelectionTemplate::Builder::SetBaseAndExtentDeprecated(): from `anchor` to
  // `focus`, collapsed at `anchor` if both are the same point, at the one that
  // is not null, or none.
  static SelectionTemplate FromBaseAndExtent(
      const PositionTemplate<Strategy>& anchor,
      const PositionTemplate<Strategy>& focus,
      TextAffinity affinity = TextAffinity::kDefault);

  bool IsNone() const { return anchor.IsNull(); }
  bool IsCaret() const { return anchor.IsNotNull() && anchor == focus; }
  bool IsRange() const { return anchor != focus; }
  // Whether the anchor comes first, or both are the same point. Blink caches
  // this until a change of the DOM's children, which every move of one
  // position past the other takes, resets it, so working it out on each call
  // gives the same.
  bool IsAnchorFirst() const;
  const PositionTemplate<Strategy>& ComputeStartPosition() const {
    return IsAnchorFirst() ? anchor : focus;
  }
  const PositionTemplate<Strategy>& ComputeEndPosition() const {
    return IsAnchorFirst() ? focus : anchor;
  }
  EphemeralRangeTemplate<Strategy> ComputeRange() const;

  bool operator==(const SelectionTemplate&) const = default;

  PositionTemplate<Strategy> anchor;
  PositionTemplate<Strategy> focus;
  TextAffinity affinity = TextAffinity::kDefault;
};

// The same selection in the other tree. An end that has no place there goes to
// the other one, and there is none if neither has.
SelectionInFlatTree ToSelectionInFlatTree(const SelectionInDomTree& selection);
SelectionInDomTree ToSelectionInDomTree(const SelectionInFlatTree& selection);

extern template class EphemeralRangeTemplate<EditingStrategy>;
extern template class EphemeralRangeTemplate<EditingInFlatTreeStrategy>;
extern template struct SelectionTemplate<EditingStrategy>;
extern template struct SelectionTemplate<EditingInFlatTreeStrategy>;

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_TEMPLATE_H_
