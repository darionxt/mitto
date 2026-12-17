// Copyright (C) 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.h
// Upstream: third_party/blink/renderer/core/dom/flat_tree_traversal.cc

#include "mitto/dom/flat_tree.h"

#include "mitto/dom/element.h"
#include "mitto/dom/html_slot_element.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/user_agent_part.h"

namespace mitto {

std::vector<Node*> FlatTreeChildren(const Element& element) {
  if (element.HasHTMLTagName(u"slot")) {
    const auto& slot = static_cast<const HTMLSlotElement&>(element);
    if (slot.SupportsAssignment()) {
      std::vector<Node*> nodes = slot.AssignedNodes();
      if (!nodes.empty()) {
        return nodes;
      }
    }
  }
  std::vector<Node*> children;
  const Node* const shadow_root = element.GetShadowRoot();
  const Node& parent = shadow_root ? *shadow_root : element;
  for (Node* child = parent.FirstChild(); child; child = child->NextSibling()) {
    if ((child->IsElementNode() || child->IsTextNode()) &&
        (shadow_root || !IsHiddenByUserAgent(element, *child))) {
      children.push_back(child);
    }
  }
  return children;
}

}  // namespace mitto
