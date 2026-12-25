// Copyright (C) 2004, 2006, 2009 Apple Inc. All rights reserved.
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2009, 2010, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2005 Alexey Proskuryakov.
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
// The text of a range as a user sees it, which Selection's toString() gives:
// what layout made of each Text node, with a line break where a block starts or
// ends, two after a paragraph, and a tab between the cells of a table.
//
// Blink's TextIterator serves the clipboard, find-in-page and the caret's moves
// too, over the DOM's tree or the flat tree, by twenty settings that say what
// it goes into and gives. This is what toString() has of it: it walks over the
// DOM's tree, goes into no shadow tree and no text control, passes over what a
// user can't select, and doesn't say where a piece of the text comes from.
//
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator.h
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator.cc
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator_text_node_handler.cc
// Upstream: third_party/blink/renderer/core/editing/iterators/text_iterator_text_state.cc
// Upstream: third_party/blink/renderer/core/editing/iterators/fully_clipped_state_stack.cc

#ifndef MITTO_DOM_TEXT_ITERATOR_H_
#define MITTO_DOM_TEXT_ITERATOR_H_

#include <string>

#include "mitto/dom/editing_forward.h"

namespace mitto {

// Blink's PlainText() with the settings of DomSelection::toString(). Both ends
// of `range` are in one tree scope, whose document's layout is up to date. ""
// for a null range.
std::u16string PlainText(const EphemeralRange& range);

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_ITERATOR_H_
