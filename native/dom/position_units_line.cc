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
// Upstream: third_party/blink/renderer/core/editing/visible_units_line.cc

#include <stdint.h>

#include <optional>
#include <string>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/inline_box_position.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/text_segments.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/inline/inline_caret_position.h"
#include "mitto/layout/inline/inline_cursor.h"
#include "mitto/layout/inline/inline_node_data.h"
#include "mitto/layout/inline/line_utils.h"
#include "mitto/layout/inline/offset_mapping.h"
#include "mitto/layout/layout_block_flow.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/position_for_point.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

namespace {

PositionInFlatTreeWithAffinity AdjustForward(
    const PositionInFlatTreeWithAffinity& position,
    const PositionInFlatTree& anchor) {
  const PositionInFlatTree adjusted =
      AdjustForwardPositionToAvoidCrossingEditingBoundaries(
          position.GetPosition(), anchor);
  return adjusted == position.GetPosition()
             ? position
             : PositionInFlatTreeWithAffinity(adjusted);
}

PositionInFlatTreeWithAffinity AdjustBackward(
    const PositionInFlatTreeWithAffinity& position,
    const PositionInFlatTree& anchor) {
  const PositionInFlatTree adjusted =
      AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
          position.GetPosition(), anchor);
  return adjusted == position.GetPosition()
             ? position
             : PositionInFlatTreeWithAffinity(adjusted);
}

// Whether `editable_root` holds the node that `position` is in, which a null
// position has none of.
bool ContainsPosition(const Node& editable_root,
                      const PositionInFlatTree& position) {
  const Node* const container = position.ComputeContainerNode();
  return container && editable_root.IsInclusiveAncestorOf(*container);
}

PositionWithAffinity AdjustForSoftLineWrap(
    const InlineCursorPosition& line_box,
    const PositionWithAffinity& position) {
  DCHECK(line_box.IsLineBox());
  if (position.IsNull() || !line_box.Style().NeedsTrailingSpace() ||
      !line_box.HasSoftWrapToNextLine()) {
    return position;
  }
  // Returns a position after first space causing soft line wrap for editable.
  const std::optional<uint32_t> offset =
      TextContentOffsetOf(position.GetPosition());
  if (!offset) {
    return position;
  }
  const InlineNodeData& data =
      *InlineFormattingContextOf(position.GetPosition())->GetInlineNodeData();
  const std::u16string& text = data.text_content;
  if (*offset == text.size()) {
    return position;
  }
  const std::optional<OffsetMapping::DOMPosition> adjusted_position =
      data.offset_mapping->GetFirstPosition(*offset + 1);
  if (!adjusted_position || !adjusted_position->node->IsTextNode() ||
      !adjusted_position->node->GetLayoutObject()
           ->Style()
           .IsCollapsibleWhiteSpace(text[*offset])) {
    return position;
  }
  // See TryResolveInlineCaretPositionInTextFragment() to locate upstream
  // position of caret after soft line wrap space.
  return PositionWithAffinity(
      Position(adjusted_position->node, adjusted_position->offset),
      TextAffinity::kUpstream);
}

// Whether `position` is anchored at a block with inline children (e.g. "div@0"
// before a leading <wbr> run in an editable <div>). `OffsetMapping` cannot map
// such positions, and adjusting them may end up inside a nested inline
// formatting context (e.g. an inline-flex atomic inline), resolving the
// boundary of the wrong line. They need to be re-anchored to the equivalent
// caret position first. See https://crbug.com/40765041.
bool NeedsCaretNormalization(const PositionInFlatTree& position) {
  if (position.IsNull() || position.IsBeforeAnchor() ||
      position.IsAfterAnchor() || position.AnchorNode()->IsTextNode()) {
    return false;
  }
  const LayoutObject* const layout_object =
      position.AnchorNode()->GetLayoutObject();
  return layout_object && layout_object->IsLayoutBlockFlow();
}

// There are visible positions at offset 0 in blocks without line boxes, like
// empty editable blocks and bordered blocks.
bool IsAtStartOfBlockWithoutLines(const PositionInFlatTree& position) {
  const LayoutObject* const layout_object =
      position.AnchorNode()->GetLayoutObject();
  return layout_object && layout_object->IsLayoutBlock() &&
         !position.ComputeEditingOffset();
}

// The end that `end_of_line` gives of the line that a caret at `position` is
// on, or null.
PositionInFlatTreeWithAffinity EndPositionForLine(
    const PositionInFlatTreeWithAffinity& position,
    PositionWithAffinity (*end_of_line)(const InlineCursor& line_box)) {
  if (position.IsNull()) {
    return PositionInFlatTreeWithAffinity();
  }
  const PositionWithAffinity adjusted =
      ToPositionInDomTree(ComputeInlineAdjustedPosition(position));
  if (!InlineFormattingContextOf(adjusted.GetPosition())) {
    return IsAtStartOfBlockWithoutLines(position.GetPosition())
               ? position
               : PositionInFlatTreeWithAffinity();
  }

  const InlineCaretPosition caret_position =
      ComputeInlineCaretPosition(adjusted);
  if (caret_position.IsNull()) {
    // TODO(crbug.com/947593): Support ComputeInlineCaretPosition() on content
    // hidden by 'text-overflow:ellipsis' so that we always have a non-null
    // `caret_position` here.
    return PositionInFlatTreeWithAffinity();
  }
  InlineCursor line_box = caret_position.cursor;
  line_box.MoveToContainingLine();
  DCHECK(line_box.Current().IsLineBox());
  return ToPositionInFlatTree(end_of_line(line_box));
}

