// Copyright 2017 The Chromium Authors
// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/layout/layout_input_node.h"

#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/input_type.h"
#include "mitto/layout/block_node.h"
#include "mitto/layout/layout_view.h"

namespace mitto {

LayoutInputNode LayoutInputNode::NextSibling() const {
  return IsInline() ? LayoutInputNode(nullptr)
                    : To<BlockNode>(*this).NextSibling();
}

bool LayoutInputNode::IsQuirkyContainer() const {
  return GetDocument().InQuirksMode() &&
         (box_->IsBody() || box_->IsTableCell());
}

bool LayoutInputNode::CanMatchSizeContainerQueries() const {
  const Node* const node = GetDOMNode();
  return node && node->IsElementNode() &&
         Style().IsContainerForSizeContainerQueries();
}

PhysicalSize LayoutInputNode::InitialContainingBlockSize() const {
  return box_->View()->InitialContainingBlockSize();
}

bool LayoutInputNode::IsSlider() const {
  const Element* const element = box_->GetElement();
  if (!element || !element->HasHTMLTagName(u"input")) {
    return false;
  }
  return static_cast<const HTMLInputElement*>(element)->GetInputType().type() ==
         InputType::Type::kRange;
}

const ComputedStyle& LayoutInputNode::FirstLineStyle() const {
  return box_->FirstLineStyleRef();
}

}  // namespace mitto
