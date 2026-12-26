#ifndef MITTO_DOM_INSERT_PARAGRAPH_SEPARATOR_COMMAND_H_
#define MITTO_DOM_INSERT_PARAGRAPH_SEPARATOR_COMMAND_H_

#include "mitto/dom/composite_edit_command.h"

// The insertion of a paragraph in the place of the selection: what comes after
// it in its block goes to a new block of the same kind, or a new empty one goes
// beside it. Blink gives that the style of the text around it too, which here
// it has only from the elements that the new block copies.
//
// Upstream: third_party/blink/renderer/core/editing/commands/insert_paragraph_separator_command.h
// Upstream: third_party/blink/renderer/core/editing/commands/insert_paragraph_separator_command.cc

namespace mitto {

class Document;
class EditingState;

class InsertParagraphSeparatorCommand final : public CompositeEditCommand {
 public:
  explicit InsertParagraphSeparatorCommand(Document& document);
  ~InsertParagraphSeparatorCommand() override;

 private:
  // CompositeEditCommand:
  void DoApply(EditingState& editing_state) override;

  // Puts copies of the elements around `node` up to `outer_block` into
  // `new_block`, and gives the innermost one, or `new_block`.
  Element& CloneHierarchyUnderNewBlock(const Node& node,
                                       const Element& outer_block,
                                       Element& new_block,
                                       EditingState& editing_state);
};

}  // namespace mitto

#endif  // MITTO_DOM_INSERT_PARAGRAPH_SEPARATOR_COMMAND_H_
