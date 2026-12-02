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
#include "mitto/dom/element.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/html_image_element.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/node_list.h"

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

std::vector<Element*> HTMLFormControlsCollection::NamedItems(
    const std::u16string& name) const {
  std::vector<Element*> by_id;
  std::vector<Element*> by_name;
  if (name.empty()) {
    return by_id;
  }
  // UpdateIdNameCache(): the IDs and names that the listed elements have.
  std::set<std::u16string> found_input_elements;
  const uint32_t length = Length();
  for (uint32_t i = 0; i < length; ++i) {
    Element* const element = Item(i);
    const std::u16string* const id = element->FindAttribute(u"id");
    const std::u16string* const element_name = element->FindAttribute(u"name");
    if (id && !id->empty()) {
      found_input_elements.insert(*id);
      if (*id == name) {
        by_id.push_back(element);
      }
    }
    if (element_name && !element_name->empty() &&
        !(id && *id == *element_name)) {
      found_input_elements.insert(*element_name);
      if (*element_name == name) {
        by_name.push_back(element);
      }
    }
  }
  for (HTMLImageElement* const image : form().ImageElements().ToVector()) {
    const std::u16string* const id = image->FindAttribute(u"id");
    const std::u16string* const image_name = image->FindAttribute(u"name");
    if (id && !id->empty() && *id == name &&
        !found_input_elements.contains(*id)) {
      by_id.push_back(image);
    }
    if (image_name && !image_name->empty() && !(id && *id == *image_name) &&
        *image_name == name && !found_input_elements.contains(*image_name)) {
      by_name.push_back(image);
    }
  }
  by_id.insert(by_id.end(), by_name.begin(), by_name.end());
  return by_id;
}

bindings::ScriptWrappable* HTMLFormControlsCollection::NamedGetter(
    const std::u16string& name) const {
  const std::vector<Element*> named_items = NamedItems(name);
  if (named_items.empty()) {
    return nullptr;
  }
  if (named_items.size() == 1) {
    return named_items[0]->HasHTMLTagName(u"img") ? nullptr : named_items[0];
  }
  // Never one of images, as the form's own named getter may give.
  return form().GetRadioNodeList(name, /*only_match_images=*/false);
}

}  // namespace mitto
