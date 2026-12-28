// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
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

#include "mitto/dom/visible_units.h"

#include <optional>
#include <string>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_names.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_iterator.h"
#include "mitto/dom/selection_adjuster.h"
#include "mitto/dom/selection_template.h"
#include "mitto/geometry/physical_size.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_box.h"
#include "mitto/layout/layout_inline.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

bool IsShadowHost(const Node& node) {
  return node.IsElementNode() &&
         static_cast<const Element&>(node).GetShadowRoot();
}

bool IsSVGElement(const Node& node) {
  return node.IsElementNode() &&
         static_cast<const Element&>(node).NamespaceURI() ==
             html_names::kSvgNamespace;
}

// Neither `visibility` nor `content-visibility` hides it.
bool IsVisible(const LayoutObject& layout_object) {
  const Node* const node = layout_object.GetNode();
  return layout_object.Style().Visibility() == EVisibility::kVisible &&
         !(node && IsInOpenHiddenContent(*node));
}

// Whether the box of `node` has something that a user can select. A node of no
// box, as a shadow root is, has not.
bool HasSelectableBox(const Node* node) {
  return node && node->GetLayoutObject() &&
         node->GetLayoutObject()->Style().IsSelectable();
}

bool HasLogicalHeight(const LayoutBox& box) {
  const PhysicalSize size = box.StitchedSize();
  return static_cast<bool>(box.Style().IsHorizontalWritingMode() ? size.height
                                                                 : size.width);
}

bool IsEmptyInline(const LayoutInline& inline_object) {
  for (const LayoutObject* child = inline_object.FirstChild(); child;
       child = child->NextSibling()) {
    if (child->IsFloatingOrOutOfFlowPositioned()) {
      continue;
    }
    if (const auto* const inline_child = DynamicTo<LayoutInline>(child);
        inline_child && IsEmptyInline(*inline_child)) {
      continue;
    }
    if (const auto* const text_child = DynamicTo<LayoutText>(child);
        text_child && text_child->IsAllCollapsibleWhitespace()) {
      continue;
    }
    return false;
  }
  return true;
}

// TODO(editing-dev): Share code with IsVisuallyEquivalentCandidate if possible.
bool EndsOfNodeAreVisuallyDistinctPositions(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  if (!layout_object) {
    return false;
  }

  if (!layout_object->IsInline()) {
    return true;
  }

  // Don't include inline tables.
  if (IsHTMLElementNamed(node, u"table")) {
    return false;
  }

  // A Marquee elements are moving so we should assume their ends are always
  // visibily distinct.
  if (IsHTMLElementNamed(node, u"marquee")) {
    return true;
  }

  // There is a VisiblePosition inside an empty inline-block container.
  return layout_object->IsAtomicInline() && CanHaveChildrenForEditing(node) &&
         !To<LayoutBox>(layout_object)->StitchedSize().IsEmpty() &&
         !HasRenderedNonAnonymousDescendantsWithHeight(*layout_object);
}

const Node* EnclosingVisualBoundary(const Node& node) {
  const Node* boundary = &node;
  while (boundary && !EndsOfNodeAreVisuallyDistinctPositions(*boundary)) {
    boundary = FlatTreeTraversal::Parent(*boundary);
  }
  return boundary;
}

// MostBackwardCaretPosition() and MostForwardCaretPosition() want to return
// positions that are either in a text node or at just before a non-text node.
// This method checks for that.
bool IsStreamer(const PositionIteratorInFlatTree& position) {
  return !position.GetNode() || IsAtomicNode(*position.GetNode()) ||
         position.AtStartOfNode();
}

bool CanHaveCaretPosition(const Node& node) {
  if (!IsSVGElement(node)) {
    return true;
  }
  // See http://crbug.com/891908 and http://crbug.com/1348816. There is no
  // caret position in other svg elements.
  const std::u16string& name = static_cast<const Element&>(node).LocalName();
  return name == u"text" || name == u"foreignObject";
}

