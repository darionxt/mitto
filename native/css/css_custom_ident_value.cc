// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_custom_ident_value.h"

#include <utility>

#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

CssCustomIdentValue::CssCustomIdentValue(std::u16string value)
    : CssValue(Type::kCustomIdent), value_(std::move(value)) {}

CssCustomIdentValue::CssCustomIdentValue(CssPropertyId property_id)
    : CssValue(Type::kCustomIdent), property_id_(property_id) {
  DCHECK(IsKnownPropertyId());
}

CssCustomIdentValue::~CssCustomIdentValue() = default;

std::u16string CssCustomIdentValue::CssText() const {
  if (IsKnownPropertyId()) {
    return base::ASCIIToUTF16(CssProperty::Get(property_id_).name);
  }
  std::u16string text;
  SerializeIdentifier(value_, text);
  return text;
}

bool CssCustomIdentValue::EqualsSameType(const CssValue& other) const {
  const auto& ident = To<CssCustomIdentValue>(other);
  return property_id_ == ident.property_id_ && value_ == ident.value_;
}

}  // namespace mitto
