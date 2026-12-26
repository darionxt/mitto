// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2012 Digia Plc. and/or its subsidiary(-ies)
// Copyright (C) 2015 Google Inc. All rights reserved.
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
//
// Copyright (C) 2006, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2012 Nokia Corporation and/or its subsidiary(-ies)
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/editing/selection_controller.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc
// Upstream: third_party/blink/renderer/core/editing/bidi_adjustment.cc
// Upstream: third_party/blink/renderer/core/layout/hit_test_result.cc

#include "mitto/dom/selection_controller.h"

#include <optional>

#include "base/check.h"
#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/compare_positions.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/event_handling_util.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/image_loader.h"
#include "mitto/dom/inline_box_position.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_iterator.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/resource.h"
#include "mitto/dom/selection_granularity.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/svg_element.h"
#include "mitto/dom/svg_image_element.h"
#include "mitto/dom/text_control_element.h"
#include "mitto/dom/text_control_inner_elements.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_selection.h"
#include "mitto/dom/visible_units.h"
#include "mitto/dom/web_mouse_event.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/hit_test_location.h"
#include "mitto/layout/hit_test_request.h"
#include "mitto/layout/hit_test_result.h"
#include "mitto/layout/inline/bidi_adjustment.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/layout_block.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/paint_layer.h"
#include "mitto/layout/position_for_point.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point.h"