// Where the walk from `position` starts, which takes no position after a node.
PositionInFlatTree EditingPositionAfterAnchor(
    const PositionInFlatTree& position) {
  const Node& anchor = *position.AnchorNode();
  return PositionInFlatTree::EditingPositionOf(
      &anchor, EditingInFlatTreeStrategy::CaretMaxOffset(anchor));
}

PositionInFlatTree AdjustPositionForBackwardIteration(
    const PositionInFlatTree& position) {
  if (!position.IsAfterAnchor()) {
    return position;
  }
  if (IsUserSelectContain(*position.AnchorNode())) {
    return position.ToOffsetInAnchor();
  }
  return EditingPositionAfterAnchor(position);
}

// The place that `algorithm` finds in the flat tree from `position`, kept in
// its shadow tree.
Position MostBackwardOrForwardCaretPosition(
    const Position& position,
    EditingBoundaryCrossingRule rule,
    PositionInFlatTree (*algorithm)(const PositionInFlatTree&,
                                    EditingBoundaryCrossingRule)) {
  if (position.IsNull()) {
    return Position();
  }
  DCHECK(position.IsValidFor(*position.GetDocument()));

  // Find the most backward or forward caret position in the flat tree.
  const Position candidate =
      ToPositionInDomTree(algorithm(ToPositionInFlatTree(position), rule));
  if (candidate.IsNull()) {
    return position;
  }

  // Fast path for common cases when there is no shadow involved.
  const Node& position_anchor = *position.AnchorNode();
  const Node& candidate_anchor = *candidate.AnchorNode();
  if (!position_anchor.IsInShadowTree() && !IsShadowHost(position_anchor) &&
      !candidate_anchor.IsInShadowTree() && !IsShadowHost(candidate_anchor)) {
    return candidate;
  }

  // Adjust the candidate to avoid crossing shadow boundaries.
  const auto selection =
      SelectionInDomTree::FromBaseAndExtent(position, candidate);
  if (selection.IsCaret()) {
    return candidate;
  }
  const SelectionInDomTree shadow_adjusted_selection =
      AdjustSelectionToAvoidCrossingShadowBoundaries(selection);
  const Position& adjusted_candidate = shadow_adjusted_selection.focus;

  // The adjusted candidate should be between the candidate and the original
  // position. Otherwise, return the original position.
  if (ComparePositions(position, candidate) ==
      ComparePositions(candidate, adjusted_candidate)) {
    return position;
  }

  // If we have to adjust the position, the editability may change, so avoid
  // crossing editing boundaries if it's not allowed.
  if (rule == EditingBoundaryCrossingRule::kCannotCross &&
      selection != shadow_adjusted_selection) {
    return AdjustSelectionToAvoidCrossingEditingBoundaries(
               shadow_adjusted_selection)
        .focus;
  }
  return adjusted_candidate;
}

// Returns true if the visually equivalent positions around have different
// editability. A position is considered at editing boundary if one of the
// following is true:
// 1. It is the first position in the node and the next visually equivalent
//    position is non editable.
// 2. It is the last position in the node and the previous visually equivalent
//    position is non editable.
// 3. It is an editable position and both the next and previous visually
//    equivalent positions are both non editable.
template <typename Strategy>
bool AtEditingBoundary(const PositionTemplate<Strategy>& position) {
  const PositionTemplate<Strategy> next_position = MostForwardCaretPosition(
      position, EditingBoundaryCrossingRule::kCanCross);
  const bool next_is_not_editable =
      next_position.IsNotNull() && !IsEditable(*next_position.AnchorNode());
  if (position.AtFirstEditingPositionForNode() && next_is_not_editable) {
    return true;
  }

  const PositionTemplate<Strategy> prev_position = MostBackwardCaretPosition(
      position, EditingBoundaryCrossingRule::kCanCross);
  const bool prev_is_not_editable =
      prev_position.IsNotNull() && !IsEditable(*prev_position.AnchorNode());
  if (position.AtLastEditingPositionForNode() && prev_is_not_editable) {
    return true;
  }

  return next_is_not_editable && prev_is_not_editable;
}

