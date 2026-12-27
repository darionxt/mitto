// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2005 Apple Computer, Inc.  All rights reserved.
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

#ifndef MITTO_DOM_INSERT_TEXT_COMMAND_H_
#define MITTO_DOM_INSERT_TEXT_COMMAND_H_

#include <optional>
#include <string>

#include "mitto/dom/composite_edit_command.h"
#include "mitto/dom/position.h"

// The insertion of text without line feeds in the place of the selection.
//
// Upstream: third_party/blink/renderer/core/editing/commands/insert_text_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/insert_text_command.cc

namespace mitto {

class Document;
class EditingState;

class InsertTextCommand final : public CompositeEditCommand {
 public:
  InsertTextCommand(Document& document, const std::u16string& text);
  ~InsertTextCommand() override;

  std::optional<std::u16string> TextDataForInputEvent() const override;

 private:
  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;

  // Replaces a selection within one text at once, and gives whether it did. It
  // does not where the white space around it may have to change.
  bool PerformTrivialReplace();
  // `position`, or a place in a new text there if it is in none.
  Position PositionInsideTextNode(const Position& position,
                                  EditingState& editing_state);
  // Inserts a tab in a span that keeps it, and gives the place after it.
  Position InsertTab(const Position& position, EditingState& editing_state);

  const std::u16string text_;
};

}  // namespace mitto

#endif  // MITTO_DOM_INSERT_TEXT_COMMAND_H_
