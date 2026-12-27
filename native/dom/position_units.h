// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009 Apple Inc. All rights
// reserved.
// Copyright (C) 2004 Apple Computer, Inc.  All rights reserved.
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
// Where the caret goes from a place by a unit of text: a character, a word, a
// sentence, a line, a paragraph or the whole document.
//
// Each function takes and gives positions of the flat tree, in which Blink's
// moves work, gives null for null, and wants the layout up to date. Those of
// paragraphs work in the DOM tree too, for Range.expand(). None but
// NextPositionOf() and PreviousPositionOf() gives a visible position, which
// Blink then makes of it (visible_position.h).
//
// Blink takes the rules of the platform for words. They are those of Windows
// here, by which a word has the spaces after it.
//
// Upstream: third_party/blink/renderer/core/editing/position_units.h
// Upstream: third_party/blink/renderer/core/editing/visible_units.h

#ifndef MITTO_DOM_POSITION_UNITS_H_
#define MITTO_DOM_POSITION_UNITS_H_

#include <cstdint>

#include "mitto/dom/editing_forward.h"
#include "mitto/dom/visible_units.h"

namespace mitto {

// The visible position of the next character on or back that looks different,
// or null at the end. By `rule` it leaves an editing host, or stays in it, or
// goes past what is not editable in it, and past the host if it comes from
// outside.
PositionInFlatTreeWithAffinity NextPositionOf(
    const PositionInFlatTreeWithAffinity& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCanSkipOver);
PositionInFlatTreeWithAffinity PreviousPositionOf(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCanSkipOver);
// The next visible position in the DOM tree and the one before, or null. By
// `rule` they leave an editing host, or stay in it, or go past what is not
// editable in it.
PositionWithAffinity NextPositionOf(
    const PositionWithAffinity& position,
    EditingBoundaryCrossingRule rule = EditingBoundaryCrossingRule::kCanCross);
PositionWithAffinity PreviousPositionOf(
    const Position& position,
    EditingBoundaryCrossingRule rule = EditingBoundaryCrossingRule::kCanCross);

// `position`, if one may go there from `anchor`: both are in one editing host,
// or neither is in any. Else the nearest place further on, or back, that one
// may go to, or the end of the text of `anchor`, or null.
PositionInFlatTree AdjustForwardPositionToAvoidCrossingEditingBoundaries(
    const PositionInFlatTree& position,
    const PositionInFlatTree& anchor);
PositionInFlatTree AdjustBackwardPositionToAvoidCrossingEditingBoundaries(
    const PositionInFlatTree& position,
    const PositionInFlatTree& anchor);

// The ends of the document element.
PositionInFlatTree StartOfDocument(const PositionInFlatTree& position);
PositionInFlatTree EndOfDocument(const PositionInFlatTree& position);
// The ends of the outermost editable node that `position` is in, or null.
PositionInFlatTree StartOfEditableContent(const PositionInFlatTree& position);
PositionInFlatTree EndOfEditableContent(const PositionInFlatTree& position);

// The start of the next word and of the word before.
PositionInFlatTree NextWordPosition(const PositionInFlatTree& start);
PositionInFlatTree PreviousWordPosition(const PositionInFlatTree& start);
// The word that a place between two of them is in. Spaces and marks count as
// words.
enum class WordSide : uint8_t {
  kNextWordIfOnBoundary,
  kPreviousWordIfOnBoundary,
};
// The ends of the word that `position` is in.
PositionInFlatTree StartOfWordPosition(
    const PositionInFlatTree& position,
    WordSide side = WordSide::kNextWordIfOnBoundary);
PositionInFlatTree EndOfWordPosition(
    const PositionInFlatTree& position,
    WordSide side = WordSide::kNextWordIfOnBoundary);

PositionInFlatTree NextSentencePosition(const PositionInFlatTree& start);
PositionInFlatTree PreviousSentencePosition(const PositionInFlatTree& start);
// The ends of the sentence that `position` is in, with the space after it.
PositionInFlatTree StartOfSentencePosition(const PositionInFlatTree& position);
PositionInFlatTree EndOfSentence(const PositionInFlatTree& position);

// Whether carets at both positions are on one line, and in one editing host or
// in none. False for null. The positions have boxes.
bool InSameLine(const PositionInFlatTreeWithAffinity& position1,
                const PositionInFlatTreeWithAffinity& position2);
// The start of the line that a caret at `position` is on, or else the nearest
// place after it that one may go to from `position`, or null. The position has
// a box.
PositionInFlatTreeWithAffinity StartOfLine(
    const PositionInFlatTreeWithAffinity& position);
PositionInFlatTreeWithAffinity EndOfLine(
    const PositionInFlatTreeWithAffinity& position);
// Where Home and End go from a place that has a box: to the ends of its line,
// or of the editing host where the line goes beyond that.
PositionInFlatTreeWithAffinity LogicalStartOfLine(
    const PositionInFlatTreeWithAffinity& position);
PositionInFlatTreeWithAffinity LogicalEndOfLine(
    const PositionInFlatTreeWithAffinity& position);

// The ends of the paragraph that `position` is in: of what is between two edges
// of blocks, `<br>`s or preserved line breaks. By `rule` it also ends where
// something is editable and the rest is not, or goes past what is not editable
// up to the end of the outermost editing host.
Position StartOfParagraph(const Position& position,
                          EditingBoundaryCrossingRule rule =
                              EditingBoundaryCrossingRule::kCannotCross);
PositionInFlatTree StartOfParagraph(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
Position EndOfParagraph(const Position& position,
                        EditingBoundaryCrossingRule rule =
                            EditingBoundaryCrossingRule::kCannotCross);
PositionInFlatTree EndOfParagraph(
    const PositionInFlatTree& position,
    EditingBoundaryCrossingRule rule =
        EditingBoundaryCrossingRule::kCannotCross);
// Whether a caret at `position` is at an end of its paragraph. False where none
// may be. The layout is up to date.
bool IsStartOfParagraph(const Position& position,
                        EditingBoundaryCrossingRule rule =
                            EditingBoundaryCrossingRule::kCannotCross);
bool IsEndOfParagraph(const Position& position,
                      EditingBoundaryCrossingRule rule =
                          EditingBoundaryCrossingRule::kCannotCross);

}  // namespace mitto

#endif  // MITTO_DOM_POSITION_UNITS_H_
