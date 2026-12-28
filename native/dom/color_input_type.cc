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

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/color.h"
#include "mitto/css/css_parser.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event.h"
#include "mitto/dom/html_div_element.h"
#include "mitto/dom/html_input_element.h"
#include "mitto/dom/shadow_root.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr char16_t kBlackColorValue[] = u"#000000";
constexpr char16_t kFallbackColorValue[] = u"#000000";

// The Page's features, or those of stable on an isolate without the bindings'
// data, such as the tree builder's tests make.
bindings::RuntimeFeatureSet FeaturesOfPage() {
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  return features ? *features : bindings::RuntimeFeatureSet::Stable();
}

}  // namespace

ColorInputType::ColorInputType(HTMLInputElement& element)
    : InputType(Type::kColor, element) {}

InputType::ValueMode ColorInputType::GetValueMode() const {
  return ValueMode::kValue;
}

std::u16string ColorInputType::SanitizeValue(
    std::u16string_view proposed) const {
  // ColorInputAcceptsCSSColors is on in stable, and
  // InputTypeColorEnhancements off.
  //
  // 'currentcolor' is resolved to black.
  if (base::EqualsCaseInsensitiveASCII(proposed, u"currentcolor")) {
    return kBlackColorValue;
  }

  Color color;
  // Handle most color formats (hex, rgb, hsl, etc.) and System Colors (e.g.
  // "ActiveBorder").
  if (ParseColor(color, proposed, FeaturesOfPage()) ||
      ParseSystemColor(color, proposed)) {
    // If the input color has transparency, we drop the alpha channel (make
    // it opaque). Convert to sRGB and serialize as #rrggbb.
    return base::ToLowerASCII(
        Color::FromRGBA32(color.MakeOpaque().Rgb()).SerializeAsCanvasColor());
  }
  return kFallbackColorValue;
}

// A valid CSS color that is not in the form #rrggbb, such as red, warns too.
// Blink gives the message of #rrggbb only with InputTypeColorEnhancements and
// ColorInputAcceptsCSSColors both off, and the latter is on in Chrome 157.
void ColorInputType::WarnIfValueIsInvalid(std::u16string_view value) const {
  if (base::EqualsCaseInsensitiveASCII(value,
                                       GetElement().SanitizeValue(value))) {
    return;
  }
  AddWarningToConsole(
      "The specified value {} does not conform to the required format.  The "
      "value must be a valid CSS color.",
      value);
}

void ColorInputType::CreateShadowSubtree(ShadowRoot& root) {
  Document& document = GetElement().GetDocument();
  HTMLDivElement* const wrapper = HTMLDivElement::Create(document);
  wrapper->SetShadowPseudoId(u"-webkit-color-swatch-wrapper");
  HTMLDivElement* const swatch = HTMLDivElement::Create(document);
  swatch->SetShadowPseudoId(u"-webkit-color-swatch");
  wrapper->ParserAppendChild(swatch);
  root.ParserAppendChild(wrapper);
}

void ColorInputType::UpdateView() {
  Element* const swatch = static_cast<Element*>(
      GetElement().UserAgentShadowRoot()->FirstChild()->FirstChild());
  swatch->SetInlineStyleProperties(
      base::StrCat({u"background-color: ", GetElement().Value()}));
}

void ColorInputType::HandleDOMActivateEvent(Event& event) {
  if (!GetElement().IsDisabledFormControl() &&
      ConsumeActivationForChooser(
          "User activation is required to show the color picker.")) {
    event.SetDefaultHandled();
  }
}

bool ColorInputType::SupportsRequired() const {
  return false;
}

}  // namespace mitto
