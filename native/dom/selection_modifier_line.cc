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
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/editing/selection_modifier_line.cc

#include "mitto/dom/selection_modifier_line.h"

#include <stdint.h>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_strategy.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/inline_box_position.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/geometry/physical_offset.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/geometry/logical_rect.h"
#include "mitto/layout/geometry/logical_size.h"
#include "mitto/layout/geometry/physical_rect.h"
#include "mitto/layout/geometry/writing_mode_converter.h"
#include "mitto/layout/inline/fragment_item.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/line_utils.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_text.h"
#include "mitto/layout/layout_text_fragment.h"
#include "mitto/layout/map_coordinates.h"
#include "mitto/layout/map_coordinates_flags.h"
#include "mitto/layout/position_for_point.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

enum class Way : uint8_t { kUp, kDown };

// Lines. Each function takes or gives a cursor at a line box, or a null one for
// none, which is Blink's AbstractLineBox.

InlineCursor LineAt(const PositionInFlatTreeWithAffinity& position) {
  if (position.IsNull() || !position.AnchorNode()->GetLayoutObject()) {
    return InlineCursor();
  }
  const PositionWithAffinity adjusted =
      ToPositionInDomTree(ComputeInlineAdjustedPosition(position));
  return adjusted.IsNotNull() ? ContainingLineBoxOf(adjusted) : InlineCursor();
}

bool CanBeCaretContainer(const InlineCursor& line) {
  // We want to skip zero height boxes.
  if (line.Current().IsEmptyLineBox() ||
      !ToLogicalSize(line.Current().Size(),
                     line.Current().Style().GetWritingMode())
           .block_size) {
    return false;
  }
  // This goes on to the end of the block, in Blink too: a line without such a
  // node is skipped only where no later line has one.
  for (InlineCursor cursor(line); cursor; cursor.MoveToNext()) {
    const InlineCursorPosition& current = cursor.Current();
    // Pseudo-elements (like ::before/::after) don't have DOM nodes that can be
    // used for caret positioning. Skip lines that only contain pseudo-elements
    // to ensure we find a valid caret position.
    if (current.GetLayoutObject() && current.IsInlineLeaf() &&
        current.GetLayoutObject()->NonPseudoNode()) {
      return true;
    }
  }
  return false;
}

// The line after or before `line` in its block, if a caret may be in it.
InlineCursor AdjacentLine(const InlineCursor& line, Way way) {
  InlineCursor adjacent_line = line;
  do {
    if (way == Way::kDown) {
      adjacent_line.MoveToNextIncludingFragmentainer();
    } else {
      adjacent_line.MoveToPreviousIncludingFragmentainer();
    }
  } while (adjacent_line &&
           (!adjacent_line.Current().IsLineBox() ||
            adjacent_line.CurrentItem()->IsRubyAnnotationLine()));
  if (!adjacent_line || adjacent_line.CurrentItem()->IsBlockInInline() ||
      !CanBeCaretContainer(adjacent_line)) {
    return InlineCursor();
  }
  return adjacent_line;
}

PhysicalOffset AbsoluteLineDirectionPointToLocalPointInBlock(
    const InlineCursor& line,
    LayoutUnit line_direction_point) {
  const LayoutBlockFlow& containing_block = *line.GetLayoutBlockFlow();
  // TODO(yosin): Is kIgnoreTransforms correct here?
  PhysicalOffset absolute_block_point =
      LocalToAbsolutePoint(containing_block, PhysicalOffset(),
                           {MapCoordinatesMode::kIgnoreTransforms});
  if (containing_block.IsScrollContainer()) {
    absolute_block_point -= ScrolledContentOffset(containing_block);
  }

  const PhysicalOffset line_offset = line.Current().OffsetInContainerFragment();
  if (containing_block.IsHorizontalWritingMode()) {
    return PhysicalOffset(line_direction_point - absolute_block_point.left,
                          line_offset.top);
  }
  return PhysicalOffset(line_offset.left,
                        line_direction_point - absolute_block_point.top);
}

bool IsEditableItem(const InlineCursor& cursor) {
  const LayoutObject* const layout_object = cursor.Current().GetLayoutObject();
  return layout_object && layout_object->GetNode() &&
         IsEditable(*layout_object->GetNode());
}

