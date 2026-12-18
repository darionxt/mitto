// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_scoped_keyword_value.cc

#include "mitto/css/css_scoped_keyword_value.h"

#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssScopedKeywordValue::CssScopedKeywordValue(CssValueId value_id)
    : CssValue(Type::kScopedKeyword), value_id_(value_id) {}

CssScopedKeywordValue::~CssScopedKeywordValue() = default;

std::u16string CssScopedKeywordValue::CssText() const {
  return base::ASCIIToUTF16(CssValueName(value_id_));
}

bool CssScopedKeywordValue::EqualsSameType(const CssValue& other) const {
  return value_id_ == To<CssScopedKeywordValue>(other).value_id_;
}

}  // namespace mitto
