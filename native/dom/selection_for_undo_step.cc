// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/selection_for_undo_step.cc

#include "mitto/dom/selection_for_undo_step.h"

#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/stored_position.h"

namespace mitto {

SelectionForUndoStep::SelectionForUndoStep(const SelectionInDomTree& selection)
    : anchor_(selection.anchor),
      focus_(selection.focus),
      affinity_(selection.affinity),
      is_anchor_first_(selection.IsAnchorFirst()),
      root_editable_element_(
          const_cast<Element*>(RootEditableElementOf(selection.anchor))) {}

// static
SelectionForUndoStep SelectionForUndoStep::Backward(const Position& anchor,
                                                    const Position& focus) {
  DCHECK(anchor.IsNotNull());
  DCHECK(focus.IsNotNull());
  DCHECK(anchor != focus);
  SelectionForUndoStep selection;
  selection.anchor_ = StoredPosition(anchor);
  selection.focus_ = StoredPosition(focus);
  selection.is_anchor_first_ = false;
  return selection;
}

void SelectionForUndoStep::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(anchor_);
  visitor->Trace(focus_);
  visitor->Trace(root_editable_element_);
}

bool SelectionForUndoStep::IsValidFor(const Document& document) const {
  if (IsNone()) {
    return true;
  }
  return anchor_.IsConnected() && focus_.IsConnected() &&
         Anchor().IsValidFor(document) && Focus().IsValidFor(document);
}

SelectionInDomTree SelectionForUndoStep::AsSelection() const {
  // A script that ran during the edit may have taken an end away.
  if (!anchor_.IsConnected() || !focus_.IsConnected()) {
    return SelectionInDomTree();
  }
  return SelectionInDomTree{Anchor(), Focus(), affinity_};
}

}  // namespace mitto
