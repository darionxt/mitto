// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Igalia S.L.
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2006, 2007, 2008, 2011 Apple Inc. All rights reserved.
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
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The commands of the clipboard (system_clipboard.h): copy, cut and paste, of a
// user's key or of execCommand(), with the events that a page has of them.
//
// Only text goes through the clipboard: a copy from an editing host does not
// keep how it looks, and what a page writes of another type is lost.
//
// Upstream: third_party/blink/renderer/core/editing/commands/clipboard_commands.h
// Upstream: third_party/blink/renderer/core/editing/commands/clipboard_commands.cc
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc
// Upstream: third_party/blink/renderer/core/editing/editor.cc

#ifndef MITTO_DOM_CLIPBOARD_COMMANDS_H_
#define MITTO_DOM_CLIPBOARD_COMMANDS_H_

#include <stdint.h>

namespace mitto {

class Document;

enum class EditorCommandSource : uint8_t {
  kKeyBinding,
  kDom,
};

// Whether a script may write the clipboard: while a user has just acted in the
// document's window, and it has the focus.
bool CanScriptWriteClipboard(Document& document);

// Whether the command has something to do, which a listener of the beforecopy
// or the beforecut event that these fire may also say. A frame shows
// `document`, as for the commands.
bool IsCopyEnabled(Document& document, EditorCommandSource source);
bool IsCutEnabled(Document& document, EditorCommandSource source);

// Fires the copy or the cut event, and unless a listener cancels it, writes the
// selection's text and for a cut deletes the selection.
void Copy(Document& document, EditorCommandSource source);
void Cut(Document& document, EditorCommandSource source);

// Fires the paste event of a user's key, and unless a listener cancels it or
// what follows it, puts the clipboard's text in the place of the selection. It
// goes in as plain text if `is_plain_text`, or where nothing else does.
void PasteByKey(Document& document, bool is_plain_text);

}  // namespace mitto

#endif  // MITTO_DOM_CLIPBOARD_COMMANDS_H_
