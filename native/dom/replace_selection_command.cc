// Copyright (C) 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2008, 2009, 2010, 2011 Google Inc. All rights reserved.
// Copyright (C) 2011 Igalia S.L.
// Copyright (C) 2011 Motorola Mobility. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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

#include "mitto/dom/replace_selection_command.h"

#include <stddef.h>
#include <stdint.h>

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/break_blockquote_command.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_fragment.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_style.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_br_element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/insert_paragraph_separator_command.h"
#include "mitto/dom/list_item_ordinal.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/replacement_fragment.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/smart_replace.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "third_party/icu/source/common/unicode/utf16.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {
namespace {

constexpr char16_t kNoBreakSpace = 0x00A0;

Text* AsText(Node* node) {
  return node && node->IsTextNode() ? static_cast<Text*>(node) : nullptr;
}

Element* AsElement(Node* node) {
  return node && node->IsElementNode() ? static_cast<Element*>(node) : nullptr;
}

Element* EnclosingBlockOf(const Node& node) {
  return const_cast<Element*>(
      EnclosingBlock(Position::FirstPositionInOrBeforeNode(node)));
}

// CharacterAfter(), of a whole character.
UChar32 CodePointAfter(const PositionWithAffinity& position) {
  const Position forward = MostForwardCaretPosition(position.GetPosition());
  if (forward.IsNull() || !forward.IsOffsetInAnchor() ||
      !forward.AnchorNode()->IsTextNode()) {
    return 0;
  }
  const std::u16string& data =
      static_cast<const Text&>(*forward.AnchorNode()).Data();
  const size_t offset = forward.OffsetInContainerNode();
  if (offset >= data.size()) {
    return 0;
  }
  UChar32 character = 0;
  U16_GET(data, 0, offset, data.size(), character);
  return character;
}

bool IsExemptFromSpace(UChar32 character, bool is_previous_character) {
  return IsCharacterSmartReplaceExempt(
      character == u'\u00A0' ? u' ' : character, is_previous_character);
}

// What shows as a space at an end of the text in `node`.
std::u16string SpaceBeside(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return !layout_object || layout_object->Style().ShouldCollapseWhiteSpaces()
             ? u"\u00A0"
             : u" ";
}

SelectionForUndoStep Caret(const Position& position) {
  return SelectionForUndoStep(SelectionInDomTree::Collapsed(position));
}

Position PositionBeforeOf(const PositionWithAffinity& position) {
  return PreviousPositionOf(position.GetPosition(),
                            EditingBoundaryCrossingRule::kCanCross)
      .GetPosition();
}

bool IsHeading(const Node& node) {
  return std::ranges::any_of(
      std::to_array<std::u16string_view>(
          {u"h1", u"h2", u"h3", u"h4", u"h5", u"h6"}),
      [&](std::u16string_view name) { return IsHTMLElementNamed(node, name); });
}

Position PositionAvoidingPrecedingNodes(Position position) {
  // If we're already on a break, it's probably a placeholder and we shouldn't
  // change our position.
  if (EditingIgnoresContent(*position.AnchorNode())) {
    return position;
  }

  // We also stop when changing block flow elements because even though the
  // visual position is the same.  E.g.,
  //   <div>foo^</div>^
  // The two positions above are the same visual position, but we want to stay
  // in the same block.
  const Element* const enclosing_block =
      EnclosingBlockOf(*position.ComputeContainerNode());
  for (Position next = position; next.ComputeContainerNode() != enclosing_block;
       position = next) {
    if (LineBreakExistsAtPosition(position)) {
      break;
    }

    const Node& container = *position.ComputeContainerNode();
    if (container.ParentNode() && !container.ParentNode()->IsShadowRoot()) {
      next = Position::InParentAfterNode(container);
    }

    if (next == position ||
        EnclosingBlockOf(*next.ComputeContainerNode()) != enclosing_block ||
        CreateVisiblePosition(position).GetPosition() !=
            CreateVisiblePosition(next).GetPosition()) {
      break;
    }
  }
  return position;
}

// The outermost element around `insertion_position` that is there only to style
// what is in it, up to its block, or null.
Element* ElementToSplitToAvoidPastingIntoInlineElementsWithStyle(
    const Position& insertion_position) {
  Node* const container = insertion_position.ComputeContainerNode();
  const Element* const containing_block = EnclosingBlockOf(*container);
  const Node* const root = HighestEditableRoot(insertion_position);
  Element* highest = nullptr;
  for (Node* node = container; node && node != containing_block;
       node = node->ParentNode()) {
    if (root && !IsEditable(*node)) {
      continue;
    }
    Element* const element = AsElement(node);
    // We don't want to skip over any block elements.
    if (element && !IsEnclosingBlock(*node) && element->IsHTMLElement() &&
        IsStyledSpanOrHtmlEquivalent(*element)) {
      highest = element;
    }
    if (node == root) {
      break;
    }
  }
  return highest;
}

// IsPlainTextMarkup(): whether it is one of the divs that hold text of a mail.
bool IsPlainTextMarkup(const Node& node) {
  if (!IsHTMLElementNamed(node, u"div") ||
      !static_cast<const Element&>(node).HasAttributes()) {
    return false;
  }
  const Node* const first = node.FirstChild();
  const Node* const last = node.LastChild();
  if (first && first == last) {
    return first->IsTextNode() || first->HasChildren();
  }
  return first && first->NextSibling() == last && last->IsTextNode() &&
         first->FirstChild() && first->FirstChild()->IsTextNode() &&
         IsTabSpanElement(*first);
}

bool HasVisibleText(const Text& text) {
  const LayoutText* const layout_text =
      static_cast<const LayoutText*>(text.GetLayoutObject());
  return layout_text && layout_text->HasNonCollapsedText();
}

bool HasIncompleteSurrogate(const std::u16string& text) {
  return !text.empty() &&
         (U16_IS_TRAIL(text.front()) || U16_IS_LEAD(text.back()));
}

// The character that shows before the one at `offset`, or 0.
char16_t PreviousCharacterForOffset(const Text& text, uint32_t offset) {
  if (offset) {
    return text.Data()[offset - 1];
  }
  // CharacterBefore().
  const Position position(&text, 0u);
  const PositionWithAffinity previous =
      PreviousPositionOf(CreateVisiblePosition(position).GetPosition(),
                         EditingBoundaryCrossingRule::kCanCross);
  return previous.IsNull() ? 0 : CharacterAfter(previous);
}

char16_t NextCharacterForOffset(const Text& text, uint32_t offset) {
  return offset < text.Length()
             ? text.Data()[offset]
             : CharacterAfter(CreateVisiblePosition(Position(&text, offset)));
}

bool IsBlockFlowElement(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return node.IsElementNode() && layout_object &&
         layout_object->IsLayoutBlockFlow();
}

// EnclosingInline(): the outermost node of the inline content that `node` is
// in.
Node& OutermostInline(Node& node) {
  Node* outermost = &node;
  while (Node* const parent = outermost->ParentNode()) {
    if (IsBlockFlowElement(*parent) || IsHTMLElementNamed(*parent, u"body")) {
      return *outermost;
    }
    // Stop if any previous sibling is a block.
    for (const Node* sibling = outermost->PreviousSibling(); sibling;
         sibling = sibling->PreviousSibling()) {
      if (IsBlockFlowElement(*sibling)) {
        return *outermost;
      }
    }
    outermost = parent;
  }
  return *outermost;
}

bool HasMatchingQuoteLevel(const Position& existing, const Position& inserted) {
  return EnclosingNodeOfType(inserted, IsMailHtmlBlockquoteElement,
                             EditingBoundaryCrossingRule::kCanCross) &&
         NumEnclosingMailBlockquotes(existing) ==
             NumEnclosingMailBlockquotes(inserted);
}

// Whether the paragraphs of two places may become one.
bool ShouldMerge(const PositionWithAffinity& source,
                 const PositionWithAffinity& destination) {
  if (source.IsNull() || destination.IsNull()) {
    return false;
  }
  Node& source_node = *source.GetPosition().AnchorNode();
  Node& destination_node = *destination.GetPosition().AnchorNode();
  Element* const source_block = EnclosingBlockOf(source_node);
  const Element* const destination_block = EnclosingBlockOf(destination_node);
  return source_block &&
         (!IsHTMLElementNamed(*source_block, u"blockquote") ||
          IsMailHtmlBlockquoteElement(*source_block)) &&
         EnclosingListChild(source_block) ==
             EnclosingListChild(&destination_node) &&
         EnclosingNodeOfType(source.GetPosition(), &IsTableCell) ==
             EnclosingNodeOfType(destination.GetPosition(), &IsTableCell) &&
         (!IsHeading(*source_block) ||
          (destination_block &&
           source_block->TagName() == destination_block->TagName())) &&
         // Don't merge to or from a position before or after a block because it
         // would be a no-op and cause infinite recursion.
         !IsEnclosingBlock(source_node) && !IsEnclosingBlock(destination_node);
}

}  // namespace

