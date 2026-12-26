#ifndef MITTO_DOM_INSERT_LINE_BREAK_COMMAND_H_
#define MITTO_DOM_INSERT_LINE_BREAK_COMMAND_H_

#include "mitto/dom/composite_edit_command.h"
#include "mitto/dom/position.h"

// The insertion of a line break in the place of the selection.
//
// Upstream: third_party/blink/renderer/core/editing/commands/insert_line_break_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/insert_line_break_command.cc

namespace mitto {

class Document;
class EditingState;

class InsertLineBreakCommand final : public CompositeEditCommand {
 public:
  explicit InsertLineBreakCommand(Document& document);
  ~InsertLineBreakCommand() override;

 private:
  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_INSERT_LINE_BREAK_COMMAND_H_