// Whether a caret may stand at `position`, one of a text.
template <typename Strategy>
bool InRenderedText(const PositionTemplate<Strategy>& position) {
  const Node& anchor_node = *position.AnchorNode();
  const uint32_t offset_in_node = position.ComputeEditingOffset();
  const auto* const text = DynamicTo<LayoutText>(
      AssociatedLayoutObjectOf(anchor_node, offset_in_node));
  if (!text) {
    return false;
  }

  const uint32_t text_offset = offset_in_node - text->TextStartOffset();
  if (!text->ContainsCaretOffset(text_offset)) {
    return false;
  }
  // Return false for offsets inside composed characters.
  // TODO(editing-dev): Previous/NextGraphemeBoundaryOf() work on DOM offsets,
  // So they should use `offset_in_node` instead of `text_offset`.
  return text_offset == text->CaretMinOffset() ||
         text_offset ==
             NextGraphemeBoundaryOf(anchor_node, PreviousGraphemeBoundaryOf(
                                                     anchor_node, text_offset));
}

template <typename Strategy>
PositionTemplate<Strategy> CanonicalizeCandidate(
    const PositionTemplate<Strategy>& candidate) {
  if (candidate.IsNull()) {
    return PositionTemplate<Strategy>();
  }
  DCHECK(IsVisuallyEquivalentCandidate(candidate));
  const PositionTemplate<Strategy> upstream =
      MostBackwardCaretPosition(candidate);
  return IsVisuallyEquivalentCandidate(upstream) ? upstream : candidate;
}

bool InSameBlock(const Node* original_node, const Node& new_position_node) {
  if (!original_node) {
    return false;
  }

  // If `new_position_node` is child node of `original_node`, they must be in
  // the same block flow element.
  if (&new_position_node != original_node &&
      original_node->IsInclusiveAncestorOf(new_position_node)) {
    return true;
  }

  const Element* const original_block =
      EnclosingBlockFlowElement(*original_node);
  // If both nodes are in editable elements, whether they are in the same block
  // flow element depends on DOM hierarchy.
  if (IsEditable(*original_node) && IsEditable(new_position_node)) {
    return original_block &&
           original_block->IsInclusiveAncestorOf(new_position_node);
  }

  return original_block == EnclosingBlockFlowElement(new_position_node);
}

// Whether `position` is among the children of a `select`, or in an `option`.
// Blink has these in slots of shadow trees that have no box here, and shows an
// option's text by a copy in its tree, so that nothing that edits the document
// gets at them. A position before the first child of a select, or after the
// last, stands for one beside it.
bool IsInSelectOrOption(const Position& position) {
  const Node* const container = position.ComputeContainerNode();
  for (const Node* node = container; node; node = node->ParentNode()) {
    if (IsHTMLElementNamed(*node, u"option")) {
      return true;
    }
    if (!IsHTMLElementNamed(*node, u"select")) {
      continue;
    }
    if (node != container) {
      return true;
    }
    const uint32_t offset = position.ComputeOffsetInContainerNode();
    if (offset && offset < NodeTraversal::CountChildren(*node)) {
      return true;
    }
  }
  return false;
}

