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
// Upstream: third_party/blink/renderer/core/editing/editing_utilities.cc

#include "mitto/dom/editing_utilities.h"

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/slot_assignment.h"
#include "mitto/layout/layout_object.h"
#include "mitto/layout/layout_view.h"
#include "mitto/style/computed_style.h"

namespace mitto {
namespace {

// Blink's GetComputedStyleForElementOrLayoutObject().
const ComputedStyle* StyleForEditing(const Node& node) {
  if (node.IsElementNode()) {
    return static_cast<const Element&>(node).GetComputedStyle();
  }
  if (const LayoutObject* const layout_object = node.GetLayoutObject()) {
    return &layout_object->Style();
  }
  if (node.IsDocumentNode()) {
    if (const LayoutView* const view =
            static_cast<const Document&>(node).GetLayoutView()) {
      return &view->Style();
    }
  }
  return nullptr;
}

}  // namespace

bool IsEditable(const Node& node) {
  if (!node.GetDocument().IsCurrentDocumentOfItsWindow()) {
    return false;
  }
  for (const Node* ancestor = &node; ancestor;
       ancestor = ancestor->ParentNode()) {
    const bool is_element = ancestor->IsElementNode();
    if (!(is_element &&
          static_cast<const Element*>(ancestor)->IsHTMLElement()) &&
        !ancestor->IsDocumentNode()) {
      continue;
    }
    // UseShadowHostStyleCheckEditable: a child of a host that no slot takes
    // goes by the host's style.
    const Node* const parent = ancestor->ParentNode();
    if (parent && parent->IsElementNode() &&
        static_cast<const Element*>(parent)->GetShadowRoot() &&
        !slot_assignment::FindSlot(*ancestor)) {
      continue;
    }
    if (const ComputedStyle* const style = StyleForEditing(*ancestor)) {
      // ComputedStyle::UsedUserModify(): an inert element is read-only.
      if (style->IsInert()) {
        return false;
      }
      switch (style->UserModify()) {
        case EUserModify::kReadOnly:
          return false;
        case EUserModify::kReadWrite:
        case EUserModify::kReadWritePlaintextOnly:
          return true;
      }
    }
    // InertElementNonEditable: Element::IsInertRoot().
    if (is_element &&
        static_cast<const Element*>(ancestor)->FindAttribute(u"inert")) {
      return false;
    }
  }
  return false;
}

bool IsRootEditableElement(const Element& element) {
  if (!IsEditable(element)) {
    return false;
  }
  const Node* const parent = element.ParentNode();
  return !parent || !IsEditable(*parent) || !parent->IsElementNode() ||
         &element == element.GetDocument().Body();
}

const Element* RootEditableElementOf(const Node& node) {
  const Element* result = nullptr;
  for (const Node* ancestor = &node; ancestor && IsEditable(*ancestor);
       ancestor = ancestor->ParentNode()) {
    if (ancestor->IsElementNode()) {
      result = static_cast<const Element*>(ancestor);
    }
    if (ancestor == node.GetDocument().Body()) {
      break;
    }
  }
  return result;
}

}  // namespace mitto
