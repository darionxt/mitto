// Copyright (c) 2010 Google Inc. All rights reserved.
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
// The output element, as Blink's HTMLOutputElement: a labelable form control
// that is never disabled, whose value is its text content, whose default
// value is that while it is in the default value mode, and the value it had
// when a script first set its value otherwise, and whose htmlFor is its for
// attribute's tokens. Its reset comes with the form's.
//
// Upstream: third_party/blink/renderer/core/html/forms/html_output_element.cc

#ifndef MITTO_DOM_HTML_OUTPUT_ELEMENT_H_
#define MITTO_DOM_HTML_OUTPUT_ELEMENT_H_

#include <string>

#include "mitto/dom/dom_token_list.h"
#include "mitto/dom/html_form_control_element.h"

namespace mitto {

class HTMLOutputElement final : public HTMLFormControlElement {
 public:
  static HTMLOutputElement* Create(Document& document);

  explicit HTMLOutputElement(Document& document);
  ~HTMLOutputElement() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;

  // The members of the interface beyond its reflected attributes.
  DOMTokenList* HtmlFor() {
    return EnsureTokenList(u"for", DOMTokenList::SupportedTokens::kNone);
  }
  std::u16string Type() const { return u"output"; }
  std::u16string Value() const;
  void SetValue(const std::u16string& value);
  std::u16string DefaultValue() const;
  void SetDefaultValue(const std::u16string& value);
  // Whether its text is its default value, which a position may then be in
  // (editing_utilities.h).
  bool IsDefaultValueMode() const { return is_default_value_mode_; }

  // HTMLElement:
  bool IsLabelable() const override;

  // Node: an output is never disabled.
  bool IsDisabledFormControl() const override;
  // Element: focusable as an HTML element is, by a tabindex.
  FocusableState SupportsFocus() const override;

  // ListedElement: an output is never a candidate for constraint validation,
  // whatever its custom error.
  bool WillValidate() const override;

 protected:
  // HTMLFormControlElement: back to the default value mode with its default
  // value as its text, unless that is its value already, as Blink's
  // ResetImpl().
  void ResetImpl() override;

 private:
  // The DOM standard's "string replace all", as Blink's setTextContent().
  void ReplaceAllWithText(const std::u16string& text);

  bool is_default_value_mode_ = true;
  std::u16string default_value_;
};

}  // namespace mitto

#endif  // MITTO_DOM_HTML_OUTPUT_ELEMENT_H_
