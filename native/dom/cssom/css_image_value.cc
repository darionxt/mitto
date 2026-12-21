// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_image_value.h"

#include <utility>

#include "mitto/bindings/v8_css_image_value.h"

namespace mitto {

CSSImageValue::CSSImageValue(scoped_refptr<const CssUriValue> url)
    : CSSStyleValue(Kind::kImage), url_(std::move(url)) {}

CSSImageValue::~CSSImageValue() = default;

const bindings::WrapperTypeInfo* CSSImageValue::GetWrapperTypeInfo() const {
  return &bindings::V8CSSImageValue::kWrapperTypeInfo;
}

scoped_refptr<const CssValue> CSSImageValue::ToCssValue() const {
  return url_;
}

}  // namespace mitto
