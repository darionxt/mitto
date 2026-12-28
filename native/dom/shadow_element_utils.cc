// Copyright 2016 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/shadow_element_utils.h"

#include <string>
#include <string_view>

#include "mitto/dom/editing_utilities.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"

namespace mitto {

namespace {

// Whether `node` is the part of the id `id` in a text control's own tree.
bool IsTextControlPart(const Node* node, std::u16string_view id) {
  if (!node || !node->IsElementNode() || !node->IsInUserAgentShadowRoot()) {
    return false;
  }
  const Element* const host = node->OwnerShadowHost();
  if (!host || !IsTextControl(*host)) {
    return false;
  }
  const std::u16string* const node_id =
      static_cast<const Element*>(node)->FindAttribute(u"id");
  return node_id && *node_id == id;
}

}  // namespace

bool IsSliderContainer(const Element& element) {
  return element.ShadowPseudoId() == kPseudoSliderContainer;
}

bool IsSliderThumb(const Node* node) {
  return node && node->IsElementNode() &&
         static_cast<const Element*>(node)->ShadowPseudoId() ==
             kPseudoSliderThumb;
}

bool IsTextControlContainer(const Node* node) {
  return IsTextControlPart(node, kIdTextFieldContainer);
}

bool IsTextControlPlaceholder(const Node* node) {
  return IsTextControlPart(node, kIdPlaceholder);
}

}  // namespace mitto
