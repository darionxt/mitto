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
// The input types that are checked or not, as Blink's
// BaseCheckableInputType has them: their value is their value attribute, or
// "on" without one, which setting the value sets. HTMLInputElement keeps
// their checkedness and what a click does to it.
//
// Upstream: third_party/blink/renderer/core/html/forms/base_checkable_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/base_checkable_input_type.cc

#ifndef MITTO_DOM_BASE_CHECKABLE_INPUT_TYPE_H_
#define MITTO_DOM_BASE_CHECKABLE_INPUT_TYPE_H_

#include <string>

#include "mitto/dom/input_type.h"

namespace mitto {

class BaseCheckableInputType : public InputType {
 public:
  ~BaseCheckableInputType() override;

  // InputType:
  ValueMode GetValueMode() const override;
  void SetValue(const std::u16string& sanitized_value,
                bool value_changed,
                TextFieldEventBehavior event_behavior,
                TextControlSetValueSelection selection) override;
  bool IsCheckable() const override;
  bool NeedsShadowSubtree() const override;
  // Space holds it down, and does not scroll.
  void HandleKeydownEvent(KeyboardEvent& event) override;
  void HandleKeypressEvent(KeyboardEvent& event) override;
  // Nothing holds it down any more.
  void HandleBlurEvent() override;
  // Its name and value while it is checked.
  void AppendToFormData(FormData& form_data) const override;

 protected:
  BaseCheckableInputType(Type type, HTMLInputElement& element);
};

}  // namespace mitto

#endif  // MITTO_DOM_BASE_CHECKABLE_INPUT_TYPE_H_
