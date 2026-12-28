// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/undo_step.cc

#include "mitto/dom/undo_step.h"

#include <stddef.h>

#include <optional>

#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/selection_for_undo_step.h"

namespace mitto {

UndoStep::UndoStep(Document& document,
                   const SelectionForUndoStep& starting_selection,
                   const SelectionForUndoStep& ending_selection)
    : document_(&document),
      starting_selection_(starting_selection),
      ending_selection_(ending_selection) {}

UndoStep::~UndoStep() = default;

void UndoStep::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(starting_selection_);
  visitor->Trace(ending_selection_);
  visitor->Trace(commands_);
}

void UndoStep::Unapply() {
  // The document may have changed since the last edit in a way that needs a
  // layout, which the commands do not ask for themselves.
  document_->UpdateStyleAndLayout();
  for (size_t i = commands_.size(); i > 0; --i) {
    commands_[i - 1]->DoUnapply();
  }

  const EventQueueScope scope;
  DidChange(InputEvent::Kind::kHistoryUndo, starting_selection_);
  document_->EnsureEditor().RegisterRedoStep(*this);
}

void UndoStep::Reapply() {
  document_->UpdateStyleAndLayout();
  for (size_t i = 0; i < commands_.size(); ++i) {
    commands_[i]->DoReapply();
  }

  const EventQueueScope scope;
  DidChange(InputEvent::Kind::kHistoryRedo, ending_selection_);
  document_->EnsureEditor().RegisterUndoStep(*this);
}

void UndoStep::Append(SimpleEditCommand& command) {
  commands_.push_back(&command);
}

void UndoStep::Append(const UndoStep& step) {
  for (size_t i = 0; i < step.commands_.size(); ++i) {
    commands_.push_back(step.commands_[i]);
  }
}

void UndoStep::DidChange(InputEvent::Kind kind,
                         const SelectionForUndoStep& selection) {
  DispatchInputEventEditableContentChanged(
      starting_selection_.RootEditableElement(),
      ending_selection_.RootEditableElement(), kind, /*data=*/std::nullopt);
  ChangeSelectionAfterCommand(*document_, selection);
  document_->EnsureEditor().SetLastEditCommand(nullptr);
}

}  // namespace mitto