template <typename Strategy>
bool IsCandidate(const PositionTemplate<Strategy>& position) {
  const Node* const anchor_node = position.AnchorNode();
  if (!anchor_node) {
    return false;
  }

  const LayoutObject* const layout_object = anchor_node->GetLayoutObject();
  if (!layout_object || !IsVisible(*layout_object)) {
    return false;
  }

  if (layout_object->IsBR()) {
    // TODO(leviw) The condition should be
    // `IsBeforeAnchor()`, but for now we still need to support legacy
    // positions.
    return !position.IsAfterAnchor() && !position.ComputeEditingOffset() &&
           HasSelectableBox(Strategy::Parent(*anchor_node));
  }

  if (layout_object->IsText()) {
    return layout_object->Style().IsSelectable() && anchor_node->IsTextNode() &&
           InRenderedText(position);
  }

  if (IsSVGElement(*anchor_node)) {
    // We don't consider SVG elements are contenteditable except for
    // associated `layout_object` returns `IsText()` true.
    return false;
  }

  if (IsDisplayInsideTable(anchor_node) ||
      EditingIgnoresContent(*anchor_node)) {
    return (position.AtFirstEditingPositionForNode() ||
            position.AtLastEditingPositionForNode()) &&
           HasSelectableBox(Strategy::Parent(*anchor_node));
  }

  if (anchor_node->GetDocument().DocumentElement() == anchor_node ||
      anchor_node->IsDocumentNode()) {
    return false;
  }

  if (!layout_object->Style().IsSelectable()) {
    return false;
  }

  if (layout_object->IsLayoutBlockFlow() || layout_object->IsFlexibleBox() ||
      layout_object->IsLayoutGrid()) {
    if (!HasLogicalHeight(*To<LayoutBox>(layout_object)) &&
        anchor_node->GetDocument().Body() != anchor_node) {
      return false;
    }
    if (!HasRenderedNonAnonymousDescendantsWithHeight(*layout_object)) {
      return position.AtFirstEditingPositionForNode();
    }
  }
  return IsEditable(*anchor_node) && AtEditingBoundary(position);
}

template <typename Strategy>
PositionTemplate<Strategy> CanonicalPosition(
    const PositionTemplate<Strategy>& position) {
  // FIXME (9535):  Canonicalizing to the leftmost candidate means that if
  // we're at a line wrap, we will ask layoutObjects to paint downstream
  // carets for other layoutObjects. To fix this, we need to either a) add
  // code to all paintCarets to pass the responsibility off to the appropriate
  // layoutObject for VisiblePosition's like these, or b) canonicalize to the
  // rightmost candidate unless the affinity is upstream.
  if (position.IsNull()) {
    return PositionTemplate<Strategy>();
  }

  const PositionTemplate<Strategy> backward_candidate =
      MostBackwardCaretPosition(position);
  if (IsVisuallyEquivalentCandidate(backward_candidate)) {
    return backward_candidate;
  }

  const PositionTemplate<Strategy> forward_candidate =
      MostForwardCaretPosition(position);
  if (IsVisuallyEquivalentCandidate(forward_candidate)) {
    return forward_candidate;
  }

  // When neither upstream or downstream gets us to a candidate
  // (upstream/downstream won't leave blocks or enter new ones), we search
  // forward and backward until we find one.
  const PositionTemplate<Strategy> next =
      CanonicalizeCandidate(NextCandidate(position));
  const PositionTemplate<Strategy> prev =
      CanonicalizeCandidate(PreviousCandidate(position));

  // The new position must be in the same editable element. Enforce that
  // first. Unless the descent is from a non-editable html element to an
  // editable body.
  const Node* const node = position.ComputeContainerNode();
  if (node && node->GetDocument().DocumentElement() == node &&
      !IsEditable(*node) && node->GetDocument().Body() &&
      IsEditable(*node->GetDocument().Body())) {
    return next.IsNotNull() ? next : prev;
  }

  const Element* const editing_root = RootEditableElementOf(position);
  // If the html element is editable, descending into its body will look like
  // a descent from non-editable to editable content since
  // `RootEditableElementOf()` always stops at the body.
  if ((editing_root &&
       editing_root->GetDocument().DocumentElement() == editing_root) ||
      position.AnchorNode()->IsDocumentNode()) {
    return next.IsNotNull() ? next : prev;
  }

  const bool prev_is_in_same_editable_element =
      prev.IsNotNull() && RootEditableElementOf(prev) == editing_root;
  const bool next_is_in_same_editable_element =
      next.IsNotNull() && RootEditableElementOf(next) == editing_root;
  if (prev_is_in_same_editable_element && !next_is_in_same_editable_element) {
    return prev;
  }

  if (next_is_in_same_editable_element && !prev_is_in_same_editable_element) {
    return next;
  }

  if (!next_is_in_same_editable_element && !prev_is_in_same_editable_element) {
    // UsePositionIfIsVisuallyEquivalentCandidate is stable: where the editing
    // roots of `prev` and `next` are other ones, an editable position that is a
    // candidate itself stays.
    if (editing_root && IsVisuallyEquivalentCandidate(position)) {
      return position;
    }
    return PositionTemplate<Strategy>();
  }

  // The new position should be in the same block flow element. Favor that.
  const bool next_is_same_original_block =
      InSameBlock(node, *next.AnchorNode());
  const bool prev_is_same_original_block =
      InSameBlock(node, *prev.AnchorNode());
  if (prev_is_same_original_block && !next_is_same_original_block) {
    return prev;
  }

  return next;
}

}  // namespace

