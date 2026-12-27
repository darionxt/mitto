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

#include "mitto/dom/insert_paragraph_separator_command.h"

#include <algorithm>
#include <array>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

#include "base/check.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/delete_selection_command.h"
#include "mitto/dom/document.h"
#include "mitto/dom/edit_command.h"
#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_element_factory.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/insert_line_break_command.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

constexpr char16_t kNoBreakSpace[] = u"\u00A0";

// 3.2.5.2.5 Phrasing content
// https://html.spec.whatwg.org/multipage/dom.html#phrasing-content
bool IsPhrasingContent(const Node& node) {
  static constexpr std::u16string_view kNames[] = {
      u"a",        u"abbr",     u"area",   u"audio",   u"b",        u"bdi",
      u"bdo",      u"br",       u"button", u"canvas",  u"cite",     u"code",
      u"data",     u"datalist", u"del",    u"dfn",     u"em",       u"embed",
      u"i",        u"iframe",   u"img",    u"input",   u"ins",      u"kbd",
      u"label",    u"link",     u"map",    u"mark",    u"meta",     u"meter",
      u"noscript", u"object",   u"output", u"picture", u"progress", u"q",
      u"ruby",     u"s",        u"samp",   u"script",  u"select",   u"slot",
      u"small",    u"span",     u"strong", u"sub",     u"sup",      u"template",
      u"textarea", u"time",     u"u",      u"var",     u"video",    u"wbr"};
  if (!node.IsElementNode()) {
    return false;
  }
  const Element& element = static_cast<const Element&>(node);
  const std::u16string& name = element.LocalName();
  return element.IsHTMLElement()
             ? std::ranges::contains(kNames, name)
             : (name == u"math" &&
                element.NamespaceURI() == html_names::kMathMlNamespace) ||
                   (name == u"svg" &&
                    element.NamespaceURI() == html_names::kSvgNamespace);
}

bool IsEditableRootPhrasingContent(const Position& position) {
  const Node* const editable_root = HighestEditableRoot(position);
  return editable_root &&
         EnclosingNodeOfType(
             Position::FirstPositionInOrBeforeNode(*editable_root),
             &IsPhrasingContent);
}

bool IsHeading(const Element& element) {
  return std::ranges::any_of(
      std::to_array<std::u16string_view>({u"h1", u"h2", u"h3", u"h4", u"h5"}),
      [&](std::u16string_view name) { return element.HasHTMLTagName(name); });
}

Element* EnclosingBlockOf(const Node& node) {
  return const_cast<Element*>(
      EnclosingBlock(Position::FirstPositionInOrBeforeNode(node)));
}

// When inserting a new line, we want to avoid nesting empty divs if we can.
// Otherwise, when pasting, it's easy to have each new line be a div deeper than
// the previous. E.g., in the case below, we want to insert at ^ instead of |.
// <div>foo<div>bar</div>|</div>^
Element& HighestVisuallyEquivalentDivBelowRoot(Element& start_block) {
  Node* block = &start_block;
  // We don't want to return a root node (if it happens to be a div, e.g., in a
  // document fragment) because there are no siblings for us to append to.
  while (!block->NextSibling()) {
    Node* const parent = block->ParentNode();
    if (!parent || !IsHTMLElementNamed(*parent, u"div") ||
        !parent->ParentNode() || !parent->ParentNode()->IsElementNode() ||
        static_cast<const Element&>(*parent).HasAttributes()) {
      break;
    }
    block = parent;
  }
  return static_cast<Element&>(*block);
}

bool InSameBlock(const PositionWithAffinity& a, const PositionWithAffinity& b) {
  if (a.IsNull()) {
    return false;
  }
  const auto block_of = [](const PositionWithAffinity& position) -> Element* {
    const Node* const container = position.GetPosition().ComputeContainerNode();
    return container ? EnclosingBlockOf(*container) : nullptr;
  };
  return block_of(a) == block_of(b);
}

}  // namespace

InsertParagraphSeparatorCommand::InsertParagraphSeparatorCommand(
    Document& document,
    bool use_default_paragraph_element)
    : CompositeEditCommand(document),
      use_default_paragraph_element_(use_default_paragraph_element) {}

