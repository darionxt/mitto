// Copyright (C) 2010 Google Inc. All rights reserved.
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
// The input types of dates and times, date, datetime-local, month, time
// and week, as Blink's BaseTemporalInputType is the base of a class for each:
// a value that is a valid string of the type, or empty, and the number of
// it, milliseconds since the epoch in UTC or, for a month, months since
// 1970-01, which valueAsNumber, valueAsDate and stepping read and write
// through Blink's DateComponents (date_components.h). It shows its value in the
// format of the locale (date_time_edit_element.h). The pickers and the fields
// that keys edit are input, which a Page does not have, and so is the stepping
// that keys and the mouse do from the time now (roadmap, M9).
//
// Upstream:
// third_party/blink/renderer/core/html/forms/base_temporal_input_type.h
// Upstream:
// third_party/blink/renderer/core/html/forms/base_temporal_input_type.cc
// Upstream:
// third_party/blink/renderer/core/html/forms/multiple_fields_temporal_input_type_view.h
// Upstream:
// third_party/blink/renderer/core/html/forms/multiple_fields_temporal_input_type_view.cc

#ifndef MITTO_DOM_BASE_TEMPORAL_INPUT_TYPE_H_
#define MITTO_DOM_BASE_TEMPORAL_INPUT_TYPE_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/time/time.h"
#include "mitto/dom/date_time_edit_element.h"
#include "mitto/dom/input_type.h"

namespace mitto {

class DateComponents;

class BaseTemporalInputType : public InputType {
 public:
  // InputType:
  ValueMode GetValueMode() const override;
  std::u16string SanitizeValue(std::u16string_view proposed) const override;
  bool SupportsReadOnly() const override;
  void UpdateView() override;
  void AdjustStyle(ComputedStyleBuilder& builder) const override;
  void MinOrMaxAttributeChanged() override;
  void StepAttributeChanged() override;
  double ValueAsDate() const override;
  void SetValueAsDate(const std::optional<base::Time>& value,
                      bindings::ExceptionState& exception_state) const override;
  double ValueAsDouble() const override;
  void SetValueAsDouble(double value, bindings::ExceptionState& exception_state)
      const override;
  Decimal ParseToNumber(std::u16string_view source,
                        const Decimal& default_value) const override;
  std::u16string Serialize(const Decimal& value) const override;

  // Parses the specified string for this InputType, and returns true if it
  // is successfully parsed. An instance pointed by the DateComponents*
  // parameter will have parsed values and be modified even if the parsing
  // fails. The DateComponents* parameter may be 0.
  bool ParseToDateComponents(std::u16string_view source,
                             DateComponents* out) const;
  virtual bool SetMillisecondToDateComponents(double value,
                                              DateComponents* date) const = 0;
  bool TypeMismatchFor(std::u16string_view value) const override;
  bool TypeMismatch() const override;
  // A required value that is empty, if the element is mutable.
  bool ValueMissing(std::u16string_view value) const override;

 protected:
  BaseTemporalInputType(Type type, HTMLInputElement& element);

  // InputType:
  void CreateShadowSubtree(ShadowRoot& root) override;

  // InputType: the messages of dates and times, whose values Blink formats
  // for the locale (see LocalizeValue() below).
  std::u16string BadInputText() const override;
  std::u16string ValueNotEqualText(const Decimal& value) const override;
  std::u16string RangeOverflowText(const Decimal& maximum) const override;
  std::u16string RangeUnderflowText(const Decimal& minimum) const override;
  std::u16string RangeInvalidText(const Decimal& minimum,
                                  const Decimal& maximum) const override;
  // The value as the locale formats its date or time, as Blink's
  // VisibleValue() shows it too.
  std::u16string LocalizeValue(std::u16string_view proposed) const override;

  std::u16string SerializeWithComponents(const DateComponents& date) const;
  // Whether a time shows its seconds: when it or the minimum has seconds or
  // milliseconds, or the step is not whole minutes.
  bool ShouldHaveSecondField(const DateComponents& date) const;

 private:
  // Sets the format in which the type shows a value like `date`.
  virtual void SetupLayoutParameters(
      DateTimeEditElement::LayoutParameters& parameters,
      const DateComponents& date) const = 0;
  virtual bool ParseToDateComponentsInternal(std::u16string_view source,
                                             DateComponents* out) const = 0;
  virtual std::u16string SerializeWithDate(
      const std::optional<base::Time>& value) const;
};

}  // namespace mitto

#endif  // MITTO_DOM_BASE_TEMPORAL_INPUT_TYPE_H_
