#ifndef MITTO_DOM_BREAK_BLOCKQUOTE_COMMAND_H_
#define MITTO_DOM_BREAK_BLOCKQUOTE_COMMAND_H_

#include "mitto/dom/composite_edit_command.h"

// The insertion of a line without a quote in the place of the selection, which
// parts the outermost quote of a mail that it is in. It does nothing in none.
//
// Upstream: third_party/blink/renderer/core/editing/commands/break_blockquote_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/break_blockquote_command.cc

namespace mitto {

class Document;
class EditingState;

class BreakBlockquoteCommand final : public CompositeEditCommand {
 public:
  explicit BreakBlockquoteCommand(Document& document);
  ~BreakBlockquoteCommand() override;

 private:
  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_BREAK_BLOCKQUOTE_COMMAND_H_
