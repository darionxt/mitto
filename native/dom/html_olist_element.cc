// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
// Copyright (C) 2010 Apple Inc. All rights reserved.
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

#include "mitto/dom/html_olist_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_olist_element.h"
#include "mitto/dom/html_parser_idioms.h"

namespace mitto {

// static
HTMLOListElement* HTMLOListElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLOListElement>(document);
}

HTMLOListElement::HTMLOListElement(Document& document)
    : HTMLElement(document, u"ol") {}

const bindings::WrapperTypeInfo* HTMLOListElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLOListElement::kWrapperTypeInfo;
}

int32_t HTMLOListElement::Start() const {
  const std::u16string* const start = FindAttribute(u"start");
  return start ? ParseHTMLInteger(*start).value_or(1) : 1;
}

void HTMLOListElement::SetStart(int32_t start) {
  SetReflectedIntegerAttribute(u"start", start);
}

}  // namespace mitto
