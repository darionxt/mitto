// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_identifier_value.h"

#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssIdentifierValue::CssIdentifierValue(CssValueId value_id)
    : CssValue(Type::kIdentifier), value_id_(value_id) {}

CssIdentifierValue::~CssIdentifierValue() = default;

std::u16string CssIdentifierValue::CssText() const {
  return base::ASCIIToUTF16(CssValueName(value_id_));
}

bool CssIdentifierValue::EqualsSameType(const CssValue& other) const {
  return value_id_ == To<CssIdentifierValue>(other).value_id_;
}

}  // namespace mitto
