// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// How an image of a background or a mask repeats:
// https://drafts.csswg.org/css-backgrounds/#typedef-repeat-style
//
// Upstream: third_party/blink/renderer/core/css/css_repeat_style_value.h

#ifndef MITTO_CSS_CSS_REPEAT_STYLE_VALUE_H_
#define MITTO_CSS_CSS_REPEAT_STYLE_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssRepeatStyleValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kRepeatStyle;
  }

  // `id` is repeat-x, repeat-y or what both axes have.
  explicit CssRepeatStyleValue(CssValueId id);
  CssRepeatStyleValue(CssValueId x, CssValueId y);

  CssValueId X() const { return x_; }
  CssValueId Y() const { return y_; }

  std::u16string CssText() const override;

 private:
  ~CssRepeatStyleValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId x_;
  const CssValueId y_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_REPEAT_STYLE_VALUE_H_
