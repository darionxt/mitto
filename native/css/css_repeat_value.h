// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// repeat() in the lists of the rules between rows and columns:
// https://drafts.csswg.org/css-gaps-1/#typedef-gap-rule-list
//
// Upstream: third_party/blink/renderer/core/css/css_repeat_value.h

#ifndef MITTO_CSS_CSS_REPEAT_VALUE_H_
#define MITTO_CSS_CSS_REPEAT_VALUE_H_

#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_list.h"

namespace mitto {

class CssRepeatValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kRepeat;
  }

  // `repetitions` is null for repeat(auto, ...).
  CssRepeatValue(scoped_refptr<const CssPrimitiveValue> repetitions,
                 scoped_refptr<const CssValueList> values);

  const CssPrimitiveValue* Repetitions() const { return repetitions_.get(); }
  bool IsAutoRepeat() const { return !repetitions_; }
  const CssValueList& Values() const { return *values_; }

  std::u16string CssText() const override;

 private:
  ~CssRepeatValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const scoped_refptr<const CssPrimitiveValue> repetitions_;
  const scoped_refptr<const CssValueList> values_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_REPEAT_VALUE_H_
