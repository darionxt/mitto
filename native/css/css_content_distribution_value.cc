// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_content_distribution_value.cc

#include "mitto/css/css_content_distribution_value.h"

#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssContentDistributionValue::CssContentDistributionValue(
    CssValueId distribution,
    CssValueId position,
    CssValueId overflow)
    : CssValue(Type::kContentDistribution),
      distribution_(distribution),
      position_(position),
      overflow_(overflow) {}

CssContentDistributionValue::~CssContentDistributionValue() = default;

std::u16string CssContentDistributionValue::CssText() const {
  std::u16string result;
  for (const CssValueId id : {distribution_, overflow_, position_}) {
    if (id == CssValueId::kInvalid) {
      continue;
    }
    if (!result.empty()) {
      result += u' ';
    }
    result += base::ASCIIToUTF16(CssValueName(id));
  }
  return result;
}

bool CssContentDistributionValue::EqualsSameType(const CssValue& other) const {
  const auto& value = To<CssContentDistributionValue>(other);
  return distribution_ == value.distribution_ && position_ == value.position_ &&
         overflow_ == value.overflow_;
}

}  // namespace mitto
