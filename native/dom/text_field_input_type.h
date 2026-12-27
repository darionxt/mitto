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
// The types whose control is a field of text, as Blink's TextFieldInputType
// has them: the value is the element's own, without line breaks.
//
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc

#ifndef MITTO_DOM_TEXT_FIELD_INPUT_TYPE_H_
#define MITTO_DOM_TEXT_FIELD_INPUT_TYPE_H_

#include <stdint.h>

#include <string>
#include <string_view>

#include "mitto/dom/input_type.h"

namespace mitto {

class TextFieldInputType : public InputType {
 public:
  ~TextFieldInputType() override;

  // InputType:
  ValueMode GetValueMode() const override;
  std::u16string SanitizeValue(std::u16string_view proposed) const override;
  void SetValue(const std::u16string& sanitized_value,
                bool value_changed,
                TextFieldEventBehavior event_behavior,
                TextControlSetValueSelection selection) override;
  void CreateShadowSubtree(ShadowRoot& root) override;
  // The text without line breaks at its end, a space for each before that, and
  // cut to what the maxlength attribute leaves, which only the types of text
  // have.
  std::u16string FilterBeforeTextInserted(const std::u16string& text) override;
  void SubtreeHasChanged() override;
  // A line break that the user types too, whose textInput event a listener may
  // have stopped the propagation of.
  bool ShouldSubmitImplicitly(const Event& event) const override;
  // Its text scrolls back to where it starts once the field loses the focus.
  // Blink passes the events of a mouse on to a spin button and to the inner
  // editor here too, which wait for input.
  void ForwardEvent(Event& event) override;
  // Its arrow comes or goes.
  void ListAttributeTargetChanged() override;
  bool SupportsReadOnly() const override;
  // A required text field whose value is empty, if it is mutable.
  bool ValueMissing(std::u16string_view value) const override;

 protected:
  TextFieldInputType(Type type, HTMLInputElement& element);

  // The maxlength attribute, or -1 without one or for a type that has none.
  virtual int32_t MaxLength() const;
  // DidSetValueByUserEdit(): a type does more after a user's edit.
  virtual void DidSetValueByUserEdit();
  // The keys of a spin button: the arrow to the top of the line steps up and
  // the one to its bottom steps down, but with Alt.
  void HandleKeydownEventForSpinButton(KeyboardEvent& event);

  // Whether its inner editor is in a box of its own beside buttons, even
  // without a spin button.
  virtual bool NeedsContainer() const;
};

}  // namespace mitto

#endif  // MITTO_DOM_TEXT_FIELD_INPUT_TYPE_H_
