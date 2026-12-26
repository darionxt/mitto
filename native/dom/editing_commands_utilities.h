// Copyright (C) 2004, 2006, 2008 Apple Inc. All rights reserved.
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
// Copyright 2018 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What the commands of an edit share (composite_edit_command.h).
//
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.h
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.cc

#ifndef MITTO_DOM_EDITING_COMMANDS_UTILITIES_H_
#define MITTO_DOM_EDITING_COMMANDS_UTILITIES_H_

#include <optional>
#include <string>

#include "mitto/dom/input_event.h"
#include "mitto/dom/position.h"

namespace mitto {

class Document;
class Element;
class Node;
class SelectionForUndoStep;

// The outermost node from `node` up that shows nothing but what is in `node`,
// and that is neither the editing host, nor `exclude_node`, nor around one of
// them, or null.
Node* HighestNodeToRemoveInPruning(Node* node, const Node* exclude_node);

// Whether a line breaks at `position`: it is at a `<br>`, or before a line feed
// that shows.
bool LineBreakExistsAtPosition(const Position& position);

// Fires the input event of an edit at the editing hosts that the selection was
// in before and after it, or once if they are the same. Null for none.
void DispatchInputEventEditableContentChanged(
    Element* start_root,
    Element* end_root,
    InputEvent::Kind kind,
    const std::optional<std::u16string>& data);

// Makes `selection` the document's, whose element gets the focus, if the
// document still has both of its ends and a frame shows it.
void ChangeSelectionAfterCommand(Document& document,
                                 const SelectionForUndoStep& selection);

}  // namespace mitto

#endif  // MITTO_DOM_EDITING_COMMANDS_UTILITIES_H_