// TODO(editing-dev): The semantics seems wrong when we're in a one-letter block
// with first-letter style, e.g., <div>F</div>, where the letter is laid-out in
// an anonymous first-letter LayoutTextFragment instead of the LayoutObject of
// the text node. It seems weird to return false in this case.
bool HasRenderedNonAnonymousDescendantsWithHeight(
    const LayoutObject& layout_object) {
  // Blink also asks whether a display lock keeps `layout_object` from being
  // painted, which has no descendants then, as nothing in a locked box has one.
  if (const auto* const block_flow =
          DynamicTo<LayoutBlockFlow>(&layout_object)) {
    // Returns false for empty content editable, e.g.
    //  - <div contenteditable></div>
    //  - <div contenteditable><span></span></div>
    // Out-of-flow objects (floating and out-of-flow positioned) used to
    // represent a U+FFFC Object Replacement Character. Keep the historical
    // behavior.
    const InlineNodeData* const inline_data = block_flow->GetInlineNodeData();
    if (inline_data && inline_data->text_content.empty() &&
        !inline_data->has_floats && !inline_data->has_out_of_flow_positioned &&
        block_flow->HasLineIfEmpty()) {
      return false;
    }
  }
  const LayoutObject* const stop = layout_object.NextInPreOrderAfterChildren();
  for (const LayoutObject* descendant = layout_object.SlowFirstChild();
       descendant && descendant != stop;
       descendant = descendant->NextInPreOrder()) {
    const Node* const node = descendant->GetNode();
    if (!node || node->GetPseudoId() != kPseudoIdNone) {
      continue;
    }

    if (const auto* const text = DynamicTo<LayoutText>(descendant)) {
      if (text->HasNonCollapsedText()) {
        return true;
      }
    } else if (const auto* const box = DynamicTo<LayoutBox>(descendant)) {
      if (HasLogicalHeight(*box) && !box->ChildLayoutBlockedByDisplayLock() &&
          !box->ChildPaintBlockedByDisplayLock()) {
        return true;
      }
    } else if (const auto* const inline_object =
                   DynamicTo<LayoutInline>(descendant)) {
      if (IsEmptyInline(*inline_object) &&
          !inline_object->PhysicalLinesBoundingBox().IsEmpty()) {
        return true;
      }
    }
  }
  return false;
}

