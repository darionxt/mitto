// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2010 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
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
// Upstream: third_party/blink/renderer/core/html/forms/html_legend_element.cc

#include "mitto/dom/html_legend_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_legend_element.h"
#include "mitto/dom/html_field_set_element.h"

namespace mitto {

// static
HTMLLegendElement* HTMLLegendElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLLegendElement>(document);
}

HTMLLegendElement::HTMLLegendElement(Document& document)
    : HTMLElement(document, u"legend") {}

const bindings::WrapperTypeInfo* HTMLLegendElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLLegendElement::kWrapperTypeInfo;
}

HTMLElement* HTMLLegendElement::FormForBinding() const {
  Node* const parent = ParentNode();
  if (parent && parent->IsElementNode() &&
      static_cast<Element*>(parent)->HasHTMLTagName(u"fieldset")) {
    return static_cast<HTMLFieldSetElement*>(parent)->FormForBinding();
  }
  return nullptr;
}

}  // namespace mitto
