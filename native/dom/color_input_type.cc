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
// Upstream: third_party/blink/renderer/core/html/forms/color_input_type.cc

#include "mitto/dom/color_input_type.h"

#include "base/strings/string_util.h"

namespace mitto {

namespace {

// https://html.spec.whatwg.org/C/#valid-simple-colour
bool IsValidColorString(std::u16string_view value) {
  if (value.empty()) {
    return false;
  }
  if (value[0] != '#') {
    return false;
  }

  // We don't accept #rgb and #aarrggbb formats.
  if (value.size() != 7) {
    return false;
  }
  for (const char16_t c : value.substr(1)) {
    if (!base::IsHexDigit(c)) {
      return false;
    }
  }
  return true;
}

}  // namespace

ColorInputType::ColorInputType(HTMLInputElement& element)
    : InputType(Type::kColor, element) {}

InputType::ValueMode ColorInputType::GetValueMode() const {
  return ValueMode::kValue;
}

std::u16string ColorInputType::SanitizeValue(
    std::u16string_view proposed) const {
  if (!IsValidColorString(proposed)) {
    return u"#000000";
  }
  return base::ToLowerASCII(proposed);
}

}  // namespace mitto
