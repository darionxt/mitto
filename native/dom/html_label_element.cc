// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2010 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/html_label_element.cc

#include "mitto/dom/html_label_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_label_element.h"
#include "mitto/dom/document.h"
#include "mitto/dom/listed_element.h"
#include "mitto/dom/shadow_root.h"

namespace mitto {

// static
HTMLLabelElement* HTMLLabelElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLLabelElement>(document);
}

HTMLLabelElement::HTMLLabelElement(Document& document)
    : HTMLElement(document, u"label") {}

const bindings::WrapperTypeInfo* HTMLLabelElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLLabelElement::kWrapperTypeInfo;
}

// https://html.spec.whatwg.org/C/#labeled-control
HTMLElement* HTMLLabelElement::ControlForBinding() const {
  const std::u16string* const control_id = FindAttribute(u"for");
  if (!control_id) {
    // Without a for attribute, the first labelable HTML descendant.
    for (Node* node = FirstChild(); node; node = node->NextInTree(this)) {
      if (node->IsElementNode() &&
          static_cast<Element*>(node)->IsHTMLElement() &&
          static_cast<HTMLElement*>(node)->IsLabelable()) {
        return static_cast<HTMLElement*>(node);
      }
    }
    return nullptr;
  }
  // IsInTreeScope(): connected, or in a shadow tree.
  Element* element = nullptr;
  if (const ShadowRoot* const shadow_root = ContainingShadowRoot()) {
    element = shadow_root->GetElementById(*control_id);
  } else if (IsConnected()) {
    element = GetDocument().GetElementById(*control_id);
  }
  if (element && element->IsHTMLElement() &&
      static_cast<HTMLElement*>(element)->IsLabelable()) {
    return static_cast<HTMLElement*>(element);
  }
  return nullptr;
}

HTMLElement* HTMLLabelElement::Control() const {
  HTMLElement* const control = ControlForBinding();
  if (!control) {
    return nullptr;
  }
  if (Element* const target = control->GetShadowReferenceTarget()) {
    return target->IsHTMLElement() ? static_cast<HTMLElement*>(target)
                                   : nullptr;
  }
  return control;
}

HTMLElement* HTMLLabelElement::FormForBinding() const {
  HTMLElement* const control = Control();
  if (!control) {
    return nullptr;
  }
  // A form control's, and a form-associated custom element's, which its
  // ElementInternals has.
  if (control->IsFormControlElement() ||
      control->IsFormAssociatedCustomElement()) {
    return control->ToListedElementOrNull()->RetargetedForm();
  }
  return nullptr;
}

}  // namespace mitto
