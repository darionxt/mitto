// Copyright 2006 The Chromium Authors
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2006, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2008 Nokia Corporation and/or its subsidiary(-ies)
// Copyright (C) 2009 Igalia S.L.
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
// Upstream: third_party/blink/renderer/core/editing/commands/editor_command.cc
// Upstream: third_party/blink/renderer/core/editing/commands/editor_command.h

#ifndef MITTO_DOM_EDITOR_COMMAND_H_
#define MITTO_DOM_EDITOR_COMMAND_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/dom/editing_commands_utilities.h"
#include "mitto/dom/selection_modifier.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

class Document;
class KeyboardEvent;

enum class EditingTriState : uint8_t {
  kFalse,
  kMixed,
  kTrue,
};

// A command that a script names to execCommand() and the queryCommand*()
// methods of a document, in any case.
class EditorCommand {
  CPPGC_STACK_ALLOCATED();

 public:
  struct Entry;

  // None for a name that scripts can't use, and in a document that no frame
  // shows.
  EditorCommand(Document& document, std::u16string_view name);

  bool IsSupported() const { return entry_; }
  // These three are of the selection that there is now.
  bool IsEnabled() const;
  EditingTriState GetState() const;
  std::u16string GetValue() const;
  bool IsValueInterpretedAsHTML() const;
  // Whether the command ran. A Known Gap does not.
  bool Execute(const std::u16string& value) const;

 private:
  Document& document_;
  const Entry* const entry_;
};

// The user's key deletes the selection, or for a caret as far as `granularity`
// goes, unless a listener cancels its beforeinput event. Returns whether the
// key has had its effect with that, which it has not where nothing is editable.
// A frame shows `document`.
bool DeleteByKey(Document& document,
                 DeleteDirection direction,
                 TextGranularity granularity);

// The user's key of `keypress` puts a line into the selection: a paragraph, or
// a line break if `is_line_break` or where only plain text goes. A beforeinput
// event and a textInput event come first, which listeners may cancel. Returns
// whether the key has had its effect. A frame shows `document`.
bool InsertNewlineByKey(Document& document,
                        const KeyboardEvent& keypress,
                        bool is_line_break);

// The same with a tab, whose beforeinput event is only for a key with Shift.
bool InsertTabByKey(Document& document, const KeyboardEvent& keypress);

// The same with the text of the key.
bool InsertTextByKey(Document& document, const KeyboardEvent& keypress);

// The user's key takes the last edit back, or makes the last one that was taken
// back again, unless a listener of the editing host that it was in cancels its
// beforeinput event. Returns whether there was one. A frame shows `document`.
bool UndoByKey(Document& document);
bool RedoByKey(Document& document);

// The user's key copies or cuts the selection into the clipboard
// (clipboard_commands.h), which it always does what it can of. A frame shows
// `document`.
bool CopyByKey(Document& document);
bool CutByKey(Document& document);

// The user's key selects all (FrameSelection::SelectAll()). Returns whether it
// may: not in an editing host that looks empty. A frame shows `document`.
bool SelectAllByKey(Document& document);

}  // namespace mitto

#endif  // MITTO_DOM_EDITOR_COMMAND_H_
