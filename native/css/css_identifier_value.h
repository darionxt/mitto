// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A value keyword, such as `auto` or `lower-roman`, other than a CSS-wide one.
//
// Upstream: third_party/blink/renderer/core/css/css_identifier_value.h
// Upstream: third_party/blink/renderer/core/css/css_identifier_value.cc

#ifndef MITTO_CSS_CSS_IDENTIFIER_VALUE_H_
#define MITTO_CSS_CSS_IDENTIFIER_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssIdentifierValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kIdentifier;
  }

  explicit CssIdentifierValue(CssValueId value_id);

  CssValueId value_id() const { return value_id_; }

  std::u16string CssText() const override;

 private:
  ~CssIdentifierValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId value_id_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_IDENTIFIER_VALUE_H_