namespace mitto {

namespace {

// Whether no listener canceled the selectstart event at `node`, which gets none
// without a box.
bool DispatchSelectStart(Node* node) {
  if (!node || !node->GetLayoutObject()) {
    return true;
  }
  // Event::CreateCancelableBubble().
  bindings::EventInit init;
  init.bubbles = true;
  init.cancelable = true;
  Event* const event = Event::Create(u"selectstart", init);
  event->SetTrusted(true);
  return node->DispatchEvent(event);
}

bool CanMouseDownStartSelect(const Node* node) {
  return !node || !node->GetLayoutObject() || CanStartSelection(*node);
}

// HitTestResult::IsOverLink().
bool IsOverLink(const HitTestResult& result) {
  Node* const node = result.InnerNode();
  return node && event_handling_util::EnclosingLinkOf(*node);
}

// HitTestResult::GetImage(): whether it is over an image that has loaded.
bool IsOverImage(const HitTestResult& result) {
  const Node* const node = result.InnerNode();
  if (!node || !node->GetLayoutObject()) {
    return false;
  }
  const ImageLoader* loader = nullptr;
  if (IsSVGElementNamed(node, u"image")) {
    loader = static_cast<const SVGImageElement*>(node)->GetImageLoader();
  } else if (IsHTMLElementNamed(*node, u"img")) {
    // Its box is one of an image once that has loaded, which is asked below.
    loader = static_cast<const HTMLImageElement*>(node)->GetImageLoader();
  } else if (IsHTMLElementNamed(*node, u"input")) {
    const auto& input = static_cast<const HTMLInputElement&>(*node);
    // One that was an image before keeps its loader.
    loader = input.Type() == u"image" ? input.GetImageLoader() : nullptr;
  }
  const Resource* const image = loader ? loader->GetContent() : nullptr;
  return image && !image->ErrorOccurred() && image->HasImage();
}

bool IsUserNodeDraggable(const HitTestResult& result) {
  const Node* const node = result.InnerNode();
  if (!node) {
    return false;
  }
  const ComputedStyle* style = nullptr;
  if (node->IsElementNode()) {
    style = static_cast<const Element*>(node)->GetComputedStyle();
  } else if (const LayoutObject* const layout_object =
                 node->GetLayoutObject()) {
    style = &layout_object->Style();
  }
  return style && style->UserDrag() == EUserDrag::kElement;
}

bool IsNonSelectable(const Node* node) {
  const LayoutObject* const layout_object =
      node ? node->GetLayoutObject() : nullptr;
  return layout_object && !layout_object->Style().IsSelectable();
}

PositionInFlatTreeWithAffinity VisiblePositionOf(const HitTestResult& result) {
  return CreateVisiblePosition(ToPositionInFlatTree(result.GetPosition()));
}

SelectionInFlatTree CollapsedAt(
    const PositionInFlatTreeWithAffinity& position) {
  return SelectionInFlatTree::Collapsed(position.GetPosition(),
                                        position.Affinity());
}

SelectionInFlatTree ExpandSelectionToRespectUserSelectAll(
    const Node* target_node,
    const SelectionInFlatTree& selection) {
  if (selection.IsNone()) {
    return selection;
  }
  const Node* const root_user_select_all =
      EditingInFlatTreeStrategy::RootUserSelectAllForNode(target_node);
  if (!root_user_select_all) {
    return selection;
  }
  return SelectionInFlatTree::FromBaseAndExtent(
      MostBackwardCaretPosition(
          PositionInFlatTree::BeforeNode(*root_user_select_all),
          EditingBoundaryCrossingRule::kCanCross),
      MostForwardCaretPosition(
          PositionInFlatTree::AfterNode(*root_user_select_all),
          EditingBoundaryCrossingRule::kCanCross),
      selection.affinity);
}

SelectionInFlatTree AdjustSelectionWithTrailingWhitespace(
    const SelectionInFlatTree& selection) {
  if (!selection.IsRange()) {
    return selection;
  }
  const PositionInFlatTree end = selection.ComputeEndPosition();
  const PositionInFlatTree new_end = SkipWhitespace(end);
  if (end == new_end) {
    return selection;
  }
  return selection.IsAnchorFirst()
             ? SelectionInFlatTree{selection.anchor, new_end}
             : SelectionInFlatTree{new_end, selection.focus};
}

// `current`, where something that can't be selected comes before `end`, or
// `end`. A position inside content which is both non-selectable and
// non-editable has no canonical position, so clamping to it collapses the whole
// selection. Keeping the wider boundary is safe: readers of the range skip
// non-selectable content. See crbug.com/553831659.
PositionInFlatTree ClampTo(const PositionInFlatTree& current,
                           const PositionInFlatTree& end) {
  return CreateVisiblePosition(current).IsNotNull() ? current : end;
}

// `selection`, but not past what can't be selected in `anchor_node`.
SelectionInFlatTree AdjustSelectionByUserSelect(
    const Node& anchor_node,
    const SelectionInFlatTree& selection) {
  if (selection.IsNone()) {
    return selection;
  }
  const SelectionInFlatTree expanded_selection =
      ExpandSelectionToRespectUserSelectAll(&anchor_node, selection);
  const Element* const enclosing_block =
      EnclosingBlock(Position::FirstPositionInOrBeforeNode(anchor_node));
  const auto stops_at = [enclosing_block](const Node* node) {
    return node != enclosing_block && !(node && node->IsTextNode()) &&
           IsNonSelectable(node);
  };

  const PositionInFlatTree anchor = expanded_selection.anchor;
  PositionInFlatTree start =
      PositionInFlatTree::FirstPositionInNode(anchor_node);
  for (PositionIteratorInFlatTree iterator(start); !iterator.AtStart();
       iterator.Decrement()) {
    const PositionInFlatTree current = iterator.ComputePosition();
    if (ComparePositions(current, anchor) <= 0) {
      start = anchor;
      break;
    }
    if (stops_at(iterator.GetNode())) {
      start = ClampTo(current, anchor);
      break;
    }
  }

  const PositionInFlatTree focus = expanded_selection.focus;
  PositionInFlatTree end = PositionInFlatTree::LastPositionInNode(anchor_node);
  for (PositionIteratorInFlatTree iterator(end); !iterator.AtEnd();
       iterator.Increment()) {
    const PositionInFlatTree current = iterator.ComputePosition();
    if (ComparePositions(current, focus) >= 0) {
      end = focus;
      break;
    }
    if (stops_at(iterator.GetNode())) {
      end = ClampTo(current, focus);
      break;
    }
  }
  return SelectionInFlatTree::FromBaseAndExtent(start, end);
}

// `position`, or the far end of what `user-select: all` selects as a whole
// around `inner_node`, if that goes past the selection.
PositionInFlatTreeWithAffinity AdjustPositionRespectUserSelectAll(
    const Node* inner_node,
    const PositionInFlatTree& selection_start,
    const PositionInFlatTree& selection_end,
    const PositionInFlatTreeWithAffinity& position) {
  const VisibleSelectionInFlatTree selection_in_user_select_all(
      ExpandSelectionToRespectUserSelectAll(inner_node, CollapsedAt(position)));
  if (!selection_in_user_select_all.IsRange()) {
    return position;
  }
  const PositionInFlatTree start = selection_in_user_select_all.Start();
  if (ComparePositions(start, selection_start) < 0) {
    return PositionInFlatTreeWithAffinity(start);
  }
  // TODO(xiaochengh): Do we need to use upstream affinity for end?
  const PositionInFlatTree end = selection_in_user_select_all.End();
  if (ComparePositions(selection_end, end) < 0) {
    return PositionInFlatTreeWithAffinity(end);
  }
  return position;
}

PositionInFlatTree ComputeStartFromEndForExtendForward(
    const PositionInFlatTree& end,
    TextGranularity granularity) {
  if (granularity == TextGranularity::kCharacter) {
    return end;
  }
  // |ComputeStartRespectingGranularity()| returns next word/paragraph for
  // end of word/paragraph position. To get start of word/paragraph at |end|,
  // we pass previous position of |end|.
  const PositionInFlatTreeWithAffinity previous(
      PreviousPositionOf(CreateVisiblePosition(end).GetPosition(),
                         EditingBoundaryCrossingRule::kCannotCross)
          .GetPosition());
  return previous.IsNull()
             ? PositionInFlatTree()
             : ComputeStartRespectingGranularity(previous, granularity);
}

// From `anchor` to `focus`, with the affinity of `position` if it is a caret.
SelectionInFlatTree SelectionFromTo(
    const PositionInFlatTree& anchor,
    const PositionInFlatTree& focus,
    const PositionInFlatTreeWithAffinity& position) {
  return {anchor, focus,
          anchor == focus ? position.Affinity() : TextAffinity::kDefault};
}

// `selection`, which is not none, up to the unit that `position` is in.
SelectionInFlatTree ExtendSelectionAsDirectional(
    const PositionInFlatTreeWithAffinity& position,
    const SelectionInFlatTree& selection,
    TextGranularity granularity) {
  DCHECK(!selection.IsNone());
  DCHECK(position.IsNotNull());
  const PositionInFlatTree anchor = selection.anchor;
  if (ComparePositions(position.GetPosition(), anchor) < 0) {
    // Extend backward yields backward selection
    //  - forward selection:  *abc ^def ghi| => |abc def^ ghi
    //  - backward selection: *abc |def ghi^ => |abc def ghi^
    const PositionInFlatTree new_start =
        ComputeStartRespectingGranularity(position, granularity);
    const PositionInFlatTree new_end =
        selection.IsAnchorFirst()
            ? ComputeEndRespectingGranularity(
                  new_start, PositionInFlatTreeWithAffinity(anchor),
                  granularity)
            : anchor;
    // By some reasons, we fail to extend `selection`.
    return new_start.IsNull() || new_end.IsNull()
               ? selection
               : SelectionFromTo(new_end, new_start, position);
  }

  // Extend forward yields forward selection
  //  - forward selection:  ^abc def| ghi* => ^abc def ghi|
  //  - backward selection: |abc def^ ghi* => abc ^def ghi|
  const PositionInFlatTree new_start =
      selection.IsAnchorFirst()
          ? anchor
          : ComputeStartFromEndForExtendForward(anchor, granularity);
  const PositionInFlatTree new_end =
      ComputeEndRespectingGranularity(new_start, position, granularity);
  return new_start.IsNull() || new_end.IsNull()
             ? selection
             : SelectionFromTo(new_start, new_end, position);
}

// Returns user-select:contain boundary element of specified position.
// Because of we've not yet implemented "user-select:contain", we consider
// following elements having "user-select:contain"
//  - root editable
//  - inner editor of text control (<input> and <textarea>)
// Note: inner editor of readonly text control isn't content editable.
const Element* UserSelectContainBoundaryOf(const Position& position) {
  if (const TextControlElement* const text_control =
          EnclosingTextControl(position)) {
    const Element* const placeholder = text_control->PlaceholderElement();
    if (placeholder && placeholder->Contains(position.ComputeContainerNode())) {
      return nullptr;
    }
    // for <input readonly>. See http://crbug.com/185089
    return text_control->InnerEditorElement();
  }
  return RootEditableElementOf(position);
}

const LayoutObject* NearestOutOfFlowObject(const LayoutObject* object) {
  while (object && !object->IsOutOfFlowPositioned()) {
    object = object->ContainingBlock();
  }
  return object;
}

// Check if anchorNode and targetNode share the same neareast out-of-flow
// ancestor.
bool HaveSameOutOfFlowAncestor(const Node& anchor_node,
                               const Node& target_node) {
  const LayoutObject* const anchor_object = anchor_node.GetLayoutObject();
  const LayoutObject* const target_object = target_node.GetLayoutObject();
  return !anchor_object || !target_object ||
         NearestOutOfFlowObject(anchor_object) ==
             NearestOutOfFlowObject(target_object);
}

// The position of `result`, which is of a node, but in the text field or the
// editing host that `position` is in, if any. Null where the mouse is over what
// a selection does not go into.
PositionWithAffinity PositionRespectingEditingBoundary(
    const Position& position,
    const HitTestResult& result) {
  const Node& target_node = *result.InnerPossiblyPseudoNode();
  const LayoutObject* const target_object = target_node.GetLayoutObject();
  if (!target_object) {
    return PositionWithAffinity();
  }

  const Element* const editable_element = UserSelectContainBoundaryOf(position);
  if (!editable_element) {
    const bool stays_out =
        position.IsNotNull() && !target_object->Style().IsSelectable() &&
        !HaveSameOutOfFlowAncestor(*position.AnchorNode(), target_node);
    return stays_out ? PositionWithAffinity() : result.GetPosition();
  }
  if (editable_element->Contains(&target_node)) {
    return result.GetPosition();
  }

  const LayoutObject* const editable_object =
      editable_element->GetLayoutObject();
  if (!editable_object || !editable_object->Style().VisibleToHitTesting()) {
    return PositionWithAffinity();
  }

  // TODO(yosin): Is this kIgnoreTransforms correct here?
  constexpr MapCoordinatesFlags kFlags = {
      MapCoordinatesMode::kIgnoreTransforms};
  return PositionForPoint(
      *editable_object,
      AbsoluteToLocalPoint(
          *editable_object,
          LocalToAbsolutePoint(*target_object, result.LocalPoint(), kFlags),
          kFlags));
}

// RangeSelectionAdjuster::RenderedPosition::CreateUncanonicalized(): the caret
// at `position` in its line, or null.
InlineCaretPosition CaretInLineAt(
    const PositionInFlatTreeWithAffinity& position) {
  if (position.IsNull() || !position.AnchorNode()->GetLayoutObject()) {
    return {};
  }
  const PositionInFlatTreeWithAffinity adjusted =
      ComputeInlineAdjustedPosition(position);
  return adjusted.IsNull()
             ? InlineCaretPosition()
             : ComputeInlineCaretPosition(ToPositionInDomTree(adjusted));
}

SelectionInFlatTree AdjustRangeAtBidiBoundary(
    const PositionInFlatTreeWithAffinity& anchor,
    const PositionInFlatTreeWithAffinity& focus) {
  SelectionInFlatTree selection = SelectionInFlatTree::FromBaseAndExtent(
      anchor.GetPosition(), focus.GetPosition());
  const std::optional<AdjustedRangeEnd> adjusted =
      AdjustForRangeSelection(CaretInLineAt(anchor), CaretInLineAt(focus));
  if (adjusted) {
    (adjusted->is_anchor ? selection.anchor : selection.focus) =
        CreateVisiblePosition(
            ToPositionInFlatTree(
                ToPositionInDomTreeWithAffinity(adjusted->position)
                    .GetPosition()))
            .GetPosition();
  }
  return selection;
}

}  // namespace

SelectionController::SelectionController(Document& document)
    : document_(&document) {}

SelectionController::~SelectionController() = default;

void SelectionController::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(original_anchor_node_);
}

