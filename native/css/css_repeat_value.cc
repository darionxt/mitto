// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_repeat_value.cc

#include "mitto/css/css_repeat_value.h"

#include <utility>

#include "base/strings/strcat.h"

namespace mitto {

CssRepeatValue::CssRepeatValue(
    scoped_refptr<const CssPrimitiveValue> repetitions,
    scoped_refptr<const CssValueList> values)
    : CssValue(Type::kRepeat),
      repetitions_(std::move(repetitions)),
      values_(std::move(values)) {}

CssRepeatValue::~CssRepeatValue() = default;

std::u16string CssRepeatValue::CssText() const {
  return base::StrCat({u"repeat(",
                       repetitions_ ? repetitions_->CssText() : u"auto", u", ",
                       values_->CssText(), u")"});
}

bool CssRepeatValue::EqualsSameType(const CssValue& other) const {
  const auto& repeat = To<CssRepeatValue>(other);
  return AreOneCssValue(repetitions_.get(), repeat.repetitions_.get()) &&
         *values_ == *repeat.values_;
}

}  // namespace mitto
