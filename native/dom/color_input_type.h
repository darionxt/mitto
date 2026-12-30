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
// The input type color, as Blink's ColorInputType: a value that is always
// a color, #rrggbb in lower case, and black for anything else. Chrome 157
// takes any CSS color that parses to an absolute color, and system colors,
// as ColorInputAcceptsCSSColors has it (css_parser.h), and makes it opaque;
// InputTypeColorEnhancements, whose colorspace and alpha attributes keep
// other forms, is off. Blink's color chooser has no counterpart.
//
// Upstream: third_party/blink/renderer/core/html/forms/color_input_type.h
// Upstream: third_party/blink/renderer/core/html/forms/color_input_type.cc

#ifndef MITTO_DOM_COLOR_INPUT_TYPE_H_
#define MITTO_DOM_COLOR_INPUT_TYPE_H_

#include <string>
#include <string_view>

#include "mitto/dom/input_type.h"

namespace mitto {

class ColorInputType final : public InputType {
 public:
  explicit ColorInputType(HTMLInputElement& element);

  // InputType:
  ValueMode GetValueMode() const override;
  std::u16string SanitizeValue(std::u16string_view proposed) const override;
  void WarnIfValueIsInvalid(std::u16string_view value) const override;
  bool SupportsRequired() const override;
  void UpdateView() override;
  // A Page has no choosers, so the activation is used up and none opens.
  void HandleDOMActivateEvent(Event& event) override;

 protected:
  // InputType: the swatch of its color, in a box of its own.
  void CreateShadowSubtree(ShadowRoot& root) override;
};

}  // namespace mitto

#endif  // MITTO_DOM_COLOR_INPUT_TYPE_H_
