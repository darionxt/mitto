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
// The input type range, as Blink's RangeInputType: a value that is always
// a number of the range, on its step, whose default is the middle of the
// range, 0 to 100 without min and max. Blink's slider, its thumb and the
// tick marks of a list have no counterpart, as nothing draws the control.
//
// Upstream: third_party/blink/renderer/core/html/forms/range_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/range_input_type.cc

#ifndef MITTO_DOM_RANGE_INPUT_TYPE_H_
#define MITTO_DOM_RANGE_INPUT_TYPE_H_

#include <string>
#include <string_view>

#include "mitto/dom/input_type.h"

namespace mitto {

class RangeInputType final : public InputType {
 public:
  explicit RangeInputType(HTMLInputElement& element);

  // InputType:
  ValueMode GetValueMode() const override;
  bool SupportsRequired() const override;
  std::u16string SanitizeValue(std::u16string_view proposed) const override;
  void WarnIfValueIsInvalid(std::u16string_view value) const override;
  void SanitizeValueInResponseToMinOrMaxAttributeChange() override;
  void StepAttributeChanged() override;
  void UpdateView() override;
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
  StepRange CreateStepRange(AnyStepHandling any_step_handling) const override;
  Decimal ParseToNumber(std::u16string_view value,
                        const Decimal& default_value) const override;
  std::u16string Serialize(const Decimal& value) const override;
  double ValueAsDouble() const override;
  // The arrows step the value, Page Up and Page Down by a tenth of the range,
  // and Home and End take it to the ends.
  void HandleKeydownEvent(KeyboardEvent& event) override;
  void SetValueAsDouble(double value, bindings::ExceptionState& exception_state)
      const override;

 protected:
  // InputType: its thumb, on its track, in a box of its own.
  void CreateShadowSubtree(ShadowRoot& root) override;
  // InputType: the messages of a range.
  std::u16string ValueNotEqualText(const Decimal& value) const override;
  std::u16string RangeOverflowText(const Decimal& maximum) const override;
  std::u16string RangeUnderflowText(const Decimal& minimum) const override;
  std::u16string RangeInvalidText(const Decimal& minimum,
                                  const Decimal& maximum) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_RANGE_INPUT_TYPE_H_