FrameSelection& SelectionController::Selection() const {
  return document_->EnsureFrameSelection();
}

PositionInFlatTree SelectionController::OriginalAnchor() const {
  if (!original_anchor_node_) {
    return PositionInFlatTree();
  }
  if (original_anchor_type_ != PositionAnchorType::kOffsetInAnchor) {
    return PositionInFlatTree(original_anchor_node_.Get(),
                              original_anchor_type_);
  }
  return PositionInFlatTree::CreateWithoutValidation(*original_anchor_node_,
                                                     original_anchor_offset_);
}

void SelectionController::SetOriginalAnchor(
    const PositionInFlatTree& position) {
  original_anchor_node_ = position.AnchorNode();
  original_anchor_offset_ =
      position.IsOffsetInAnchor() ? position.OffsetInContainerNode() : 0;
  original_anchor_type_ = position.AnchorType();
}

void SelectionController::HandleSingleClick(const WebMouseEvent& mouse_event,
                                            const HitTestResult& result,
                                            const gfx::Point& point) {
  Node* const inner_node = result.InnerNode();
  const Node* const inner_pseudo = result.InnerPossiblyPseudoNode();
  if (!inner_node || !inner_node->GetLayoutObject() || !inner_pseudo ||
      !inner_pseudo->GetLayoutObject() || !mouse_down_may_start_select_) {
    return;
  }

  // Extend the selection if the Shift key is down, unless the click is in a
  // link or image.
  const bool extend_selection = IsExtendingSelection(mouse_event, result);

  PositionInFlatTreeWithAffinity position = VisiblePositionOf(result);
  if (position.IsNull()) {
    position = CreateVisiblePosition(
        PositionInFlatTree::FirstPositionInOrBeforeNode(*inner_node));
  }
  const VisibleSelectionInFlatTree selection =
      Selection().ComputeVisibleSelectionInFlatTree();

  // Don't restart the selection when the mouse is pressed on an
  // existing selection so we can allow for text dragging.
  if (!extend_selection && Selection().Contains(point)) {
    mouse_down_was_single_click_in_selection_ = true;
    return;
  }

  if (extend_selection && !selection.IsNone()) {
    const PositionInFlatTreeWithAffinity adjusted_position =
        AdjustPositionRespectUserSelectAll(inner_node, selection.Start(),
                                           selection.End(), position);
    const TextGranularity granularity = Selection().Granularity();
    UpdateSelectionForMouseDown(
        inner_node,
        adjusted_position.IsNull()
            ? selection.AsSelection()
            : ExtendSelectionAsDirectional(
                  adjusted_position, selection.AsSelection(), granularity),
        granularity);
    return;
  }

  // A listener of an event of the press or of the focus has selected something.
  if (selection_state_ == SelectionState::kExtendedSelection) {
    UpdateSelectionForMouseDown(inner_node, selection.AsSelection(),
                                TextGranularity::kCharacter);
    return;
  }

  // None where `position` is null.
  UpdateSelectionForMouseDown(
      inner_node,
      ExpandSelectionToRespectUserSelectAll(inner_node, CollapsedAt(position)),
      TextGranularity::kCharacter);
}

