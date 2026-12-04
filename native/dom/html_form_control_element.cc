// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element.cc

#include "mitto/dom/html_form_control_element.h"

#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/dom/html_form_element.h"
#include "mitto/dom/qualified_name.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

HTMLFormControlElement::HTMLFormControlElement(Document& document,
                                               const std::u16string& local_name)
    : HTMLElement(document, local_name) {}

HTMLFormControlElement::~HTMLFormControlElement() = default;

void HTMLFormControlElement::Trace(cppgc::Visitor* visitor) const {
  HTMLElement::Trace(visitor);
  ListedElement::Trace(visitor);
}

Element* HTMLFormControlElement::FormOwner() const {
  return Form();
}

bool HTMLFormControlElement::MatchesValidityPseudoClasses() const {
  return WillValidate();
}

bool HTMLFormControlElement::IsDisabledFormControl() const {
  return IsActuallyDisabled();
}

Node::InsertionNotificationRequest HTMLFormControlElement::InsertedInto(
    Node& insertion_point) {
  const InsertionNotificationRequest request =
      HTMLElement::InsertedInto(insertion_point);
  ListedElement::InsertedInto(insertion_point);
  return request;
}

void HTMLFormControlElement::RemovedFrom(Node& insertion_point) {
  HTMLElement::RemovedFrom(insertion_point);
  ListedElement::RemovedFrom(insertion_point);
}

void HTMLFormControlElement::DidMoveToNewDocument(Document& old_document) {
  ListedElement::DidMoveToNewDocument(old_document);
  HTMLElement::DidMoveToNewDocument(old_document);
}

void HTMLFormControlElement::AttributeChanged(const QualifiedName& name,
                                              const std::u16string* old_value,
                                              const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  // ParseAttribute().
  if (!name.namespace_uri && name.local_name == u"form") {
    FormAttributeChanged();
  }
}

bool CleanUpActivationBehaviorEnabled() {
  return bindings::PerIsolateData::From(v8::Isolate::GetCurrent())
      ->features()
      .IsEnabled(bindings::RuntimeFeature::kCleanUpActivationBehavior);
}

bool HTMLFormControlElement::CanBeSuccessfulSubmitButton() const {
  return false;
}

bool HTMLFormControlElement::IsActivatedSubmit() const {
  return false;
}

void HTMLFormControlElement::SetActivatedSubmit(bool flag) {}

const HTMLElement& HTMLFormControlElement::ToHTMLElement() const {
  return *this;
}

bool HTMLFormControlElement::IsEnumeratable() const {
  return true;
}

ListedElement* HTMLFormControlElement::ToListedElementOrNull() {
  return this;
}

bool HTMLFormControlElement::IsFormControlElement() const {
  return true;
}

}  // namespace mitto
