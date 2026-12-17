// Copyright 2021 The Chromium Authors
// Copyright 2025 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_ratio_value.cc
// Upstream: third_party/blink/renderer/core/css/css_superellipse_value.cc

#include "mitto/css/css_box_values.h"

#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"

namespace mitto {

CssRatioValue::CssRatioValue(scoped_refptr<const CssPrimitiveValue> first,
                             scoped_refptr<const CssPrimitiveValue> second)
    : CssValue(Type::kRatio),
      first_(std::move(first)),
      second_(std::move(second)) {
  DCHECK(first_ && second_);
}

CssRatioValue::~CssRatioValue() = default;

std::u16string CssRatioValue::CssText() const {
  return base::StrCat({first_->CssText(), u" / ", second_->CssText()});
}

bool CssRatioValue::EqualsSameType(const CssValue& other) const {
  const auto& ratio = To<CssRatioValue>(other);
  return *first_ == *ratio.first_ && *second_ == *ratio.second_;
}

CssSuperellipseValue::CssSuperellipseValue(
    scoped_refptr<const CssPrimitiveValue> param)
    : CssValue(Type::kSuperellipse), param_(std::move(param)) {
  DCHECK(param_);
}

CssSuperellipseValue::~CssSuperellipseValue() = default;

std::u16string CssSuperellipseValue::CssText() const {
  return base::StrCat({u"superellipse(", param_->CssText(), u")"});
}

bool CssSuperellipseValue::EqualsSameType(const CssValue& other) const {
  return *param_ == *To<CssSuperellipseValue>(other).param_;
}

}  // namespace mitto
