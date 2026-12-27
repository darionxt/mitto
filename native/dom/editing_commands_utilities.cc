// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2005 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2005, 2006, 2007 Apple, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.cc
// Upstream: third_party/blink/renderer/core/editing/commands/delete_selection_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/edit_command.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units.cc

#include "mitto/dom/editing_commands_utilities.h"

#include <stdint.h>

#include <optional>
#include <string>

#include "base/check.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/dom/data_transfer.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/editor.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/input_type.h"
#include "mitto/dom/list_item_ordinal.h"
#include "mitto/dom/local_caret_rect.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/dom/range.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/caret_rect.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/style/computed_style.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

bool HasRenderedDescendant(const Node& node, const Node* excluded_node) {
  for (const Node* descendant = node.FirstChild(); descendant;) {
    if (descendant == excluded_node) {
      descendant = NodeTraversal::NextSkippingChildren(*descendant, &node);
      continue;
    }
    if (descendant->GetLayoutObject()) {
      return true;
    }
    descendant = NodeTraversal::Next(*descendant, &node);
  }
  return false;
}

// What Blink edits as a whole when all of it is selected.
bool IsSpecialElement(const Node& node) {
  if (!node.IsElementNode() ||
      !static_cast<const Element&>(node).IsHTMLElement()) {
    return false;
  }
  if (pseudo_class_state::IsLink(static_cast<const Element&>(node))) {
    return true;
  }
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return layout_object && (layout_object->Style().IsDisplayTable() ||
                           layout_object->IsFloating());
}

Element* FirstInSpecialElement(const Position& position) {
  const Element* const root =
      RootEditableElementOf(*position.ComputeContainerNode());
  for (Node* node = position.AnchorNode(); node; node = node->ParentNode()) {
    if (RootEditableElementOf(*node) != root) {
      return nullptr;
    }
    if (!IsSpecialElement(*node)) {
      continue;
    }
    const Position visible = CreateVisiblePosition(position).GetPosition();
    const PositionWithAffinity first_in_element =
        CreateVisiblePosition(Position::FirstPositionInOrBeforeNode(*node));
    if ((IsDisplayInsideTable(node) &&
         !list_item_ordinal::IsListItem(*visible.ComputeContainerNode()) &&
         visible == NextPositionOf(first_in_element).GetPosition()) ||
        visible == first_in_element.GetPosition()) {
      return static_cast<Element*>(node);
    }
  }
  return nullptr;
}

Element* LastInSpecialElement(const Position& position) {
  const Element* const root =
      RootEditableElementOf(*position.ComputeContainerNode());
  for (Node* node = position.AnchorNode(); node; node = node->ParentNode()) {
    if (RootEditableElementOf(*node) != root) {
      return nullptr;
    }
    if (!IsSpecialElement(*node)) {
      continue;
    }
    const Position visible = CreateVisiblePosition(position).GetPosition();
    const Position last_in_element =
        CreateVisiblePosition(Position::LastPositionInOrAfterNode(*node))
            .GetPosition();
    if ((IsDisplayInsideTable(node) &&
         visible == PreviousPositionOf(last_in_element).GetPosition()) ||
        visible == last_in_element) {
      return static_cast<Element*>(node);
    }
  }
  return nullptr;
}

// `result`, a place beside `element` in its parent, if it is in the editing
// host of `position`.
Position BesideSpecialElement(const Position& position,
                              const Position& result,
                              Element& element,
                              Element*& special_element) {
  if (result.IsNull() || RootEditableElementOf(*result.AnchorNode()) !=
                             RootEditableElementOf(*position.AnchorNode())) {
    return position;
  }
  special_element = &element;
  return result;
}

