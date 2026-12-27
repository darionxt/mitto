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
// The input types of buttons, as Blink's BaseButtonInputType has them:
// their value is their value attribute, which setting the value sets, and a
// text in their shadow tree shows it.
//
// Upstream: third_party/blink/renderer/core/html/forms/base_button_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/base_button_input_type.cc

#ifndef MITTO_DOM_BASE_BUTTON_INPUT_TYPE_H_
#define MITTO_DOM_BASE_BUTTON_INPUT_TYPE_H_

#include <string>

#include "mitto/dom/input_type.h"

namespace mitto {

class BaseButtonInputType : public InputType {
 public:
  ~BaseButtonInputType() override;

  // InputType:
  ValueMode GetValueMode() const override;
  void SetValue(const std::u16string& sanitized_value,
                bool value_changed,
                TextFieldEventBehavior event_behavior,
                TextControlSetValueSelection selection) override;
  bool IsAutoDirectionalityFormAssociated() const override;
  // None: a submit or an image button gives its entries as the submitter.
  void AppendToFormData(FormData& form_data) const override;
  bool SupportsPopoverTriggering() const override;
  void ValueAttributeChanged() override;
  // What submit, reset and button inputs do. An image is none of these.
  void AdjustStyle(ComputedStyleBuilder& builder) const override;

 protected:
  BaseButtonInputType(Type type, HTMLInputElement& element);

  // InputType:
  void CreateShadowSubtree(ShadowRoot& root) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_BASE_BUTTON_INPUT_TYPE_H_
