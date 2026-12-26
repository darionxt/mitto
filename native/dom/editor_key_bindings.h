// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Igalia S.L.
// Copyright (C) 2006, 2007 Apple, Inc.  All rights reserved.
// Copyright (C) 2012 Google, Inc.  All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the editor does by itself for a key that no listener canceled, as
// Blink's Editor::HandleEditingKeyboardEvent() finds the command of the key in
// EditingBehavior's table for Windows and runs it if it is enabled: the arrow
// keys, Home, End, Page Up and Page Down move the caret in editable text or,
// with Shift, extend the selection, and Ctrl+A selects all. The keys that
// change the text have no command here yet.
//
// Upstream: cc/input/scroll_utils.cc
// Upstream: cc/input/scroll_utils.h
// Upstream: third_party/blink/renderer/core/editing/commands/editor_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/move_commands.cc
// Upstream: third_party/blink/renderer/core/editing/editing_behavior.cc
// Upstream: third_party/blink/renderer/core/editing/editor_key_bindings.cc

#ifndef MITTO_DOM_EDITOR_KEY_BINDINGS_H_
#define MITTO_DOM_EDITOR_KEY_BINDINGS_H_

namespace mitto {

class Document;
class KeyboardEvent;

// Whether the editor handled `event`, a keydown or a keypress in `document`,
// which a frame shows. The events that a command fires may take the frame away.
bool HandleEditingKeyboardEvent(Document& document, const KeyboardEvent& event);

}  // namespace mitto

#endif  // MITTO_DOM_EDITOR_KEY_BINDINGS_H_
