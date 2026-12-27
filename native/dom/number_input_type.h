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
// The input type number, as Blink's NumberInputType: a field of text whose
// value is a valid floating-point number or empty. Blink's localized view
// of the value has no counterpart, as nothing draws the control.
//
// Upstream: third_party/blink/renderer/core/html/forms/number_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/number_input_type.cc

#ifndef MITTO_DOM_NUMBER_INPUT_TYPE_H_
#define MITTO_DOM_NUMBER_INPUT_TYPE_H_

#include <string>
#include <string_view>

#include "mitto/dom/text_field_input_type.h"

namespace mitto {

class NumberInputType final : public TextFieldInputType {
 public:
  explicit NumberInputType(HTMLInputElement& element);

  // InputType:
  std::u16string SanitizeValue(std::u16string_view proposed) const override;
  void WarnIfValueIsInvalid(std::u16string_view value) const override;
  bool SupportsPlaceholder() const override;
  StepRange CreateStepRange(AnyStepHandling any_step_handling) const override;
  Decimal ParseToNumber(std::u16string_view value,
                        const Decimal& default_value) const override;
  std::u16string Serialize(const Decimal& value) const override;
  double ValueAsDouble() const override;
  void SetValueAsDouble(double value, bindings::ExceptionState& exception_state)
      const override;
  void SetValueAsDecimal(const Decimal& value,
                         TextFieldEventBehavior event_behavior) const override;
  void SetValue(const std::u16string& sanitized_value,
                bool value_changed,
                TextFieldEventBehavior event_behavior,
                TextControlSetValueSelection selection) override;
  std::u16string VisibleValue() const override;
  std::u16string ConvertFromVisibleValue(
      std::u16string_view visible) const override;
  // The characters of `text` that a number may have where the selection is,
  // which a Japanese keyboard's wide digits and signs are too. A number does
  // not take the maxlength attribute.
  std::u16string FilterBeforeTextInserted(const std::u16string& text) override;
  void HandleKeydownEvent(KeyboardEvent& event) override;
  // Whether what the user has typed is no number.
  bool HasBadInput() const override;
  SizeWithDecoration GetSizeWithDecoration() const override;

 protected:
  // InputType: the messages of numbers.
  std::u16string BadInputText() const override;
  std::u16string ValueNotEqualText(const Decimal& value) const override;
  std::u16string RangeOverflowText(const Decimal& maximum) const override;
  std::u16string RangeUnderflowText(const Decimal& minimum) const override;
  std::u16string RangeInvalidText(const Decimal& minimum,
                                  const Decimal& maximum) const override;
  // A number but one in scientific notation, in the locale's digits.
  std::u16string LocalizeValue(std::u16string_view proposed) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_NUMBER_INPUT_TYPE_H_
