// Copyright (C) 2007, 2009, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2008 Google Inc.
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
// Upstream: third_party/blink/renderer/core/page/drag_controller.cc

#include "mitto/dom/drag_controller.h"

#include "mitto/dom/document.h"
#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/frame_selection.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_class_state.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_replaced.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "ui/gfx/geometry/point.h"

namespace mitto {
namespace {

bool SelectTextInsteadOfDrag(const Node& node) {
  if (!node.IsTextNode()) {
    return false;
  }

  // Editable elements loose their draggability,
  // see https://github.com/whatwg/html/issues/3114.
  if (IsEditable(node)) {
    return true;
  }

  for (const Node* ancestor = &node; ancestor;
       ancestor = ancestor->ParentNode()) {
    if (ancestor->IsElementNode() &&
        static_cast<const Element*>(ancestor)->IsHTMLElement() &&
        static_cast<const HTMLElement*>(ancestor)->Draggable()) {
      return false;
    }
  }

  return CanStartSelection(node);
}

}  // namespace

const Node* DraggableNode(const Node& start_node,
                          const gfx::Point& drag_origin) {
  const FrameSelection* const selection =
      start_node.GetDocument().ExistingFrameSelection();
  if (selection && selection->Contains(drag_origin)) {
    return &start_node;
  }

  for (const LayoutObject* layout_object = start_node.GetLayoutObject();
       layout_object; layout_object = layout_object->Parent()) {
    const Node* const node = layout_object->NonPseudoNode();
    if (!node) {
      // Anonymous layout blocks don't correspond to actual DOM nodes, so we
      // skip over them for the purposes of finding a draggable node.
      continue;
    }
    if (SelectTextInsteadOfDrag(*node)) {
      // We have a click in an unselected, selectable text that is not
      // draggable... so we want to start the selection process instead
      // of looking for a parent to try to drag.
      return nullptr;
    }
    if (!node->IsElementNode()) {
      continue;
    }
    const EUserDrag drag_mode = layout_object->Style().UserDrag();
    if (drag_mode == EUserDrag::kNone) {
      continue;
    }
    // Other draggable elements are considered unselectable.
    if (IsImage(*layout_object) || drag_mode == EUserDrag::kElement) {
      return node;
    }
    if (IsHTMLElementNamed(*node, u"a") && !IsEditable(*node) &&
        pseudo_class_state::IsLink(*static_cast<const Element*>(node))) {
      return node;
    }
  }
  // Nothing under the cursor is considered draggable, so we bail out.
  return nullptr;
}

}  // namespace mitto
