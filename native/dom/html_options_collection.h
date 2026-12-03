// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2000 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008 Apple Inc. All rights reserved.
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
// A select's options collection, as Blink's HTMLOptionsCollection: the
// options of the select's option list, those that are its children, its
// optgroups' children, or deeper ones that belong to it, in tree order
// (html_collection.h), whose members change the select through it.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_options_collection.cc

#ifndef MITTO_DOM_HTML_OPTIONS_COLLECTION_H_
#define MITTO_DOM_HTML_OPTIONS_COLLECTION_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/html_collection.h"

namespace mitto {

class Element;
class HTMLElement;
class HTMLOptionElement;
class HTMLSelectElement;

namespace bindings {
class ExceptionState;
}  // namespace bindings

class HTMLOptionsCollection final : public HTMLCollection {
 public:
  static HTMLOptionsCollection* Create(HTMLSelectElement& select);

  explicit HTMLOptionsCollection(HTMLSelectElement& select);
  ~HTMLOptionsCollection() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // Whether the collection of `select` holds `element`, as Blink's
  // ElementMatches().
  static bool ElementMatches(const HTMLSelectElement& select,
                             const Element& element);

  // The members of the interface.
  void SetLength(uint32_t length, bindings::ExceptionState& exception_state);
  void AnonymousIndexedSetter(uint32_t index,
                              HTMLOptionElement* value,
                              bindings::ExceptionState& exception_state);
  Element* AnonymousIndexedGetter(uint32_t index) const { return Item(index); }
  Element* AnonymousNamedGetter(const std::u16string& name) const {
    return NamedItem(name);
  }
  void Add(const bindings::HTMLOptionElementOrHTMLOptGroupElement& element,
           const std::optional<bindings::HTMLElementOrLong>& before,
           bindings::ExceptionState& exception_state);
  void Remove(int32_t index);
  int32_t SelectedIndex() const;
  void SetSelectedIndex(int32_t index);

 private:
  HTMLSelectElement& select() const;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_OPTIONS_COLLECTION_H_