PositionInFlatTreeWithAffinity StartOfLineBoxAt(
    const PositionInFlatTreeWithAffinity& position) {
  return EndPositionForLine(position, PositionForStartOfLine);
}

PositionInFlatTreeWithAffinity EndOfLineBoxAt(
    const PositionInFlatTreeWithAffinity& position) {
  return EndPositionForLine(position, [](const InlineCursor& line_box) {
    return AdjustForSoftLineWrap(line_box.Current(),
                                 PositionForEndOfLine(line_box));
  });
}

bool IsInlineBlock(const LayoutBlockFlow* block_flow) {
  return block_flow && block_flow->Style().Display() == EDisplay::kInlineBlock;
}

}  // namespace

PositionInFlatTreeWithAffinity StartOfLine(
    const PositionInFlatTreeWithAffinity& position) {
  // TODO: this is the current behavior that might need to be fixed.
  // Please refer to https://bugs.webkit.org/show_bug.cgi?id=49107 for detail.
  return AdjustBackward(StartOfLineBoxAt(position), position.GetPosition());
}

PositionInFlatTreeWithAffinity EndOfLine(
    const PositionInFlatTreeWithAffinity& position) {
  // TODO(yosin) this is the current behavior that might need to be fixed.
  // Please refer to https://bugs.webkit.org/show_bug.cgi?id=49107 for detail.
  return AdjustForward(EndOfLineBoxAt(position), position.GetPosition());
}

PositionInFlatTreeWithAffinity LogicalStartOfLine(
    const PositionInFlatTreeWithAffinity& position) {
  const PositionInFlatTree& passed_position = position.GetPosition();
  const PositionInFlatTreeWithAffinity start_of_line = StartOfLineBoxAt(
      NeedsCaretNormalization(passed_position)
          ? PositionInFlatTreeWithAffinity(
                MostBackwardCaretPosition(passed_position), position.Affinity())
          : position);

  if (const Node* const editable_root = HighestEditableRoot(passed_position)) {
    if (start_of_line.IsNull()) {
      // When the start-of-line position cannot be determined (e.g., because the
      // caret is in an empty inline element with no layout information), fall
      // back to the start of the enclosing block rather than the start of the
      // entire editable root. See https://crbug.com/41053053.
      for (const Node* node = passed_position.ComputeContainerNode();
           node && node != editable_root;
           node = FlatTreeTraversal::Parent(*node)) {
        if (node->GetLayoutObject() &&
            node->GetLayoutObject()->IsLayoutBlock()) {
          return PositionInFlatTreeWithAffinity(
              PositionInFlatTree::FirstPositionInNode(*node));
        }
      }
    }
    if (!ContainsPosition(*editable_root, start_of_line.GetPosition())) {
      return PositionInFlatTreeWithAffinity(
          PositionInFlatTree::FirstPositionInNode(*editable_root));
    }
  }
  return AdjustBackward(start_of_line, passed_position);
}

PositionInFlatTreeWithAffinity LogicalEndOfLine(
    const PositionInFlatTreeWithAffinity& position) {
  const PositionInFlatTree& passed_position = position.GetPosition();
  const PositionInFlatTreeWithAffinity end_of_line = EndOfLineBoxAt(
      NeedsCaretNormalization(passed_position)
          ? PositionInFlatTreeWithAffinity(
                MostForwardCaretPosition(passed_position), position.Affinity())
          : position);

  const Node* const editable_root = HighestEditableRoot(passed_position);
  if (editable_root &&
      !ContainsPosition(*editable_root, end_of_line.GetPosition())) {
    return PositionInFlatTreeWithAffinity(
        PositionInFlatTree::LastPositionInNode(*editable_root));
  }
  return AdjustForward(end_of_line, passed_position);
}

bool InSameLine(const PositionInFlatTreeWithAffinity& position1,
                const PositionInFlatTreeWithAffinity& position2) {
  if (position1.IsNull() || position2.IsNull()) {
    return false;
  }
  DCHECK_EQ(position1.GetDocument(), position2.GetDocument());

  const PositionWithAffinity dom_position1 = ToPositionInDomTree(position1);
  const PositionWithAffinity dom_position2 = ToPositionInDomTree(position2);
  const LayoutBlockFlow* const block1 =
      InlineFormattingContextOf(dom_position1.GetPosition());
  const LayoutBlockFlow* const block2 =
      InlineFormattingContextOf(dom_position2.GetPosition());
  if (block1 || block2) {
    if (IsInlineBlock(block1) || IsInlineBlock(block2)) {
      // All lines of an inline block count as one, in Blink too.
      if (InlineContentsBlockOf(position1.GetPosition()) !=
          InlineContentsBlockOf(position2.GetPosition())) {
        return false;
      }
    } else if (block1 != block2 ||
               !InSameLineBox(dom_position1, dom_position2)) {
      return false;
    }
    return RootEditableElementOf(position1.GetPosition()) ==
           RootEditableElementOf(position2.GetPosition());
  }

  const PositionInFlatTreeWithAffinity start_of_line1 = StartOfLine(position1);
  const PositionInFlatTreeWithAffinity start_of_line2 = StartOfLine(position2);
  if (start_of_line1 == start_of_line2) {
    return true;
  }
  const PositionInFlatTree canonicalized1 =
      CanonicalPositionOf(start_of_line1.GetPosition());
  return canonicalized1 == start_of_line2.GetPosition() ||
         canonicalized1 == CanonicalPositionOf(start_of_line2.GetPosition());
}

}  // namespace mitto
