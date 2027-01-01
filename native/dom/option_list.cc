// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/html/forms/option_list.cc

#include "mitto/dom/option_list.h"

#include "mitto/dom/element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"

namespace mitto {

namespace {

// ElementTraversal::Next() and NextSkippingChildren() within `root`.
Element* NextElement(const Node& node, const Node& root, bool skip_children) {
  for (Node* next = skip_children ? node.NextInTreeSkippingChildren(&root)
                                  : node.NextInTree(&root);
       next; next = next->NextInTree(&root)) {
    if (next->IsElementNode()) {
      return static_cast<Element*>(next);
    }
  }
  return nullptr;
}

}  // namespace

OptionListIterator::OptionListIterator(const HTMLSelectElement& select,
                                       bool at_end)
    : select_(&select) {
  if (!at_end) {
    Advance(nullptr);
  }
}

OptionListIterator& OptionListIterator::operator++() {
  Advance(current_);
  return *this;
}

void OptionListIterator::Advance(const HTMLOptionElement* previous) {
  Element* current =
      previous ? NextElement(*previous, *select_, /*skip_children=*/true)
               : NextElement(*select_, *select_, /*skip_children=*/false);
  while (current) {
    if (current->HasHTMLTagName(u"option")) {
      current_ = static_cast<HTMLOptionElement*>(current);
      return;
    }
    current = NextElement(
        *current, *select_,
        select_->ShouldIgnoreDescendantsForElementTraversals(*current));
  }
  current_ = nullptr;
}

size_t OptionList::size() const {
  size_t count = 0;
  for (OptionListIterator iterator = begin(); iterator; ++iterator) {
    ++count;
  }
  return count;
}

}  // namespace mitto
