// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A <string>.
//
// Upstream: third_party/blink/renderer/core/css/css_string_value.h
// Upstream: third_party/blink/renderer/core/css/css_string_value.cc

#ifndef MITTO_CSS_CSS_STRING_VALUE_H_
#define MITTO_CSS_CSS_STRING_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"

namespace mitto {

class CssStringValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kString;
  }

  explicit CssStringValue(std::u16string value);

  const std::u16string& Value() const { return value_; }

  std::u16string CssText() const override;

 private:
  ~CssStringValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::u16string value_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_STRING_VALUE_H_