// The nearest place before `position` that shows as another one, in one editing
// host, or `position`.
Position PreviousCharacterPosition(const Position& position,
                                   TextAffinity affinity) {
  const Element* const root = RootEditableElementOf(*position.AnchorNode());
  const PositionWithAffinity visible =
      CreateVisiblePosition(position, affinity);
  const PositionInFlatTreeWithAffinity visible_in_flat_tree =
      ToPositionInFlatTree(visible);
  const bool at_start_of_line =
      visible.IsNotNull() &&
      visible_in_flat_tree.GetPosition() ==
          CreateVisiblePosition(StartOfLine(visible_in_flat_tree))
              .GetPosition();
  const bool rendered = IsVisuallyEquivalentCandidate(position);

  for (Position current = position; !current.AtStartOfTree();) {
    // TODO(yosin) When we use `PreviousCharacterPosition()` other than
    // finding leading whitespace, we should use `Character` instead of
    // `CodePoint`.
    current = PreviousPositionOf(current, PositionMoveType::kCodeUnit);
    if (RootEditableElementOf(*current.AnchorNode()) != root) {
      return position;
    }
    if (at_start_of_line || !rendered
            ? IsVisuallyEquivalentCandidate(current)
            : RendersInDifferentPosition(position, current)) {
      return current;
    }
  }
  return position;
}

// The box that is not in a line around the container of `position`, or null.
const Element* BlockAround(const Position& position) {
  const Node* const container = position.ComputeContainerNode();
  const Node* const block =
      container ? EnclosingNodeOfType(
                      Position::FirstPositionInOrBeforeNode(*container),
                      IsEnclosingBlock, EditingBoundaryCrossingRule::kCanCross)
                : nullptr;
  return block && block->IsElementNode() ? static_cast<const Element*>(block)
                                         : nullptr;
}

template <typename Strategy>
Element* TableElementJustBeforeAlgorithm(
    const PositionTemplate<Strategy>& position) {
  const PositionTemplate<Strategy> upstream =
      MostBackwardCaretPosition(position);
  return IsDisplayInsideTable(upstream.AnchorNode()) &&
                 upstream.AtLastEditingPositionForNode()
             ? static_cast<Element*>(upstream.AnchorNode())
             : nullptr;
}

}  // namespace

Node* HighestNodeToRemoveInPruning(Node* node, const Node* exclude_node) {
  Node* previous_node = nullptr;
  const Element* const root = node ? RootEditableElementOf(*node) : nullptr;
  for (; node; node = node->ParentNode()) {
    if (const LayoutObject* const layout_object = node->GetLayoutObject()) {
      if (!layout_object->CanHaveChildren() ||
          HasRenderedDescendant(*node, previous_node) || root == node ||
          exclude_node == node) {
        return previous_node;
      }
    }
    previous_node = node;
  }
  return nullptr;
}

bool LineBreakExistsAtPosition(const Position& position) {
  if (position.IsNull()) {
    return false;
  }
  const Node& node = *position.AnchorNode();
  if (IsHTMLElementNamed(node, u"br") &&
      position.AtFirstEditingPositionForNode()) {
    return true;
  }
  if (!node.IsTextNode() || !node.GetLayoutObject() ||
      !node.GetLayoutObject()->Style().ShouldPreserveBreaks()) {
    return false;
  }
  const std::u16string& data = static_cast<const Text&>(node).Data();
  const uint32_t offset = position.OffsetInContainerNode();
  return offset < data.size() && data[offset] == '\n';
}

bool LineBreakExistsAtVisiblePosition(const PositionWithAffinity& position) {
  return LineBreakExistsAtPosition(
      MostForwardCaretPosition(position.GetPosition()));
}

bool IsTableCell(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return layout_object ? layout_object->IsTableCell()
                       : IsHTMLElementNamed(node, u"td") ||
                             IsHTMLElementNamed(node, u"th");
}

bool IsTableStructureNode(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return layout_object &&
         (layout_object->IsTableCell() || layout_object->IsTableRow() ||
          layout_object->IsTableSection() || layout_object->IsLayoutTableCol());
}

Element* TableElementJustAfter(const Position& position) {
  const Position downstream = MostForwardCaretPosition(position);
  return IsDisplayInsideTable(downstream.AnchorNode()) &&
                 downstream.AtFirstEditingPositionForNode()
             ? static_cast<Element*>(downstream.AnchorNode())
             : nullptr;
}