// TODO(yosin): We should make `Most{Back,For}wardCaretPosition()` to work for
// positions other than `kOffsetInAnchor`. When we convert `position` to
// `kOffsetInAnchor`, following tests are failed:
//  * editing/execCommand/delete-non-editable-range-crash.html
//  * editing/execCommand/keep_typing_style.html
//  * editing/selection/skip-over-contenteditable.html
// See also `AdjustForEditingBoundary()`. It has workaround for before/after
// positions.
PositionInFlatTree MostBackwardCaretPosition(const PositionInFlatTree& position,
                                             EditingBoundaryCrossingRule rule) {
  const Node* const start_node = position.AnchorNode();
  if (!start_node) {
    return PositionInFlatTree();
  }

  // iterate backward from there, looking for a qualified position
  const Node* const boundary = EnclosingVisualBoundary(*start_node);
  // FIXME: PositionIterator should respect Before and After positions.
  PositionIteratorInFlatTree last_visible(
      AdjustPositionForBackwardIteration(position));
  const Node* last_node = start_node;
  const bool start_editable = IsEditable(*start_node);
  bool boundary_crossed = false;
  std::optional<WritingMode> writing_mode;
  for (PositionIteratorInFlatTree current_position = last_visible;
       !current_position.AtStart(); current_position.Decrement()) {
    const Node* const current_node = current_position.GetNode();
    DCHECK(current_node);
    // Don't check for an editability change if we haven't moved to a different
    // node, to avoid the expense of computing IsEditable().
    if (current_node != last_node) {
      // Don't change editability.
      if (start_editable != IsEditable(*current_node)) {
        if (rule == EditingBoundaryCrossingRule::kCannotCross) {
          break;
        }
        boundary_crossed = true;
      }
      last_node = current_node;
    }

    if (!CanHaveCaretPosition(*current_node)) {
      continue;
    }

    // If we've moved to a position that is visually distinct, return the last
    // saved position. There is code below that terminates early if we're
    // *about* to move to a visually distinct position.
    if (EndsOfNodeAreVisuallyDistinctPositions(*current_node) &&
        current_node != boundary) {
      return last_visible.DeprecatedComputePosition();
    }

    // skip position in non-laid out or invisible node
    const LayoutObject* const layout_object = AssociatedLayoutObjectOf(
        *current_node,
        current_node->IsTextNode() ? current_position.OffsetInTextNode() : 0,
        LayoutObjectSide::kFirstLetterIfOnBoundary);
    if (!layout_object || !IsVisible(*layout_object)) {
      continue;
    }

    if (!writing_mode) {
      writing_mode = layout_object->Style().GetWritingMode();
    } else if (*writing_mode != layout_object->Style().GetWritingMode()) {
      return last_visible.ComputePosition();
    }

    if (boundary_crossed && rule == EditingBoundaryCrossingRule::kCanCross) {
      last_visible = current_position;
      break;
    }

    // track last visible streamer position
    if (IsStreamer(current_position)) {
      last_visible = current_position;
    }

    // Don't move past a position that is visually distinct.  We could rely on
    // code above to terminate and return last_visible on the next iteration,
    // but we terminate early to avoid doing a NodeIndex() call.
    if (EndsOfNodeAreVisuallyDistinctPositions(*current_node) &&
        current_position.AtStartOfNode()) {
      return last_visible.DeprecatedComputePosition();
    }

    // Return position after tables and nodes which have content that can be
    // ignored.
    if (EditingIgnoresContent(*current_node) ||
        IsDisplayInsideTable(current_node)) {
      if (current_position.AtEndOfNode()) {
        return PositionInFlatTree::AfterNode(*current_node);
      }
      continue;
    }

    // return current position if it is in laid out text
    const auto* const text = DynamicTo<LayoutText>(layout_object);
    if (!text || !text->HasNonCollapsedText()) {
      continue;
    }
    if (current_node != start_node) {
      return PositionInFlatTree(
          current_node, text->CaretMaxOffset() + text->TextStartOffset());
    }

    DCHECK_GE(current_position.OffsetInTextNode(), text->TextStartOffset());
    if (text->IsAfterNonCollapsedCharacter(current_position.OffsetInTextNode() -
                                           text->TextStartOffset())) {
      return current_position.ComputePosition();
    }
  }
  return last_visible.DeprecatedComputePosition();
}

