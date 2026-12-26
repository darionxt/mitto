// Copyright 2016 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006 Apple Computer, Inc.  All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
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
// Upstream: third_party/blink/renderer/core/editing/selection_adjuster.cc
// Upstream: third_party/blink/renderer/core/editing/visible_selection.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units.cc
// Upstream: third_party/blink/renderer/core/editing/visible_units_line.cc
// Upstream: third_party/blink/renderer/core/editing/position_units.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc

#include "mitto/dom/selection_granularity.h"

#include <stddef.h>

#include <string>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/flat_tree.h"
#include "mitto/dom/node.h"
#include "mitto/dom/position.h"
#include "mitto/dom/position_units.h"
#include "mitto/dom/selection_adjuster.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text_iterator.h"
#include "mitto/dom/visible_position.h"
#include "mitto/dom/visible_units.h"
#include "mitto/layout/layout_object.h"
#include "third_party/icu/source/common/unicode/uchar.h"

namespace mitto {

namespace {

// Blink's functions of visible positions, which are not null where these ask.

bool IsStartOfLine(const PositionInFlatTreeWithAffinity& position) {
  return position.GetPosition() == StartOfLine(position).GetPosition();
}

bool IsEndOfLine(const PositionInFlatTreeWithAffinity& position) {
  return position.GetPosition() == EndOfLine(position).GetPosition();
}

PositionInFlatTreeWithAffinity VisibleStartOfParagraph(
    const PositionInFlatTreeWithAffinity& position) {
  return CreateVisiblePosition(StartOfParagraph(position.GetPosition()));
}

PositionInFlatTreeWithAffinity VisibleEndOfParagraph(
    const PositionInFlatTreeWithAffinity& position) {
  return CreateVisiblePosition(EndOfParagraph(position.GetPosition()));
}

bool IsEndOfParagraph(const PositionInFlatTreeWithAffinity& position) {
  return position.GetPosition() ==
         VisibleEndOfParagraph(position).GetPosition();
}

bool IsEndOfEditableOrNonEditableContent(
    const PositionInFlatTreeWithAffinity& position) {
  const PositionInFlatTree next =
      NextPositionOf(position, EditingBoundaryCrossingRule::kCanCross)
          .GetPosition();
  // The end of a text control's inner editor, too, which the DOM's version
  // finds as the end of its tree.
  return next.IsNull() ||
         (next.IsAfterAnchor() && IsTextControl(*next.AnchorNode()));
}

WordSide ChooseWordSide(const PositionInFlatTreeWithAffinity& position) {
  if (position.IsNull()) {
    return WordSide::kNextWordIfOnBoundary;
  }
  return IsEndOfEditableOrNonEditableContent(position) ||
                 (IsEndOfLine(position) && !IsStartOfLine(position) &&
                  !IsEndOfParagraph(position))
             ? WordSide::kPreviousWordIfOnBoundary
             : WordSide::kNextWordIfOnBoundary;
}

// Whether `node` is a table cell with nothing in it but perhaps one br, or that
// br.
bool IsEmptyTableCell(const Node* node) {
  // Find rendered node
  while (node && !node->GetLayoutObject()) {
    node = node->ParentNode();
  }
  if (!node) {
    return false;
  }

  // Make sure the rendered node is a table cell or <br>.
  // If it's a <br>, then the parent node has to be a table cell.
  const LayoutObject* layout_object = node->GetLayoutObject();
  if (layout_object->IsBR()) {
    layout_object = layout_object->Parent();
    if (!layout_object) {
      return false;
    }
  }
  if (!layout_object->IsTableCell()) {
    return false;
  }

  // Check that the table cell contains no child layoutObjects except for
  // perhaps a single <br>.
  const LayoutObject* const child_layout_object =
      layout_object->SlowFirstChild();
  return !child_layout_object ||
         (child_layout_object->IsBR() && !child_layout_object->NextSibling());
}

bool IsTableCell(const Node& node) {
  const LayoutObject* const layout_object = node.GetLayoutObject();
  return layout_object ? layout_object->IsTableCell()
                       : IsHTMLElementNamed(node, u"td") ||
                             IsHTMLElementNamed(node, u"th");
}

// EnclosingTableCell(): whether there is a table cell around `position`, in the
// editing host that it is in, if any.
bool IsInTableCell(const PositionInFlatTree& position) {
  if (position.IsNull()) {
    return false;
  }
  const Node* const root = HighestEditableRoot(position);
  for (const Node* node = position.AnchorNode(); node;
       node = FlatTreeTraversal::Parent(*node)) {
    if (root && !IsEditable(*node)) {
      continue;
    }
    if (IsTableCell(*node)) {
      return true;
    }
    if (node == root) {
      return false;
    }
  }
  return false;
}

const Node* TableElementJustBefore(const PositionInFlatTree& position) {
  const PositionInFlatTree upstream = MostBackwardCaretPosition(position);
  return IsDisplayInsideTable(upstream.AnchorNode()) &&
                 upstream.AtLastEditingPositionForNode()
             ? upstream.AnchorNode()
             : nullptr;
}

// Past the paragraph break after `end`, a visible position at the end of a
// paragraph, or `end` where there is none.
PositionInFlatTree IncludeParagraphBreak(
    const PositionInFlatTreeWithAffinity& end) {
  const PositionInFlatTreeWithAffinity after_break =
      NextPositionOf(end, EditingBoundaryCrossingRule::kCanCross);
  const Node* const table = TableElementJustBefore(after_break.GetPosition());
  if (!table) {
    return after_break.IsNull() ? end.GetPosition() : after_break.GetPosition();
  }

  if (!IsEnclosingBlock(*table)) {
    // There is no paragraph break after the last paragraph in the
    // last cell of an inline table.
    return end.GetPosition();
  }

  // The paragraph break after the last paragraph in the last cell of
  // a block table ends at the start of the paragraph after the table,
  // not at the position just after the table.
  const PositionInFlatTree next =
      NextPositionOf(after_break, EditingBoundaryCrossingRule::kCannotCross)
          .GetPosition();
  return next.IsNull() ? end.GetPosition() : next;
}

// General case: Select the word the caret is positioned inside of.
// If the caret is on the word boundary, select the word according to
// ChooseWordSide().
// Edge case: If the caret is after the last word in a soft-wrapped line
// or the last word in the document, select that last word
// (kPreviousWordIfOnBoundary).
// Edge case: If the caret is after the last word in a paragraph, select
// from the end of the last word to the line break (also
// kNextWordIfOnBoundary);
PositionInFlatTree EndOfWordOrParagraphBreak(
    const PositionInFlatTree& start,
    const PositionInFlatTreeWithAffinity& end) {
  const PositionInFlatTreeWithAffinity original_end =
      CreateVisiblePosition(end);
  if (original_end.IsNull() || !IsEndOfParagraph(original_end)) {
    return CreateVisiblePosition(
               EndOfWordPosition(end.GetPosition(),
                                 ChooseWordSide(original_end)))
        .GetPosition();
  }
  // If the end was in a table cell, we don't want the \t from between
  // cells or \n after the row, so return last word
  if (IsEmptyTableCell(start.AnchorNode()) ||
      IsInTableCell(original_end.GetPosition())) {
    return original_end.GetPosition();
  }
  // Select the paragraph break (the space from the end of a paragraph
  // to the start of the next one) to match TextEdit.
  return IncludeParagraphBreak(original_end);
}

// WTF's IsSpaceOrNewline().
bool IsSpaceOrNewline(char16_t character) {
  return character <= 0x7F
             ? character == u' ' || (character >= u'\t' && character <= u'\r')
             : u_charDirection(character) == U_WHITE_SPACE_NEUTRAL;
}

}  // namespace

PositionInFlatTree ComputeStartRespectingGranularity(
    const PositionInFlatTreeWithAffinity& start,
    TextGranularity granularity) {
  DCHECK(start.IsNotNull());
  switch (granularity) {
    case TextGranularity::kCharacter:
      return start.GetPosition();
    case TextGranularity::kWord:
      return CreateVisiblePosition(
                 StartOfWordPosition(
                     start.GetPosition(),
                     ChooseWordSide(CreateVisiblePosition(start))))
          .GetPosition();
    case TextGranularity::kParagraph: {
      const PositionInFlatTreeWithAffinity position =
          CreateVisiblePosition(start);
      if (position.IsNotNull() && IsStartOfLine(position) &&
          IsEndOfEditableOrNonEditableContent(position)) {
        return VisibleStartOfParagraph(
                   PreviousPositionOf(position.GetPosition(),
                                      EditingBoundaryCrossingRule::kCanCross))
            .GetPosition();
      }
      return VisibleStartOfParagraph(position).GetPosition();
    }
    case TextGranularity::kSentence:
    case TextGranularity::kLine:
    case TextGranularity::kSentenceBoundary:
    case TextGranularity::kLineBoundary:
    case TextGranularity::kParagraphBoundary:
    case TextGranularity::kDocumentBoundary:
      break;
  }
  NOTREACHED();
}

PositionInFlatTree ComputeEndRespectingGranularity(
    const PositionInFlatTree& start,
    const PositionInFlatTreeWithAffinity& end,
    TextGranularity granularity) {
  DCHECK(end.IsNotNull());
  switch (granularity) {
    case TextGranularity::kCharacter:
      return end.GetPosition();
    case TextGranularity::kWord:
      return EndOfWordOrParagraphBreak(start, end);
    case TextGranularity::kParagraph: {
      const PositionInFlatTreeWithAffinity paragraph_end =
          VisibleEndOfParagraph(CreateVisiblePosition(end));
      // If we're selecting within a table cell, constrain the selection
      // to stay within that cell to avoid including unwanted table structure
      return IsInTableCell(paragraph_end.GetPosition())
                 ? paragraph_end.GetPosition()
                 : IncludeParagraphBreak(paragraph_end);
    }
    case TextGranularity::kSentence:
    case TextGranularity::kLine:
    case TextGranularity::kSentenceBoundary:
    case TextGranularity::kLineBoundary:
    case TextGranularity::kParagraphBoundary:
    case TextGranularity::kDocumentBoundary:
      break;
  }
  NOTREACHED();
}

SelectionInFlatTree ExpandWithGranularity(
    const PositionInFlatTreeWithAffinity& position,
    TextGranularity granularity) {
  const PositionInFlatTreeWithAffinity caret(
      CreateVisiblePosition(position).GetPosition());
  if (caret.IsNull()) {
    return SelectionInFlatTree();
  }
  PositionInFlatTree start =
      ComputeStartRespectingGranularity(caret, granularity);
  if (start.IsNull()) {
    start = caret.GetPosition();
  }
  PositionInFlatTree end =
      ComputeEndRespectingGranularity(start, caret, granularity);
  if (end.IsNull()) {
    end = caret.GetPosition();
  }
  // ComputeAdjustedSelection(), of a caret.
  const EphemeralRangeInFlatTree range(start, end);
  SelectionInFlatTree selection =
      AdjustSelectionToAvoidCrossingEditingBoundaries(
          AdjustSelectionToAvoidCrossingShadowBoundaries(
              range.IsCollapsed()
                  ? SelectionInFlatTree::Collapsed(range.StartPosition())
                  : SelectionInFlatTree{range.StartPosition(),
                                        range.EndPosition()}));
  selection.affinity = position.Affinity();
  return AdjustSelectionType(selection);
}

PositionInFlatTree SkipWhitespace(const PositionInFlatTree& position) {
  // MakeSearchRange(): to the end of the block.
  const Node* const container = position.ComputeContainerNode();
  const Element* const block =
      container && container->GetDocument().DocumentElement()
          ? EnclosingBlockFlowElement(*container)
          : nullptr;
  if (!block) {
    return position;
  }
  const EphemeralRangeInFlatTree range(
      position, PositionInFlatTree::LastPositionInNode(*block));
  const std::u16string text = CaretText(range);
  size_t length = 0;
  while (length < text.size() && text[length] != u'\n' &&
         (IsSpaceOrNewline(text[length]) || text[length] == u'\u00A0')) {
    ++length;
  }
  return length ? PositionInCaretText(range, length - 1, CharacterSide::kAfter)
                : position;
}

}  // namespace mitto