bool SelectionController::UpdateSelectionForMouseDown(
    Node* target_node,
    const SelectionInFlatTree& selection,
    TextGranularity granularity) {
  const auto is_valid = [this, &selection] {
    return selection.anchor.IsValidFor(*document_) &&
           selection.focus.IsValidFor(*document_);
  };
  if ((target_node && &target_node->GetDocument() != document_.Get()) ||
      !is_valid() || IsNonSelectable(target_node)) {
    return false;
  }

  // A listener can take the frame, its document or an end of `selection` away.
  if (!DispatchSelectStart(target_node) || !Selection().IsAvailable() ||
      !is_valid()) {
    return false;
  }

  document_->UpdateStyleAndLayout();
  const SelectionInFlatTree visible_selection =
      VisibleSelectionInFlatTree(selection).AsSelection();
  selection_state_ = visible_selection.IsRange()
                         ? SelectionState::kExtendedSelection
                         : SelectionState::kPlacedCaret;
  SetSelectionIfNeeded(visible_selection, granularity,
                       EndPointsAdjustment::kNone);
  return true;
}

WebInputEventResult SelectionController::UpdateSelectionForMouseDrag(
    const HitTestResult& result) {
  if (!mouse_down_may_start_select_) {
    return WebInputEventResult::kNotHandled;
  }
  Node* const target = result.InnerPossiblyPseudoNode();
  if (!target) {
    return WebInputEventResult::kNotHandled;
  }

  document_->UpdateStyleAndLayout();
  const PositionInFlatTreeWithAffinity target_position =
      Selection().SelectionHasFocus()
          ? CreateVisiblePosition(
                ToPositionInFlatTree(PositionRespectingEditingBoundary(
                    Selection().ComputeVisibleSelectionInDomTree().Start(),
                    result)))
          : PositionInFlatTreeWithAffinity();
  // Don't modify the selection if we're not on a node.
  if (target_position.IsNull()) {
    return WebInputEventResult::kNotHandled;
  }

  // Restart the selection if this is the first mouse move. This work is usually
  // done in HandleMousePressEvent(), but not if the mouse press was on an
  // existing selection.
  if (selection_state_ == SelectionState::kHaveNotStartedSelection &&
      !DispatchSelectStart(target)) {
    return WebInputEventResult::kHandledApplication;
  }

  // |DispatchSelectStart()| can take the frame or the document away or
  // invalidate |target_position|.
  if (!Selection().IsAvailable() ||
      !target_position.GetPosition().IsValidFor(*document_)) {
    return WebInputEventResult::kNotHandled;
  }
  // A listener may have changed the document.
  document_->UpdateStyleAndLayout();

  const bool should_extend_selection =
      selection_state_ == SelectionState::kExtendedSelection;
  // Always extend selection here because it's caused by a mouse drag
  selection_state_ = SelectionState::kExtendedSelection;

  const VisibleSelectionInFlatTree visible_selection =
      Selection().ComputeVisibleSelectionInFlatTree();
  if (visible_selection.IsNone()) {
    return WebInputEventResult::kNotHandled;
  }

  const TextGranularity granularity = Selection().Granularity();
  const PositionInFlatTreeWithAffinity adjusted_position =
      AdjustPositionRespectUserSelectAll(target, visible_selection.Start(),
                                         visible_selection.End(),
                                         target_position);
  const SelectionInFlatTree adjusted_selection =
      should_extend_selection
          ? ExtendSelectionAsDirectional(
                adjusted_position, visible_selection.AsSelection(), granularity)
          : CollapsedAt(adjusted_position);

  // When |adjusted_selection| is caret, it's already canonical. No need to re-
  // canonicalize it.
  const SelectionInFlatTree new_visible_selection =
      adjusted_selection.IsRange()
          ? VisibleSelectionInFlatTree(adjusted_selection).AsSelection()
          : adjusted_selection;
  if (new_visible_selection.IsNone()) {
    // See http://crbug.com/1412880
    return WebInputEventResult::kNotHandled;
  }
  SetSelectionIfNeeded(new_visible_selection, granularity,
                       EndPointsAdjustment::kAtBidiBoundary);
  return WebInputEventResult::kHandledSystem;
}