PositionInFlatTree MostForwardCaretPosition(const PositionInFlatTree& position,
                                            EditingBoundaryCrossingRule rule) {
  const Node* const start_node = position.AnchorNode();
  if (!start_node) {
    return PositionInFlatTree();
  }

  // iterate forward from there, looking for a qualified position
  const Node* const boundary = EnclosingVisualBoundary(*start_node);
  // FIXME: PositionIterator should respect Before and After positions.
  PositionIteratorInFlatTree last_visible(
      position.IsAfterAnchor() ? EditingPositionAfterAnchor(position)
                               : position);
  const Node* last_node = start_node;
  const bool start_editable = IsEditable(*start_node);
  bool boundary_crossed = false;
  std::optional<WritingMode> writing_mode;
  for (PositionIteratorInFlatTree current_position = last_visible;
       !current_position.AtEnd(); current_position.Increment()) {
    const Node* const current_node = current_position.GetNode();
    DCHECK(current_node);
    // Don't check for an editability change if we haven't moved to a different
    // node, to avoid the expense of computing IsEditable().
    if (current_node != last_node) {
      // Don't change editability.
      if (start_editable != IsEditable(*current_node)) {
        if (rule == EditingBoundaryCrossingRule::kCannotCross) {
          break;
        }
        boundary_crossed = true;
      }
      last_node = current_node;
    }

    // stop before going above the body, up into the head
    // return the last visible streamer position
    if (IsHTMLElementNamed(*current_node, u"body") &&
        current_position.AtEndOfNode()) {
      break;
    }

    if (!CanHaveCaretPosition(*current_node)) {
      continue;
    }

    // Do not move to a visually distinct position.
    if (EndsOfNodeAreVisuallyDistinctPositions(*current_node) &&
        current_node != boundary) {
      return last_visible.DeprecatedComputePosition();
    }
    // Do not move past a visually disinct position.
    // Note: The first position after the last in a node whose ends are visually
    // distinct positions will be [boundary->ParentNode(),
    // original_block->NodeIndex() + 1].
    if (boundary && FlatTreeTraversal::Parent(*boundary) == current_node) {
      return last_visible.DeprecatedComputePosition();
    }

    // skip position in non-laid out or invisible node
    const LayoutObject* const layout_object = AssociatedLayoutObjectOf(
        *current_node,
        current_node->IsTextNode() ? current_position.OffsetInTextNode() : 0);
    if (!layout_object || !IsVisible(*layout_object)) {
      continue;
    }

    if (!writing_mode) {
      writing_mode = layout_object->Style().GetWritingMode();
    } else if (*writing_mode != layout_object->Style().GetWritingMode()) {
      return last_visible.ComputePosition();
    }

    if (boundary_crossed && rule == EditingBoundaryCrossingRule::kCanCross) {
      return current_position.DeprecatedComputePosition();
    }

    // track last visible streamer position
    if (IsStreamer(current_position)) {
      last_visible = current_position;
    }

    // Return position before tables and nodes which have content that can be
    // ignored.
    if (EditingIgnoresContent(*current_node) ||
        IsDisplayInsideTable(current_node)) {
      if (current_position.AtStartOfNode()) {
        return PositionInFlatTree::EditingPositionOf(current_node, 0);
      }
      continue;
    }

    // return current position if it is in laid out text
    const auto* const text = DynamicTo<LayoutText>(layout_object);
    if (!text || !text->HasNonCollapsedText()) {
      continue;
    }
    if (current_node != start_node) {
      return PositionInFlatTree(
          current_node, text->CaretMinOffset() + text->TextStartOffset());
    }

    DCHECK_GE(current_position.OffsetInTextNode(), text->TextStartOffset());
    if (text->IsBeforeNonCollapsedCharacter(
            current_position.OffsetInTextNode() - text->TextStartOffset())) {
      return current_position.ComputePosition();
    }
  }
  return last_visible.DeprecatedComputePosition();
}

Position MostBackwardCaretPosition(const Position& position,
                                   EditingBoundaryCrossingRule rule) {
  return MostBackwardOrForwardCaretPosition(position, rule,
                                            MostBackwardCaretPosition);
}

Position MostForwardCaretPosition(const Position& position,
                                  EditingBoundaryCrossingRule rule) {
  return MostBackwardOrForwardCaretPosition(position, rule,
                                            MostForwardCaretPosition);
}

bool IsVisuallyEquivalentCandidate(const Position& position) {
  return IsCandidate(position) && !IsInSelectOrOption(position);
}

bool IsVisuallyEquivalentCandidate(const PositionInFlatTree& position) {
  return IsCandidate(position);
}

Position CanonicalPositionOf(const Position& position) {
  return IsInSelectOrOption(position) ? Position()
                                      : CanonicalPosition(position);
}

PositionInFlatTree CanonicalPositionOf(const PositionInFlatTree& position) {
  return CanonicalPosition(position);
}

}  // namespace mitto
