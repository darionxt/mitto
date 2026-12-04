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
// The types of text, as Blink's BaseTextInputType has them: email,
// password, search, tel, text and url, which take a placeholder and whose
// value dir=auto reads.
//
// Upstream: third_party/blink/renderer/core/html/forms/base_text_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/base_text_input_type.cc

#ifndef MITTO_DOM_BASE_TEXT_INPUT_TYPE_H_
#define MITTO_DOM_BASE_TEXT_INPUT_TYPE_H_

#include <string>
#include <string_view>

#include "mitto/dom/text_field_input_type.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

namespace bindings {
class ScriptRegexp;
}  // namespace bindings

class BaseTextInputType : public TextFieldInputType {
 public:
  ~BaseTextInputType() override;

  void Trace(cppgc::Visitor* visitor) const override;

  // InputType:
  bool SupportsPlaceholder() const override;
  bool SupportsSelectionAPI() const override;
  bool IsAutoDirectionalityFormAssociated() const override;
  // Whether the value, or with the multiple attribute an email address of
  // it, does not match all of the pattern attribute, compiled with the v
  // flag. A pattern that does not compile on its own matches anything, and
  // adds Blink's console error, once for each pattern, as the type keeps the
  // last one it compiled.
  bool PatternMismatch(std::u16string_view value) const override;

 protected:
  BaseTextInputType(Type type, HTMLInputElement& element);

 private:
  bool PatternMismatchPerValue(std::u16string_view value) const;

  mutable cppgc::Member<bindings::ScriptRegexp> regexp_;
  mutable std::u16string pattern_for_regexp_;
};

}  // namespace mitto

#endif  // MITTO_DOM_BASE_TEXT_INPUT_TYPE_H_
