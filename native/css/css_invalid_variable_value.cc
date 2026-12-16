// Copyright 2018 The Chromium Authors
// Copyright 2021 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_invalid_variable_value.h"

namespace mitto {

CssInvalidVariableValue::CssInvalidVariableValue(Reason reason)
    : CssValue(reason == Reason::kCyclic ? Type::kCyclicVariable
                                         : Type::kInvalidVariable) {}

CssInvalidVariableValue::~CssInvalidVariableValue() = default;

std::u16string CssInvalidVariableValue::CssText() const {
  return std::u16string();
}

bool CssInvalidVariableValue::EqualsSameType(const CssValue& other) const {
  return true;
}

}  // namespace mitto
