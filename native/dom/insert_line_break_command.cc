// Copyright (C) 2005, 2006 Apple Computer, Inc.  All rights reserved.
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

#include "mitto/dom/insert_line_break_command.h"

#include <string>

#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_br_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

constexpr char16_t kNoBreakSpace[] = u"\u00A0";

// Whether we should insert a break element or a '\n'.
bool ShouldUseBreakElement(const Position& insertion_position) {
  // An editing position like [input, 0] actually refers to the position before
  // the input element, and in that case we need to check the input element's
  // parent's layoutObject.
  const Position position = insertion_position.ParentAnchoredEquivalent();
  if (const Element* const text_control = EnclosingTextControl(position)) {
    return IsHTMLElementNamed(*text_control, u"textarea");
  }
  // Use <br> for <pre> elements to align with other browsers
  if (EnclosingHTMLElementWithTag(position, u"pre")) {
    return true;
  }
  const LayoutObject* const layout_object =
      position.AnchorNode()->GetLayoutObject();
  return IsRichlyEditablePosition(position) && layout_object &&
         !layout_object->Style().ShouldPreserveBreaks();
}

}  // namespace

InsertLineBreakCommand::InsertLineBreakCommand(Document& document)
    : CompositeEditCommand(document) {}

InsertLineBreakCommand::~InsertLineBreakCommand() = default;

void InsertLineBreakCommand::DoApply(EditingState& editing_state) {
  if (!DeleteSelection(editing_state, {.expand_for_special_elements = true,
                                       .merge_blocks_after_delete = true,
                                       .sanitize_markup = true})) {
    return;
  }

  const VisibleSelection selection = EndingVisibleSelection();
  if (selection.IsNone() || !selection.Start().IsConnected() ||
      !selection.End().IsConnected()) {
    return;
  }
  // FIXME: If the node is hidden, we should still be able to insert text.
  // For now, we return to avoid a crash.
  // https://bugs.webkit.org/show_bug.cgi?id=40342
  Position position = selection.VisibleStart().GetPosition();
  if (position.IsNull()) {
    return;
  }

  position =
      PositionOutsideTabSpan(PositionAvoidingSpecialElementBoundary(position));

  Node* node_to_insert =
      ShouldUseBreakElement(position)
          ? static_cast<Node*>(CreateHTMLElement(GetDocument(), u"br"))
          : Text::Create(GetDocument(), u"\n");
  const auto clone = [&]() -> Node& {
    return *node_to_insert->Clone(GetDocument(), /*deep=*/false);
  };
  const auto set_caret = [&](const Position& caret) {
    SetEndingSelection(
        SelectionForUndoStep(SelectionInDomTree::Collapsed(caret)));
  };
  GetDocument().UpdateStyleAndLayout();

  // FIXME: Need to merge text nodes when inserting just after or before text.

  const PositionWithAffinity caret = CreateVisiblePosition(position);
  if (IsEndOfParagraph(caret.GetPosition()) &&
      !LineBreakExistsAtVisiblePosition(caret)) {
    const Node& anchor = *position.AnchorNode();
    const bool need_extra_line_break = !IsHTMLElementNamed(anchor, u"hr") &&
                                       !IsHTMLElementNamed(anchor, u"table");
    InsertNodeAt(*node_to_insert, position, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    if (need_extra_line_break) {
      Node* extra_node = nullptr;
      if (const TextControlElement* const text_control =
              EnclosingTextControl(node_to_insert)) {
        extra_node = text_control->CreatePlaceholderBreakElement();
        // The placeholder BR should be the last child.  There might be
        // empty Text nodes at `position`.
        AppendNode(*extra_node, *node_to_insert->ParentNode(), editing_state);
      } else {
        extra_node = &clone();
        InsertNodeAfter(*extra_node, *node_to_insert, editing_state);
      }
      if (editing_state.IsAborted()) {
        return;
      }
      node_to_insert = extra_node;
    }
    set_caret(Position::BeforeNode(*node_to_insert));
  } else if (position.ComputeEditingOffset() <=
             CaretMinOffset(*position.AnchorNode())) {
    InsertNodeAt(*node_to_insert, position, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    GetDocument().UpdateStyleAndLayout();

    // Insert an extra br or '\n' if the just inserted one collapsed.
    if (!IsStartOfParagraph(
            CreateVisiblePosition(Position::BeforeNode(*node_to_insert))
                .GetPosition())) {
      InsertNodeBefore(clone(), *node_to_insert, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
    set_caret(Position::InParentAfterNode(*node_to_insert));
    // If we're inserting after all of the rendered text in a text node, or into
    // a non-text node, a simple insertion is sufficient.
  } else if (!position.AnchorNode()->IsTextNode() ||
             position.ComputeOffsetInContainerNode() >=
                 EditingStrategy::CaretMaxOffset(*position.AnchorNode())) {
    InsertNodeAt(*node_to_insert, position, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    set_caret(Position::InParentAfterNode(*node_to_insert));
  } else {
    // Split a text node
    Text& text_node = static_cast<Text&>(*position.AnchorNode());
    SplitTextNode(text_node, position.ComputeOffsetInContainerNode());
    InsertNodeBefore(*node_to_insert, text_node, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    Position ending_position = Position::FirstPositionInNode(text_node);

    // Handle whitespace that occurs after the split
    GetDocument().UpdateStyleAndLayout();
    if (!IsRenderedCharacter(ending_position)) {
      const Position position_before_text_node =
          Position::InParentBeforeNode(text_node);
      // Clear out all whitespace and insert one non-breaking space
      DeleteInsignificantTextDownstream(ending_position);
      // Deleting insignificant whitespace will remove textNode if it contains
      // nothing but insignificant whitespace.
      if (text_node.IsConnected()) {
        InsertTextIntoNode(text_node, 0, kNoBreakSpace);
      } else {
        Text& nbsp_node = *Text::Create(GetDocument(), kNoBreakSpace);
        InsertNodeAt(nbsp_node, position_before_text_node, editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
        ending_position = Position::FirstPositionInNode(nbsp_node);
      }
    }
    set_caret(ending_position);
  }

  RebalanceWhitespace();
}

}  // namespace mitto
