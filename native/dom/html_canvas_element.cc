// Copyright (C) 2004, 2006, 2007 Apple Inc. All rights reserved.
// Copyright (C) 2007 Alp Toker <alp@atoker.com>
// Copyright (C) 2010 Torch Mobile (Beijing) Co. Ltd. All rights reserved.
// Copyright (C) 2004, 2006, 2009, 2010 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/dom/html_canvas_element.h"

#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "mitto/bindings/per_isolate_data.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/bindings/runtime_features.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_html_canvas_element.h"
#include "mitto/dom/html_parser_idioms.h"
#include "mitto/dom/html_plugin_element.h"
#include "mitto/dom/style_version.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/layout_html_canvas.h"
#include "v8/include/v8-isolate.h"

namespace mitto {

namespace {

constexpr uint32_t kDefaultWidth = 300;
constexpr uint32_t kDefaultHeight = 150;

}  // namespace

// static
uint32_t HTMLCanvasElement::Dimension(const Element& element,
                                      std::u16string_view name,
                                      uint32_t default_value) {
  // Blink's Reset(): an attribute that is not a non-negative integer of at
  // most 2147483647 gives the default.
  const std::u16string* value = element.FindAttribute(name);
  const std::optional<uint32_t> parsed =
      value ? ParseHTMLNonNegativeInteger(*value) : std::nullopt;
  return parsed && *parsed <= 0x7fffffffu ? *parsed : default_value;
}

// static
HTMLCanvasElement* HTMLCanvasElement::Create(Document& document) {
  return bindings::MakeGarbageCollected<HTMLCanvasElement>(document);
}

HTMLCanvasElement::HTMLCanvasElement(Document& document)
    : HTMLElement(document, u"canvas") {}

const bindings::WrapperTypeInfo* HTMLCanvasElement::GetWrapperTypeInfo() const {
  return &bindings::V8HTMLCanvasElement::kWrapperTypeInfo;
}

uint32_t HTMLCanvasElement::Width() const {
  return Dimension(*this, u"width", kDefaultWidth);
}

void HTMLCanvasElement::SetWidth(uint32_t value,
                                 bindings::ExceptionState& exception_state) {
  // Blink's SetUnsignedIntegralAttribute() with the canvas's default.
  SetAttributeWithoutValidation(
      u"width",
      base::NumberToString16(value > 0x7fffffffu ? kDefaultWidth : value));
}

uint32_t HTMLCanvasElement::Height() const {
  return Dimension(*this, u"height", kDefaultHeight);
}

void HTMLCanvasElement::SetHeight(uint32_t value,
                                  bindings::ExceptionState& exception_state) {
  SetAttributeWithoutValidation(
      u"height",
      base::NumberToString16(value > 0x7fffffffu ? kDefaultHeight : value));
}

gfx::Size HTMLCanvasElement::Size() const {
  // Neither is more than an int holds.
  return gfx::Size(static_cast<int>(Width()), static_cast<int>(Height()));
}

void HTMLCanvasElement::AttributeChanged(const QualifiedName& name,
                                         const std::u16string* old_value,
                                         const std::u16string* new_value) {
  HTMLElement::AttributeChanged(name, old_value, new_value);
  if (name.namespace_uri) {
    return;
  }
  if (name.local_name == u"width" || name.local_name == u"height") {
    // Its box is another one while its scripts are off.
    if (auto* const canvas = DynamicTo<LayoutHTMLCanvas>(GetLayoutObject())) {
      canvas->CanvasSizeChanged();
      RunStyleChangeCallbacks();
    }
    return;
  }
  if (name.local_name != u"content") {
    return;
  }
  v8::Isolate* const isolate = v8::Isolate::TryGetCurrent();
  const bindings::RuntimeFeatureSet* const features =
      isolate ? bindings::PerIsolateData::FeaturesOf(isolate) : nullptr;
  if (!features ||
      !features->IsEnabled(bindings::RuntimeFeature::kCanvasDrawElement)) {
    return;
  }
  const auto drawable = [](const std::u16string* value) {
    return value && base::EqualsCaseInsensitiveASCII(*value, u"drawable");
  };
  if (drawable(old_value) != drawable(new_value)) {
    HTMLPlugInElement::ReattachPluginElementsIn(*this);
  }
}

}  // namespace mitto
