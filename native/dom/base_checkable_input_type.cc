// Copyright (C) 2010 Google Inc. All rights reserved.
// Copyright (C) 2011 Apple Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/html/forms/base_checkable_input_type.cc

#include "mitto/dom/base_checkable_input_type.h"

#include "mitto/dom/form_data.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/keyboard_event.h"

namespace mitto {

BaseCheckableInputType::BaseCheckableInputType(Type type,
                                               HTMLInputElement& element)
    : InputType(type, element) {}

BaseCheckableInputType::~BaseCheckableInputType() = default;

void BaseCheckableInputType::AppendToFormData(FormData& form_data) const {
  if (GetElement().Checked()) {
    const std::u16string* const name = GetElement().FindAttribute(u"name");
    form_data.AppendFromElement(name ? *name : std::u16string(),
                                GetElement().Value());
  }
}

void BaseCheckableInputType::HandleKeydownEvent(KeyboardEvent& event) {
  if (event.Key() == u" ") {
    GetElement().SetActive(true);
    // No SetDefaultHandled(), because IE dispatches a keypress in this case
    // and the caller will only dispatch a keypress if we don't call
    // SetDefaultHandled().
  }
}

void BaseCheckableInputType::HandleKeypressEvent(KeyboardEvent& event) {
  if (event.CharCode() == ' ') {
    // Prevent scrolling down the page.
    event.SetDefaultHandled();
  }
}

void BaseCheckableInputType::HandleBlurEvent() {
  // The input might be the control element of a label
  // that is in :active state. In that case the control should
  // remain :active to avoid crbug.com/40934455.
  if (!GetElement().HasActiveLabel()) {
    GetElement().SetActive(false);
  }
}

InputType::ValueMode BaseCheckableInputType::GetValueMode() const {
  return ValueMode::kDefaultOn;
}

void BaseCheckableInputType::SetValue(const std::u16string& sanitized_value,
                                      bool,
                                      TextFieldEventBehavior,
                                      TextControlSetValueSelection) {
  GetElement().SetAttributeWithoutValidation(u"value", sanitized_value);
}

bool BaseCheckableInputType::NeedsShadowSubtree() const {
  return false;
}

bool BaseCheckableInputType::IsCheckable() const {
  return true;
}

}  // namespace mitto
