// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_flip_revert_value.h
// Upstream: third_party/blink/renderer/core/css/css_flip_revert_value.cc

#include "mitto/style/css_flip_revert_value.h"

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/css/css_property.h"

namespace mitto {

CssFlipRevertValue::CssFlipRevertValue(CssPropertyId property_id,
                                       TryTacticTransform transform)
    : CssValue(Type::kFlipRevert),
      property_id_(property_id),
      transform_(transform) {}

CssFlipRevertValue::~CssFlipRevertValue() = default;

std::u16string CssFlipRevertValue::CssText() const {
  return base::StrCat({u"-internal-flip-revert(",
                       base::ASCIIToUTF16(CssProperty::Get(property_id_).name),
                       u")"});
}

bool CssFlipRevertValue::EqualsSameType(const CssValue& other) const {
  const auto& value = To<CssFlipRevertValue>(other);
  return property_id_ == value.property_id_ && transform_ == value.transform_;
}

}  // namespace mitto
