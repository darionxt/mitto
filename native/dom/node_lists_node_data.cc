// Copyright (C) 2008, 2010 Apple Inc. All rights reserved.
// Copyright (C) 2008 David Smith <catfish.man@gmail.com>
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

#include "mitto/dom/node_lists_node_data.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/document.h"
#include "mitto/dom/html_element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/labels_node_list.h"
#include "mitto/dom/node.h"
#include "mitto/dom/node_list.h"
#include "mitto/dom/radio_node_list.h"

namespace mitto {

struct NodeListsNodeData::Entry final : public cppgc::GarbageCollected<Entry> {
  Entry(HTMLCollection* collection, NodeList* list, Entry* next)
      : collection(collection), list(list), next(next) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(collection);
    visitor->Trace(list);
    visitor->Trace(next);
  }

  // One of them.
  cppgc::WeakMember<HTMLCollection> collection;
  cppgc::WeakMember<NodeList> list;
  cppgc::Member<Entry> next;
};

NodeListsNodeData::NodeListsNodeData() = default;
NodeListsNodeData::~NodeListsNodeData() = default;

void NodeListsNodeData::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(first_);
}

HTMLCollection* NodeListsNodeData::FindCollection(
    HTMLCollection::Type type,
    const std::u16string& name,
    const std::optional<std::u16string>& namespace_uri) {
  HTMLCollection* found = nullptr;
  cppgc::Member<Entry>* link = &first_;
  while (Entry* const entry = link->Get()) {
    if (!entry->collection && !entry->list) {
      *link = entry->next;
      continue;
    }
    HTMLCollection* const collection = entry->collection.Get();
    if (!found && collection && collection->type() == type &&
        collection->name() == name &&
        collection->namespace_uri() == namespace_uri) {
      found = collection;
    }
    link = &entry->next;
  }
  return found;
}

void NodeListsNodeData::Add(HTMLCollection* collection, NodeList* list) {
  first_ =
      bindings::MakeGarbageCollected<Entry>(collection, list, first_.Get());
}

HTMLCollection* NodeListsNodeData::TagCollection(Node& root,
                                                 const std::u16string& name) {
  const HTMLCollection::Type type =
      root.GetDocument().IsHTMLDocument()
          ? HTMLCollection::Type::kHTMLTagCollection
          : HTMLCollection::Type::kTagCollection;
  if (HTMLCollection* found = FindCollection(type, name, std::nullopt)) {
    return found;
  }
  HTMLCollection* const collection =
      HTMLCollection::CreateTagCollection(&root, name);
  Add(collection, nullptr);
  return collection;
}

HTMLCollection* NodeListsNodeData::TagCollectionNS(
    Node& root,
    const std::optional<std::u16string>& namespace_uri,
    const std::u16string& local_name) {
  if (HTMLCollection* found = FindCollection(
          HTMLCollection::Type::kTagCollectionNS, local_name, namespace_uri)) {
    return found;
  }
  HTMLCollection* const collection =
      HTMLCollection::CreateTagCollectionNS(&root, namespace_uri, local_name);
  Add(collection, nullptr);
  return collection;
}

HTMLCollection* NodeListsNodeData::ClassCollection(
    Node& root,
    const std::u16string& class_names) {
  if (HTMLCollection* found = FindCollection(
          HTMLCollection::Type::kClassCollection, class_names, std::nullopt)) {
    return found;
  }
  HTMLCollection* const collection =
      HTMLCollection::CreateClassCollection(&root, class_names);
  Add(collection, nullptr);
  return collection;
}

HTMLCollection* NodeListsNodeData::NamedItems(Node& root,
                                              HTMLCollection::Type type,
                                              const std::u16string& name) {
  if (HTMLCollection* found = FindCollection(type, name, std::nullopt)) {
    return found;
  }
  HTMLCollection* const collection =
      HTMLCollection::CreateNamedItems(&root, type, name);
  Add(collection, nullptr);
  return collection;
}

NodeList* NodeListsNodeData::NameNodeList(Node& root,
                                          const std::u16string& name) {
  for (Entry* entry = first_.Get(); entry; entry = entry->next.Get()) {
    NodeList* const list = entry->list.Get();
    if (list && list->type() == NodeList::Type::kName && list->name() == name) {
      return list;
    }
  }
  NodeList* const list = NodeList::CreateName(&root, name);
  Add(nullptr, list);
  return list;
}

NodeList* NodeListsNodeData::FindList(NodeList::Type type,
                                      const std::u16string& name) {
  NodeList* found = nullptr;
  cppgc::Member<Entry>* link = &first_;
  while (Entry* const entry = link->Get()) {
    if (!entry->collection && !entry->list) {
      *link = entry->next;
      continue;
    }
    NodeList* const list = entry->list.Get();
    if (!found && list && list->type() == type && list->name() == name) {
      found = list;
    }
    link = &entry->next;
  }
  return found;
}

NodeList* NodeListsNodeData::Labels(HTMLElement& owner) {
  if (NodeList* const found = FindList(NodeList::Type::kLabels, u"")) {
    return found;
  }
  NodeList* const list = LabelsNodeList::Create(owner);
  Add(nullptr, list);
  return list;
}

NodeList* NodeListsNodeData::RadioNodeList(HTMLFormElement& form,
                                           const std::u16string& name,
                                           bool only_match_images) {
  const NodeList::Type type =
      only_match_images ? NodeList::Type::kRadioImg : NodeList::Type::kRadio;
  if (NodeList* const found = FindList(type, name)) {
    return found;
  }
  NodeList* const list =
      mitto::RadioNodeList::Create(form, name, only_match_images);
  Add(nullptr, list);
  return list;
}

}  // namespace mitto
