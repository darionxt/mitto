// Copyright (C) 2006, 2011, 2012 Apple Computer, Inc.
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
// Upstream: third_party/blink/renderer/core/html/forms/html_options_collection.cc

#include "mitto/dom/html_options_collection.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_options_collection.h"
#include "mitto/dom/element.h"
#include "mitto/dom/html_option_element.h"
#include "mitto/dom/html_select_element.h"

namespace mitto {

// static
HTMLOptionsCollection* HTMLOptionsCollection::Create(
    HTMLSelectElement& select) {
  return bindings::MakeGarbageCollected<HTMLOptionsCollection>(select);
}

HTMLOptionsCollection::HTMLOptionsCollection(HTMLSelectElement& select)
    : HTMLCollection(&select, Type::kSelectOptions) {}

HTMLOptionsCollection::~HTMLOptionsCollection() = default;

const bindings::WrapperTypeInfo* HTMLOptionsCollection::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLOptionsCollection::kWrapperTypeInfo;
}

HTMLSelectElement& HTMLOptionsCollection::select() const {
  return *static_cast<HTMLSelectElement*>(root());
}

// static
bool HTMLOptionsCollection::ElementMatches(const HTMLSelectElement& select,
                                           const Element& element) {
  if (!element.HasHTMLTagName(u"option")) {
    return false;
  }
  const Node* const parent = element.ParentNode();
  if (!parent) {
    return false;
  }
  if (parent == &select) {
    return true;
  }
  if (parent->IsElementNode() &&
      static_cast<const Element*>(parent)->HasHTMLTagName(u"optgroup") &&
      parent->ParentNode() == &select) {
    return true;
  }
  // If there is another <select> in between RootNode and element, then
  // RootNode should not include element in its options.
  return static_cast<const HTMLOptionElement&>(element).OwnerSelectElement() ==
         &select;
}

void HTMLOptionsCollection::Add(
    const bindings::HTMLOptionElementOrHTMLOptGroupElement& element,
    const std::optional<bindings::HTMLElementOrLong>& before,
    bindings::ExceptionState& exception_state) {
  select().Add(element, before, exception_state);
}

void HTMLOptionsCollection::Remove(int32_t index) {
  select().Remove(index);
}

int32_t HTMLOptionsCollection::SelectedIndex() const {
  return select().SelectedIndex();
}

void HTMLOptionsCollection::SetSelectedIndex(int32_t index) {
  select().SetSelectedIndex(index);
}

void HTMLOptionsCollection::SetLength(
    uint32_t length,
    bindings::ExceptionState& exception_state) {
  select().SetLength(length, exception_state);
}

void HTMLOptionsCollection::AnonymousIndexedSetter(
    uint32_t index,
    HTMLOptionElement* value,
    bindings::ExceptionState& exception_state) {
  HTMLSelectElement& base = select();
  if (!value) {  // undefined or null
    base.Remove(static_cast<int32_t>(index));
    return;
  }
  base.SetOption(index, value, exception_state);
}

}  // namespace mitto
