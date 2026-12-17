// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A keyword that stands for names of the tree that its rule is in, such as that
// of `anchor-scope: all`.
//
// Upstream: third_party/blink/renderer/core/css/css_scoped_keyword_value.h

#ifndef MITTO_CSS_CSS_SCOPED_KEYWORD_VALUE_H_
#define MITTO_CSS_CSS_SCOPED_KEYWORD_VALUE_H_

#include <string>

#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssScopedKeywordValue final : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kScopedKeyword;
  }

  explicit CssScopedKeywordValue(CssValueId value_id);

  CssValueId value_id() const { return value_id_; }

  std::u16string CssText() const override;

 private:
  ~CssScopedKeywordValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssValueId value_id_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_SCOPED_KEYWORD_VALUE_H_
