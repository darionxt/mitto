// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_function_value.h"

#include <utility>

#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"

namespace mitto {

CssFunctionValue::CssFunctionValue(CssValueId function_type,
                                   Separator separator,
                                   Values values)
    : CssValueList(Type::kFunction, separator, std::move(values)),
      function_type_(function_type) {}

CssFunctionValue::~CssFunctionValue() = default;

std::u16string CssFunctionValue::CssText() const {
  return base::StrCat({base::ASCIIToUTF16(CssValueName(function_type_)), u"(",
                       CssValueList::CssText(), u")"});
}

bool CssFunctionValue::EqualsSameType(const CssValue& other) const {
  return function_type_ == To<CssFunctionValue>(other).function_type_ &&
         CssValueList::EqualsSameType(other);
}

}  // namespace mitto