// The position at `point` of the block in the text or atomic inline of `line`
// that is the nearest to it, or null.
PositionInFlatTreeWithAffinity PositionForPointInLine(
    const InlineCursor& line,
    const PhysicalOffset& point,
    bool only_editable_leaves) {
  DCHECK(line.Current().IsLineBox());
  const PhysicalSize unit_square(LayoutUnit(1), LayoutUnit(1));
  const LayoutUnit inline_offset =
      WritingModeConverter({line.Current().Style().GetWritingMode(),
                            line.Current().BaseDirection()},
                           line.Current().Size())
          .ToLogical(point, unit_square)
          .inline_offset;
  InlineCursor closest_leaf_child;
  LayoutUnit closest_leaf_distance;
  for (InlineCursor cursor = line.CursorForDescendants(); cursor;
       cursor.MoveToNext()) {
    if (!cursor.Current().GetLayoutObject() ||
        !cursor.Current().IsInlineLeaf()) {
      continue;
    }
    if (only_editable_leaves && !IsEditableItem(cursor)) {
      // This condition allows us to move editable to editable with skipping
      // non-editable element.
      // [1] editing/selection/modify_move/move_backward_line_table.html
      continue;
    }

    const LogicalRect rect = line.Current().ConvertChildToLogical(
        cursor.Current().RectInContainerFragment());
    const LayoutUnit inline_min = rect.offset.inline_offset;
    const LayoutUnit inline_max = inline_min + rect.size.inline_size;
    if (inline_offset >= inline_min && inline_offset < inline_max) {
      closest_leaf_child = cursor;
      break;
    }

    const LayoutUnit distance =
        inline_offset < inline_min ? inline_min - inline_offset
                                   : inline_offset - inline_max + LayoutUnit(1);
    if (!closest_leaf_child || distance < closest_leaf_distance) {
      closest_leaf_child = cursor;
      closest_leaf_distance = distance;
    }
  }
  const Node* const node =
      closest_leaf_child ? closest_leaf_child.Current().GetNode() : nullptr;
  if (!node) {
    return PositionInFlatTreeWithAffinity();
  }
  if (EditingIgnoresContent(*node)) {
    return PositionInFlatTreeWithAffinity(
        PositionInFlatTree::BeforeNode(*node));
  }
  return ToPositionInFlatTree(
      PositionForPointInChild(closest_leaf_child, point));
}

// When the caret is inside an atomic inline element (e.g., inline-block),
// escapes to the outer formatting context to find the adjacent line.
InlineCursor AdjacentLineOfAtomicInline(const PositionInFlatTree& position,
                                        Way way) {
  const LayoutBlockFlow* const context =
      InlineFormattingContextOf(ToPositionInDomTree(position));
  if (!context || !context->IsInline()) {
    return InlineCursor();
  }
  const Node* const atomic_inline_node = context->NonPseudoNode();
  if (!atomic_inline_node) {
    return InlineCursor();
  }
  const InlineCursor line = LineAt(PositionInFlatTreeWithAffinity(
      way == Way::kDown ? PositionInFlatTree::AfterNode(*atomic_inline_node)
                        : PositionInFlatTree::BeforeNode(*atomic_inline_node)));
  return line ? AdjacentLine(line, way) : InlineCursor();
}

// Leaves of the flat tree.

bool IsAtomicNodeInFlatTree(const Node& node) {
  return !FlatTreeTraversal::HasChildren(node) || EditingIgnoresContent(node);
}

const Node* PreviousNodeConsideringAtomicNodes(const Node& start) {
  const Node* node = FlatTreeTraversal::PreviousSibling(start);
  if (!node) {
    return FlatTreeTraversal::Parent(start);
  }
  while (!IsAtomicNodeInFlatTree(*node)) {
    node = FlatTreeTraversal::LastChild(*node);
  }
  return node;
}

const Node* NextNodeConsideringAtomicNodes(const Node& start) {
  return IsAtomicNodeInFlatTree(start)
             ? FlatTreeTraversal::NextSkippingChildren(start)
             : FlatTreeTraversal::FirstChild(start);
}

// The next leaf node that way, or null if there are no more. Delivers leaf
// nodes as if the whole DOM tree were a linear chain of its leaf nodes.
const Node* AdjacentLeafWithEditability(const Node& start,
                                        Way way,
                                        bool editable) {
  const auto adjacent_node = way == Way::kDown
                                 ? NextNodeConsideringAtomicNodes
                                 : PreviousNodeConsideringAtomicNodes;
  const Node* node = adjacent_node(start);
  while (node &&
         (!IsAtomicNodeInFlatTree(*node) || IsEditable(*node) != editable)) {
    node = adjacent_node(*node);
  }
  return node;
}

bool IsNodeInSameLine(const Node& node,
                      const PositionInFlatTreeWithAffinity& position) {
  return !node.GetLayoutObject() ||
         InSameLine(CreateVisiblePosition(
                        PositionInFlatTree::FirstPositionInOrBeforeNode(node)),
                    position);
}

uint32_t CaretMinOffset(const Node& node) {
  const auto* const layout_text =
      DynamicTo<LayoutText>(AssociatedLayoutObjectOf(node, 0));
  return layout_text ? layout_text->CaretMinOffset() : 0;
}

// The last place in `node` for a caret that comes up to it, or the first for
// one that comes down.
PositionInFlatTree CandidateIn(const Node& node, Way way) {
  if (way == Way::kDown) {
    return PositionInFlatTree::EditingPositionOf(&node, CaretMinOffset(node));
  }
  return IsHTMLElementNamed(node, u"br")
             ? PositionInFlatTree::BeforeNode(node)
             : PositionInFlatTree::EditingPositionOf(
                   &node, EditingStrategy::CaretMaxOffset(node));
}

