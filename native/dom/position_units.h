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
// sentence or the whole document. Units of lines and paragraphs are not here
// yet.
//
// Each function takes and gives positions of the flat tree, in which Blink's
// moves work, gives null for null, and wants the layout up to date. None but
// NextPositionOf() and PreviousPositionOf() gives a canonical position, which
// Blink then makes of it (CanonicalPositionOf() in visible_units.h).
//
// Blink takes the rules of the platform for words. They are those of Windows
// here, by which a word has the spaces after it.
//
// Upstream: third_party/blink/renderer/core/editing/position_units.h
// Upstream: third_party/blink/renderer/core/editing/visible_units.h

#ifndef MITTO_DOM_POSITION_UNITS_H_
#define MITTO_DOM_POSITION_UNITS_H_

#include "mitto/dom/editing_forward.h"

namespace mitto {

// The canonical position of the next character on or back that looks different,
// or null at the end. One from an editing host goes past what is not editable
// in it and does not leave it, and one from outside goes past the host.
PositionInFlatTree NextPositionOf(const PositionInFlatTree& position);
PositionInFlatTree PreviousPositionOf(const PositionInFlatTree& position);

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
// The ends of the word that `position` is in, or of the one after it where it
// is between two. Spaces and marks count as words.
PositionInFlatTree StartOfWordPosition(const PositionInFlatTree& position);
PositionInFlatTree EndOfWordPosition(const PositionInFlatTree& position);

PositionInFlatTree NextSentencePosition(const PositionInFlatTree& start);
PositionInFlatTree PreviousSentencePosition(const PositionInFlatTree& start);
// The ends of the sentence that `position` is in, with the space after it.
PositionInFlatTree StartOfSentencePosition(const PositionInFlatTree& position);
PositionInFlatTree EndOfSentence(const PositionInFlatTree& position);

}  // namespace mitto

#endif  // MITTO_DOM_POSITION_UNITS_H_
