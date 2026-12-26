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
