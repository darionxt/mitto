// Copyright 2005 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The edit that a user makes by typing, which goes on until the selection
// changes otherwise, so that one undo takes all of it back. It only deletes
// yet.
//
// Upstream: third_party/blink/renderer/core/editing/commands/typing_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/typing_command.cc

#ifndef MITTO_DOM_TYPING_COMMAND_H_
#define MITTO_DOM_TYPING_COMMAND_H_

#include <stdint.h>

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
  };

  TypingCommand(Document& document,
                Type type,
                TextGranularity granularity = TextGranularity::kCharacter);
  ~TypingCommand() override;

  // Each of these three goes on with the edit that the user is typing, or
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

  // The next key starts an edit of its own.
  static void CloseTyping(Document& document);
  // A node leaves `document`, which ends typing unless a script's command did
  // it.
  static void CloseTypingIfNeeded(Document& document);

 private:
  // The edit that the user is typing in `document`, or null.
  static TypingCommand* LastTypingCommandIfStillOpen(Document& document);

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
  bool is_open_ = true;
};

}  // namespace mitto

#endif  // MITTO_DOM_TYPING_COMMAND_H_