InsertParagraphSeparatorCommand::~InsertParagraphSeparatorCommand() = default;

Element& InsertParagraphSeparatorCommand::CloneHierarchyUnderNewBlock(
    const Node& node,
    const Element& outer_block,
    Element& new_block,
    EditingState& editing_state) {
  std::vector<cppgc::Persistent<Element>> ancestors;
  if (&node != &outer_block) {
    for (Node* parent = node.ParentNode();
         parent && parent != &outer_block && parent->IsElementNode();
         parent = parent->ParentNode()) {
      ancestors.emplace_back(static_cast<Element*>(parent));
    }
  }
  Element* parent = &new_block;
  for (const cppgc::Persistent<Element>& ancestor :
       std::views::reverse(ancestors)) {
    Element& child = ancestor->CloneWithoutChildren();
    // It should always be okay to remove id from the cloned elements, since the
    // originals are not deleted.
    child.RemoveAttribute(std::u16string(u"id"));
    AppendNode(child, *parent, editing_state);
    if (editing_state.IsAborted()) {
      break;
    }
    parent = &child;
  }
  return *parent;
}

void InsertParagraphSeparatorCommand::DoApply(EditingState& editing_state) {
  // TODO(editing-dev): We shouldn't construct an
  // InsertParagraphSeparatorCommand with none or invalid selection.
  VisibleSelection selection = EndingVisibleSelection();
  if (selection.IsNone() || !EndingSelection().IsValidFor(GetDocument())) {
    return;
  }

  // Delete the current selection.
  if (EndingSelection().IsRange()) {
    if (!DeleteSelection(editing_state, {.expand_for_special_elements = true,
                                         .merge_blocks_after_delete = true,
                                         .sanitize_markup = true})) {
      return;
    }
    selection = EndingVisibleSelection();
  }
  Position insertion_position = selection.Start();
  const TextAffinity affinity = selection.AsSelection().affinity;
  if (insertion_position.IsNull()) {
    return;
  }

  // FIXME: The parentAnchoredEquivalent conversion needs to be moved into
  // enclosingBlock.
  Node& container =
      *insertion_position.ParentAnchoredEquivalent().ComputeContainerNode();
  Element* const start_block = EnclosingBlockOf(container);
  Node* const list_child_node = EnclosingListChild(&container);
  Element* const list_child =
      list_child_node && list_child_node->IsElementNode() &&
              static_cast<Element*>(list_child_node)->IsHTMLElement()
          ? static_cast<Element*>(list_child_node)
          : nullptr;
  const Position canonical_position =
      CreateVisiblePosition(insertion_position).GetPosition();
  const auto is_line_break_enough = [&] {
    const Node* const parent =
        start_block ? start_block->ParentNode() : nullptr;
    if (!parent || parent->IsShadowRoot() ||
        IsEditableRootPhrasingContent(insertion_position)) {
      return true;
    }
    const ComputedStyle* const list_child_style =
        list_child ? list_child->GetComputedStyle() : nullptr;
    if ((list_child_style && list_child_style->IsDisplayInlineType()) ||
        IsTableCell(*start_block) || start_block->HasHTMLTagName(u"form") ||
        start_block->HasHTMLTagName(u"pre")) {
      return true;
    }
    // FIXME: If the node is hidden, we don't have a canonical position so we
    // will do the wrong thing for tables and <hr>.
    // https://bugs.webkit.org/show_bug.cgi?id=40342
    return canonical_position.IsNotNull() &&
           (IsDisplayInsideTable(canonical_position.AnchorNode()) ||
            IsHTMLElementNamed(*canonical_position.AnchorNode(), u"hr"));
  };
  if (is_line_break_enough()) {
    ApplyCommandToComposite(
        *bindings::MakeGarbageCollected<InsertLineBreakCommand>(GetDocument()),
        editing_state);
    return;
  }

  // Use the leftmost candidate.
  insertion_position = MostBackwardCaretPosition(insertion_position);
  if (!IsVisuallyEquivalentCandidate(insertion_position)) {
    insertion_position = MostForwardCaretPosition(insertion_position);
  }

  // Adjust the insertion position after the delete
  insertion_position =
      PositionAvoidingSpecialElementBoundary(insertion_position);
  if (!start_block->ParentNode()) {
    editing_state.Abort();
    return;
  }

  //---------------------------------------------------------------------
  // Handle special case of typing return on an empty list item
  if (BreakOutOfEmptyListItem(editing_state) || editing_state.IsAborted()) {
    return;
  }

  //---------------------------------------------------------------------
  // Prepare for more general cases.

  // Create block to be inserted.
  GetDocument().UpdateStyleAndLayout();
  const bool nest_new_block = IsRootEditableElement(*start_block);
  // Assumes that if there was a range selection, it was already deleted.
  Element& block_to_insert =
      nest_new_block || use_default_paragraph_element_ ||
              (IsHeading(*start_block) &&
               IsEndOfBlock(EndingVisibleSelection().VisibleStart()))
          ? *CreateDefaultParagraphElement(GetDocument())
          : start_block->CloneWithoutChildren();
  const auto insert_beside_list_child = [&](bool before) {
    Element& list_child_to_insert = list_child->CloneWithoutChildren();
    AppendNode(block_to_insert, list_child_to_insert, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    if (before) {
      InsertNodeBefore(list_child_to_insert, *list_child, editing_state);
    } else {
      InsertNodeAfter(list_child_to_insert, *list_child, editing_state);
    }
  };
  const auto set_caret = [&](const Position& caret) {
    SetEndingSelection(
        SelectionForUndoStep(SelectionInDomTree::Collapsed(caret)));
  };

  PositionWithAffinity visible_position =
      CreateVisiblePosition(insertion_position, affinity);
  const bool is_first_in_block = IsStartOfBlock(visible_position);

  //---------------------------------------------------------------------
  // Handle case when position is in the last visible position in its block,
  // including when the block is empty.
  if (IsEndOfBlock(visible_position)) {
    if (nest_new_block) {
      if (is_first_in_block &&
          !LineBreakExistsAtVisiblePosition(visible_position)) {
        // The block is empty.  Create an empty block to
        // represent the paragraph that we're leaving.
        Element& extra_block = *CreateDefaultParagraphElement(GetDocument());
        AppendNode(extra_block, *start_block, editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
        AppendBlockPlaceholder(extra_block, editing_state);
        if (editing_state.IsAborted()) {
          return;
        }
      }
      AppendNode(block_to_insert, *start_block, editing_state);
    } else if (list_child && list_child != start_block) {
      insert_beside_list_child(/*before=*/false);
    } else {
      // Most of the time we want to stay at the nesting level of the
      // startBlock (e.g., when nesting within lists). However, for div nodes,
      // this can result in nested div tags that are hard to break out of.
      InsertNodeAfter(block_to_insert,
                      block_to_insert.HasHTMLTagName(u"div")
                          ? HighestVisuallyEquivalentDivBelowRoot(*start_block)
                          : *start_block,
                      editing_state);
    }
    if (editing_state.IsAborted()) {
      return;
    }

    // Recreate the same structure in the new paragraph.
    Element& parent = CloneHierarchyUnderNewBlock(
        *PositionOutsideTabSpan(insertion_position).AnchorNode(), *start_block,
        block_to_insert, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    AppendBlockPlaceholder(parent, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    set_caret(Position::FirstPositionInNode(parent));
    return;
  }

  //---------------------------------------------------------------------
  // Handle case when position is in the first visible position in its block,
  // and similar case where previous position is in another, presumeably nested,
  // block.
  if (is_first_in_block ||
      !InSameBlock(visible_position,
                   PreviousPositionOf(visible_position.GetPosition()))) {
    Node* ref_node = nullptr;
    insertion_position = PositionOutsideTabSpan(insertion_position);

    if (is_first_in_block && !nest_new_block) {
      if (list_child && list_child != start_block) {
        insert_beside_list_child(/*before=*/true);
        if (editing_state.IsAborted()) {
          return;
        }
      } else {
        ref_node = start_block;
      }
    } else if (is_first_in_block) {
      // startBlock should always have children, otherwise isLastInBlock would
      // be true and it's handled above.
      DCHECK(start_block->HasChildren());
      ref_node = start_block->FirstChild();
    } else if (insertion_position.AnchorNode() == start_block &&
               nest_new_block) {
      ref_node = NodeTraversal::ChildAt(
          *start_block, insertion_position.ComputeEditingOffset());
      DCHECK(ref_node);  // must be true or we'd be in the end of block case
    } else {
      ref_node = insertion_position.AnchorNode();
    }

    // find ending selection position easily before inserting the paragraph
    GetDocument().UpdateStyleAndLayout();
    insertion_position = MostForwardCaretPosition(insertion_position);

    if (ref_node) {
      InsertNodeBefore(block_to_insert, *ref_node, editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }

    // Recreate the same structure in the new paragraph.
    insertion_position = PositionAvoidingSpecialElementBoundary(
        PositionOutsideTabSpan(insertion_position));
    Element& placeholder = CloneHierarchyUnderNewBlock(
        *insertion_position.AnchorNode(), *start_block, block_to_insert,
        editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    AppendBlockPlaceholder(placeholder, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    // In this case, we need to set the new ending selection.
    set_caret(insertion_position);
    return;
  }

  //---------------------------------------------------------------------
  // Handle the (more complicated) general case,

  // All of the content in the current block after visiblePos is
  // about to be wrapped in a new paragraph element.  Add a br before
  // it if visiblePos is at the start of a paragraph so that the
  // content will move down a line.
  if (IsStartOfParagraph(visible_position.GetPosition())) {
    Element& br = *CreateHTMLElement(GetDocument(), u"br");
    InsertNodeAt(br, insertion_position, editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    GetDocument().UpdateStyleAndLayout();

    insertion_position = Position::InParentAfterNode(br);
    visible_position = CreateVisiblePosition(insertion_position);
    // If the insertion point is a break element, there is nothing else
    // we need to do.
    if (visible_position.IsNotNull() && visible_position.GetPosition()
                                            .AnchorNode()
                                            ->GetLayoutObject()
                                            ->IsBR()) {
      set_caret(insertion_position);
      return;
    }
  }

  // Move downstream. Typing style code will take care of carrying along the
  // style of the upstream position.
  insertion_position = MostForwardCaretPosition(insertion_position);

  // At this point, the insertionPosition's node could be a container, and we
  // want to make sure we include all of the correct nodes when building the
  // ancestor list. So this needs to be the deepest representation of the
  // position before we walk the DOM tree.
  visible_position = CreateVisiblePosition(insertion_position);
  if (visible_position.IsNull()) {
    editing_state.Abort();
    return;
  }

  insertion_position = PositionOutsideTabSpan(visible_position.GetPosition());
  // If the returned position lies either at the end or at the start of an
  // element that is ignored by editing we should move to its upstream or
  // downstream position.
  if (EditingIgnoresContent(*insertion_position.AnchorNode())) {
    if (insertion_position.AtLastEditingPositionForNode()) {
      insertion_position = MostForwardCaretPosition(insertion_position);
    } else if (insertion_position.AtFirstEditingPositionForNode()) {
      insertion_position = MostBackwardCaretPosition(insertion_position);
    }
  }
  if (!IsEditablePosition(insertion_position)) {
    editing_state.Abort();
    return;
  }

  // Make sure we do not cause a rendered space to become unrendered.
  // FIXME: We need the affinity for pos, but mostForwardCaretPosition does not
  // give it
  // FIXME: leadingCollapsibleWhitespacePosition is returning the position
  // before preserved newlines for positions after the preserved newline,
  // causing the newline to be turned into a nbsp.
  if (const Position leading_whitespace = LeadingCollapsibleWhitespacePosition(
          insertion_position, TextAffinity::kDefault);
      leading_whitespace.IsNotNull() &&
      leading_whitespace.AnchorNode()->IsTextNode()) {
    ReplaceTextInNode(static_cast<Text&>(*leading_whitespace.AnchorNode()),
                      leading_whitespace.ComputeOffsetInContainerNode(), 1,
                      kNoBreakSpace);
    GetDocument().UpdateStyleAndLayout();
  }

  // Split at pos if in the middle of a text node.
  Position position_after_split;
  if (insertion_position.IsOffsetInAnchor() &&
      insertion_position.AnchorNode()->IsTextNode()) {
    Text& text_node = static_cast<Text&>(*insertion_position.AnchorNode());
    const uint32_t offset = insertion_position.OffsetInContainerNode();
    if (offset > 0 && offset < text_node.Length()) {
      SplitTextNode(text_node, offset);
      GetDocument().UpdateStyleAndLayout();
      position_after_split = Position::FirstPositionInNode(text_node);
      insertion_position = Position(text_node.PreviousSibling(), offset);
    }
  }

  // If we got detached due to synchronous events, just bail out.
  if (!start_block->ParentNode()) {
    return;
  }

  // Put the added block in the tree.
  if (nest_new_block) {
    AppendNode(block_to_insert, *start_block, editing_state);
  } else if (list_child && list_child != start_block) {
    insert_beside_list_child(/*before=*/false);
  } else {
    InsertNodeAfter(block_to_insert, *start_block, editing_state);
  }
  if (editing_state.IsAborted()) {
    return;
  }

  GetDocument().UpdateStyleAndLayout();
  visible_position = CreateVisiblePosition(insertion_position);

  // If the paragraph separator was inserted at the end of a paragraph, an empty
  // line must be created.  All of the nodes, starting at visiblePos, are about
  // to be added to the new paragraph element.  If the first node to be inserted
  // won't be one that will hold an empty line open, add a br.
  if (IsEndOfParagraph(visible_position.GetPosition()) &&
      !LineBreakExistsAtVisiblePosition(visible_position)) {
    AppendNode(*CreateHTMLElement(GetDocument(), u"br"), block_to_insert,
               editing_state);
    if (editing_state.IsAborted()) {
      return;
    }
    GetDocument().UpdateStyleAndLayout();
  }

  // Move the start node and the siblings of the start node.
  if (CreateVisiblePosition(insertion_position).GetPosition() !=
      CreateVisiblePosition(Position::BeforeNode(block_to_insert))
          .GetPosition()) {
    Node* node = nullptr;
    if (insertion_position.ComputeContainerNode() == start_block) {
      node = insertion_position.ComputeNodeAfterPosition();
    } else {
      Node* split_to = insertion_position.ComputeContainerNode();
      if (split_to->IsTextNode() &&
          insertion_position.OffsetInContainerNode() >=
              EditingStrategy::CaretMaxOffset(*split_to)) {
        split_to = NodeTraversal::Next(*split_to, start_block);
      }
      if (split_to) {
        SplitTreeToNode(*split_to, *start_block);
      }

      GetDocument().UpdateStyleAndLayout();
      const Position visible_insertion_position =
          CreateVisiblePosition(insertion_position).GetPosition();
      for (node = start_block->FirstChild(); node; node = node->NextSibling()) {
        const Position before_node =
            CreateVisiblePosition(Position::BeforeNode(*node)).GetPosition();
        if (before_node.IsNotNull() &&
            ComparePositions(visible_insertion_position, before_node) <= 0) {
          break;
        }
      }
    }
    if (node) {
      MoveRemainingSiblingsToNewParent(node, &block_to_insert, block_to_insert,
                                       editing_state);
      if (editing_state.IsAborted()) {
        return;
      }
    }
  }

  // Handle whitespace that occurs after the split
  if (position_after_split.IsNotNull()) {
    GetDocument().UpdateStyleAndLayout();
    if (!IsRenderedCharacter(position_after_split)) {
      // Clear out all whitespace and insert one non-breaking space
      DeleteInsignificantTextDownstream(position_after_split);
      InsertTextIntoNode(static_cast<Text&>(*position_after_split.AnchorNode()),
                         0, kNoBreakSpace);
    }
  }

  set_caret(Position::FirstPositionInNode(block_to_insert));
}

}  // namespace mitto
