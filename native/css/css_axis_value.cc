// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Upstream: third_party/blink/renderer/core/css/css_axis_value.cc

#include "mitto/css/css_axis_value.h"

#include <stddef.h>

#include <algorithm>
#include <utility>

#include "base/notreached.h"
#include "base/strings/utf_string_conversions.h"

namespace mitto {

namespace {

constexpr std::array<CssValueId, 3> kNames = {CssValueId::kX, CssValueId::kY,
                                              CssValueId::kZ};

CssAxisValue::Vector VectorOf(CssValueId name) {
  CssAxisValue::Vector vector;
  for (size_t i = 0; i < vector.size(); ++i) {
    vector[i] = CssNumericLiteralValue::Create(kNames[i] == name ? 1 : 0,
                                               CssUnit::kNumber);
  }
  return vector;
}

// kInvalid for a vector that is on no axis or has a number that is not known.
CssValueId NameOf(const CssAxisValue::Vector& vector) {
  CssValueId name = CssValueId::kInvalid;
  for (size_t i = 0; i < vector.size(); ++i) {
    const auto* const number =
        DynamicTo<CssNumericLiteralValue>(vector[i].get());
    if (!number || number->DoubleValue() < 0 ||
        (number->DoubleValue() > 0 && name != CssValueId::kInvalid)) {
      return CssValueId::kInvalid;
    }
    if (number->DoubleValue() > 0) {
      name = kNames[i];
    }
  }
  return name;
}

}  // namespace

CssAxisValue::CssAxisValue(CssValueId name)
    : CssValue(Type::kAxis), name_(name), vector_(VectorOf(name)) {}

CssAxisValue::CssAxisValue(Vector vector)
    : CssValue(Type::kAxis),
      name_(NameOf(vector)),
      vector_(name_ == CssValueId::kInvalid ? std::move(vector)
                                            : VectorOf(name_)) {}

CssAxisValue::~CssAxisValue() = default;

std::u16string CssAxisValue::CssText() const {
  if (name_ != CssValueId::kInvalid) {
    return base::ASCIIToUTF16(CssValueName(name_));
  }
  return vector_[0]->CssText() + u' ' + vector_[1]->CssText() + u' ' +
         vector_[2]->CssText();
}

bool CssAxisValue::EqualsSameType(const CssValue& other) const {
  return std::ranges::equal(
      vector_, To<CssAxisValue>(other).vector_,
      [](const auto& a, const auto& b) { return *a == *b; });
}

}  // namespace mitto