void SelectionController::SetSelectionIfNeeded(
    const SelectionInFlatTree& new_selection,
    TextGranularity granularity,
    EndPointsAdjustment adjustment) {
  const PositionInFlatTree anchor_position = OriginalAnchor();
  const PositionInFlatTreeWithAffinity original_anchor =
      anchor_position.IsConnected() ? CreateVisiblePosition(anchor_position)
                                    : PositionInFlatTreeWithAffinity();
  const PositionInFlatTreeWithAffinity anchor =
      original_anchor.IsNotNull() ? original_anchor
                                  : CreateVisiblePosition(new_selection.anchor);
  const PositionInFlatTreeWithAffinity focus =
      CreateVisiblePosition(new_selection.focus);
  const SelectionInFlatTree adjusted_selection =
      adjustment == EndPointsAdjustment::kAtBidiBoundary
          ? AdjustRangeAtBidiBoundary(anchor, focus)
          : SelectionInFlatTree::FromBaseAndExtent(anchor.GetPosition(),
                                                   focus.GetPosition());

  SelectionInFlatTree selection = new_selection;
  if (adjusted_selection.anchor != anchor.GetPosition() ||
      adjusted_selection.focus != focus.GetPosition()) {
    SetOriginalAnchor(anchor.GetPosition());
    selection.anchor = adjusted_selection.anchor;
    selection.focus = adjusted_selection.focus;
  } else if (original_anchor.IsNotNull()) {
    if (CreateVisiblePosition(
            Selection().ComputeVisibleSelectionInFlatTree().Anchor())
            .GetPosition() ==
        CreateVisiblePosition(new_selection.anchor).GetPosition()) {
      selection.anchor = original_anchor.GetPosition();
    }
    SetOriginalAnchor(PositionInFlatTree());
  }

  // If selection has not changed we do not clear editing style.
  if (Selection().ComputeVisibleSelectionInFlatTree().AsSelection() ==
      VisibleSelectionInFlatTree(selection).AsSelection()) {
    return;
  }
  Selection().SetSelection(ToSelectionInDomTree(selection),
                           SelectionFocus::kSet, SetSelectionBy::kSystem,
                           granularity);
}

