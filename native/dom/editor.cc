// Copyright (C) 2006, 2007 Apple, Inc.  All rights reserved.
// Copyright (C) 2012 Google, Inc.  All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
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
// Upstream: third_party/blink/renderer/core/editing/commands/undo_stack.cc
// Upstream: third_party/blink/renderer/core/editing/editor.cc

#include "mitto/dom/editor.h"

#include <stddef.h>

#include "base/auto_reset.h"
#include "base/check.h"
#include "mitto/dom/composite_edit_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/undo_step.h"

namespace mitto {

namespace {

// Arbitrary depth limit for the undo stack, to keep it from using
// unbounded memory. This is the maximum number of distinct undoable
// actions -- unbroken stretches of typed characters are coalesced
// into a single action.
constexpr size_t kMaximumUndoStackDepth = 1000;

}  // namespace

Editor::Editor() = default;
Editor::~Editor() = default;

void Editor::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(last_edit_command_);
  visitor->Trace(undo_steps_);
  visitor->Trace(redo_steps_);
}

void Editor::Undo() {
  if (!CanUndo()) {
    return;
  }
  UndoStep* const step = undo_steps_.back();
  undo_steps_.pop_back();
  // It comes back by RegisterRedoStep().
  step->Unapply();
}

void Editor::Redo() {
  if (!CanRedo()) {
    return;
  }
  UndoStep* const step = redo_steps_.back();
  redo_steps_.pop_back();
  DCHECK(!in_redo_);
  const base::AutoReset<bool> redo_scope(&in_redo_, true);
  step->Reapply();
}

void Editor::RegisterUndoStep(UndoStep& step) {
  if (undo_steps_.size() == kMaximumUndoStackDepth) {
    undo_steps_.erase(0);
  }
  if (!in_redo_) {
    redo_steps_.clear();
  }
  undo_steps_.push_back(&step);
  DidSetEndingSelection(step);
}

void Editor::RegisterRedoStep(UndoStep& step) {
  redo_steps_.push_back(&step);
}

// static
void Editor::DidSetEndingSelection(const UndoStep& step) {
  if (Element* const root = step.EndingSelection().RootEditableElement()) {
    root->SetHasUndoStack(true);
  }
}

void Editor::ElementRemoved(Element& element) {
  DCHECK(element.HasUndoStack());
  if (last_edit_command_ &&
      last_edit_command_->EndingSelection().RootEditableElement() == &element) {
    last_edit_command_ = nullptr;
  }
  // In design mode, every root editable element can be reinserted.
  if (element.GetDocument().InDesignMode()) {
    return;
  }
  const auto is_in_element = [&](const UndoStep* step) {
    return step->EndingSelection().RootEditableElement() == &element;
  };
  undo_steps_.EraseIf(is_in_element);
  redo_steps_.EraseIf(is_in_element);
  element.SetHasUndoStack(false);
}

}  // namespace mitto
