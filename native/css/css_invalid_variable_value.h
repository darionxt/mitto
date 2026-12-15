// Copyright 2018 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What a custom property holds where its value turned out invalid when style
// was computed, or where it depends on itself:
// https://drafts.csswg.org/css-variables/#guaranteed-invalid
//
// Upstream: third_party/blink/renderer/core/css/css_invalid_variable_value.h
// Upstream: third_party/blink/renderer/core/css/css_invalid_variable_value.cc
// Upstream: third_party/blink/renderer/core/css/css_cyclic_variable_value.h
// Upstream: third_party/blink/renderer/core/css/css_cyclic_variable_value.cc

#ifndef MITTO_CSS_CSS_INVALID_VARIABLE_VALUE_H_
#define MITTO_CSS_CSS_INVALID_VARIABLE_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"

namespace mitto {

class CssInvalidVariableValue final : public CssValue {
 public:
  enum class Reason {
    kInvalid,
    kCyclic,
  };

  static bool Is(const CssValue& value) {
    return value.type() == Type::kInvalidVariable ||
           value.type() == Type::kCyclicVariable;
  }

  explicit CssInvalidVariableValue(Reason reason = Reason::kInvalid);

  bool IsCyclic() const { return type() == Type::kCyclicVariable; }

  std::u16string CssText() const override;

 private:
  ~CssInvalidVariableValue() override;

  bool EqualsSameType(const CssValue& other) const override;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_INVALID_VARIABLE_VALUE_H_
