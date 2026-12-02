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
// and week, as Blink's BaseTemporalInputType has them: a value that is a
// valid string of the type, or empty. Until the Runtime has Blink's
// DateComponents and a class for each type (#281), one class serves the
// five and checks a value as the selectors parse it; valueAsDate,
// valueAsNumber and stepping come with them.
//
// Upstream: third_party/blink/renderer/core/html/forms/base_temporal_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/base_temporal_input_type.cc

#ifndef MITTO_DOM_BASE_TEMPORAL_INPUT_TYPE_H_
#define MITTO_DOM_BASE_TEMPORAL_INPUT_TYPE_H_

#include <string>
#include <string_view>

#include "mitto/dom/input_type.h"

namespace mitto {

class BaseTemporalInputType final : public InputType {
 public:
  BaseTemporalInputType(Type type, HTMLInputElement& element);

  // InputType:
  ValueMode GetValueMode() const override;
  std::u16string SanitizeValue(std::u16string_view proposed) const override;
  bool SupportsReadOnly() const override;
};

}  // namespace mitto

#endif  // MITTO_DOM_BASE_TEMPORAL_INPUT_TYPE_H_
