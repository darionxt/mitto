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
// This file is part of the WebKit project.
//
// Copyright (C) 2009 Michelangelo De Simone <micdesim@gmail.com>
// Copyright (C) 2010 Google Inc. All rights reserved.
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// The input type email, as Blink's EmailInputType: a value without line
// breaks or leading and trailing spaces, or, with the multiple attribute,
// addresses between commas, each without them. The value that the value
// attribute gives has its domains of other scripts in ASCII, by UTS 46, as
// Chrome's SanitizeIDNEmailFormInput has it.
//
// Upstream: third_party/blink/renderer/core/html/forms/email_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/email_input_type.cc

#ifndef MITTO_DOM_EMAIL_INPUT_TYPE_H_
#define MITTO_DOM_EMAIL_INPUT_TYPE_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mitto/dom/base_text_input_type.h"

namespace mitto {

class EmailInputType final : public BaseTextInputType {
 public:
  explicit EmailInputType(HTMLInputElement& element);

  // Whether `address` is a valid email address, by the HTML Standard's
  // pattern, which Blink matches with a regular expression.
  static bool IsValidEmailAddress(std::u16string_view address);
  // An address whose domain is not ASCII, in ASCII by UTS 46, if that
  // makes it valid, or else as it is.
  static std::u16string ConvertEmailAddressToAscii(std::u16string_view address);
  // The pieces of a value between commas, empty ones too.
  static std::vector<std::u16string_view> ParseMultipleValues(
      std::u16string_view value);

  // InputType:
  std::u16string SanitizeValue(std::u16string_view proposed) const override;
  bool SupportsSelectionAPI() const override;
  void MultipleAttributeChanged() override;
  bool TypeMismatchFor(std::u16string_view value) const override;
  bool TypeMismatch() const override;

  // Blink's ConvertFromVisibleValue(), which turns the sanitized value of
  // the value attribute into the element's value.
  std::u16string ConvertFromVisibleValue(std::u16string_view visible) const;

 protected:
  // Chrome's message for the first address that is not valid, which names
  // what is wrong with it. Blink shows the domain of an address whose
  // labels start with "xn--" in Unicode, by url_formatter's rules of when
  // that is safe, which a Page lacks: a Known Gap, which shows it as it is.
  std::u16string TypeMismatchText() const override;

 private:
  // Blink's FindInvalidAddress(): null for a valid value, else the first
  // address that is not valid, stripped of HTML spaces.
  std::optional<std::u16string> FindInvalidAddress(
      std::u16string_view value) const;
};

}  // namespace mitto

#endif  // MITTO_DOM_EMAIL_INPUT_TYPE_H_
