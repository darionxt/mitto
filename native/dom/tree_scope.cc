// Copyright (C) 2011 Google Inc. All Rights Reserved.
// Copyright (C) 2012 Apple Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/tree_scope.h"

#include <optional>
#include <string>
#include <vector>

#include "base/check.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/id_target_observer.h"
#include "mitto/dom/node.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/svg_element.h"

namespace mitto {

namespace {

// `scope` and the scopes around it, through the hosts, from the inside out.
std::vector<Node*> InclusiveAncestorScopes(const Node& scope) {
  std::vector<Node*> scopes;
  Node* ancestor = const_cast<Node*>(&scope);
  while (ancestor) {
    scopes.push_back(ancestor);
    Element* const host = ancestor->OwnerShadowHost();
    ancestor = host ? &TreeScopeOf(*host) : nullptr;
  }
  return scopes;
}

}  // namespace

Node& TreeScopeOf(const Node& node) {
  if (ShadowRoot* const root = node.ContainingShadowRoot()) {
    return *root;
  }
  return node.GetDocument();
}

Node& OriginatingTreeScopeOf(const Node& node) {
  if (IsSVGElement(&node)) {
    if (const SVGElement* const corresponding_element =
            static_cast<const SVGElement&>(node).CorrespondingElement()) {
      DCHECK(!corresponding_element->CorrespondingElement());
      return TreeScopeOf(*corresponding_element);
    }
  }
  return TreeScopeOf(node);
}

Element* ElementByIdIn(Node& scope, const std::u16string& id) {
  IdTargetObserverRegistry* const registry =
      IdTargetObserverRegistry::Of(scope, /*create=*/false);
  if (registry) {
    if (const std::optional<Element*> target =
            registry->TargetWhileNotifying(id)) {
      return *target;
    }
  }
  Element* target = nullptr;
  if (!scope.IsDocumentNode()) {
    target = static_cast<const ShadowRoot&>(scope).GetElementById(id);
  } else if (const auto& document = static_cast<const Document&>(scope);
             document.HasElementWithId(id)) {
    target = document.GetElementById(id);
  }
  if (registry) {
    registry->RememberTargetWhileNotifying(id, target);
  }
  return target;
}

Node* CommonAncestorTreeScope(const Node& scope_a, const Node& scope_b) {
  std::vector<Node*> chain_a = InclusiveAncestorScopes(scope_a);
  std::vector<Node*> chain_b = InclusiveAncestorScopes(scope_b);
  // Keep popping out the last elements of these chains until a mismatched pair
  // is found. If the scopes are in different documents, null will be returned.
  Node* last_ancestor = nullptr;
  while (!chain_a.empty() && !chain_b.empty() &&
         chain_a.back() == chain_b.back()) {
    last_ancestor = chain_a.back();
    chain_a.pop_back();
    chain_b.pop_back();
  }
  return last_ancestor;
}

Node* AncestorInTreeScope(const Node& scope, Node* node) {
  while (node) {
    if (&TreeScopeOf(*node) == &scope) {
      return node;
    }
    if (!node->IsInShadowTree()) {
      return nullptr;
    }

    node = node->OwnerShadowHost();
  }
  return nullptr;
}

}  // namespace mitto
