// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_repeat_style_value.cc

#include "mitto/css/css_repeat_style_value.h"

#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssRepeatStyleValue::CssRepeatStyleValue(CssValueId id)
    : CssRepeatStyleValue(
          id == CssValueId::kRepeatX
              ? CssValueId::kRepeat
              : (id == CssValueId::kRepeatY ? CssValueId::kNoRepeat : id),
          id == CssValueId::kRepeatX
              ? CssValueId::kNoRepeat
              : (id == CssValueId::kRepeatY ? CssValueId::kRepeat : id)) {}

CssRepeatStyleValue::CssRepeatStyleValue(CssValueId x, CssValueId y)
    : CssValue(Type::kRepeatStyle), x_(x), y_(y) {}

CssRepeatStyleValue::~CssRepeatStyleValue() = default;

std::u16string CssRepeatStyleValue::CssText() const {
  const auto name_of = [](CssValueId id) {
    return base::ASCIIToUTF16(CssValueName(id));
  };
  if (x_ == y_) {
    return name_of(x_);
  }
  if (x_ == CssValueId::kRepeat && y_ == CssValueId::kNoRepeat) {
    return name_of(CssValueId::kRepeatX);
  }
  if (x_ == CssValueId::kNoRepeat && y_ == CssValueId::kRepeat) {
    return name_of(CssValueId::kRepeatY);
  }
  return name_of(x_) + u' ' + name_of(y_);
}

bool CssRepeatStyleValue::EqualsSameType(const CssValue& other) const {
  const auto& style = To<CssRepeatStyleValue>(other);
  return x_ == style.x_ && y_ == style.y_;
}

}  // namespace mitto
