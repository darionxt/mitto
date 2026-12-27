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
// The input type time, a valid time string such as 14:30, whose number is the
// milliseconds since midnight, and whose range may wrap past midnight when its
// maximum comes before its minimum, as Blink's TimeInputType has it.
//
// Upstream: third_party/blink/renderer/core/html/forms/time_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/time_input_type.cc

#ifndef MITTO_DOM_TIME_INPUT_TYPE_H_
#define MITTO_DOM_TIME_INPUT_TYPE_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/time/time.h"
#include "mitto/dom/base_temporal_input_type.h"

namespace mitto {

class TimeInputType final : public BaseTemporalInputType {
 public:
  explicit TimeInputType(HTMLInputElement& element);

  // InputType:
  StepRange CreateStepRange(AnyStepHandling any_step_handling) const override;
  void WarnIfValueIsInvalid(std::u16string_view value) const override;

  // BaseTemporalInputType:
  bool SetMillisecondToDateComponents(double value,
                                      DateComponents* date) const override;

 protected:
  // InputType: a time outside a range that crosses midnight.
  std::u16string ReversedRangeOutOfRangeText(
      const Decimal& minimum,
      const Decimal& maximum) const override;
  // BaseTemporalInputType: a time with its seconds only where it needs them.
  std::u16string LocalizeValue(std::u16string_view proposed) const override;

 private:
  bool ParseToDateComponentsInternal(std::u16string_view source,
                                     DateComponents* out) const override;
  void SetupLayoutParameters(DateTimeEditElement::LayoutParameters& parameters,
                             const DateComponents& date) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_TIME_INPUT_TYPE_H_
