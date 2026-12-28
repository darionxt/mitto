// Copyright (C) 2009 Google Inc. All rights reserved.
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
// Copyright (C) 2006, 2007 Apple, Inc.  All rights reserved.
// Copyright (C) 2012 Google, Inc.  All rights reserved.
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// What a document's edits leave: the last one, which typing goes on with, and
// those to undo and to make again. Blink's Editor and UndoStack, which a frame
// has and empties for its next document.
//
// Upstream: third_party/blink/renderer/core/editing/commands/undo_stack.h
// Upstream: third_party/blink/renderer/core/editing/commands/undo_stack.cc
// Upstream: third_party/blink/renderer/core/editing/editor.h
// Upstream: third_party/blink/renderer/core/editing/editor.cc

#ifndef MITTO_DOM_EDITOR_H_
#define MITTO_DOM_EDITOR_H_

#include <string>

#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class CompositeEditCommand;
class Element;
class UndoStep;

class Editor final : public cppgc::GarbageCollected<Editor> {
 public:
  Editor();
  Editor(const Editor&) = delete;
  Editor& operator=(const Editor&) = delete;
  ~Editor();

  void Trace(cppgc::Visitor* visitor) const;

  // Null after an undo or a redo too.
  CompositeEditCommand* LastEditCommand() const {
    return last_edit_command_.Get();
  }
  void SetLastEditCommand(CompositeEditCommand* command) {
    last_edit_command_ = command;
  }

  // The local name of the elements that edits put paragraphs in, "div" or "p",
  // as execCommand("defaultParagraphSeparator") sets it.
  const std::u16string& DefaultParagraphSeparator() const {
    return default_paragraph_separator_;
  }
  void SetDefaultParagraphSeparator(const std::u16string& local_name) {
    default_paragraph_separator_ = local_name;
  }

  // Whether commands that format use CSS, as execCommand("styleWithCSS") sets
  // it.
  bool ShouldStyleWithCSS() const { return should_style_with_css_; }
  void SetShouldStyleWithCSS(bool should_style_with_css) {
    should_style_with_css_ = should_style_with_css;
  }

  bool CanUndo() const { return !undo_steps_.empty(); }
  bool CanRedo() const { return !redo_steps_.empty(); }
  // The steps that Undo() and Redo() take, or null.
  const UndoStep* NextUndoStep() const {
    return CanUndo() ? undo_steps_.back() : nullptr;
  }
  const UndoStep* NextRedoStep() const {
    return CanRedo() ? redo_steps_.back() : nullptr;
  }
  // Nothing if there is none. A window's frame shows the document.
  void Undo();
  void Redo();

  // An edit was made, which leaves nothing to make again unless Redo() made it.
  void RegisterUndoStep(UndoStep& step);
  void RegisterRedoStep(UndoStep& step);
  // A step that is here has another ending selection.
  static void DidSetEndingSelection(const UndoStep& step);
  // `element`, which an edit that is here was in, leaves its tree, and what was
  // done in it can't be undone, but in design mode, where it may come back.
  void ElementRemoved(Element& element);

 private:
  cppgc::Member<CompositeEditCommand> last_edit_command_;
  // The latest one is the last.
  HeapVector<UndoStep> undo_steps_;
  HeapVector<UndoStep> redo_steps_;
  bool in_redo_ = false;
  std::u16string default_paragraph_separator_ = u"div";
  bool should_style_with_css_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_EDITOR_H_
