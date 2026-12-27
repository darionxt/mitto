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
// Upstream: third_party/blink/renderer/core/html/forms/html_field_set_element.cc

#include "mitto/dom/html_field_set_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_field_set_element.h"
#include "mitto/dom/custom_element_definition.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element_internals.h"
#include "mitto/dom/html_collection.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_legend_element.h"
#include "mitto/dom/input_type.h"

namespace mitto {

// static
HTMLFieldSetElement* HTMLFieldSetElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLFieldSetElement>(document);
}

HTMLFieldSetElement::HTMLFieldSetElement(Document& document)
    : HTMLFormControlElement(document, u"fieldset") {}

HTMLFieldSetElement::~HTMLFieldSetElement() = default;

const bindings::WrapperTypeInfo* HTMLFieldSetElement::GetWrapperTypeInfo()
    const {
  return &bindings::V8HTMLFieldSetElement::kWrapperTypeInfo;
}

void HTMLFieldSetElement::Trace(cppgc::Visitor* visitor) const {
  HTMLFormControlElement::Trace(visitor);
  visitor->Trace(elements_);
}

HTMLCollection* HTMLFieldSetElement::Elements() {
  if (!elements_) {
    elements_ =
        HTMLCollection::Create(this, HTMLCollection::Type::kFormControls);
  }
  return elements_.Get();
}

HTMLLegendElement* HTMLFieldSetElement::Legend() const {
  // Traversal<HTMLLegendElement>::FirstChild().
  for (Node* child = FirstChild(); child; child = child->NextSibling()) {
    if (child->IsElementNode() &&
        static_cast<Element*>(child)->HasHTMLTagName(u"legend")) {
      return static_cast<HTMLLegendElement*>(child);
    }
  }
  return nullptr;
}

bool HTMLFieldSetElement::IsDisabledFormControl() const {
  return false;
}

// static
void HTMLFieldSetElement::InvalidateDescendantDisabledState(Node& base) {
  // A form control finds its disabled state again each time. What has anything
  // to hear are the type of an input, as a file input's button has the state
  // of its own, and a form-associated custom element.
  const bool has_custom_elements = MayHaveFormAssociatedCustomElements();
  for (Node* node = base.FirstChild(); node; node = node->NextInTree(&base)) {
    if (!node->IsElementNode() ||
        !static_cast<Element*>(node)->IsHTMLElement()) {
      continue;
    }
    auto* const element = static_cast<HTMLElement*>(node);
    if (element->HasHTMLTagName(u"input")) {
      static_cast<HTMLInputElement*>(element)
          ->GetInputType()
          .DisabledAttributeChanged();
      continue;
    }
    // Blink tells the internals of a customized form control nothing.
    if (has_custom_elements && !element->IsFormControlElement() &&
        element->IsFormAssociatedCustomElement()) {
      element->EnsureElementInternals().AncestorDisabledStateWasChanged();
    }
  }
}

Element* HTMLFieldSetElement::FindDisabledFocusedElement(Node& base) const {
  Element* const focused = AdjustedFocusedElementInTreeScope();
  if (!focused || focused == &base || !base.Contains(focused) ||
      !focused->IsHTMLElement()) {
    return nullptr;
  }
  const auto* const element = static_cast<const HTMLElement*>(focused);
  return (element->IsFormControlElement() ||
          element->IsFormAssociatedCustomElement()) &&
                 element->IsDisabledFormControl()
             ? focused
             : nullptr;
}

void HTMLFieldSetElement::ChildrenChanged(ChildrenChangeType type,
                                          Node& child,
                                          bool by_parser) {
  HTMLFormControlElement::ChildrenChanged(type, child, by_parser);
  // Its first legend changes only as a legend comes or goes. Blink looks at
  // its legends on any change, which tells no element anything more, since
  // an element that comes or goes hears of its own insertion or removal.
  // While RemoveChildren() takes them all out, which Blink tells it of once
  // they are gone, each element under them hears of its own removal.
  if (IsRemovingAllChildren()) {
    return;
  }
  const bool tells_elements =
      child.IsElementNode() &&
      static_cast<Element&>(child).HasHTMLTagName(u"legend");
  // Any change of its children takes the focus from a disabled control in a
  // legend in Blink, whose replaceChild() and others look at the tree again
  // once a `blur` listener ran. Here only an insertion does, which tells it
  // last of all, and what else changes leaves it to the next frame's check.
  const bool may_blur = (type == ChildrenChangeType::kElementInserted ||
                         type == ChildrenChangeType::kNonElementInserted) &&
                        AdjustedFocusedElementInTreeScope() &&
                        !GetDocument().StatePreservingAtomicMoveInProgress();
  if (!tells_elements && !may_blur) {
    return;
  }
  // Traversal<HTMLLegendElement>::ChildrenOf(): its first legend may have
  // changed.
  Element* focused_element = nullptr;
  for (Node* node = FirstChild(); node; node = node->NextSibling()) {
    if (!node->IsElementNode() ||
        !static_cast<Element*>(node)->HasHTMLTagName(u"legend")) {
      continue;
    }
    if (tells_elements) {
      InvalidateDescendantDisabledState(*node);
    }
    if (may_blur && !focused_element) {
      focused_element = FindDisabledFocusedElement(*node);
    }
  }
  if (focused_element) {
    focused_element->Blur();
  }
}

void HTMLFieldSetElement::AttributeChanged(const QualifiedName& name,
                                           const std::u16string* old_value,
                                           const std::u16string* new_value) {
  HTMLFormControlElement::AttributeChanged(name, old_value, new_value);
  if (!name.namespace_uri && name.local_name == u"disabled" &&
      !old_value != !new_value) {
    InvalidateDescendantDisabledState(*this);
    if (Element* const focused_element = FindDisabledFocusedElement(*this)) {
      focused_element->Blur();
    }
  }
}

bool HTMLFieldSetElement::MatchesValidityPseudoClasses() const {
  return true;
}

bool HTMLFieldSetElement::IsValidElement() const {
  // Its elements collection's form controls: those of its descendants.
  for (const Node* node = FirstChild(); node; node = node->NextInTree(this)) {
    if (!node->IsElementNode() ||
        !static_cast<const Element*>(node)->IsHTMLElement()) {
      continue;
    }
    auto& element =
        const_cast<HTMLElement&>(static_cast<const HTMLElement&>(*node));
    if ((element.IsFormControlElement() ||
         element.IsFormAssociatedCustomElement()) &&
        !element.ToListedElementOrNull()->IsNotCandidateOrValid()) {
      return false;
    }
  }
  return true;
}

bool HTMLFieldSetElement::RecalcWillValidate() const {
  return false;
}

Element::FocusableState HTMLFieldSetElement::SupportsFocus() const {
  if (IsDisabledFormControl()) {
    return FocusableState::kNotFocusable;
  }
  return HTMLElement::SupportsFocus();
}

}  // namespace mitto
