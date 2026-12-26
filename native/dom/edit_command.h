// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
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
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A change of the document that a user makes by editing, and what it is made
// of. Blink's EditCommand and SimpleEditCommand.
//
// Upstream: third_party/blink/renderer/core/editing/commands/edit_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/editing_state.h

#ifndef MITTO_DOM_EDIT_COMMAND_H_
#define MITTO_DOM_EDIT_COMMAND_H_

#include <optional>
#include <string>

#include "base/check.h"
#include "base/memory/stack_allocated.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;

// Whether an edit can go on. It is aborted where its next change can't be
// made, as a script that ran during it moved what it works on. Each function
// that takes one leaves the rest of the edit to be skipped then.
class EditingState {
  STACK_ALLOCATED();

 public:
  EditingState() = default;
  EditingState(const EditingState&) = delete;
  EditingState& operator=(const EditingState&) = delete;

  void Abort() {
    DCHECK(!is_aborted_);
    is_aborted_ = true;
  }
  bool IsAborted() const { return is_aborted_; }

 private:
  bool is_aborted_ = false;
};

class EditCommand : public cppgc::GarbageCollected<EditCommand> {
 public:
  EditCommand(const EditCommand&) = delete;
  EditCommand& operator=(const EditCommand&) = delete;
  virtual ~EditCommand();

  virtual void Trace(cppgc::Visitor* visitor) const;

  virtual void DoApply(EditingState& editing_state) = 0;

  // The data of the input event that tells of the command, or null.
  virtual std::optional<std::u16string> TextDataForInputEvent() const;

 protected:
  explicit EditCommand(Document& document);

  Document& GetDocument() const { return *document_; }

 private:
  const cppgc::Member<Document> document_;
};

// One change of the tree, which can be taken back and made again.
class SimpleEditCommand : public EditCommand {
 public:
  virtual void DoUnapply() = 0;
  // As DoApply(), unless the command keeps what it made the first time.
  virtual void DoReapply();

 protected:
  using EditCommand::EditCommand;
};

}  // namespace mitto

#endif  // MITTO_DOM_EDIT_COMMAND_H_
