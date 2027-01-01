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
// A form's elements collection, as Blink's HTMLFormControlsCollection: its
// listed elements but image buttons, in tree order (html_collection.h), whose
// namedItem() gives the one element of an ID or name, or a RadioNodeList of
// the name for more than one. The named items it finds for the form's named
// getter take the form's images too, those of an ID or name that no listed
// element has.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_form_controls_collection.cc

#ifndef MITTO_DOM_HTML_FORM_CONTROLS_COLLECTION_H_
#define MITTO_DOM_HTML_FORM_CONTROLS_COLLECTION_H_

#include <stdint.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "mitto/dom/heap_value_vector.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/dom/html_collection.h"
#include "v8/include/cppgc/member.h"

namespace mitto {

class Element;
class HTMLFormElement;

class HTMLFormControlsCollection final : public HTMLCollection {
 public:
  static HTMLFormControlsCollection* Create(HTMLFormElement& form);

  explicit HTMLFormControlsCollection(HTMLFormElement& form);
  ~HTMLFormControlsCollection() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface: namedItem() and the named properties give
  // an Element, a RadioNodeList or null, as Blink's namedGetter().
  bindings::ScriptWrappable* NamedGetter(const std::u16string& name) const;
  Element* AnonymousIndexedGetter(uint32_t index) const { return Item(index); }

  // HTMLCollection::NamedItems() of its id and name cache: the listed
  // elements, then the form's images of an ID or name that no listed element
  // has, those of the ID first, then those of the name whose ID differs.
  HeapValueVector<cppgc::Member<Element>> NamedItems(
      const std::u16string& name) const;

  void Trace(cppgc::Visitor* visitor) const override;

  // Lets go of what it found, its index of names too, as the form's listed
  // elements or images changed.
  void InvalidateFormControls() const;

 private:
  HTMLFormElement& form() const;
  // UpdateIdNameCache(): the index of the elements by ID and by name, found
  // again once a tree changed.
  void UpdateIdNameCache() const;

  // The elements of the index, which `by_id_` and `by_name_` give the places
  // of in it.
  mutable HeapVector<Element> indexed_;
  mutable std::map<std::u16string, std::vector<size_t>> by_id_;
  mutable std::map<std::u16string, std::vector<size_t>> by_name_;
  mutable std::optional<uint64_t> index_version_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_FORM_CONTROLS_COLLECTION_H_