bool SelectionController::HandleDoubleClick(const WebMouseEvent& mouse_event,
                                            const HitTestResult& result) {
  if (!Selection().IsAvailable() ||
      mouse_event.button != WebPointerProperties::Button::kLeft) {
    return false;
  }

  if (Selection().ComputeVisibleSelectionInDomTree().IsRange()) {
    // A double-click when range is already selected
    // should not change the selection.  So, do not call
    // SelectClosestWord(), but do set selection_state_ to prevent
    // HandleMouseReleaseEvent() from setting caret selection.
    selection_state_ = SelectionState::kExtendedSelection;
  } else if (mouse_down_may_start_select_) {
    SelectClosestWord(result);
  }
  return true;
}

void SelectionController::SelectClosestWord(const HitTestResult& result) {
  Node* const inner_node = result.InnerPossiblyPseudoNode();
  if (!inner_node || !inner_node->GetLayoutObject() ||
      IsNonSelectable(inner_node)) {
    return;
  }
  const PositionInFlatTreeWithAffinity position = VisiblePositionOf(result);
  if (position.IsNull()) {
    return;
  }
  const SelectionInFlatTree new_selection =
      ExpandWithGranularity(position, TextGranularity::kWord);
  if (new_selection.IsNone()) {
    return;
  }
  // The second click of a row takes the white space after the word, on Windows.
  UpdateSelectionForMouseDown(
      inner_node,
      ExpandSelectionToRespectUserSelectAll(
          inner_node, AdjustSelectionWithTrailingWhitespace(new_selection)),
      TextGranularity::kWord);
}

