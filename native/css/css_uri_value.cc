// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/css/css_uri_value.h"

#include <utility>

namespace mitto {

CssUriValue::CssUriValue(CssUrlData url_data)
    : CssValue(Type::kUri), url_data_(std::move(url_data)) {}

CssUriValue::~CssUriValue() = default;

scoped_refptr<const CssUriValue> CssUriValue::ComputedCssValue(
    const GURL& base_url,
    std::string_view encoding) const {
  return base::MakeRefCounted<CssUriValue>(
      url_data_.MakeResolved(base_url, encoding));
}

std::u16string CssUriValue::CssText() const {
  return url_data_.CssText();
}

bool CssUriValue::EqualsSameType(const CssValue& other) const {
  return url_data_ == To<CssUriValue>(other).url_data_;
}

}  // namespace mitto
