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
// Upstream: third_party/blink/renderer/core/editing/commands/editing_commands_utilities.cc

#include "mitto/dom/editing_commands_utilities.h"

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_queue_scope.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/input_event.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_traversal.h"
#include "mitto/dom/position.h"
#include "mitto/dom/selection_for_undo_step.h"
#include "mitto/dom/selection_template.h"
#include "mitto/dom/text.h"
#include "mitto/layout/layout_object.h"
#include "mitto/style/computed_style.h"

namespace mitto {

namespace {

bool HasRenderedDescendant(const Node& node, const Node* excluded_node) {
  for (const Node* descendant = node.FirstChild(); descendant;) {
    if (descendant == excluded_node) {
      descendant = NodeTraversal::NextSkippingChildren(*descendant, &node);
      continue;
    }
    if (descendant->GetLayoutObject()) {
      return true;
    }
    descendant = NodeTraversal::Next(*descendant, &node);
  }
  return false;
}

}  // namespace

Node* HighestNodeToRemoveInPruning(Node* node, const Node* exclude_node) {
  Node* previous_node = nullptr;
  const Element* const root = node ? RootEditableElementOf(*node) : nullptr;
  for (; node; node = node->ParentNode()) {
    if (const LayoutObject* const layout_object = node->GetLayoutObject()) {
      if (!layout_object->CanHaveChildren() ||
          HasRenderedDescendant(*node, previous_node) || root == node ||
          exclude_node == node) {
        return previous_node;
      }
    }
    previous_node = node;
  }
  return nullptr;
}

bool LineBreakExistsAtPosition(const Position& position) {
  if (position.IsNull()) {
    return false;
  }
  const Node& node = *position.AnchorNode();
  if (IsHTMLElementNamed(node, u"br") &&
      position.AtFirstEditingPositionForNode()) {
    return true;
  }
  if (!node.IsTextNode() || !node.GetLayoutObject() ||
      !node.GetLayoutObject()->Style().ShouldPreserveBreaks()) {
    return false;
  }
  const std::u16string& data = static_cast<const Text&>(node).Data();
  const uint32_t offset = position.OffsetInContainerNode();
  return offset < data.size() && data[offset] == '\n';
}

void DispatchInputEventEditableContentChanged(
    Element* start_root,
    Element* end_root,
    InputEvent::Kind kind,
    const std::optional<std::u16string>& data) {
  if (start_root) {
    DispatchScopedEvent(*start_root, *InputEvent::CreateInput(kind, data));
  }
  if (end_root && end_root != start_root) {
    DispatchScopedEvent(*end_root, *InputEvent::CreateInput(kind, data));
  }
}

void ChangeSelectionAfterCommand(Document& document,
                                 const SelectionForUndoStep& selection) {
  if (!selection.IsValidFor(document) || !document.GetFrame()) {
    return;
  }
  const SelectionInDomTree new_selection = selection.AsSelection();
  if (!new_selection.IsNone()) {
    document.EnsureFrameSelection().SetSelection(new_selection,
                                                 SelectionFocus::kSet);
  }
}

}  // namespace mitto
