// Copyright 2005 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// The edit that a user makes by typing, which goes on until the selection
// changes otherwise, so that one undo takes all of it back.
//
// Upstream: third_party/blink/renderer/core/editing/commands/typing_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/typing_command.cc

#ifndef MITTO_DOM_TYPING_COMMAND_H_
#define MITTO_DOM_TYPING_COMMAND_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/composite_edit_command.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_modifier.h"

namespace mitto {

class Document;

class TypingCommand final : public CompositeEditCommand {
 public:
  enum class Type : uint8_t {
    kDeleteSelection,
    kDeleteKey,
    kForwardDeleteKey,
    kInsertText,
    kInsertLineBreak,
    kInsertParagraphSeparator,
    kInsertParagraphSeparatorInQuotedContent,
  };

  TypingCommand(Document& document,
                Type type,
                TextGranularity granularity = TextGranularity::kCharacter);
  TypingCommand(Document& document, const std::u16string& text_to_insert);
  ~TypingCommand() override;

  // That of the last part, or no text if a key only selected something.
  std::optional<std::u16string> TextDataForInputEvent() const override;

  // Each of these goes on with the edit that the user is typing, or
  // starts one. A window's frame shows `document`, whose styles and layout are
  // up to date.

  // Deletes the selection if it is a range.
  static void DeleteSelection(Document& document);
  // Deletes the selection, or for a caret what is before it.
  static void DeleteKeyPressed(
      Document& document,
      TextGranularity granularity = TextGranularity::kCharacter);
  // The same with what is after it.
  static void ForwardDeleteKeyPressed(
      Document& document,
      EditingState& editing_state,
      TextGranularity granularity = TextGranularity::kCharacter);

  // Puts `text`, whose line feeds part paragraphs, in the place of `selection`,
  // which need not be the document's.
  static void InsertText(Document& document,
                         const std::u16string& text,
                         const SelectionInDomTree& selection,
                         EditingState& editing_state);
  // These put a line break or a paragraph in the place of the selection. The
  // last one parts the quote of a mail that it is in. False if aborted.
  static bool InsertLineBreak(Document& document);
  static bool InsertParagraphSeparator(Document& document);
  static bool InsertParagraphSeparatorInQuotedContent(Document& document);

  // The next key starts an edit of its own.
  static void CloseTyping(Document& document);
  // A node leaves `document`, which ends typing unless a script's command did
  // it.
  static void CloseTypingIfNeeded(Document& document);

 private:
  // The edit that the user is typing in `document`, or null.
  static TypingCommand* LastTypingCommandIfStillOpen(Document& document);
  // Goes on with it by `insert`, or starts one of `type`.
  static bool Insert(Document& document,
                     Type type,
                     void (TypingCommand::*insert)(EditingState&));

  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;
  // By what was typed last, but with the granularity that the edit began with,
  // as Blink has it.
  InputEvent::Kind GetInputType() const override;
  bool IsTypingCommand() const override;

  // The edit goes on from the selection that there is now.
  void UpdateSelectionIfDifferentFromCurrentSelection();
  void DeleteSelection(EditingState& editing_state);
  void DeleteKeyPressed(TextGranularity granularity,
                        EditingState& editing_state);
  void ForwardDeleteKeyPressed(TextGranularity granularity,
                               EditingState& editing_state);
  void InsertText(const std::u16string& text, EditingState& editing_state);
  void InsertTextRunWithoutNewlines(const std::u16string& text,
                                    EditingState& editing_state);
  void InsertLineBreak(EditingState& editing_state);
  void InsertParagraphSeparator(EditingState& editing_state);
  void InsertParagraphSeparatorInQuotedContent(EditingState& editing_state);
  // Deletes `selection`, unless it is a caret, for a key of `type`.
  void DeleteSelectionByKey(const SelectionForUndoStep& selection,
                            Type type,
                            EditingState& editing_state);
  // Empties the editing host but for a `<br>` that holds it open, and gives
  // whether it did.
  bool MakeEditableRootEmpty(EditingState& editing_state);
  void TypingAddedToOpenCommand(Type type);

  // What was typed last.
  Type type_;
  const TextGranularity granularity_;
  // Its lines end in line feeds.
  std::u16string text_to_insert_;
  // What an inserted text says that it is, its line feeds too, or kNone, where
  // `type_` says it.
  InputEvent::Kind input_type_ = InputEvent::Kind::kNone;
  bool is_open_ = true;
};

}  // namespace mitto

#endif  // MITTO_DOM_TYPING_COMMAND_H_
