// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A selection before or after an edit, which stays the same while the document
// changes, so that its ends may be in nodes that have left it.
//
// Upstream: third_party/blink/renderer/core/editing/commands/selection_for_undo_step.h
// Upstream: third_party/blink/renderer/core/editing/commands/selection_for_undo_step.cc

#ifndef MITTO_DOM_SELECTION_FOR_UNDO_STEP_H_
#define MITTO_DOM_SELECTION_FOR_UNDO_STEP_H_

#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/stored_position.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;

class SelectionForUndoStep {
  CPPGC_DISALLOW_NEW();

 public:
  // None.
  SelectionForUndoStep() = default;
  // `selection`, whose ends are in the document now, whose styles are up to
  // date.
  explicit SelectionForUndoStep(const SelectionInDomTree& selection);
  // From `anchor` back to `focus`, another position, which may come after it in
  // the tree where both look the same.
  static SelectionForUndoStep Backward(const Position& anchor,
                                       const Position& focus);

  void Trace(cppgc::Visitor* visitor) const;

  Position Anchor() const { return anchor_.ToPosition(); }
  Position Focus() const { return focus_.ToPosition(); }
  TextAffinity Affinity() const { return affinity_; }
  // The end that came first when this was made, and the other one.
  Position Start() const { return is_anchor_first_ ? Anchor() : Focus(); }
  Position End() const { return is_anchor_first_ ? Focus() : Anchor(); }
  bool IsNone() const { return Anchor().IsNull(); }
  bool IsCaret() const { return !IsNone() && Anchor() == Focus(); }
  bool IsRange() const { return Anchor() != Focus(); }
  // The editing host that the anchor was in when this was made, or null.
  Element* RootEditableElement() const { return root_editable_element_.Get(); }

  // Whether it is none, or both ends are places that `document` still has.
  bool IsValidFor(const Document& document) const;
  // None if an end is not in the document any more.
  SelectionInDomTree AsSelection() const;

 private:
  StoredPosition anchor_;
  StoredPosition focus_;
  TextAffinity affinity_ = TextAffinity::kDefault;
  bool is_anchor_first_ = true;
  cppgc::Member<Element> root_editable_element_;
};

}  // namespace mitto

#endif  // MITTO_DOM_SELECTION_FOR_UNDO_STEP_H_
