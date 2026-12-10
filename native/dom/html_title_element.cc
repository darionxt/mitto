// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2003, 2010 Apple Inc. All rights reserved.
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

#include "mitto/dom/html_title_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_title_element.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/text.h"

namespace mitto {

// static
HTMLTitleElement* HTMLTitleElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLTitleElement>(document);
}

HTMLTitleElement::HTMLTitleElement(Document& document)
    : HTMLElement(document, u"title") {}

const bindings::WrapperTypeInfo* HTMLTitleElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLTitleElement::kWrapperTypeInfo;
}

void HTMLTitleElement::SetText(const std::u16string& text) {
  // The DOM standard's "string replace all", one record for observers.
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  if (!text.empty()) {
    ParserAppendChild(mitto::Text::Create(GetDocument(), text));
  }
}

}  // namespace mitto
