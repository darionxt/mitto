// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A <custom-ident>, such as an animation's name, or a property's name where a
// value holds one, as in transition-property.
//
// ident() is behind CSSIdentFunction, which Chrome does not turn on, so a
// custom ident never holds a function here.
//
// Upstream: third_party/blink/renderer/core/css/css_custom_ident_value.h
// Upstream: third_party/blink/renderer/core/css/css_custom_ident_value.cc

#ifndef MITTO_CSS_CSS_CUSTOM_IDENT_VALUE_H_
#define MITTO_CSS_CSS_CUSTOM_IDENT_VALUE_H_

#include <string>

#include "mitto/css/css_property_id.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssCustomIdentValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kCustomIdent;
  }

  explicit CssCustomIdentValue(std::u16string value);
  explicit CssCustomIdentValue(CssPropertyId property_id);

  // The ident, unless it names a property that Chrome knows.
  const std::u16string& Value() const {
    DCHECK(!IsKnownPropertyId());
    return value_;
  }
  bool IsKnownPropertyId() const {
    return property_id_ != CssPropertyId::kInvalid;
  }
  CssPropertyId ValueAsPropertyId() const {
    DCHECK(IsKnownPropertyId());
    return property_id_;
  }

  std::u16string CssText() const override;

 private:
  ~CssCustomIdentValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const std::u16string value_;
  const CssPropertyId property_id_ = CssPropertyId::kInvalid;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_CUSTOM_IDENT_VALUE_H_
