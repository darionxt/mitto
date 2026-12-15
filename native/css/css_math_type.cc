// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions are
// met:
//
//     * Redistributions of source code must retain the above copyright
// notice, this list of conditions and the following disclaimer.
//     * Redistributions in binary form must reproduce the above
// copyright notice, this list of conditions and the following disclaimer
// in the documentation and/or other materials provided with the
// distribution.
//     * Neither the name of Google Inc. nor the names of its
// contributors may be used to endorse or promote products derived from
// this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
// A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
// OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
// SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
// LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
// DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
// THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/css/css_math_type.h"

#include <numeric>

#include "base/check.h"
#include "base/notreached.h"

namespace mitto {

// As Blink's UnitCategory().
CssCalcCategory CssCalcCategoryOf(CssUnit unit) {
  if (IsLengthUnit(unit)) {
    return unit == CssUnit::kQuirkyEms ? CssCalcCategory::kOther
                                       : CssCalcCategory::kLength;
  }
  switch (CssUnitCategoryOf(unit)) {
    case CssUnitCategory::kNumber:
      return CssCalcCategory::kNumber;
    case CssUnitCategory::kPercent:
      return CssCalcCategory::kPercent;
    case CssUnitCategory::kAngle:
      return CssCalcCategory::kAngle;
    case CssUnitCategory::kTime:
      return CssCalcCategory::kTime;
    case CssUnitCategory::kFrequency:
      return CssCalcCategory::kFrequency;
    case CssUnitCategory::kResolution:
      return CssCalcCategory::kResolution;
    default:
      return CssCalcCategory::kOther;
  }
}

bool HasCanonicalUnit(CssCalcCategory category) {
  switch (category) {
    case CssCalcCategory::kNumber:
    case CssCalcCategory::kLength:
    case CssCalcCategory::kPercent:
    case CssCalcCategory::kAngle:
    case CssCalcCategory::kTime:
    case CssCalcCategory::kFrequency:
    case CssCalcCategory::kResolution:
      return true;
    case CssCalcCategory::kLengthFunction:
    case CssCalcCategory::kIntermediate:
    case CssCalcCategory::kPercentAngle:
    case CssCalcCategory::kIdent:
    case CssCalcCategory::kOther:
      return false;
  }
}

CssMathType::CssMathType(CssCalcCategory category) {
  if (category != CssCalcCategory::kNumber) {
    powers_[BaseTypeOf(category)] = 1;
  }
  if (category == CssCalcCategory::kLengthFunction) {
    percent_hint_ = kLength;
  } else if (category == CssCalcCategory::kPercentAngle) {
    percent_hint_ = kAngle;
  }
}

// static
CssMathType CssMathType::Invalid() {
  CssMathType type;
  type.is_valid_ = false;
  return type;
}

// static
CssCalcCategory CssMathType::CategoryOf(BaseType base_type) {
  switch (base_type) {
    case kLength:
      return CssCalcCategory::kLength;
    case kPercent:
      return CssCalcCategory::kPercent;
    case kAngle:
      return CssCalcCategory::kAngle;
    case kTime:
      return CssCalcCategory::kTime;
    case kFrequency:
      return CssCalcCategory::kFrequency;
    case kResolution:
      return CssCalcCategory::kResolution;
    case kFlex:
    case kNumTypes:
      NOTREACHED();
  }
}

// static
CssMathType::BaseType CssMathType::BaseTypeOf(CssCalcCategory category) {
  switch (category) {
    case CssCalcCategory::kLength:
    case CssCalcCategory::kLengthFunction:
      return kLength;
    case CssCalcCategory::kPercent:
      return kPercent;
    case CssCalcCategory::kAngle:
    case CssCalcCategory::kPercentAngle:
      return kAngle;
    case CssCalcCategory::kTime:
      return kTime;
    case CssCalcCategory::kFrequency:
      return kFrequency;
    case CssCalcCategory::kResolution:
      return kResolution;
    case CssCalcCategory::kNumber:
    case CssCalcCategory::kIdent:
    case CssCalcCategory::kOther:
    case CssCalcCategory::kIntermediate:
      NOTREACHED();
  }
}

CssCalcCategory CssMathType::Category() const {
  if (!IsValid()) {
    return CssCalcCategory::kOther;
  }
  BaseType type = kNumTypes;
  int sum = 0;
  for (uint8_t index = 0; index < kNumTypes; ++index) {
    const int8_t power = powers_[index];
    if (!power) {
      continue;
    }
    // With a power of more than one base type, it's intermediate.
    if (sum != 0) {
      if (index != kPercent) {
        return CssCalcCategory::kIntermediate;
      }
      // Nothing gives an expression its percent hint from outside, as
      // css-values has it, so `width: (1% * 1%) / 1px` has the powers
      // [percent -> 2, length -> -1] and no hint. With exactly one other base
      // type, percentages are taken to resolve against that one.
      sum += power;
      break;
    }
    type = static_cast<BaseType>(index);
    sum += power;
  }
  if (sum == 0) {
    return CssCalcCategory::kNumber;
  }
  if (sum != 1) {
    return CssCalcCategory::kIntermediate;
  }
  if (percent_hint_) {
    if (powers_[kLength]) {
      return CssCalcCategory::kLengthFunction;
    }
    if (powers_[kAngle]) {
      return CssCalcCategory::kPercentAngle;
    }
    return CssCalcCategory::kOther;
  }
  return CategoryOf(type);
}

bool CssMathType::IsIntermediateResult() const {
  return IsValid() && Category() == CssCalcCategory::kIntermediate;
}

void CssMathType::ApplyHint(BaseType hint) {
  if (percent_hint_) {
    return;
  }
  percent_hint_ = hint;
  if (hint != kPercent) {
    powers_[hint] += powers_[kPercent];
    powers_[kPercent] = 0;
  }
}

int CssMathType::SumOfPowers() const {
  return std::accumulate(powers_.begin(), powers_.end(), 0);
}

// static
bool CssMathType::ShareHint(CssMathType& type1, CssMathType& type2) {
  DCHECK(type1.IsValid() && type2.IsValid());
  if (type1.percent_hint_ && type2.percent_hint_ &&
      type1.percent_hint_ != type2.percent_hint_) {
    return false;
  }
  if (type1.percent_hint_ && !type2.percent_hint_) {
    type2.ApplyHint(*type1.percent_hint_);
  }
  if (!type1.percent_hint_ && type2.percent_hint_) {
    type1.ApplyHint(*type2.percent_hint_);
  }
  return true;
}

CssMathType operator+(CssMathType type1, CssMathType type2) {
  if (!CssMathType::ShareHint(type1, type2)) {
    return CssMathType::Invalid();
  }
  if (type1 == type2) {
    return type1;
  }
  // "If type1 and/or type2 contain "percent" with a non-zero value, and type1
  // and/or type2 contain a key other than "percent" with a non-zero value",
  // where Blink compares the sum of the powers with percent's own.
  const int8_t percent1 = type1.powers_[CssMathType::kPercent];
  const int8_t percent2 = type2.powers_[CssMathType::kPercent];
  if ((percent1 != 0 || percent2 != 0) &&
      (percent1 != type1.SumOfPowers() || percent2 != type2.SumOfPowers())) {
    for (uint8_t index = 0; index < CssMathType::kNumTypes; ++index) {
      const auto hint = static_cast<CssMathType::BaseType>(index);
      if (hint == CssMathType::kPercent) {
        continue;
      }
      CssMathType hinted1 = type1;
      CssMathType hinted2 = type2;
      hinted1.ApplyHint(hint);
      hinted2.ApplyHint(hint);
      if (hinted1 == hinted2) {
        return hinted1;
      }
    }
  }
  return CssMathType::Invalid();
}

CssMathType operator*(CssMathType type1, CssMathType type2) {
  if (!CssMathType::ShareHint(type1, type2)) {
    return CssMathType::Invalid();
  }
  for (uint8_t index = 0; index < CssMathType::kNumTypes; ++index) {
    type1.powers_[index] += type2.powers_[index];
  }
  return type1;
}

CssMathType operator/(CssMathType type1, CssMathType type2) {
  return type1 * -type2;
}

CssMathType CssMathType::operator-() const {
  CssMathType type(*this);
  for (int8_t& power : type.powers_) {
    power = -power;
  }
  return type;
}

}  // namespace mitto
