// Copyright (c) 2010 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_output_element.cc

#include "mitto/dom/html_output_element.h"

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_output_element.h"
#include "mitto/dom/child_list_mutation_scope.h"
#include "mitto/dom/document.h"
#include "mitto/dom/text.h"

namespace mitto {

// static
HTMLOutputElement* HTMLOutputElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLOutputElement>(document);
}

HTMLOutputElement::HTMLOutputElement(Document& document)
    : HTMLFormControlElement(document, u"output") {}

HTMLOutputElement::~HTMLOutputElement() = default;

const bindings::WrapperTypeInfo* HTMLOutputElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLOutputElement::kWrapperTypeInfo;
}

void HTMLOutputElement::ReplaceAllWithText(const std::u16string& text) {
  // Blink's setTextContent() keeps a sole text child of the same text that
  // is not empty, while no mutation observer has observed a node of the
  // document.
  if (Node* const child = FirstChild();
      child && !child->NextSibling() && child->IsTextNode() && !text.empty() &&
      static_cast<Text*>(child)->Data() == text &&
      !GetDocument().MayHaveMutationObservers()) {
    return;
  }
  const ChildListMutationScope mutation(*this);
  RemoveChildren();
  if (!text.empty()) {
    ParserAppendChild(Text::Create(GetDocument(), text));
  }
}

void HTMLOutputElement::ResetImpl() {
  const std::u16string default_value = DefaultValue();
  if (default_value == Value()) {
    return;
  }
  ReplaceAllWithText(default_value);
  is_default_value_mode_ = true;
}

std::u16string HTMLOutputElement::Value() const {
  return DescendantTextContent();
}

void HTMLOutputElement::SetValue(const std::u16string& new_value) {
  const std::u16string old_value = Value();
  if (is_default_value_mode_) {
    default_value_ = old_value;
  }
  // The value mode flag set to "value" when the value attribute is set.
  is_default_value_mode_ = false;
  if (new_value != old_value) {
    ReplaceAllWithText(new_value);
  }
}

std::u16string HTMLOutputElement::DefaultValue() const {
  return is_default_value_mode_ ? Value() : default_value_;
}

void HTMLOutputElement::SetDefaultValue(const std::u16string& value) {
  if (default_value_ == value) {
    return;
  }
  default_value_ = value;
  // The value attribute set to the default value in the default value mode.
  if (is_default_value_mode_) {
    ReplaceAllWithText(value);
  }
}

bool HTMLOutputElement::IsLabelable() const {
  return true;
}

bool HTMLOutputElement::IsDisabledFormControl() const {
  return false;
}

bool HTMLOutputElement::WillValidate() const {
  return false;
}

Element::FocusableState HTMLOutputElement::SupportsFocus() const {
  return HTMLElement::SupportsFocus();
}

}  // namespace mitto