bool SelectionController::HandleTripleClick(const WebMouseEvent& mouse_event,
                                            const HitTestResult& result) {
  if (!Selection().IsAvailable() ||
      mouse_event.button != WebPointerProperties::Button::kLeft) {
    return false;
  }

  Node* const inner_node = result.InnerNode();
  const Node* const inner_pseudo = result.InnerPossiblyPseudoNode();
  if (!inner_node || !inner_node->GetLayoutObject() || !inner_pseudo ||
      !inner_pseudo->GetLayoutObject() || !mouse_down_may_start_select_) {
    return false;
  }

  const PositionInFlatTreeWithAffinity position = VisiblePositionOf(result);
  return UpdateSelectionForMouseDown(
      inner_node,
      AdjustSelectionByUserSelect(
          *inner_node,
          position.IsNull()
              ? SelectionInFlatTree()
              : ExpandWithGranularity(position, TextGranularity::kParagraph)),
      TextGranularity::kParagraph);
}

bool SelectionController::HandleMousePressEvent(
    const WebMouseEvent& mouse_event,
    const HitTestResult& result,
    const gfx::Point& point) {
  // If we got the event back, that must mean it wasn't prevented,
  // so it's allowed to start a drag or selection if it wasn't in a scrollbar.
  // No pseudo-element with an activation behavior, such as ::scroll-marker, has
  // a box here.
  mouse_down_may_start_select_ = CanMouseDownStartSelect(result.InnerNode()) ||
                                 IsSelectionOverLink(mouse_event, result);
  mouse_down_was_single_click_in_selection_ = false;

  if (mouse_event.click_count >= 3) {
    return HandleTripleClick(mouse_event, result);
  }
  if (mouse_event.click_count == 2) {
    return HandleDoubleClick(mouse_event, result);
  }
  HandleSingleClick(mouse_event, result, point);
  return false;
}

