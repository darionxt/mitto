// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The value of `align-content` and `justify-content`:
// https://drafts.csswg.org/css-align-3/#content-distribution
//
// Upstream: third_party/blink/renderer/core/css/css_content_distribution_value.h

#ifndef MITTO_CSS_CSS_CONTENT_DISTRIBUTION_VALUE_H_
#define MITTO_CSS_CSS_CONTENT_DISTRIBUTION_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssContentDistributionValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kContentDistribution;
  }

  // Each is kInvalid where the value does not say it.
  CssContentDistributionValue(CssValueId distribution,
                              CssValueId position,
                              CssValueId overflow);

  CssValueId Distribution() const { return distribution_; }
  CssValueId Position() const { return position_; }
  CssValueId Overflow() const { return overflow_; }

  std::u16string CssText() const override;

 private:
  ~CssContentDistributionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId distribution_;
  const CssValueId position_;
  const CssValueId overflow_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_CONTENT_DISTRIBUTION_VALUE_H_