Element* TableElementJustBefore(const Position& position) {
  return TableElementJustBeforeAlgorithm(position);
}

Element* TableElementJustBefore(const PositionInFlatTree& position) {
  return TableElementJustBeforeAlgorithm(position);
}

Node* EnclosingNodeOfType(const Position& position,
                          bool (*is_of_type)(const Node&),
                          EditingBoundaryCrossingRule rule) {
  // TODO(yosin) support CanSkipCrossEditingBoundary
  DCHECK(rule != EditingBoundaryCrossingRule::kCanSkipOver);
  if (position.IsNull()) {
    return nullptr;
  }
  const Node* const root = rule == EditingBoundaryCrossingRule::kCannotCross
                               ? HighestEditableRoot(position)
                               : nullptr;
  for (Node* node = position.AnchorNode(); node; node = node->ParentNode()) {
    // Don't return a non-editable node if the input position was editable,
    // since the callers from editing will no doubt want to perform editing
    // inside the returned node.
    if (root && !IsEditable(*node)) {
      continue;
    }
    if (is_of_type(*node)) {
      return node;
    }
    if (node == root) {
      return nullptr;
    }
  }
  return nullptr;
}

Element* EnclosingHTMLElementWithTag(const Position& position,
                                     std::u16string_view local_name) {
  if (position.IsNull()) {
    return nullptr;
  }
  const Node* const root = HighestEditableRoot(position);
  for (Node* node = position.AnchorNode(); node; node = node->ParentNode()) {
    if (!node->IsElementNode() || (root && !IsEditable(*node))) {
      continue;
    }
    if (IsHTMLElementNamed(*node, local_name)) {
      return static_cast<Element*>(node);
    }
    if (node == root) {
      return nullptr;
    }
  }
  return nullptr;
}

Node* HighestEnclosingNodeOfType(const Position& position,
                                 bool (*is_of_type)(const Node&)) {
  Node* highest = nullptr;
  const Node* const root = HighestEditableRoot(position);
  for (Node* node = position.ComputeContainerNode(); node;
       node = node->ParentNode()) {
    if (root && !IsEditable(*node)) {
      continue;
    }
    if (is_of_type(*node)) {
      highest = node;
    }
    if (node == root) {
      break;
    }
  }
  return highest;
}

bool IsMailHtmlBlockquoteElement(const Node& node) {
  return IsHTMLElementNamed(node, u"blockquote") &&
         static_cast<const Element&>(node).GetAttribute(u"type") == u"cite";
}

size_t NumEnclosingMailBlockquotes(const Position& position) {
  size_t count = 0;
  for (const Node* node = position.AnchorNode(); node;
       node = node->ParentNode()) {
    count += IsMailHtmlBlockquoteElement(*node);
  }
  return count;
}

bool IsStartOfBlock(const PositionWithAffinity& position) {
  if (position.IsNull()) {
    return false;
  }
  const Element* const block = BlockAround(position.GetPosition());
  return block &&
         position.GetPosition() ==
             CreateVisiblePosition(Position::FirstPositionInNode(*block))
                 .GetPosition();
}

bool IsEndOfBlock(const PositionWithAffinity& position) {
  if (position.IsNull()) {
    return false;
  }
  const Element* const block = BlockAround(position.GetPosition());
  return block &&
         position.GetPosition() ==
             CreateVisiblePosition(Position::LastPositionInNode(*block))
                 .GetPosition();
}

Position PositionBeforeContainingSpecialElement(const Position& position,
                                                Element*& special_element) {
  Element* const element = FirstInSpecialElement(position);
  return element ? BesideSpecialElement(position,
                                        Position::InParentBeforeNode(*element),
                                        *element, special_element)
                 : position;
}

Position PositionAfterContainingSpecialElement(const Position& position,
                                               Element*& special_element) {
  Element* const element = LastInSpecialElement(position);
  return element ? BesideSpecialElement(position,
                                        Position::InParentAfterNode(*element),
                                        *element, special_element)
                 : position;
}

