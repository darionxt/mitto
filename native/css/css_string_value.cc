// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_string_value.h"

#include <utility>

#include "mitto/css/css_serialization.h"

namespace mitto {

CssStringValue::CssStringValue(std::u16string value)
    : CssValue(Type::kString), value_(std::move(value)) {}

CssStringValue::~CssStringValue() = default;

std::u16string CssStringValue::CssText() const {
  std::u16string text;
  SerializeString(value_, text);
  return text;
}

bool CssStringValue::EqualsSameType(const CssValue& other) const {
  return value_ == To<CssStringValue>(other).value_;
}

}  // namespace mitto
