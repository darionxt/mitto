// Copyright (C) 2011 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An edit that a user can undo, and make again once it was undone: the changes
// of the tree that it was made of, and the selection before and after.
//
// Upstream: third_party/blink/renderer/core/editing/commands/undo_step.h
// Upstream: third_party/blink/renderer/core/editing/commands/undo_step.cc

#ifndef MITTO_DOM_UNDO_STEP_H_
#define MITTO_DOM_UNDO_STEP_H_

#include "mitto/dom/heap_vector.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class SimpleEditCommand;

class UndoStep final : public cppgc::GarbageCollected<UndoStep> {
 public:
  UndoStep(Document& document,
           const SelectionForUndoStep& starting_selection,
           const SelectionForUndoStep& ending_selection);
  UndoStep(const UndoStep&) = delete;
  UndoStep& operator=(const UndoStep&) = delete;
  ~UndoStep();

  void Trace(cppgc::Visitor* visitor) const;

  // Takes the changes back, the last one first, or makes them again: then tells
  // the editing hosts by an input event, selects what was selected before or
  // after the edit, and goes to the other end of the document's editor
  // (editor.h). A window's frame shows the document.
  void Unapply();
  void Reapply();
  // `command` was applied.
  void Append(SimpleEditCommand& command);
  // The commands of `step` too, which was applied behind this one.
  void Append(const UndoStep& step);

  const SelectionForUndoStep& StartingSelection() const {
    return starting_selection_;
  }
  const SelectionForUndoStep& EndingSelection() const {
    return ending_selection_;
  }
  void SetStartingSelection(const SelectionForUndoStep& selection) {
    starting_selection_ = selection;
  }
  void SetEndingSelection(const SelectionForUndoStep& selection) {
    ending_selection_ = selection;
  }

 private:
  void DidChange(InputEvent::Kind kind, const SelectionForUndoStep& selection);

  const cppgc::Member<Document> document_;
  SelectionForUndoStep starting_selection_;
  SelectionForUndoStep ending_selection_;
  HeapVector<SimpleEditCommand> commands_;
};

}  // namespace mitto

#endif  // MITTO_DOM_UNDO_STEP_H_