void ReplaceSelectionCommand::InsertedNodes::RespondToNodeInsertion(
    Node& node) {
  if (!first_node_inserted_) {
    first_node_inserted_ = &node;
  }
  last_node_inserted_ = &node;
}

void ReplaceSelectionCommand::InsertedNodes::WillRemoveNode(Node& node) {
  if (first_node_inserted_ == &node && last_node_inserted_ == &node) {
    first_node_inserted_ = nullptr;
    last_node_inserted_ = nullptr;
  } else if (first_node_inserted_ == &node) {
    first_node_inserted_ = NodeTraversal::NextSkippingChildren(node);
  } else if (last_node_inserted_ == &node) {
    // NodeTraversal::PreviousAbsoluteSibling().
    Node* ancestor = &node;
    while (ancestor && !ancestor->PreviousSibling()) {
      ancestor = ancestor->ParentNode();
    }
    last_node_inserted_ = ancestor ? ancestor->PreviousSibling() : nullptr;
  }
  if (ref_node_ && node.IsInclusiveAncestorOf(*ref_node_)) {
    ref_node_ = NodeTraversal::NextSkippingChildren(node);
  }
}

Node* ReplaceSelectionCommand::InsertedNodes::LastLeafInserted() const {
  Node* node = last_node_inserted_;
  while (node && node->LastChild()) {
    node = node->LastChild();
  }
  return node;
}

Node* ReplaceSelectionCommand::InsertedNodes::PastLastLeaf() const {
  Node* const last = LastLeafInserted();
  return last ? NodeTraversal::Next(*last) : nullptr;
}

ReplaceSelectionCommand::ReplaceSelectionCommand(Document& document,
                                                 DocumentFragment& fragment,
                                                 const Options& options,
                                                 InputEvent::Kind input_type,
                                                 DataTransfer* data_transfer)
    : CompositeEditCommand(document),
      document_fragment_(&fragment),
      data_transfer_(data_transfer),
      input_type_(input_type),
      match_style_(options.match_style),
      prevent_nesting_(options.prevent_nesting),
      moving_paragraph_(options.moving_paragraph),
      select_replacement_(options.select_replacement),
      smart_replace_(options.smart_replace) {}

ReplaceSelectionCommand::~ReplaceSelectionCommand() = default;

void ReplaceSelectionCommand::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_fragment_);
  visitor->Trace(data_transfer_);
  visitor->Trace(start_of_inserted_content_);
  visitor->Trace(end_of_inserted_content_);
  visitor->Trace(start_of_inserted_range_);
  visitor->Trace(end_of_inserted_range_);
  CompositeEditCommand::Trace(visitor);
}

InputEvent::Kind ReplaceSelectionCommand::GetInputType() const {
  return input_type_;
}

std::optional<std::u16string> ReplaceSelectionCommand::TextDataForInputEvent()
    const {
  // As per spec https://www.w3.org/TR/input-events-1/#overview
  // input event data should be set for certain input types.
  return input_type_ == InputEvent::Kind::kInsertFromPaste ||
                 input_type_ == InputEvent::Kind::kInsertFromDrop ||
                 input_type_ == InputEvent::Kind::kInsertReplacementText
             ? input_event_data_
             : std::nullopt;
}

DataTransfer* ReplaceSelectionCommand::DataTransferForInputEvent() const {
  return data_transfer_.Get();
}

bool ReplaceSelectionCommand::PerformTrivialReplace(
    const ReplacementFragment& fragment,
    EditingState& editing_state) {
  // Save the text to set event data for input events.
  input_event_data_ = fragment.TrivialReplacementText();

  // A moved text has an element with its style around it in Blink.
  if (moving_paragraph_ || smart_replace_ ||
      !fragment.IsTrivialTextOnlyFragment() ||
      fragment.HasInterchangeNewlineAtStart() ||
      fragment.HasInterchangeNewlineAtEnd()) {
    return false;
  }

  // e.g. when "bar" is inserted after "foo" in <div><u>foo</u></div>, "bar"
  // should not be underlined.
  if (ElementToSplitToAvoidPastingIntoInlineElementsWithStyle(
          EndingVisibleSelection().Start())) {
    return false;
  }

  GetDocument().UpdateStyleAndLayout();

  Node* const node_after_insertion_position =
      MostForwardCaretPosition(
          EndingSelection().AsSelection().ComputeEndPosition())
          .AnchorNode();
  // Our fragment creation code handles tabs, spaces, and newlines, so we don't
  // have to worry about those here.
  const Position start = EndingVisibleSelection().Start();
  const Position end = ReplaceSelectedTextInNode(
      static_cast<const Text*>(fragment.FirstChild())->Data());
  if (end.IsNull()) {
    return false;
  }

  GetDocument().UpdateStyleAndLayout();

  if (node_after_insertion_position &&
      node_after_insertion_position->ParentNode() &&
      IsHTMLElementNamed(*node_after_insertion_position, u"br") &&
      ShouldRemoveEndBR(
          static_cast<const Element&>(*node_after_insertion_position),
          CreateVisiblePosition(
              Position::BeforeNode(*node_after_insertion_position))
              .GetPosition())) {
    RemoveNodeAndPruneAncestors(*node_after_insertion_position, editing_state);
    if (editing_state.IsAborted()) {
      return false;
    }
  }

  start_of_inserted_range_ = StoredPosition(start);
  end_of_inserted_range_ = StoredPosition(end);
  if (ShouldNormalizeNbspInInsertedContent()) {
    NormalizeNbspInInsertedContent();
  }
  SetEndingSelection(select_replacement_
                         ? SelectionForUndoStep(SelectionInDomTree{start, end})
                         : Caret(end));
  return true;
}

void ReplaceSelectionCommand::InsertParagraphSeparator(
    EditingState& editing_state,
    bool use_default_paragraph_element) {
  ApplyCommandToComposite(
      *bindings::MakeGarbageCollected<InsertParagraphSeparatorCommand>(
          GetDocument(), use_default_paragraph_element),
      editing_state);
}

