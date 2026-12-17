// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_quad_value.cc

#include "mitto/css/css_quad_value.h"

#include <utility>

#include "base/check.h"
#include "base/strings/strcat.h"

namespace mitto {

CssQuadValue::CssQuadValue(scoped_refptr<const CssValue> top,
                           scoped_refptr<const CssValue> right,
                           scoped_refptr<const CssValue> bottom,
                           scoped_refptr<const CssValue> left,
                           TypeForSerialization serialization_type)
    : CssValue(Type::kQuad),
      top_(std::move(top)),
      right_(std::move(right)),
      bottom_(std::move(bottom)),
      left_(std::move(left)),
      serialization_type_(serialization_type) {
  DCHECK(top_ && right_ && bottom_ && left_);
}

CssQuadValue::CssQuadValue(scoped_refptr<const CssValue> all_sides,
                           TypeForSerialization serialization_type)
    : CssQuadValue(all_sides,
                   all_sides,
                   all_sides,
                   all_sides,
                   serialization_type) {}

CssQuadValue::~CssQuadValue() = default;

std::u16string CssQuadValue::CssText() const {
  const std::u16string top = top_->CssText();
  const std::u16string right = right_->CssText();
  const std::u16string bottom = bottom_->CssText();
  const std::u16string left = left_->CssText();
  if (serialization_type_ == TypeForSerialization::kSerializeAsRect) {
    return base::StrCat(
        {u"rect(", top, u", ", right, u", ", bottom, u", ", left, u")"});
  }
  if (left != right) {
    return base::StrCat({top, u" ", right, u" ", bottom, u" ", left});
  }
  if (bottom != top) {
    return base::StrCat({top, u" ", right, u" ", bottom});
  }
  return right == top ? top : base::StrCat({top, u" ", right});
}

bool CssQuadValue::EqualsSameType(const CssValue& other) const {
  const auto& quad = To<CssQuadValue>(other);
  return *top_ == *quad.top_ && *right_ == *quad.right_ &&
         *bottom_ == *quad.bottom_ && *left_ == *quad.left_;
}

}  // namespace mitto
