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
// Upstream: third_party/blink/renderer/core/html/forms/text_field_input_type.cc

#include "mitto/dom/text_field_input_type.h"

#include "mitto/dom/html_input_element.h"

namespace mitto {

namespace {

bool IsASCIILineBreak(char16_t c) {
  return c == '\r' || c == '\n';
}

}  // namespace

TextFieldInputType::TextFieldInputType(Type type, HTMLInputElement& element)
    : InputType(type, element) {}

TextFieldInputType::~TextFieldInputType() = default;

InputType::ValueMode TextFieldInputType::GetValueMode() const {
  return ValueMode::kValue;
}

std::u16string TextFieldInputType::SanitizeValue(
    std::u16string_view proposed) const {
  // Blink's LimitLength() to the largest int leaves any string that fits
  // in memory as it is.
  std::u16string value;
  value.reserve(proposed.size());
  for (const char16_t c : proposed) {
    if (!IsASCIILineBreak(c)) {
      value.push_back(c);
    }
  }
  return value;
}

void TextFieldInputType::SetValue(const std::u16string& sanitized_value, bool) {
  // We don't use InputType::SetValue. TextFieldInputType dispatches events
  // different way from InputType::SetValue, and a script's setting fires
  // none.
  GetElement().SetNonAttributeValue(sanitized_value);
}

bool TextFieldInputType::SupportsReadOnly() const {
  return true;
}

}  // namespace mitto
