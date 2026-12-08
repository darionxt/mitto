// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2010 Nokia Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Upstream: third_party/blink/renderer/core/html/forms/labels_node_list.cc

#include "mitto/dom/labels_node_list.h"

#include <set>
#include <string>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_path.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_label_element.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

// static
LabelsNodeList* LabelsNodeList::Create(HTMLElement& owner) {
  return bindings::MakeGarbageCollected<LabelsNodeList>(owner);
}

LabelsNodeList::LabelsNodeList(HTMLElement& owner)
    : NodeList(Type::kLabels, &owner) {}

LabelsNodeList::~LabelsNodeList() = default;

void LabelsNodeList::CollectLiveNodes(HeapVector<Node>& nodes) const {
  auto& owner = static_cast<Element&>(*root());
  // A for attribute can name the owner only by its ID, or by that of a host
  // whose reference target it is, so only a label of one of those is
  // resolved, which keeps the first element of the ID winning.
  std::set<std::u16string> ids;
  if (const std::u16string* const id = owner.FindAttribute(u"id")) {
    ids.insert(*id);
  }
  // RootNode(): the owner's tree for one in a tree scope, a document's or a
  // shadow tree's, else the owner itself, and the tree of each host whose
  // reference target the owner is, outwards.
  const Node* tree_root = &owner;
  if (owner.IsConnected() || owner.IsInShadowTree()) {
    tree_root = &EventPath::TreeScopeRootOf(owner);
    for (Element* host = owner.OwnerShadowHost();
         host && host->GetShadowReferenceTarget() == &owner;
         host = host->OwnerShadowHost()) {
      tree_root = &EventPath::TreeScopeRootOf(*host);
      if (const std::u16string* const id = host->FindAttribute(u"id")) {
        ids.insert(*id);
      }
    }
  }
  CollectUnder(*tree_root, ids, nodes);
}

void LabelsNodeList::CollectUnder(const Node& root,
                                  const std::set<std::u16string>& ids,
                                  HeapVector<Node>& nodes) const {
  const Node* const owner = this->root();
  for (Node* node = root.FirstChild(); node; node = node->NextInTree(&root)) {
    if (!node->IsElementNode()) {
      continue;
    }
    auto* const element = static_cast<Element*>(node);
    // ElementMatches().
    if (element->HasHTMLTagName(u"label")) {
      const std::u16string* const control_id = element->FindAttribute(u"for");
      if ((!control_id || ids.contains(*control_id)) &&
          static_cast<HTMLLabelElement*>(element)->Control() == owner) {
        nodes.push_back(element);
      }
    }
    // Next(): into the shadow tree of a host whose reference target the
    // owner is, before the host's children.
    if (element->GetShadowReferenceTarget() == owner) {
      if (const ShadowRoot* const shadow_root = element->GetShadowRoot()) {
        CollectUnder(*shadow_root, ids, nodes);
      }
    }
  }
}

}  // namespace mitto
