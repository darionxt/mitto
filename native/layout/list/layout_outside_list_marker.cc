// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/list/layout_outside_list_marker.h"

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"

namespace mitto {

LayoutOutsideListMarker::LayoutOutsideListMarker(Node* node)
    : LayoutBlockFlow(node) {
  AddType(kOutsideListMarker);
}

const char* LayoutOutsideListMarker::GetName() const {
  return "LayoutOutsideListMarker";
}

bool LayoutOutsideListMarker::NeedsOccupyWholeLine() const {
  if (!GetDocument().InQuirksMode()) {
    return false;
  }
  // Apply the quirks when the next sibling is a block-level `<ul>` or `<ol>`.
  const LayoutObject* const next_sibling = NextSibling();
  if (!next_sibling || next_sibling->IsInline() ||
      next_sibling->IsFloatingOrOutOfFlowPositioned()) {
    return false;
  }
  const Element* const element = next_sibling->GetElement();
  return element &&
         (element->HasHTMLTagName(u"ul") || element->HasHTMLTagName(u"ol"));
}

}  // namespace mitto
