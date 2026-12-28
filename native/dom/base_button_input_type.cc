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
// Upstream: third_party/blink/renderer/core/html/forms/base_button_input_type.cc

#include "mitto/dom/base_button_input_type.h"

#include "mitto/dom/html_input_element.h"
#include "mitto/dom/shadow_root.h"
#include "mitto/dom/text.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"

namespace mitto {

BaseButtonInputType::BaseButtonInputType(Type type, HTMLInputElement& element)
    : InputType(type, element) {}

BaseButtonInputType::~BaseButtonInputType() = default;

void BaseButtonInputType::CreateShadowSubtree(ShadowRoot& root) {
  root.ParserAppendChild(Text::Create(GetElement().GetDocument(),
                                      GetElement().ValueOrDefaultLabel()));
}

void BaseButtonInputType::ValueAttributeChanged() {
  if (!HasCreatedShadowSubtree()) {
    return;
  }
  static_cast<Text*>(GetElement().UserAgentShadowRoot()->FirstChild())
      ->SetData(GetElement().ValueOrDefaultLabel());
}

void BaseButtonInputType::AdjustStyle(ComputedStyleBuilder& builder) const {
  builder.SetShouldIgnoreOverflowPropertyForInlineBlockBaseline();
  builder.SetInlineBlockBaselineEdge(EInlineBlockBaselineEdge::kContentBox);
}

void BaseButtonInputType::AppendToFormData(FormData& form_data) const {}

bool BaseButtonInputType::SupportsPopoverTriggering() const {
  return true;
}

bool BaseButtonInputType::IsAutoDirectionalityFormAssociated() const {
  return true;
}

InputType::ValueMode BaseButtonInputType::GetValueMode() const {
  return ValueMode::kDefault;
}

void BaseButtonInputType::SetValue(const std::u16string& sanitized_value,
                                   bool,
                                   TextFieldEventBehavior,
                                   TextControlSetValueSelection) {
  GetElement().SetAttributeWithoutValidation(u"value", sanitized_value);
}

}  // namespace mitto
