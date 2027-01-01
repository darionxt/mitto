// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2003, 2004, 2005, 2006, 2007, 2010, 2011, 2012 Apple Inc. All
// rights reserved.
// Copyright (C) 2014 Samsung Electronics. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/html_form_controls_collection.cc

#include "mitto/dom/html_form_controls_collection.h"

#include <set>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_form_controls_collection.h"
#include "mitto/dom/dom_tree_version.h"
#include "mitto/dom/element.h"
#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/node_list.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

// static
HTMLFormControlsCollection* HTMLFormControlsCollection::Create(
    HTMLFormElement& form) {
  return bindings::MakeGarbageCollected<HTMLFormControlsCollection>(form);
}

HTMLFormControlsCollection::HTMLFormControlsCollection(HTMLFormElement& form)
    : HTMLCollection(&form, Type::kFormControls) {}

HTMLFormControlsCollection::~HTMLFormControlsCollection() = default;

const bindings::WrapperTypeInfo*
HTMLFormControlsCollection::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLFormControlsCollection::kWrapperTypeInfo;
}

HTMLFormElement& HTMLFormControlsCollection::form() const {
  return static_cast<HTMLFormElement&>(*root());
}

void HTMLFormControlsCollection::Trace(cppgc::Visitor* visitor) const {
  HTMLCollection::Trace(visitor);
  visitor->Trace(indexed_);
}

void HTMLFormControlsCollection::InvalidateFormControls() const {
  InvalidateCache();
  indexed_.clear();
  by_id_.clear();
  by_name_.clear();
  index_version_.reset();
}

void HTMLFormControlsCollection::UpdateIdNameCache() const {
  if (index_version_ == DomTreeVersion()) {
    return;
  }
  indexed_.clear();
  by_id_.clear();
  by_name_.clear();
  const auto add = [this](std::map<std::u16string, std::vector<size_t>>& index,
                          const std::u16string& key, Element* element) {
    index[key].push_back(indexed_.size());
    indexed_.push_back(element);
  };
  // The IDs and names that the listed elements have.
  std::set<std::u16string> found_input_elements;
  const uint32_t length = Length();
  for (uint32_t i = 0; i < length; ++i) {
    Element* const element = Item(i);
    const std::u16string* const id = element->FindAttribute(u"id");
    const std::u16string* const name = element->FindAttribute(u"name");
    if (id && !id->empty()) {
      add(by_id_, *id, element);
      found_input_elements.insert(*id);
    }
    if (name && !name->empty() && !(id && *id == *name)) {
      add(by_name_, *name, element);
      found_input_elements.insert(*name);
    }
  }
  // The form's images, which only its named getter reads, of an ID or name
  // that no listed element has.
  for (HTMLImageElement* const image : form().ImageElements().ToVector()) {
    const std::u16string* const id = image->FindAttribute(u"id");
    const std::u16string* const name = image->FindAttribute(u"name");
    if (id && !id->empty() && !found_input_elements.contains(*id)) {
      add(by_id_, *id, image);
    }
    if (name && !name->empty() && !(id && *id == *name) &&
        !found_input_elements.contains(*name)) {
      add(by_name_, *name, image);
    }
  }
  index_version_ = DomTreeVersion();
}

HeapValueVector<cppgc::Member<Element>> HTMLFormControlsCollection::NamedItems(
    const std::u16string& name) const {
  HeapValueVector<cppgc::Member<Element>> named_items;
  if (name.empty()) {
    return named_items;
  }
  UpdateIdNameCache();
  for (const auto* const index : {&by_id_, &by_name_}) {
    if (const auto found = index->find(name); found != index->end()) {
      for (const size_t place : found->second) {
        named_items.push_back(indexed_[place]);
      }
    }
  }
  return named_items;
}

bindings::ScriptWrappable* HTMLFormControlsCollection::NamedGetter(
    const std::u16string& name) const {
  const HeapValueVector<cppgc::Member<Element>> named_items = NamedItems(name);
  if (named_items.empty()) {
    return nullptr;
  }
  if (named_items.size() == 1) {
    return named_items[0]->HasHTMLTagName(u"img") ? nullptr
                                                  : named_items[0].Get();
  }
  // Never one of images, as the form's own named getter may give.
  return form().GetRadioNodeList(name, /*only_match_images=*/false);
}

}  // namespace mitto
