// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A selection and a range as pairs of positions in the DOM's tree, Blink's
// SelectionInDomTree and EphemeralRange, which live on the stack.
//
// Blink's selection has an affinity too, which says on which line a caret at a
// line break is; nothing asks for it yet.
//
// Upstream: third_party/blink/renderer/core/editing/selection_template.h
// Upstream: third_party/blink/renderer/core/editing/selection_template.cc
// Upstream: third_party/blink/renderer/core/editing/ephemeral_range.h
// Upstream: third_party/blink/renderer/core/editing/ephemeral_range.cc

#ifndef MITTO_DOM_SELECTION_IN_DOM_TREE_H_
#define MITTO_DOM_SELECTION_IN_DOM_TREE_H_

#include "mitto/dom/position.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

// A start and an end, which is not before it, or both null for no range.
class EphemeralRange {
  CPPGC_STACK_ALLOCATED();

 public:
  EphemeralRange() = default;
  // An `end` that is the same point as `start` becomes `start`.
  EphemeralRange(const Position& start, const Position& end);

  const Position& StartPosition() const { return start_position_; }
  const Position& EndPosition() const { return end_position_; }
  bool IsNull() const { return start_position_.IsNull(); }
  bool IsCollapsed() const { return start_position_ == end_position_; }

 private:
  Position start_position_;
  Position end_position_;
};

// An anchor and a focus, or both null for none.
struct SelectionInDomTree {
  CPPGC_STACK_ALLOCATED();

 public:
  // A selection collapsed at `position`.
  static SelectionInDomTree Collapsed(const Position& position);
  // SelectionTemplate::Builder::SetBaseAndExtentDeprecated(): from `anchor` to
  // `focus`, collapsed at `anchor` if both are the same point, at the one that
  // is not null, or none.
  static SelectionInDomTree FromBaseAndExtent(const Position& anchor,
                                              const Position& focus);

  bool IsNone() const { return anchor.IsNull(); }
  bool IsCaret() const { return anchor.IsNotNull() && anchor == focus; }
  bool IsRange() const { return anchor != focus; }
  // Whether the anchor comes first, or both are the same point. Blink caches
  // this until a change of the DOM's children, which every move of one
  // position past the other takes, resets it, so working it out on each call
  // gives the same.
  bool IsAnchorFirst() const;
  const Position& ComputeStartPosition() const {
    return IsAnchorFirst() ? anchor : focus;
  }
  const Position& ComputeEndPosition() const {
    return IsAnchorFirst() ? focus : anchor;
  }
  EphemeralRange ComputeRange() const;

  bool operator==(const SelectionInDomTree&) const = default;

  Position anchor;
  Position focus;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_IN_DOM_TREE_H_