void ReplaceSelectionCommand::InsertParagraphSeparatorIfNeeds(
    const VisibleSelection& selection,
    const ReplacementFragment& fragment,
    EditingState& editing_state) {
  const PositionWithAffinity visible_start = selection.VisibleStart();
  const PositionWithAffinity visible_end = selection.VisibleEnd();
  const Position start = visible_start.GetPosition();
  const Position end = visible_end.GetPosition();

  const Element* const enclosing_block_of_visible_start =
      EnclosingBlockOf(*start.AnchorNode());
  const bool start_is_inside_mail_blockquote =
      EnclosingNodeOfType(selection.Start(), IsMailHtmlBlockquoteElement,
                          EditingBoundaryCrossingRule::kCanCross);
  const bool selection_is_plain_text =
      !IsRichlyEditablePosition(selection.Anchor());

  if ((IsStartOfParagraph(start) && IsEndOfParagraph(end) &&
       !start_is_inside_mail_blockquote) ||
      enclosing_block_of_visible_start == selection.RootEditableElement() ||
      (enclosing_block_of_visible_start &&
       list_item_ordinal::IsListItem(*enclosing_block_of_visible_start)) ||
      selection_is_plain_text) {
    prevent_nesting_ = false;
  }

  if (selection.IsRange()) {
    // When the end of the selection being pasted into is at the end of a
    // paragraph, and that selection spans multiple blocks, not merging may
    // leave an empty line.
    // When the start of the selection being pasted into is at the start of a
    // block, not merging will leave hanging block(s).
    // Merge blocks if the start of the selection was in a Mail blockquote,
    // since we handle that case specially to prevent nesting.
    const bool merge_blocks_after_delete = start_is_inside_mail_blockquote ||
                                           IsEndOfParagraph(end) ||
                                           IsStartOfBlock(visible_start);
    // FIXME: We should only expand to include fully selected special elements
    // if we are copying a selection and pasting it on top of itself.
    if (!DeleteSelection(editing_state, {.merge_blocks_after_delete =
                                             merge_blocks_after_delete,
                                         .sanitize_markup = true})) {
      return;
    }
    if (fragment.HasInterchangeNewlineAtStart()) {
      const PositionWithAffinity start_after_delete =
          EndingVisibleSelection().VisibleStart();
      const PositionWithAffinity next = NextPositionOf(
          start_after_delete, EditingBoundaryCrossingRule::kCanCross);
      if (IsEndOfParagraph(start_after_delete.GetPosition()) &&
          !IsStartOfParagraph(start_after_delete.GetPosition()) &&
          next.IsNotNull()) {
        SetEndingSelection(Caret(next.GetPosition()));
      } else {
        InsertParagraphSeparator(editing_state);
      }
    }
    return;
  }

  DCHECK(selection.IsCaret());
  if (fragment.HasInterchangeNewlineAtStart()) {
    const PositionWithAffinity next = NextPositionOf(
        visible_start, EditingBoundaryCrossingRule::kCannotCross);
    if (IsEndOfParagraph(start) && !IsStartOfParagraph(start) &&
        next.IsNotNull()) {
      SetEndingSelection(Caret(next.GetPosition()));
    } else {
      InsertParagraphSeparator(editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
  }
  // We split the current paragraph in two to avoid nesting the blocks from
  // the fragment inside the current block.
  //
  // For example, paste
  //   <div>foo</div><div>bar</div><div>baz</div>
  // into
  //   <div>x^x</div>
  // where ^ is the caret.
  //
  // As long as the div styles are the same, visually you'd expect:
  //   <div>xbar</div><div>bar</div><div>bazx</div>
  // not
  //   <div>xbar<div>bar</div><div>bazx</div></div>
  // Don't do this if the selection started in a Mail blockquote.
  //
  // Skip the paragraph split for insertHTML commands whose fragment contains
  // only inline content, since splitting incorrectly pushes inline elements
  // outside their containing block. See https://crbug.com/41024699.
  const Position visible_start_position =
      EndingVisibleSelection().VisibleStart().GetPosition();
  if (prevent_nesting_ && !start_is_inside_mail_blockquote &&
      !IsEndOfParagraph(visible_start_position) &&
      !IsStartOfParagraph(visible_start_position) &&
      (fragment.HasBlockLevelContent() ||
       input_type_ == InputEvent::Kind::kInsertFromPaste ||
       input_type_ == InputEvent::Kind::kInsertFromDrop ||
       input_type_ == InputEvent::Kind::kInsertReplacementText)) {
    InsertParagraphSeparator(editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    SetEndingSelection(
        Caret(PositionBeforeOf(EndingVisibleSelection().VisibleStart())));
  }
}

void ReplaceSelectionCommand::DoApply(EditingState& editing_state) {
  const VisibleSelection selection = EndingVisibleSelection();
  if (selection.IsNone() || !EndingSelection().IsValidFor(GetDocument())) {
    editing_state.Abort();
    return;
  }

  const Element* const current_root = selection.RootEditableElement();
  if (!current_root) {
    return;
  }

  ReplacementFragment fragment(GetDocument(), *document_fragment_, selection);

  const bool trivial_replace_result =
      PerformTrivialReplace(fragment, editing_state);
  if (editing_state.IsAborted() || trivial_replace_result) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();

  const bool start_is_inside_mail_blockquote =
      EnclosingNodeOfType(selection.Start(), IsMailHtmlBlockquoteElement,
                          EditingBoundaryCrossingRule::kCanCross);
  const bool selection_is_plain_text =
      !IsRichlyEditablePosition(selection.Anchor());
  const bool selection_end_was_end_of_paragraph =
      IsEndOfParagraph(selection.VisibleEnd().GetPosition());
  const bool selection_start_was_start_of_paragraph =
      IsStartOfParagraph(selection.VisibleStart().GetPosition());
  InsertParagraphSeparatorIfNeeds(selection, fragment, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  Position insertion_position = EndingVisibleSelection().Start();
  if (insertion_position.IsNull()) {
    return;
  }

  // We don't want any of the pasted content to end up nested in a Mail
  // blockquote, so first break out of any surrounding Mail blockquotes. Unless
  // we're inserting in a table, in which case breaking the blockquote will
  // prevent the content from actually being inserted in the table.
  if (EnclosingNodeOfType(insertion_position, IsMailHtmlBlockquoteElement,
                          EditingBoundaryCrossingRule::kCanCross) &&
      prevent_nesting_ &&
      !EnclosingNodeOfType(insertion_position, &IsTableStructureNode)) {
    ApplyCommandToComposite(
        *bindings::MakeGarbageCollected<BreakBlockquoteCommand>(GetDocument()),
        editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    // This will leave a br between the split.
    Node* const br = EndingVisibleSelection().Start().AnchorNode();
    DCHECK(IsHTMLElementNamed(*br, u"br"));
    // Insert content between the two blockquotes, but remove the br (since it
    // was just a placeholder).
    insertion_position = Position::InParentBeforeNode(*br);
    RemoveNode(br, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }

  // Inserting content could cause whitespace to collapse, e.g. inserting
  // <div>foo</div> into hello^ world.
  PrepareWhitespaceAtPositionForSplit(insertion_position);

  GetDocument().UpdateStyleAndLayout();

  const Position placeholder =
      IsEditablePosition(insertion_position) &&
              IsRichlyEditablePosition(insertion_position)
          ? ComputePlaceholderToCollapseAt(insertion_position)
          : Position();

  // NOTE: This would be an incorrect usage of downstream() if downstream() were
  // changed to mean the last position after p that maps to the same visible
  // position as p (since in the case where a br is at the end of a block and
  // collapsed away, there are positions after the br which map to the same
  // visible position as [br, 0]).
  Node* const downstream_node =
      MostForwardCaretPosition(insertion_position).AnchorNode();
  // If the downstream node has been removed there's no point in continuing.
  if (!downstream_node) {
    return;
  }
  Element* end_br = IsHTMLElementNamed(*downstream_node, u"br")
                        ? static_cast<Element*>(downstream_node)
                        : nullptr;
  if (end_br && EnclosingTextControl(end_br) &&
      !TextControlElement::IsPlaceholderBreakElement(end_br)) {
    end_br = nullptr;
  }
  const Position original_position_before_end_br =
      end_br ? PositionBeforeOf(
                   CreateVisiblePosition(Position::BeforeNode(*end_br)))
             : Position();

  Element* enclosing_block_of_insertion_position =
      EnclosingBlockOf(*insertion_position.AnchorNode());

  // Adjust `enclosing_block_of_insertion_position` to prevent nesting.
  // If the start was in a Mail blockquote, we will have already handled
  // adjusting it above.
  if (prevent_nesting_ && enclosing_block_of_insertion_position &&
      enclosing_block_of_insertion_position != current_root &&
      !IsTableCell(*enclosing_block_of_insertion_position) &&
      !start_is_inside_mail_blockquote) {
    const PositionWithAffinity visible_insertion_position =
        CreateVisiblePosition(insertion_position);
    if (IsEndOfBlock(visible_insertion_position) &&
        !(IsStartOfBlock(visible_insertion_position) &&
          fragment.HasInterchangeNewlineAtEnd())) {
      insertion_position =
          Position::InParentAfterNode(*enclosing_block_of_insertion_position);
    } else if (IsStartOfBlock(visible_insertion_position)) {
      insertion_position =
          Position::InParentBeforeNode(*enclosing_block_of_insertion_position);
    }
  }

  // Paste at start or end of link goes outside of link.
  insertion_position =
      PositionAvoidingSpecialElementBoundary(insertion_position);

  GetDocument().UpdateStyleAndLayout();

  // We don't want the destination to end up inside nodes that weren't selected.
  // To avoid that, we move the position forward without changing the visible
  // position so we're still at the same visible location, but outside of
  // preceding tags.
  insertion_position = PositionAvoidingPrecedingNodes(insertion_position);

  // Paste into run of tabs splits the tab span.
  insertion_position = PositionOutsideTabSpan(insertion_position);

  // We're finished if there is nothing to add.
  if (!fragment.FirstChild()) {
    return;
  }

  // If we are not trying to match the destination style we prefer a position
  // that is outside inline elements that provide style.
  // This way we can produce a less verbose markup.
  // We can skip this optimization for fragments not wrapped in one of
  // our style spans and for positions inside list items
  // since InsertAsListItems() already does the right thing.
  if (!match_style_ &&
      !HighestEnclosingNodeOfType(insertion_position, &IsHtmlListElement)) {
    Text* const text = AsText(insertion_position.ComputeContainerNode());
    if (text && insertion_position.OffsetInContainerNode() &&
        !insertion_position.AtLastEditingPositionForNode()) {
      SplitTextNode(*text, insertion_position.OffsetInContainerNode());
      insertion_position = Position::FirstPositionInNode(*text);
    }

    if (Element* const element_to_split_to =
            ElementToSplitToAvoidPastingIntoInlineElementsWithStyle(
                insertion_position)) {
      Node* const end = element_to_split_to->ParentNode();
      if (insertion_position.ComputeContainerNode() != end) {
        Node* split_start = insertion_position.ComputeNodeAfterPosition();
        if (!split_start) {
          split_start = insertion_position.ComputeContainerNode();
        }
        Node& node_to_split_to = SplitTreeToNode(*split_start, *end);
        insertion_position =
            insertion_position.IsAfterChildren() ||
                    insertion_position.IsAfterAnchor()
                ? Position::InParentAfterNode(node_to_split_to)
                : Position::InParentBeforeNode(node_to_split_to);
      }
    }
  }

  // 1) Insert the content.
  // 2) Move the blocks of it out of what may not hold them.
  // 3) Do one of the following:
  //    a) expand the last br if the fragment ends with one and it collapsed, or
  //    b) handle an interchange newline at the end of the incoming fragment.
  // 4) Select the place after the replacement.

  const NodeVector nodes = fragment.TakeNodes();
  const bool plain_text_fragment =
      std::ranges::all_of(nodes, [](const cppgc::Persistent<Node>& node) {
        return IsPlainTextMarkup(*node);
      });

  InsertedNodes inserted_nodes;
  inserted_nodes.SetRefNode(nodes.front().Get());

  Element* const block_start =
      EnclosingBlockOf(*insertion_position.AnchorNode());
  Element* const list_element = AsElement(inserted_nodes.RefNode());
  if (list_element &&
      (IsHtmlListElement(*list_element) || IsListItemTag(*list_element) ||
       (list_element->FirstChild() &&
        IsHtmlListElement(*list_element->FirstChild()))) &&
      block_start && list_item_ordinal::IsListItem(*block_start) &&
      IsEditable(*block_start->ParentNode())) {
    inserted_nodes.SetRefNode(InsertAsListItems(*list_element, *block_start,
                                                insertion_position,
                                                inserted_nodes, editing_state));
    if (editing_state.IsAborted()) {
      return;
    }
    if (IsListItemTag(*block_start) && !block_start->FirstChild()) {
      RemoveNode(block_start, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
  } else {
    InsertNodeAt(*inserted_nodes.RefNode(), insertion_position, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    inserted_nodes.RespondToNodeInsertion(*inserted_nodes.RefNode());
  }

  // Synchronous events (bug 22634) may have already removed the inserted
  // content
  if (!inserted_nodes.RefNode()->IsConnected()) {
    return;
  }

  if (nodes.size() > 1) {
    const NodeVector rest(nodes.begin() + 1, nodes.end());
    InsertNodeListAfter(rest, *inserted_nodes.RefNode(), editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    inserted_nodes.RespondToNodeInsertion(*rest.front());
    inserted_nodes.RespondToNodeInsertion(*rest.back());
    inserted_nodes.SetRefNode(rest.back().Get());
  }

  if (IsRichlyEditablePosition(insertion_position)) {
    RemoveUnrenderedTextNodesAtEnds(inserted_nodes);
    if (!inserted_nodes.RefNode()) {
      editing_state.Abort();
      return;
    }
  }

  GetDocument().UpdateStyleAndLayout();

  // Synchronous events (bug 20161) may have already removed the inserted
  // content
  if (!inserted_nodes.FirstNodeInserted() ||
      !inserted_nodes.FirstNodeInserted()->IsConnected()) {
    return;
  }

  // Scripts specified in javascript protocol may remove
  // `enclosing_block_of_insertion_position` during insertion, e.g. <iframe
  // src="javascript:...">
  if (enclosing_block_of_insertion_position &&
      !enclosing_block_of_insertion_position->IsConnected()) {
    enclosing_block_of_insertion_position = nullptr;
  }

  const Position start_of_inserted_content =
      CreateVisiblePosition(Position::FirstPositionInOrBeforeNode(
                                *inserted_nodes.FirstNodeInserted()))
          .GetPosition();

  // We inserted before the `enclosing_block_of_insertion_position` to prevent
  // nesting, and the content before it wasn't in its own block and didn't have
  // a br after it, so the inserted content ended up in the same paragraph.
  if (start_of_inserted_content.IsNotNull() &&
      enclosing_block_of_insertion_position &&
      insertion_position.AnchorNode() ==
          enclosing_block_of_insertion_position->ParentNode() &&
      insertion_position.ComputeEditingOffset() <
          NodeTraversal::Index(*enclosing_block_of_insertion_position) &&
      !IsStartOfParagraph(start_of_inserted_content)) {
    InsertNodeAt(*HTMLBRElement::Create(GetDocument()),
                 start_of_inserted_content, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }

  GetDocument().UpdateStyleAndLayout();

  const ComputedStyle* const root_style = current_root->GetComputedStyle();
  const bool is_root_display_inline =
      root_style && root_style->IsDisplayInlineType();

  if (end_br &&
      (plain_text_fragment || is_root_display_inline ||
       (ShouldRemoveEndBR(*end_br, original_position_before_end_br) &&
        !(fragment.HasInterchangeNewlineAtEnd() && selection_is_plain_text)))) {
    Node* const parent = end_br->ParentNode();
    inserted_nodes.WillRemoveNode(*end_br);
    if (!inserted_nodes.RefNode()) {
      editing_state.Abort();
      return;
    }
    RemoveNode(end_br, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    if (Node* const node_to_remove =
            HighestNodeToRemoveInPruning(parent, /*exclude_node=*/nullptr)) {
      inserted_nodes.WillRemoveNode(*node_to_remove);
      if (!inserted_nodes.RefNode()) {
        editing_state.Abort();
        return;
      }
      RemoveNode(node_to_remove, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
  }

  MakeInsertedContentRoundTrippableWithHTMLTreeBuilder(inserted_nodes,
                                                       editing_state);
  if (editing_state.IsAborted()) {
    return;
  }
  RemoveNestedEditability(inserted_nodes);

  start_of_inserted_content_ =
      StoredPosition(inserted_nodes.FirstNodeInserted()
                         ? Position::FirstPositionInOrBeforeNode(
                               *inserted_nodes.FirstNodeInserted())
                         : Position());
  end_of_inserted_content_ =
      StoredPosition(inserted_nodes.LastLeafInserted()
                         ? Position::LastPositionInOrAfterNode(
                               *inserted_nodes.LastLeafInserted())
                         : Position());

  // Determine whether or not we should merge the end of inserted content with
  // what's after it before we do the start merge so that the start merge
  // doesn't effect our decision.
  const bool should_merge_end =
      ShouldMergeEnd(selection_end_was_end_of_paragraph);
  if (ShouldMergeStart(selection_start_was_start_of_paragraph,
                       fragment.HasInterchangeNewlineAtStart(),
                       start_is_inside_mail_blockquote)) {
    MergeStart(inserted_nodes, should_merge_end, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }

  Position last_position_to_select;
  if (fragment.HasInterchangeNewlineAtEnd()) {
    if (inserted_nodes.LastLeafInserted()) {
      last_position_to_select =
          InsertNewlineAtEnd(inserted_nodes, *current_root,
                             selection_end_was_end_of_paragraph, editing_state);
    }
  } else if (should_merge_end) {
    MergeEnd(editing_state);
  }
  if (editing_state.IsAborted()) {
    return;
  }

  if (ShouldPerformSmartReplace()) {
    AddSpacesForSmartReplace(editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }

  CompleteHtmlReplacement(last_position_to_select, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  // Remove the placeholder after the replacement is complete
  if (placeholder.IsNotNull() && placeholder.IsConnected()) {
    RemovePlaceholderAt(placeholder);
  }

  if (ShouldNormalizeNbspInInsertedContent()) {
    NormalizeNbspInInsertedContent();
  }
}

bool ReplaceSelectionCommand::ShouldMergeStart(
    bool selection_start_was_start_of_paragraph,
    bool fragment_has_interchange_newline_at_start,
    bool selection_start_was_inside_mail_blockquote) const {
  if (moving_paragraph_) {
    return false;
  }

  const Position start = PositionAtStartOfInsertedContent();
  if (start.IsNull()) {
    return false;
  }
  const PositionWithAffinity previous =
      PreviousPositionOf(start, EditingBoundaryCrossingRule::kCannotCross);
  if (previous.IsNull() || !IsStartOfParagraph(start)) {
    return false;
  }

  // When we have matching quote levels, its ok to merge more frequently.
  // For a successful merge, we still need to make sure that the inserted
  // content starts with the beginning of a paragraph. And we should only merge
  // here if the selection start was inside a mail blockquote. This prevents
  // against removing a blockquote from newly pasted quoted content that was
  // pasted into an unquoted position. If that unquoted position happens to be
  // right after another blockquote, we don't want to merge and risk stripping a
  // valid block (and newline) from the pasted content.
  if (selection_start_was_inside_mail_blockquote) {
    const Position end = PositionAtEndOfInsertedContent();
    if (end.IsNotNull() && HasMatchingQuoteLevel(previous.GetPosition(), end)) {
      return true;
    }
  }

  return !selection_start_was_start_of_paragraph &&
         !fragment_has_interchange_newline_at_start &&
         !IsHTMLElementNamed(*start.AnchorNode(), u"br") &&
         ShouldMerge(PositionWithAffinity(start), previous);
}

bool ReplaceSelectionCommand::ShouldMergeEnd(
    bool selection_end_was_end_of_paragraph) const {
  // One that a moved paragraph joined would move forever.
  if (moving_paragraph_ || selection_end_was_end_of_paragraph) {
    return false;
  }
  const Position end = PositionAtEndOfInsertedContent();
  if (end.IsNull()) {
    return false;
  }
  const PositionWithAffinity next = NextPositionOf(
      PositionWithAffinity(end), EditingBoundaryCrossingRule::kCannotCross);
  return next.IsNotNull() && IsEndOfParagraph(end) &&
         !IsHTMLElementNamed(*end.AnchorNode(), u"br") &&
         ShouldMerge(PositionWithAffinity(end), next);
}

void ReplaceSelectionCommand::MergeStart(const InsertedNodes& inserted_nodes,
                                         bool should_merge_end,
                                         EditingState& editing_state) {
  Position start_of_paragraph_to_move = PositionAtStartOfInsertedContent();
  Position destination =
      PositionBeforeOf(PositionWithAffinity(start_of_paragraph_to_move));
  if (destination.IsNull()) {
    return;
  }

  // We need to handle the case where we need to merge the end but our
  // destination node is inside an inline that is the last in the block.
  // We insert a placeholder before the newly inserted content to avoid being
  // merged into the inline.
  Node& destination_node = *destination.AnchorNode();
  Node& destination_inline = OutermostInline(destination_node);
  if (should_merge_end && &destination_node != &destination_inline &&
      destination_inline.NextSibling() && inserted_nodes.RefNode()) {
    InsertNodeBefore(*HTMLBRElement::Create(GetDocument()),
                     *inserted_nodes.RefNode(), editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }

  // Merging the the first paragraph of inserted content with the content that
  // came before the selection that was pasted into would also move content
  // after the selection that was pasted into if: only one paragraph was being
  // pasted, and it was not wrapped in a block, the selection that was pasted
  // into ended at the end of a block and the next paragraph didn't start at the
  // start of a block.
  // Insert a line break just after the inserted content to separate it from
  // what comes after and prevent that from happening.
  const Position end_of_inserted_content = PositionAtEndOfInsertedContent();
  if (end_of_inserted_content.IsNotNull() &&
      CreateVisiblePosition(StartOfParagraph(end_of_inserted_content))
              .GetPosition() == start_of_paragraph_to_move) {
    InsertNodeAt(*HTMLBRElement::Create(GetDocument()), end_of_inserted_content,
                 editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }
  // Synchronous events (bug 22634) triggered by inserting the <br> might have
  // removed the content we're about to move
  if (!start_of_paragraph_to_move.IsConnected() || !destination.IsConnected()) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  start_of_paragraph_to_move =
      CreateVisiblePosition(start_of_paragraph_to_move).GetPosition();
  destination = CreateVisiblePosition(destination).GetPosition();
  if (start_of_paragraph_to_move.IsNull() || destination.IsNull()) {
    return;
  }

  MoveParagraph(
      start_of_paragraph_to_move,
      CreateVisiblePosition(EndOfParagraph(start_of_paragraph_to_move))
          .GetPosition(),
      destination, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  const VisibleSelection moved = EndingVisibleSelection();
  if (moved.IsNone()) {
    return;
  }
  start_of_inserted_content_ = StoredPosition(
      MostForwardCaretPosition(moved.VisibleStart().GetPosition()));
  if (!end_of_inserted_content_.ToPosition().IsConnected()) {
    end_of_inserted_content_ = StoredPosition(
        MostBackwardCaretPosition(moved.VisibleEnd().GetPosition()));
  }
}

void ReplaceSelectionCommand::MergeEnd(EditingState& editing_state) {
  const Position start_of_inserted_content = PositionAtStartOfInsertedContent();
  const Position end_of_inserted_content = PositionAtEndOfInsertedContent();
  if (start_of_inserted_content.IsNull() || end_of_inserted_content.IsNull()) {
    return;
  }

  // Merging two paragraphs will destroy the moved one's block styles.  Always
  // move the end of inserted forward to preserve the block style of the
  // paragraph already in the document, unless the paragraph to move would
  // include the what was the start of the selection that was pasted into, so
  // that we preserve that paragraph's block styles.
  const Position start_of_last_paragraph =
      CreateVisiblePosition(StartOfParagraph(end_of_inserted_content))
          .GetPosition();
  // InSameParagraph().
  const bool is_one_paragraph =
      CreateVisiblePosition(StartOfParagraph(start_of_inserted_content))
          .GetPosition() == start_of_last_paragraph;
  const bool merge_forward =
      !is_one_paragraph || IsStartOfParagraph(start_of_inserted_content);

  const Position next =
      NextPositionOf(PositionWithAffinity(end_of_inserted_content),
                     EditingBoundaryCrossingRule::kCanCross)
          .GetPosition();
  Position destination = merge_forward ? next : end_of_inserted_content;
  Position start_of_paragraph_to_move =
      merge_forward ? start_of_last_paragraph : next;
  if (destination.IsNull() || start_of_paragraph_to_move.IsNull()) {
    return;
  }

  // Merging forward could result in deleting the destination anchor node.
  // To avoid this, we add a placeholder node before the start of the paragraph.
  if (CreateVisiblePosition(EndOfParagraph(start_of_paragraph_to_move))
          .GetPosition() == destination) {
    Element& placeholder = *HTMLBRElement::Create(GetDocument());
    InsertNodeBefore(placeholder, *start_of_paragraph_to_move.AnchorNode(),
                     editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    GetDocument().UpdateStyleAndLayout();

    destination =
        CreateVisiblePosition(Position::BeforeNode(placeholder)).GetPosition();
    start_of_paragraph_to_move =
        CreateVisiblePosition(start_of_paragraph_to_move).GetPosition();
    if (destination.IsNull() || start_of_paragraph_to_move.IsNull()) {
      return;
    }
  }
  MoveParagraph(start_of_paragraph_to_move,
                CreateVisiblePosition(
                    EndOfParagraph(start_of_paragraph_to_move,
                                   EditingBoundaryCrossingRule::kCanSkipOver))
                    .GetPosition(),
                destination, editing_state);
  if (editing_state.IsAborted()) {
    return;
  }

  // Merging forward will remove `end_of_inserted_content_` from the document.
  if (!merge_forward) {
    return;
  }
  GetDocument().UpdateStyleAndLayout();
  const VisibleSelection moved = EndingVisibleSelection();
  if (!start_of_inserted_content_.ToPosition().IsConnected()) {
    start_of_inserted_content_ =
        StoredPosition(moved.VisibleStart().GetPosition());
  }
  end_of_inserted_content_ = StoredPosition(moved.VisibleEnd().GetPosition());
  // If we merged text nodes, `end_of_inserted_content_` could be null. If this
  // is the case, we use `start_of_inserted_content_`.
  if (end_of_inserted_content_.ToPosition().IsNull()) {
    end_of_inserted_content_ = start_of_inserted_content_;
  }
}

Position ReplaceSelectionCommand::InsertNewlineAtEnd(
    const InsertedNodes& inserted_nodes,
    const Element& current_root,
    bool selection_end_was_end_of_paragraph,
    EditingState& editing_state) {
  const Position end_of_inserted_content = PositionAtEndOfInsertedContent();
  if (end_of_inserted_content.IsNull()) {
    return Position();
  }
  const PositionWithAffinity next =
      NextPositionOf(PositionWithAffinity(end_of_inserted_content),
                     EditingBoundaryCrossingRule::kCannotCross);

  if (!selection_end_was_end_of_paragraph &&
      IsEndOfParagraph(end_of_inserted_content) && next.IsNotNull()) {
    // Select up to the beginning of the next paragraph.
    return MostForwardCaretPosition(next.GetPosition());
  }
  Node& last_leaf = *inserted_nodes.LastLeafInserted();
  if (const TextControlElement* const text_control =
          EnclosingTextControl(&current_root)) {
    if (!last_leaf.NextSibling()) {
      InsertNodeAfter(*text_control->CreatePlaceholderBreakElement(), last_leaf,
                      editing_state);
      if (editing_state.IsAborted()) {
        return Position();
      }
    }
    SetEndingSelection(Caret(Position::AfterNode(last_leaf)));
    // Select up to the paragraph separator that was added.
    return EndingVisibleSelection().VisibleStart().GetPosition();
  }
  if (IsStartOfParagraph(end_of_inserted_content)) {
    return Position();
  }

  SetEndingSelection(Caret(end_of_inserted_content));
  Element* const enclosing_block =
      EnclosingBlockOf(*end_of_inserted_content.AnchorNode());
  if (enclosing_block && list_item_ordinal::IsListItem(*enclosing_block)) {
    Element* const new_list_item = CreateHTMLElement(GetDocument(), u"li");
    InsertNodeAfter(*new_list_item, *enclosing_block, editing_state);
    if (editing_state.IsAborted()) {
      return Position();
    }
    SetEndingSelection(Caret(Position::FirstPositionInNode(*new_list_item)));
  } else {
    // Use a default paragraph element (a plain div) for the empty paragraph,
    // using the last paragraph block's style seems to annoy users.
    InsertParagraphSeparator(editing_state,
                             /*use_default_paragraph_element=*/true);
    if (editing_state.IsAborted()) {
      return Position();
    }
  }

  // Select up to the paragraph separator that was added.
  const Position last_position_to_select =
      EndingVisibleSelection().VisibleStart().GetPosition();
  if (Node* node = last_position_to_select.AnchorNode()) {
    // UpdateNodesInserted().
    while (node->LastChild()) {
      node = node->LastChild();
    }
    end_of_inserted_content_ =
        StoredPosition(Position::LastPositionInOrAfterNode(*node));
  }
  return last_position_to_select;
}

bool ReplaceSelectionCommand::ShouldRemoveEndBR(
    const Element& end_br,
    const Position& original_position) const {
  if (!end_br.IsConnected()) {
    return false;
  }

  const PositionWithAffinity visible_position =
      CreateVisiblePosition(Position::BeforeNode(end_br));

  // Don't remove the br if nothing was inserted.
  if (PositionBeforeOf(visible_position) == original_position) {
    return false;
  }

  // Remove the br if it is collapsed away and so is unnecessary.
  const Position position = visible_position.GetPosition();
  if (!GetDocument().InNoQuirksMode() && IsEndOfBlock(visible_position) &&
      !IsStartOfParagraph(position)) {
    return true;
  }

  // A br that was originally holding a line open should be displaced by
  // inserted content or turned into a line break.
  // A br that was originally acting as a line break should still be acting as a
  // line break, not as a placeholder.
  return IsStartOfParagraph(position) && IsEndOfParagraph(position);
}

void ReplaceSelectionCommand::
    MakeInsertedContentRoundTrippableWithHTMLTreeBuilder(
        const InsertedNodes& inserted_nodes,
        EditingState& editing_state) {
  const Node* const past_end_node = inserted_nodes.PastLastLeaf();
  Node* next = nullptr;
  for (Node* node = inserted_nodes.FirstNodeInserted();
       node && node != past_end_node; node = next) {
    next = NodeTraversal::Next(*node);

    // MoveElementOutOfAncestor() in a previous iteration might have failed,
    // and `node` might have been detached from the document tree.
    Element* const element = AsElement(node);
    if (!element || !element->IsHTMLElement() || !node->IsConnected()) {
      continue;
    }

    if (IsProhibitedParagraphChild(*element)) {
      if (Element* const paragraph_element = EnclosingHTMLElementWithTag(
              Position::InParentBeforeNode(*element), u"p")) {
        MoveElementOutOfAncestor(*element, *paragraph_element, editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
      }
    }

    if (IsHeading(*element)) {
      if (Node* const header_element = HighestEnclosingNodeOfType(
              Position::InParentBeforeNode(*element), &IsHeading)) {
        MoveElementOutOfAncestor(
            *element, static_cast<Element&>(*header_element), editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
      }
    }
  }
}

void ReplaceSelectionCommand::MoveElementOutOfAncestor(
    Element& element,
    Element& ancestor,
    EditingState& editing_state) {
  Node* const parent = ancestor.ParentNode();
  if (!parent || !IsEditable(*parent)) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  const Position position_at_end_of_node =
      CreateVisiblePosition(Position::LastPositionInOrAfterNode(element))
          .GetPosition();
  const Position last_position_in_paragraph =
      CreateVisiblePosition(Position::LastPositionInNode(ancestor))
          .GetPosition();
  if (position_at_end_of_node == last_position_in_paragraph) {
    RemoveNode(&element, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    if (Node* const next = ancestor.NextSibling()) {
      InsertNodeBefore(element, *next, editing_state);
    } else {
      AppendNode(element, *parent, editing_state);
    }
  } else {
    Node& node_to_split_to = SplitTreeToNode(element, *parent);
    RemoveNode(&element, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    InsertNodeBefore(element, node_to_split_to, editing_state);
  }
  if (editing_state.IsAborted()) {
    return;
  }
  if (!ancestor.HasChildren()) {
    RemoveNode(&ancestor, editing_state);
  }
}

void ReplaceSelectionCommand::RemoveNestedEditability(
    const InsertedNodes& inserted_nodes) {
  GetDocument().UpdateStyleAndLayout();
  const Node* const past_end_node = inserted_nodes.PastLastLeaf();
  for (Node* node = inserted_nodes.FirstNodeInserted();
       node && node != past_end_node; node = NodeTraversal::Next(*node)) {
    Element* const element = AsElement(node);
    if (element && element->HasAttribute(u"contenteditable") &&
        element->ParentNode() && IsRichlyEditable(*element->ParentNode()) &&
        IsRichlyEditable(*element)) {
      RemoveElementAttribute(*element, u"contenteditable");
    }
  }
}

void ReplaceSelectionCommand::RemoveUnrenderedTextNodesAtEnds(
    InsertedNodes& inserted_nodes) {
  // Removing a Text node won't dispatch synchronous events.
  const auto remove = [&](Text& text) {
    inserted_nodes.WillRemoveNode(text);
    EditingState editing_state;
    RemoveNode(&text, editing_state);
    DCHECK(!editing_state.IsAborted());
  };

  GetDocument().UpdateStyleAndLayout();
  Text* const last_leaf_inserted = AsText(inserted_nodes.LastLeafInserted());
  if (last_leaf_inserted && !HasVisibleText(*last_leaf_inserted)) {
    const Position position =
        Position::FirstPositionInOrBeforeNode(*last_leaf_inserted);
    if (!EnclosingHTMLElementWithTag(position, u"select") &&
        !EnclosingHTMLElementWithTag(position, u"script")) {
      remove(*last_leaf_inserted);
    }
  }

  // We don't have to make sure that the first one isn't inside a select or
  // script element, because it is a top level node in the fragment and the user
  // can't insert into those elements.
  if (Text* const first_node_inserted =
          AsText(inserted_nodes.FirstNodeInserted())) {
    GetDocument().UpdateStyleAndLayout();
    if (!HasVisibleText(*first_node_inserted)) {
      remove(*first_node_inserted);
    }
  }
}

bool ReplaceSelectionCommand::ShouldPerformSmartReplace() const {
  return smart_replace_ &&
         !IsInPasswordField(PositionAtStartOfInsertedContent());
}

void ReplaceSelectionCommand::AddSpacesForSmartReplace(
    EditingState& editing_state) {
  const PositionWithAffinity end_of_inserted_content(
      PositionAtEndOfInsertedContent());
  const Position end_upstream =
      MostBackwardCaretPosition(end_of_inserted_content.GetPosition());
  Node* end_node = end_upstream.ComputeNodeBeforePosition();
  uint32_t end_offset =
      end_node && end_node->IsTextNode()
          ? static_cast<uint32_t>(
                static_cast<const Text*>(end_node)->Data().size())
          : 0;
  if (end_upstream.IsOffsetInAnchor()) {
    end_node = end_upstream.ComputeContainerNode();
    end_offset = end_upstream.OffsetInContainerNode();
  }

  if (end_node && !IsEndOfParagraph(end_of_inserted_content.GetPosition()) &&
      !IsExemptFromSpace(CodePointAfter(end_of_inserted_content),
                         /*is_previous_character=*/false)) {
    if (end_node->IsTextNode()) {
      InsertTextIntoNode(static_cast<Text&>(*end_node), end_offset,
                         SpaceBeside(*end_node));
      const Position end = end_of_inserted_content_.ToPosition();
      if (end.ComputeContainerNode() == end_node) {
        end_of_inserted_content_ =
            StoredPosition(Position(end_node, end.OffsetInContainerNode() + 1));
      }
    } else {
      Text& node =
          *Text::CreateEditingText(GetDocument(), SpaceBeside(*end_node));
      InsertNodeAfter(node, *end_node, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
      end_of_inserted_content_ =
          StoredPosition(Position::LastPositionInOrAfterNode(node));
    }
  }

  const PositionWithAffinity start_of_inserted_content(
      PositionAtStartOfInsertedContent());
  const Position start_downstream =
      MostForwardCaretPosition(start_of_inserted_content.GetPosition());
  Node* start_node = start_downstream.ComputeNodeAfterPosition();
  uint32_t start_offset = 0;
  if (start_downstream.IsOffsetInAnchor()) {
    start_node = start_downstream.ComputeContainerNode();
    start_offset = start_downstream.OffsetInContainerNode();
  }

  if (!start_node ||
      IsStartOfParagraph(start_of_inserted_content.GetPosition()) ||
      IsExemptFromSpace(CodePointAfter(PreviousPositionOf(
                            start_of_inserted_content.GetPosition())),
                        /*is_previous_character=*/true)) {
    return;
  }
  if (start_node->IsTextNode()) {
    InsertTextIntoNode(static_cast<Text&>(*start_node), start_offset,
                       SpaceBeside(*start_node));
    const Position end = end_of_inserted_content_.ToPosition();
    if (end.ComputeContainerNode() == start_node &&
        end.OffsetInContainerNode()) {
      end_of_inserted_content_ =
          StoredPosition(Position(start_node, end.OffsetInContainerNode() + 1));
    }
  } else {
    Text& node =
        *Text::CreateEditingText(GetDocument(), SpaceBeside(*start_node));
    // The end of what went in stays where it is.
    InsertNodeBefore(node, *start_node, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    start_of_inserted_content_ =
        StoredPosition(Position::FirstPositionInNode(node));
  }
}

Position ReplaceSelectionCommand::PositionAtStartOfInsertedContent() const {
  GetDocument().UpdateStyleAndLayout();
  const Position start = start_of_inserted_content_.ToPosition();
  return start.IsConnected() ? CreateVisiblePosition(start).GetPosition()
                             : Position();
}

Position ReplaceSelectionCommand::PositionAtEndOfInsertedContent() const {
  GetDocument().UpdateStyleAndLayout();
  const Position end = end_of_inserted_content_.ToPosition();
  return end.IsConnected() ? CreateVisiblePosition(end).GetPosition()
                           : Position();
}

void ReplaceSelectionCommand::CompleteHtmlReplacement(
    const Position& last_position_to_select,
    EditingState& editing_state) {
  Position start = PositionAtStartOfInsertedContent();
  Position end = PositionAtEndOfInsertedContent();

  // Synchronous events may have deleted start or end
  if (start.IsNotNull() && end.IsNotNull()) {
    // FIXME (11475): Remove this and require that the creator of the fragment
    // to use nbsps.
    RebalanceWhitespaceAt(start);
    RebalanceWhitespaceAt(end);

    if (last_position_to_select.IsNotNull()) {
      end = last_position_to_select;
    }

    MergeTextNodesAroundPosition(start, end, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  } else if (last_position_to_select.IsNotNull()) {
    start = end = last_position_to_select;
  } else {
    return;
  }

  start_of_inserted_range_ = StoredPosition(start);
  end_of_inserted_range_ = StoredPosition(end);

  if (end.IsNull()) {
    SetEndingSelection(SelectionForUndoStep());
  } else if ((moving_paragraph_ || select_replacement_) && start.IsNotNull()) {
    SetEndingSelection(SelectionForUndoStep(SelectionInDomTree{start, end}));
  } else {
    SetEndingSelection(Caret(end));
  }
}

void ReplaceSelectionCommand::MergeTextNodesAroundPosition(
    Position& position,
    Position& position_only_to_be_updated,
    EditingState& editing_state) {
  const bool position_is_offset_in_anchor = position.IsOffsetInAnchor();
  const bool position_only_to_be_updated_is_offset_in_anchor =
      position_only_to_be_updated.IsOffsetInAnchor();
  Text* text = nullptr;
  if (Text* const container = AsText(position.ComputeContainerNode());
      position_is_offset_in_anchor && container) {
    text = container;
  } else if (Text* const before =
                 AsText(position.ComputeNodeBeforePosition())) {
    text = before;
  } else {
    text = AsText(position.ComputeNodeAfterPosition());
  }

  if (!text) {
    return;
  }

  // Merging Text nodes causes an additional layout. We'd like to skip it if the
  // editable text is huge.
  // TODO(tkent): 1024 was chosen by my intuition.  We need data.
  constexpr uint32_t kMergeSizeLimit = 1024;
  const bool has_incomplete_surrogate = HasIncompleteSurrogate(text->Data());
  if (!has_incomplete_surrogate && text->Length() > kMergeSizeLimit) {
    return;
  }
  if (Text* const previous = AsText(text->PreviousSibling());
      previous &&
      (has_incomplete_surrogate || previous->Length() <= kMergeSizeLimit)) {
    const uint32_t previous_length = previous->Length();
    InsertTextIntoNode(*text, 0, previous->Data());

    position =
        position_is_offset_in_anchor
            ? Position(position.ComputeContainerNode(),
                       previous_length + position.OffsetInContainerNode())
            : ComputePositionForNodeRemoval(position, *previous);

    if (!position_only_to_be_updated_is_offset_in_anchor) {
      position_only_to_be_updated =
          ComputePositionForNodeRemoval(position_only_to_be_updated, *previous);
    } else if (position_only_to_be_updated.ComputeContainerNode() == text) {
      position_only_to_be_updated = Position(
          text, previous_length +
                    position_only_to_be_updated.OffsetInContainerNode());
    } else if (position_only_to_be_updated.ComputeContainerNode() == previous) {
      position_only_to_be_updated =
          Position(text, position_only_to_be_updated.OffsetInContainerNode());
    }

    RemoveNode(previous, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
  }
  if (Text* const next = AsText(text->NextSibling());
      next && (has_incomplete_surrogate || next->Length() <= kMergeSizeLimit)) {
    const uint32_t original_length = text->Length();
    InsertTextIntoNode(*text, original_length, next->Data());

    if (!position_is_offset_in_anchor) {
      position = ComputePositionForNodeRemoval(position, *next);
    }

    position_only_to_be_updated =
        position_only_to_be_updated_is_offset_in_anchor &&
                position_only_to_be_updated.ComputeContainerNode() == next
            ? Position(text,
                       original_length +
                           position_only_to_be_updated.OffsetInContainerNode())
            : ComputePositionForNodeRemoval(position_only_to_be_updated, *next);

    RemoveNode(next, editing_state);
  }
}

bool ReplaceSelectionCommand::ShouldNormalizeNbspInInsertedContent() const {
  if (input_type_ != InputEvent::Kind::kInsertFromPaste &&
      input_type_ != InputEvent::Kind::kInsertFromDrop) {
    return false;
  }
  const Node* const node = EndingSelection().Anchor().AnchorNode();
  return node && IsRichlyEditable(*node);
}

void ReplaceSelectionCommand::NormalizeNbspInInsertedContent() {
  const Position range_start = start_of_inserted_range_.ToPosition();
  const Position range_end = end_of_inserted_range_.ToPosition();
  if (range_start.IsNull() || range_end.IsNull() ||
      !range_start.IsValidFor(GetDocument()) ||
      !range_end.IsValidFor(GetDocument()) ||
      !SelectionInDomTree{range_start, range_end}.IsAnchorFirst()) {
    return;
  }
  GetDocument().UpdateStyleAndLayout();

  std::vector<std::pair<cppgc::Persistent<Text>, std::u16string>> changes;
  const Node* const past_last = range_end.NodeAsRangePastLastNode();
  for (Node* node = range_start.NodeAsRangeFirstNode();
       node && node != past_last; node = NodeTraversal::Next(*node)) {
    Text* const text = AsText(node);
    const LayoutObject* const layout_object =
        text ? text->GetLayoutObject() : nullptr;
    if (!layout_object) {
      continue;
    }
    const ComputedStyle& style = layout_object->Style();
    if (style.ShouldPreserveWhiteSpaces() &&
        style.UsedUserModify() != EUserModify::kReadWritePlaintextOnly) {
      continue;
    }

    const uint32_t start_offset =
        range_start.AnchorNode() == text
            ? range_start.ComputeOffsetInContainerNode()
            : 0;
    const uint32_t end_offset = range_end.AnchorNode() == text
                                    ? range_end.ComputeOffsetInContainerNode()
                                    : text->Length();
    std::u16string data = text->Data();
    for (uint32_t i = start_offset; i < end_offset; ++i) {
      if (data[i] != kNoBreakSpace) {
        continue;
      }
      const char16_t previous = PreviousCharacterForOffset(*text, i);
      const char16_t next = NextCharacterForOffset(*text, i + 1);
      if (previous && !IsWhitespace(previous) && next && !IsWhitespace(next)) {
        data[i] = u' ';
      }
    }
    if (data != text->Data()) {
      changes.emplace_back(text, std::move(data));
    }
  }

  for (const auto& [text, data] : changes) {
    ReplaceTextInNode(*text, 0, text->Length(), data);
  }
}

// If the user is inserting a list into an existing list, instead of nesting the
// list, we put the list items into the existing list.
Node* ReplaceSelectionCommand::InsertAsListItems(
    Element& list_element,
    Element& insertion_block,
    const Position& insert_position,
    InsertedNodes& inserted_nodes,
    EditingState& editing_state) {
  NodeVector items;
  if (IsListItemTag(list_element)) {
    items.emplace_back(&list_element);
  } else {
    Node* list = &list_element;
    while (list->FirstChild() && list->FirstChild() == list->LastChild() &&
           IsHtmlListElement(*list->FirstChild())) {
      list = list->FirstChild();
    }
    while (Node* const item = list->FirstChild()) {
      items.emplace_back(item);
      list->ParserRemoveChild(*item);
    }
  }

  GetDocument().UpdateStyleAndLayout();
  const Position caret = CreateVisiblePosition(insert_position).GetPosition();
  const bool is_start = IsStartOfParagraph(caret);
  const bool is_end = IsEndOfParagraph(caret);
  const bool is_middle = !is_start && !is_end;
  Node* last_node = &insertion_block;

  // If we're in the middle of a list item, we should split it into two separate
  // list items and insert these nodes between them.
  if (is_middle) {
    Text* const text = AsText(insert_position.AnchorNode());
    if (text && insert_position.OffsetInContainerNode() > 0) {
      SplitTextNode(*text, insert_position.OffsetInContainerNode());
    }
    SplitTreeToNode(*insert_position.AnchorNode(), *last_node->ParentNode());
  }
  for (const cppgc::Persistent<Node>& item : items) {
    if (is_start || is_middle) {
      InsertNodeBefore(*item, *last_node, editing_state);
    } else {
      InsertNodeAfter(*item, *last_node, editing_state);
      last_node = item.Get();
    }
    if (editing_state.IsAborted()) {
      return nullptr;
    }
    inserted_nodes.RespondToNodeInsertion(*item);
  }
  if ((is_start || is_middle) && last_node->PreviousSibling()) {
    return last_node->PreviousSibling();
  }
  return last_node;
}

}  // namespace mitto