bool IsHtmlListElement(const Node& node) {
  return IsHTMLElementNamed(node, u"ul") || IsHTMLElementNamed(node, u"ol") ||
         IsHTMLElementNamed(node, u"dl");
}

bool IsListItemTag(const Node& node) {
  return IsHTMLElementNamed(node, u"li") || IsHTMLElementNamed(node, u"dd") ||
         IsHTMLElementNamed(node, u"dt");
}

Node* EnclosingListChild(Node* node) {
  if (!node) {
    return nullptr;
  }
  // Check for a list item element, or for a node whose parent is a list
  // element. Such a node will appear visually as a list item (but without a
  // list marker)
  const Node* const root =
      HighestEditableRoot(Position::FirstPositionInOrBeforeNode(*node));
  for (; node && node->ParentNode(); node = node->ParentNode()) {
    if (node == root) {
      return nullptr;
    }
    if (IsListItemTag(*node) || IsHtmlListElement(*node->ParentNode())) {
      return node;
    }
    if (IsTableCell(*node)) {
      return nullptr;
    }
  }
  return nullptr;
}

Node* EnclosingEmptyListItem(const Position& position) {
  // Check that position is on a line by itself inside a list item
  Node* const list_child = EnclosingListChild(position.AnchorNode());
  if (!list_child || !IsStartOfParagraph(position) ||
      !IsEndOfParagraph(position)) {
    return nullptr;
  }
  return CreateVisiblePosition(
             Position::FirstPositionInOrBeforeNode(*list_child))
                         .GetPosition() == position &&
                 CreateVisiblePosition(
                     Position::LastPositionInOrAfterNode(*list_child))
                         .GetPosition() == position
             ? list_child
             : nullptr;
}

bool CanMergeLists(const Element& first_list, const Element& second_list) {
  return first_list.IsHTMLElement() && second_list.IsHTMLElement() &&
         // make sure the list types match (ol vs. ul)
         first_list.LocalName() == second_list.LocalName() &&
         // both lists are editable
         IsEditable(first_list) && IsEditable(second_list) &&
         // don't cross editing boundaries
         RootEditableElementOf(first_list) ==
             RootEditableElementOf(second_list) &&
         // Make sure there is no visible content between this li and the
         // previous list
         CreateVisiblePosition(Position::InParentAfterNode(first_list))
                 .GetPosition() ==
             CreateVisiblePosition(
                 MostBackwardCaretPosition(
                     Position::InParentBeforeNode(second_list)))
                 .GetPosition();
}

char16_t CharacterAfter(const PositionWithAffinity& position) {
  // We canonicalize to the first of two equivalent candidates, but the second
  // of the two candidates is the one that will be inside the text node
  // containing the character after this visible position.
  const Position forward = MostForwardCaretPosition(position.GetPosition());
  if (forward.IsNull() || !forward.IsOffsetInAnchor() ||
      !forward.AnchorNode()->IsTextNode()) {
    return 0;
  }
  const std::u16string& data =
      static_cast<const Text&>(*forward.AnchorNode()).Data();
  const uint32_t offset = forward.OffsetInContainerNode();
  return offset < data.size() ? data[offset] : 0;
}

bool IsCollapsibleWhitespace(char16_t character) {
  return character == ' ' || character == '\n';
}

Position LeadingCollapsibleWhitespacePosition(const Position& position,
                                              TextAffinity affinity) {
  DCHECK(IsEditablePosition(position));
  if (position.IsNull() ||
      IsHTMLElementNamed(*MostBackwardCaretPosition(position).AnchorNode(),
                         u"br")) {
    return Position();
  }

  const Position previous = PreviousCharacterPosition(position, affinity);
  if (previous == position) {
    return Position();
  }
  const Node& anchor_node = *previous.AnchorNode();
  if (!anchor_node.IsTextNode() ||
      EnclosingBlockFlowElement(anchor_node) !=
          EnclosingBlockFlowElement(*position.AnchorNode())) {
    return Position();
  }
  if (anchor_node.GetLayoutObject() &&
      anchor_node.GetLayoutObject()->Style().ShouldPreserveWhiteSpaces()) {
    return Position();
  }
  const std::u16string& data = static_cast<const Text&>(anchor_node).Data();
  const uint32_t offset = previous.ComputeOffsetInContainerNode();
  return offset < data.size() && IsCollapsibleWhitespace(data[offset]) &&
                 IsEditablePosition(previous)
             ? previous
             : Position();
}

