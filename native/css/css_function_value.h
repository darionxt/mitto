// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A function and its arguments, such as one of transform's.
//
// Upstream: third_party/blink/renderer/core/css/css_function_value.h
// Upstream: third_party/blink/renderer/core/css/css_function_value.cc

#ifndef MITTO_CSS_CSS_FUNCTION_VALUE_H_
#define MITTO_CSS_CSS_FUNCTION_VALUE_H_

#include <string>

#include "mitto/css/css_value_id.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

class CssFunctionValue final : public CssValueList {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kFunction;
  }

  explicit CssFunctionValue(CssValueId function_type,
                            Separator separator = Separator::kComma,
                            Values values = {});

  CssValueId FunctionType() const { return function_type_; }

  std::u16string CssText() const override;

 private:
  ~CssFunctionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId function_type_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_FUNCTION_VALUE_H_
