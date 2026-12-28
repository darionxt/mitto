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
// The input type week, a valid week string such as 2026-W49, whose number is
// the milliseconds since the epoch of the start of its Monday in UTC, and whose
// step is in weeks, as Blink's WeekInputType has it.
//
// Upstream: third_party/blink/renderer/core/html/forms/week_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/week_input_type.cc

#ifndef MITTO_DOM_WEEK_INPUT_TYPE_H_
#define MITTO_DOM_WEEK_INPUT_TYPE_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/time/time.h"
#include "mitto/dom/base_temporal_input_type.h"

namespace mitto {

class WeekInputType final : public BaseTemporalInputType {
 public:
  explicit WeekInputType(HTMLInputElement& element);

  // InputType:
  StepRange CreateStepRange(AnyStepHandling any_step_handling) const override;
  void WarnIfValueIsInvalid(std::u16string_view value) const override;

  // BaseTemporalInputType:
  bool SetMillisecondToDateComponents(double value,
                                      DateComponents* date) const override;

 private:
  bool ParseToDateComponentsInternal(std::u16string_view source,
                                     DateComponents* out) const override;
  void SetupLayoutParameters(DateTimeEditElement::LayoutParameters& parameters,
                             const DateComponents& date) const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_WEEK_INPUT_TYPE_H_
