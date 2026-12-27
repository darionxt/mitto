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
// Upstream: third_party/blink/renderer/core/html/forms/url_input_type.cc

#include "mitto/dom/url_input_type.h"

#include "mitto/dom/html_input_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/platform_locale.h"
#include "mitto/dom/resolved_url.h"

namespace mitto {

URLInputType::URLInputType(HTMLInputElement& element)
    : BaseTextInputType(Type::kURL, element) {}

std::u16string URLInputType::SanitizeValue(std::u16string_view proposed) const {
  return BaseTextInputType::SanitizeValue(StripHTMLSpaces(proposed));
}

std::u16string URLInputType::SanitizeUserInputValue(
    std::u16string_view proposed) const {
  // Do not call URLInputType::SanitizeValue.
  return BaseTextInputType::SanitizeValue(proposed);
}

bool URLInputType::TypeMismatchFor(std::u16string_view value) const {
  return !value.empty() && !ResolvedURL(ResolvedURL(), value).IsValid();
}

bool URLInputType::TypeMismatch() const {
  return TypeMismatchFor(GetElement().Value());
}

std::u16string URLInputType::TypeMismatchText() const {
  return Locale::DefaultLocale().QueryString(
      Locale::StringId::kTypeMismatchUrl);
}

}  // namespace mitto