Position TrailingWhitespacePosition(const Position& position) {
  DCHECK(IsEditablePosition(position));
  if (position.IsNull()) {
    return Position();
  }
  const PositionWithAffinity visible = CreateVisiblePosition(position);
  // The space must not be in another paragraph and it must be editable.
  return IsCollapsibleWhitespace(CharacterAfter(visible)) &&
                 !IsEndOfParagraph(visible.GetPosition()) &&
                 NextPositionOf(visible,
                                EditingBoundaryCrossingRule::kCannotCross)
                     .IsNotNull()
             ? position
             : Position();
}

Position ComputePlaceholderToCollapseAt(const Position& position) {
  // We want to remove preserved newlines and brs that will collapse (and thus
  // become unnecessary) when content is inserted just before them.
  // FIXME: We shouldn't really have to do this, but removing placeholders is a
  // workaround for 9661.
  // If the caret is just before a placeholder, downstream will normalize the
  // caret to it.
  const Position downstream = MostForwardCaretPosition(position);
  if (!LineBreakExistsAtPosition(downstream)) {
    return Position();
  }
  // FIXME: This doesn't handle placeholders at the end of anonymous blocks.
  const PositionWithAffinity caret = CreateVisiblePosition(position);
  return IsEndOfBlock(caret) && IsStartOfParagraph(caret.GetPosition())
             ? downstream
             : Position();
}

Position ComputePositionForNodeRemovalPreservingChildren(
    const Position& position,
    const Node& node) {
  const uint32_t offset =
      position.IsOffsetInAnchor() ? position.OffsetInContainerNode() : 0;
  const Position result = ComputePositionForNodeRemoval(position, node);
  return offset == 0 ? result
                     : Position::CreateWithoutValidation(
                           *result.ComputeContainerNode(), offset);
}

bool IsRenderedCharacter(const Position& position) {
  if (position.IsNull()) {
    return false;
  }
  DCHECK(position.IsOffsetInAnchor());
  const Node& node = *position.AnchorNode();
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!node.IsTextNode() || !layout_object || !layout_object->IsText()) {
    return false;
  }
  const OffsetMapping* const mapping = OffsetMapping::GetFor(layout_object);
  return mapping && mapping->IsBeforeNonCollapsedContent(
                        node, position.OffsetInContainerNode());
}

bool RendersInDifferentPosition(const Position& position1,
                                const Position& position2) {
  if (position1.IsNull() || position2.IsNull()) {
    return false;
  }
  const LocalCaretRect caret_rect1 = LocalCaretRectOfPosition(
      ToPositionInFlatTree(PositionWithAffinity(position1)));
  const LocalCaretRect caret_rect2 = LocalCaretRectOfPosition(
      ToPositionInFlatTree(PositionWithAffinity(position2)));
  if (!caret_rect1.layout_object || !caret_rect2.layout_object) {
    return caret_rect1.layout_object != caret_rect2.layout_object;
  }
  return LocalRectToAbsoluteQuad(*caret_rect1.layout_object,
                                 caret_rect1.rect) !=
         LocalRectToAbsoluteQuad(*caret_rect2.layout_object, caret_rect2.rect);
}

Element* CreateDefaultParagraphElement(Document& document) {
  return CreateHTMLElement(document,
                           document.EnsureEditor().DefaultParagraphSeparator());
}

InputEvent::Kind DeletionInputTypeFromTextGranularity(
    DeleteDirection direction,
    TextGranularity granularity) {
  using enum InputEvent::Kind;
  const bool is_forward = direction == DeleteDirection::kForward;
  switch (granularity) {
    case TextGranularity::kWord:
      return is_forward ? kDeleteWordForward : kDeleteWordBackward;
    case TextGranularity::kLineBoundary:
      return is_forward ? kDeleteSoftLineForward : kDeleteSoftLineBackward;
    case TextGranularity::kParagraphBoundary:
      return is_forward ? kDeleteHardLineForward : kDeleteHardLineBackward;
    default:
      return is_forward ? kDeleteContentForward : kDeleteContentBackward;
  }
}

