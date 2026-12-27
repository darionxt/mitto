// Copyright (C) 2006, 2007, 2008, 2009, 2010, 2011 Apple Inc. All rights
// reserved.
// Copyright (C) 2006 Alexey Proskuryakov (ap@webkit.org)
// Copyright (C) 2012 Digia Plc. and/or its subsidiary(-ies)
// Copyright (C) 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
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

#ifndef MITTO_DOM_EDITOR_TEXT_INPUT_H_
#define MITTO_DOM_EDITOR_TEXT_INPUT_H_

#include <string>

namespace mitto {

class Document;
class KeyboardEvent;
class TextEvent;

// Fires the textInput event of `text`, which the key of `keypress` types, at
// that event's target in `document`, whose default action is the edit. A line
// feed is a line break if `is_line_break`, else a paragraph. Returns whether a
// listener canceled it or the edit was made.
//
// Upstream: third_party/blink/renderer/core/input/event_handler.cc
bool HandleTextInputEvent(Document& document,
                          const std::u16string& text,
                          const KeyboardEvent& keypress,
                          bool is_line_break);

// That default action: types the text of `event` into the selection of
// `document`, which a frame shows, if it can be edited, or puts what a paste's
// event has in its place.
//
// Upstream: third_party/blink/renderer/core/editing/editor.cc
void DefaultTextInputEventHandler(Document& document, TextEvent& event);

}  // namespace mitto

#endif  // MITTO_DOM_EDITOR_TEXT_INPUT_H_
