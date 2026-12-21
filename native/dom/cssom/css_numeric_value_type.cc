// Copyright 2018 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/cssom/css_numeric_value_type.h"

#include <algorithm>

#include "base/check_op.h"
#include "base/notreached.h"
#include "base/numerics/wrapping_math.h"

namespace mitto {

namespace {

CSSNumericValueType::BaseType BaseTypeOf(CssUnit unit) {
  using BaseType = CSSNumericValueType::BaseType;
  if (unit == CssUnit::kFlex) {
    return BaseType::kFlex;
  }
  // A relative length too, which has no category of its own.
  if (IsLengthUnit(unit)) {
    return BaseType::kLength;
  }
  switch (CssUnitCategoryOf(unit)) {
    case CssUnitCategory::kPercent:
      return BaseType::kPercent;
    case CssUnitCategory::kAngle:
      return BaseType::kAngle;
    case CssUnitCategory::kTime:
      return BaseType::kTime;
    case CssUnitCategory::kFrequency:
      return BaseType::kFrequency;
    case CssUnitCategory::kResolution:
      return BaseType::kResolution;
    case CssUnitCategory::kNumber:
    case CssUnitCategory::kLength:
    case CssUnitCategory::kOther:
      NOTREACHED();
  }
}

}  // namespace

CSSNumericValueType::CSSNumericValueType(CssUnit unit, int exponent) {
  if (unit != CssUnit::kNumber) {
    SetExponent(BaseTypeOf(unit), exponent);
  }
}

CSSNumericValueType CSSNumericValueType::NegateExponents() const {
  CSSNumericValueType type(*this);
  for (int& exponent : type.exponents_) {
    exponent = base::WrappingSub(0, exponent);
  }
  return type;
}

// static
std::optional<CSSNumericValueType> CSSNumericValueType::Add(
    CSSNumericValueType type1,
    CSSNumericValueType type2) {
  if (!ShareHint(type1, type2)) {
    return std::nullopt;
  }
  // Where the two differ, percentages may make up for it.
  for (size_t i = 0; i < kNumBaseTypes; ++i) {
    if (type1.exponents_[i] == type2.exponents_[i]) {
      continue;
    }
    const auto base_type = static_cast<BaseType>(i);
    if (base_type != BaseType::kPercent) {
      type1.ApplyPercentHint(base_type);
      type2.ApplyPercentHint(base_type);
    }
    if (type1.exponents_[i] != type2.exponents_[i]) {
      return std::nullopt;
    }
  }
  return type1;
}

// static
std::optional<CSSNumericValueType> CSSNumericValueType::Multiply(
    CSSNumericValueType type1,
    CSSNumericValueType type2) {
  if (!ShareHint(type1, type2)) {
    return std::nullopt;
  }
  for (size_t i = 0; i < kNumBaseTypes; ++i) {
    type1.exponents_[i] =
        base::WrappingAdd(type1.exponents_[i], type2.exponents_[i]);
  }
  return type1;
}

bool CSSNumericValueType::MatchesBaseType(BaseType base_type) const {
  DCHECK_NE(base_type, BaseType::kPercent);
  return IsOnly(base_type) && !percent_hint_;
}

bool CSSNumericValueType::MatchesPercentage() const {
  return IsOnly(BaseType::kPercent);
}

bool CSSNumericValueType::MatchesBaseTypePercentage(BaseType base_type) const {
  DCHECK_NE(base_type, BaseType::kPercent);
  return IsOnly(base_type) || IsOnly(BaseType::kPercent);
}

bool CSSNumericValueType::MatchesNumber() const {
  return HasNoExponents() && !percent_hint_;
}

void CSSNumericValueType::ApplyPercentHint(BaseType hint) {
  DCHECK_NE(hint, BaseType::kPercent);
  SetExponent(hint,
              base::WrappingAdd(Exponent(hint), Exponent(BaseType::kPercent)));
  SetExponent(BaseType::kPercent, 0);
  percent_hint_ = hint;
}

// static
bool CSSNumericValueType::ShareHint(CSSNumericValueType& type1,
                                    CSSNumericValueType& type2) {
  if (type1.percent_hint_ && type2.percent_hint_) {
    return type1.percent_hint_ == type2.percent_hint_;
  }
  if (type1.percent_hint_) {
    type2.ApplyPercentHint(*type1.percent_hint_);
  } else if (type2.percent_hint_) {
    type1.ApplyPercentHint(*type2.percent_hint_);
  }
  return true;
}

bool CSSNumericValueType::HasNoExponents() const {
  return std::ranges::all_of(exponents_,
                             [](int exponent) { return exponent == 0; });
}

bool CSSNumericValueType::IsOnly(BaseType base_type) const {
  return Exponent(base_type) == 1 &&
         std::ranges::count_if(exponents_,
                               [](int exponent) { return exponent != 0; }) == 1;
}

}  // namespace mitto
