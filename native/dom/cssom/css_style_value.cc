// Copyright 2016 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_style_value.h"

#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_style_value.h"

namespace mitto {

namespace {

class StyleValueForKnownGap : public CSSStyleValue {
 public:
  StyleValueForKnownGap() : CSSStyleValue(Kind::kKnownGap) {}

  scoped_refptr<const CssValue> ToCssValue() const override { return nullptr; }
};

}  // namespace

// static
bindings::ScriptWrappable* CSSStyleValue::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  return bindings::MakeForKnownGap<StyleValueForKnownGap>(
      info, bindings::V8CSSStyleValue::kWrapperTypeInfo);
}

CSSStyleValue::CSSStyleValue(Kind kind) : kind_(kind) {}

CSSStyleValue::~CSSStyleValue() = default;

const bindings::WrapperTypeInfo* CSSStyleValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSStyleValue::kWrapperTypeInfo;
}

std::u16string CSSStyleValue::ToString() const {
  const scoped_refptr<const CssValue> value = ToCssValue();
  return value ? value->CssText() : std::u16string();
}

// static
void CSSStyleValue::ThrowIndexOutsideRange(
    uint32_t index,
    uint32_t size,
    bindings::ExceptionState& exception_state) {
  exception_state.ThrowRangeError(base::StrCat(
      {"The index provided (", base::NumberToString(index),
       ") is outside the range [0, ", base::NumberToString(size), "]."}));
}

}  // namespace mitto
