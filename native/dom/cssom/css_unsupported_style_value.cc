// Copyright 2016 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_unsupported_style_value.h"

#include <utility>

#include "mitto/bindings/script_wrappable.h"

namespace mitto {

CSSUnsupportedStyleValue::CSSUnsupportedStyleValue(
    std::optional<CssPropertyName> name,
    std::u16string css_text)
    : CSSStyleValue(Kind::kUnsupported),
      name_(std::move(name)),
      css_text_(std::move(css_text)) {}

CSSUnsupportedStyleValue::~CSSUnsupportedStyleValue() = default;

// static
const CSSUnsupportedStyleValue* CSSUnsupportedStyleValue::From(
    const CSSStyleValue& value) {
  return value.GetKind() == Kind::kUnsupported
             ? static_cast<const CSSUnsupportedStyleValue*>(&value)
             : nullptr;
}

CSSUnsupportedStyleValue* CSSUnsupportedStyleValue::WithCssText(
    std::u16string css_text) const {
  return bindings::MakeGarbageCollected<CSSUnsupportedStyleValue>(
      name_, std::move(css_text));
}

scoped_refptr<const CssValue> CSSUnsupportedStyleValue::ToCssValue() const {
  return nullptr;
}

std::u16string CSSUnsupportedStyleValue::ToString() const {
  return css_text_;
}

}  // namespace mitto
