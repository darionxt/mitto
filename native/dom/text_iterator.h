// Copyright (C) 2004, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov.
// Copyright (C) 2004, 2008, 2009, 2010 Apple Inc. All rights reserved.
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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The text of a range as a user sees it: what layout made of each Text node,
// with a line break where a block starts or ends, two after a paragraph, and a
// tab between the cells of a table.
//
// Blink's TextIterator serves find-in-page too, by twenty settings that say
// what it goes into and gives. This is what Selection's toString(), the caret's
// moves, edits and the clipboard have of it: only the last goes into a text
// control. It walks over the DOM's tree, into no shadow tree, for the first and
// for edits, and over the flat tree for the others.
//
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator.h
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator.cc
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator_text_node_handler.cc
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator_text_state.cc
// Upstream: third_party/blink/renderer/core/editing/iterators/fully_clipped_state_stack.cc
// Upstream: third_party/blink/renderer/core/editing/iterators/character_iterator.cc
// Upstream: third_party/blink/renderer/core/editing/frame_selection.cc

#ifndef MITTO_DOM_TEXT_ITERATOR_H_
#define MITTO_DOM_TEXT_ITERATOR_H_

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "mitto/dom/editing_forward.h"

namespace mitto {

// Blink's PlainText() with the settings of DomSelection::toString(). Both ends
// of `range` are in one tree scope, whose document's layout is up to date. ""
// for a null range.
std::u16string PlainText(const EphemeralRange& range);

// The DOM's own text of what of `range`, both ends of which are in one tree
// scope, shows: without the white space that collapses, and as it is before
// text-transform.
std::u16string OriginalText(const EphemeralRange& range);
// The same with the text that `visibility` hides.
std::u16string OriginalTextIgnoringVisibility(const EphemeralRange& range);

// The text that a copy of `selection` puts into the clipboard: of what shows,
// with that of text controls and the alternative text of images, and as it is
// before text-transform. "" for one that has no two ends where a caret may be.
// Its document's layout is up to date.
std::u16string ClipboardText(const SelectionInDomTree& selection);

// The text that the caret's moves look for words and sentences in, which has a
// character for each place that a caret may be at: besides those of
// PlainText(), a comma for an image or a control, and a space at each end of a
// table and for a rule. It has what a user can't select, and an "x" for each
// character that -webkit-text-security hides, as the disc that shows would end
// a word.
std::u16string CaretText(const EphemeralRangeInFlatTree& range);

enum class CharacterSide : uint8_t { kBefore, kAfter };

// The position before or after the character at `offset` of CaretText(), or the
// end of `range` if the text is shorter.
PositionInFlatTree PositionInCaretText(const EphemeralRangeInFlatTree& range,
                                       size_t offset,
                                       CharacterSide side);

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_ITERATOR_H_