WebInputEventResult SelectionController::HandleMouseDraggedEvent(
    const HitTestResult& result,
    const gfx::Point& mouse_down_pos) {
  if (!Selection().IsAvailable()) {
    return WebInputEventResult::kNotHandled;
  }
  if (selection_state_ != SelectionState::kExtendedSelection) {
    if (const LayoutView* const view = document_->GetLayoutView()) {
      const HitTestLocation location{PhysicalOffset(mouse_down_pos)};
      HitTestResult mouse_down_result(
          HitTestRequest(HitTestRequest::kReadOnly | HitTestRequest::kActive),
          location);
      HitTestView(*view, location, mouse_down_result);
      UpdateSelectionForMouseDrag(mouse_down_result);
    }
  }
  return UpdateSelectionForMouseDrag(result);
}

bool SelectionController::HandleMouseReleaseEvent(
    const WebMouseEvent& mouse_event,
    const HitTestResult& result,
    bool has_moved) {
  if (!Selection().IsAvailable()) {
    return false;
  }

  bool handled = false;
  mouse_down_may_start_select_ = false;
  // Clear the selection if the mouse didn't move after the last mouse
  // press and it's not a context menu click.  We do this so when clicking
  // on the selection, the selection goes away.  However, if we are
  // editing, place the caret.
  if (mouse_down_was_single_click_in_selection_ &&
      selection_state_ != SelectionState::kExtendedSelection && !has_moved &&
      Selection().ComputeVisibleSelectionInDomTree().IsRange() &&
      mouse_event.button != WebPointerProperties::Button::kRight) {
    const Node* const node = result.InnerNode();
    const SelectionInFlatTree new_selection =
        node && node->GetLayoutObject() && IsEditable(*node)
            ? CollapsedAt(VisiblePositionOf(result))
            : SelectionInFlatTree();
    if (Selection().ComputeVisibleSelectionInFlatTree().AsSelection() !=
        VisibleSelectionInFlatTree(new_selection).AsSelection()) {
      Selection().SetSelection(ToSelectionInDomTree(new_selection),
                               SelectionFocus::kSet);
    }
    handled = true;
  }

  // The focus that the caret brought may have taken the frame away.
  if (Selection().IsAvailable()) {
    Selection().NotifyTextControlOfSelectionChange(SetSelectionBy::kUser);
  }
  return handled;
}

void SelectionController::PassMousePressEventToSubframe(
    const HitTestResult& result,
    const gfx::Point& point) {
  document_->UpdateStyleAndLayout();
  // If we're clicking into a frame that is selected, the frame will appear
  // greyed out even though we're clicking on the selection.  This looks
  // really strange (having the whole frame be greyed out), so we deselect the
  // selection.
  if (!Selection().IsAvailable() || !Selection().Contains(point)) {
    return;
  }
  Selection().SetSelection(
      ToSelectionInDomTree(CollapsedAt(VisiblePositionOf(result))),
      SelectionFocus::kSet);
}

void SelectionController::NotifySelectionChanged() {
  const SelectionInDomTree selection = Selection().GetSelectionInDomTree();
  if (selection.IsNone()) {
    selection_state_ = SelectionState::kHaveNotStartedSelection;
  } else {
    selection_state_ = selection.IsCaret() ? SelectionState::kPlacedCaret
                                           : SelectionState::kExtendedSelection;
  }
}

bool IsSelectionOverLink(const WebMouseEvent& mouse_event,
                         const HitTestResult& result) {
  return (mouse_event.modifiers & WebInputEvent::kAltKey) != 0 &&
         IsOverLink(result);
}

bool IsExtendingSelection(const WebMouseEvent& mouse_event,
                          const HitTestResult& result) {
  return (mouse_event.modifiers & WebInputEvent::kShiftKey) != 0 &&
         !IsOverLink(result) && !IsOverImage(result) &&
         !IsUserNodeDraggable(result);
}

}  // namespace mitto
