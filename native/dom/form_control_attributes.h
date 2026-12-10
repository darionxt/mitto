// Copyright (C) 1999 Lars Knoll (knoll@kde.org)
//           (C) 1999 Antti Koivisto (koivisto@kde.org)
//           (C) 2001 Dirk Mueller (mueller@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007 Apple Inc. All rights reserved.
//           (C) 2006 Alexey Proskuryakov (ap@nypop.com)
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
// What form controls reflect of their content attributes as Blink's form
// classes read them: the form's encoding type, method and action that
// formEnctype, formMethod and formAction give, the autofill value that
// autocomplete gives, and a text control's maxLength and minLength.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element.cc
// Upstream: third_party/blink/renderer/core/html/forms/html_form_control_element_with_state.cc
// Upstream: third_party/blink/renderer/core/html/forms/text_control_element.cc
// Upstream: third_party/blink/renderer/core/loader/form_submission.cc

#ifndef MITTO_DOM_FORM_CONTROL_ATTRIBUTES_H_
#define MITTO_DOM_FORM_CONTROL_ATTRIBUTES_H_

#include <stdint.h>

#include <string>
#include <string_view>

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Element;

// FormSubmission::Attributes::ParseEncodingType(): multipart/form-data or
// text/plain in any case, else application/x-www-form-urlencoded.
std::u16string_view ParseFormEncodingType(std::u16string_view type);
// MethodString(ParseMethodType()): post or dialog in any case, else get.
std::u16string_view ParseFormMethod(std::u16string_view method);

// HTMLFormControlElement's formEnctype and formMethod: "" while the content
// attribute is missing.
std::u16string FormEnctypeOf(const Element& element);
std::u16string FormMethodOf(const Element& element);
// formAction and the form's action: the document's URL while the content
// attribute is missing or empty, else the attribute resolved, which an URL
// that does not resolve gives as the canonicalizer wrote it.
std::u16string FormActionOf(const Element& element, std::u16string_view name);

// IDLExposedAutofillValue(): the autocomplete attribute's autofill detail
// tokens, lowercased, or "" for tokens that do not make one. A hidden input
// gives "" for "on" and "off".
std::u16string ExposedAutofillValue(const Element& element,
                                    bool is_hidden_input);

// TextControlElement's maxLength and minLength: the content attribute's
// integer, or -1 for one that is missing, does not parse or is negative.
int32_t TextControlMaxLength(const Element& element);
int32_t TextControlMinLength(const Element& element);
void SetTextControlMaxLength(Element& element,
                             int32_t value,
                             bindings::ExceptionState& exception_state);
void SetTextControlMinLength(Element& element,
                             int32_t value,
                             bindings::ExceptionState& exception_state);

}  // namespace mitto

#endif  // MITTO_DOM_FORM_CONTROL_ATTRIBUTES_H_