// The nearest such place that is on another line than `position`, by the leaves
// from `node` on, in the same editing host, or null.
PositionInFlatTree CandidateInAdjacentLine(
    const Node& node,
    const PositionInFlatTreeWithAffinity& position,
    Way way) {
  const Node* const highest_root = HighestEditableRoot(position.GetPosition());
  const bool editable =
      way == Way::kDown
          ? IsEditable(*position.GetPosition().ComputeContainerNode())
          : IsEditable(node);
  const Node* leaf = AdjacentLeafWithEditability(node, way, editable);
  while (leaf && IsNodeInSameLine(*leaf, position)) {
    leaf = AdjacentLeafWithEditability(*leaf, way, editable);
  }

  for (; leaf; leaf = AdjacentLeafWithEditability(*leaf, way, editable)) {
    if (HighestEditableRoot(PositionInFlatTree::FirstPositionInOrBeforeNode(
            *leaf)) != highest_root) {
      break;
    }
    const PositionInFlatTree candidate = CandidateIn(*leaf, way);
    if (IsVisuallyEquivalentCandidate(candidate)) {
      return candidate;
    }
  }
  return PositionInFlatTree();
}

// The leaf that a walk to another line starts from.
const Node& StartOfWalk(const PositionInFlatTree& position, Way way) {
  const Node* node = position.AnchorNode();
  // FIXME: We need do the same in previousLinePosition.
  if (way == Way::kDown) {
    if (const Node* const child = FlatTreeTraversal::ChildAt(
            *node, position.ComputeEditingOffset())) {
      return *child;
    }
    while (const Node* const last_child = FlatTreeTraversal::LastChild(*node)) {
      node = last_child;
    }
  }
  return *node;
}

PositionInFlatTreeWithAffinity AdjacentLinePosition(
    const PositionInFlatTreeWithAffinity& position_with_affinity,
    LayoutUnit line_direction_point,
    Way way) {
  const PositionInFlatTree& position = position_with_affinity.GetPosition();
  if (position.IsNull() || !position.AnchorNode()->GetLayoutObject()) {
    return PositionInFlatTreeWithAffinity();
  }

  InlineCursor line = LineAt(position_with_affinity);
  if (line) {
    line = AdjacentLine(line, way);
  }
  if (!line) {
    line = AdjacentLineOfAtomicInline(position, way);
  }
  if (!line) {
    const PositionInFlatTree candidate = CandidateInAdjacentLine(
        StartOfWalk(position, way), position_with_affinity, way);
    if (candidate.IsNotNull()) {
      line = LineAt(CreateVisiblePosition(candidate));
      if (!line) {
        // TODO(editing-dev): Investigate if this is correct for a null visible
        // position of `candidate`.
        return PositionInFlatTreeWithAffinity(candidate);
      }
    }
  }

  const bool is_editable = IsEditablePosition(position);
  if (line) {
    // FIXME: Can be wrong for multi-column layout and with transforms.
    const PositionInFlatTreeWithAffinity candidate =
        PositionForPointInLine(line,
                               AbsoluteLineDirectionPointToLocalPointInBlock(
                                   line, line_direction_point),
                               /*only_editable_leaves=*/is_editable);
    if (candidate.IsNotNull()) {
      // If the current position is inside an editable position, then the next
      // shouldn't end up inside non-editable as that would cross the editing
      // boundaries which would be an invalid selection. Another editing host in
      // the same block is as good as this one, in Blink too.
      if (is_editable && !IsEditablePosition(candidate.GetPosition())) {
        return PositionInFlatTreeWithAffinity(
            way == Way::kDown
                ? AdjustForwardPositionToAvoidCrossingEditingBoundaries(
                      candidate.GetPosition(), position)
                : AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
                      candidate.GetPosition(), position));
      }
      return candidate;
    }
  }

  // Could not find such a line. This means we must already be on the first line
  // or the last. Move to the start or the end of the content in this block,
  // which effectively moves us to that of the line we're on.
  const Node& node = *position.AnchorNode();
  const Element* const root_element =
      IsEditable(node) ? RootEditableElementOf(node)
                       : node.GetDocument().DocumentElement();
  if (!root_element) {
    return PositionInFlatTreeWithAffinity();
  }
  return PositionInFlatTreeWithAffinity(
      way == Way::kDown
          ? PositionInFlatTree::LastPositionInNode(*root_element)
          : PositionInFlatTree::FirstPositionInNode(*root_element));
}

}  // namespace

PositionInFlatTreeWithAffinity NextLinePosition(
    const PositionInFlatTreeWithAffinity& position,
    LayoutUnit line_direction_point) {
  return AdjacentLinePosition(position, line_direction_point, Way::kDown);
}

PositionInFlatTreeWithAffinity PreviousLinePosition(
    const PositionInFlatTreeWithAffinity& position,
    LayoutUnit line_direction_point) {
  return AdjacentLinePosition(position, line_direction_point, Way::kUp);
}

}  // namespace mitto