bool DispatchBeforeInput(Node& target,
                         InputEvent::Kind kind,
                         const std::optional<std::u16string>& data,
                         Range* target_range) {
  InputEvent* const event =
      InputEvent::CreateBeforeInput(kind, data, target_range);
  event->SetTrusted(true);
  return target.DispatchEvent(event);
}

Range* CreateRange(Document& document,
                   const Position& start,
                   const Position& end) {
  Range* const range = Range::Create(document);
  bindings::ExceptionState exception_state(v8::Isolate::GetCurrent());
  range->SetStart(start.ComputeContainerNode(),
                  start.ComputeOffsetInContainerNode(), exception_state);
  range->SetEnd(end.ComputeContainerNode(), end.ComputeOffsetInContainerNode(),
                exception_state);
  DCHECK(!exception_state.HadException());
  return range;
}

Range* RangeFromCurrentSelection(const Node& target) {
  if (!IsRichlyEditable(target)) {
    return nullptr;
  }
  Document& document = target.GetDocument();
  document.UpdateStyleAndLayout();
  const VisibleSelection selection =
      VisibleSelection(document.EnsureFrameSelection().GetSelectionInDomTree());
  return selection.IsNone()
             ? nullptr
             : CreateRange(document,
                           selection.Start().ParentAnchoredEquivalent(),
                           selection.End().ParentAnchoredEquivalent());
}

bool DispatchBeforeInputDataTransfer(Element& target,
                                     InputEvent::Kind kind,
                                     DataTransfer* data_transfer) {
  target.GetDocument().UpdateStyleAndLayoutTree();
  const bool has_data = data_transfer && !IsRichlyEditable(target);
  InputEvent* const event =
      has_data ? InputEvent::CreateBeforeInput(
                     kind,
                     std::optional<std::u16string>(
                         data_transfer->GetData(u"text/plain")),
                     RangeFromCurrentSelection(target))
               : InputEvent::CreateBeforeInput(
                     kind, data_transfer, RangeFromCurrentSelection(target));
  event->SetTrusted(true);
  return target.DispatchEvent(event);
}

bool IsInPasswordField(const Position& position) {
  const TextControlElement* const text_control = EnclosingTextControl(position);
  return text_control && IsHTMLElementNamed(*text_control, u"input") &&
         static_cast<const HTMLInputElement*>(text_control)
             ->GetInputType()
             .IsPasswordInputType();
}

void DispatchInputEventEditableContentChanged(
    Element* start_root,
    Element* end_root,
    InputEvent::Kind kind,
    const std::optional<std::u16string>& data,
    DataTransfer* data_transfer) {
  // DispatchEditableContentChangedEvents().
  if (start_root) {
    start_root->NotifyEditableContentChanged();
  }
  if (end_root && end_root != start_root) {
    end_root->NotifyEditableContentChanged();
  }

  const auto dispatch = [&](Element& root) {
    const bool use_data_transfer =
        data_transfer && !EnclosingTextControl(&root);
    DispatchScopedEvent(
        root,
        *InputEvent::CreateInput(
            kind, use_data_transfer ? std::optional<std::u16string>() : data,
            use_data_transfer ? data_transfer : nullptr));
  };
  if (start_root) {
    dispatch(*start_root);
  }
  if (end_root && end_root != start_root) {
    dispatch(*end_root);
  }
}

void ChangeSelectionAfterCommand(Document& document,
                                 const SelectionForUndoStep& selection) {
  if (!selection.IsValidFor(document) || !document.GetFrame()) {
    return;
  }
  const SelectionInDomTree new_selection = selection.AsSelection();
  if (!new_selection.IsNone()) {
    document.EnsureFrameSelection().SetSelectionByEdit(new_selection);
  }
}

}  // namespace mitto
