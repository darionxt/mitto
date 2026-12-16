// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_pending_substitution_value.h"

#include <utility>

namespace mitto {

CssPendingSubstitutionValue::CssPendingSubstitutionValue(
    CssPropertyId shorthand_property_id,
    scoped_refptr<const CssUnparsedDeclarationValue> shorthand_value)
    : CssValue(Type::kPendingSubstitution),
      shorthand_property_id_(shorthand_property_id),
      shorthand_value_(std::move(shorthand_value)) {
  DCHECK(shorthand_value_);
}

CssPendingSubstitutionValue::~CssPendingSubstitutionValue() = default;

std::u16string CssPendingSubstitutionValue::CssText() const {
  return std::u16string();
}

bool CssPendingSubstitutionValue::EqualsSameType(const CssValue& other) const {
  return *shorthand_value_ ==
         *To<CssPendingSubstitutionValue>(other).shorthand_value_;
}

}  // namespace mitto
