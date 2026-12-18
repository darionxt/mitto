// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2012 Apple Inc. All rights
// reserved.
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU Library General Public License
// along with this library; see the file COPYING.LIB.  If not, write to
// the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
// Boston, MA 02110-1301, USA.
//
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2011, 2012 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.

#include "mitto/css/css_primitive_value.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_serialization.h"

namespace mitto {

namespace {

// Whether Blink has the numbers of `value` in a cache.
bool IsPooledNumber(double value) {
  constexpr int kMaximumCacheableIntegerValue = 255;
  return value >= 0 && value <= kMaximumCacheableIntegerValue &&
         std::trunc(value) == value && !std::signbit(value);
}

bool IsPooled(const CssValue& value) {
  if (const auto* literal = DynamicTo<CssNumericLiteralValue>(&value)) {
    return IsPooledNumber(literal->DoubleValue()) &&
           (literal->IsNumber() || literal->IsPercentage() ||
            literal->unit() == CssUnit::kPixels);
  }
  return value.type() == CssValue::Type::kIdentifier;
}

}  // namespace

CssPrimitiveValue::~CssPrimitiveValue() = default;

bool AreOneCssValue(const CssValue* a, const CssValue* b) {
  return a == b || (a && b && IsPooled(*a) && IsPooled(*b) && *a == *b);
}

// static
scoped_refptr<const CssNumericLiteralValue> CssNumericLiteralValue::Create(
    double value,
    CssUnit unit) {
  return base::MakeRefCounted<CssNumericLiteralValue>(value,
                                                      PooledUnit(value, unit));
}

// static
CssUnit CssNumericLiteralValue::PooledUnit(double value, CssUnit unit) {
  return unit == CssUnit::kNumber && IsPooledNumber(value) ? CssUnit::kInteger
                                                           : unit;
}

CssNumericLiteralValue::CssNumericLiteralValue(double value, CssUnit unit)
    : CssPrimitiveValue(Type::kNumericLiteral), value_(value), unit_(unit) {
  DCHECK_NE(unit, CssUnit::kUnknown);
}

CssNumericLiteralValue::~CssNumericLiteralValue() = default;

double CssNumericLiteralValue::ClampedDoubleValue() const {
  return std::clamp(std::isnan(value_) ? 0 : value_,
                    std::numeric_limits<double>::lowest(),
                    std::numeric_limits<double>::max());
}

bool CssNumericLiteralValue::IsNumber() const {
  return unit_ == CssUnit::kNumber || unit_ == CssUnit::kInteger;
}

bool CssNumericLiteralValue::IsInteger() const {
  return unit_ == CssUnit::kInteger;
}

bool CssNumericLiteralValue::IsLength() const {
  return IsLengthUnit(unit_);
}

bool CssNumericLiteralValue::IsAngle() const {
  return CssUnitCategoryOf(unit_) == CssUnitCategory::kAngle;
}

bool CssNumericLiteralValue::IsTime() const {
  return CssUnitCategoryOf(unit_) == CssUnitCategory::kTime;
}

bool CssNumericLiteralValue::IsResolution() const {
  return IsResolutionUnit(unit_);
}

bool CssNumericLiteralValue::IsPercentage() const {
  return unit_ == CssUnit::kPercentage;
}

bool CssNumericLiteralValue::HasPercentage() const {
  return IsPercentage();
}

bool CssNumericLiteralValue::IsComputationallyIndependent() const {
  return IsComputationallyIndependentUnit(unit_);
}

bool CssNumericLiteralValue::IsElementDependent() const {
  return false;
}

bool CssNumericLiteralValue::HasRandomFunctions() const {
  return false;
}

std::optional<double> CssNumericLiteralValue::GetValueIfKnown() const {
  return value_ * ConversionToCanonicalUnits(unit_);
}

double CssNumericLiteralValue::ComputeValueInCanonicalUnit(
    const CssLengthResolver& resolver) const {
  if (IsLength()) {
    return resolver.ComputedPixels(value_, unit_);
  }
  return value_ * ConversionToCanonicalUnits(unit_);
}

std::u16string CssNumericLiteralValue::CssText() const {
  return NumericLiteralCssText(value_, unit_);
}

bool CssNumericLiteralValue::EqualsSameType(const CssValue& other) const {
  const auto& literal = To<CssNumericLiteralValue>(other);
  // Blink has no two quirky ems equal.
  return unit_ == literal.unit_ && unit_ != CssUnit::kQuirkyEms &&
         value_ == literal.value_;
}

CssMathFunctionValue::CssMathFunctionValue(CssMathFunction function,
                                           PercentageBase percentage_base)
    : CssPrimitiveValue(Type::kMathFunction),
      function_(std::move(function)),
      percentage_base_(percentage_base) {}

CssMathFunctionValue::~CssMathFunctionValue() = default;

scoped_refptr<const CssPrimitiveValue> CssMathFunctionValue::Negated() const {
  CssMathFunction negated = function_.Negated();
  const CssMathNode& root = negated.root();
  if (root.kind == CssMathNode::Kind::kLiteral) {
    return CssNumericLiteralValue::Create(root.value, root.unit);
  }
  return base::MakeRefCounted<CssMathFunctionValue>(std::move(negated));
}

bool CssMathFunctionValue::IsNumber() const {
  return Category() == CssCalcCategory::kNumber;
}

bool CssMathFunctionValue::IsInteger() const {
  return IsNumber();
}

bool CssMathFunctionValue::IsLength() const {
  return Category() == CssCalcCategory::kLength;
}

bool CssMathFunctionValue::IsAngle() const {
  return Category() == CssCalcCategory::kAngle;
}

bool CssMathFunctionValue::IsTime() const {
  return Category() == CssCalcCategory::kTime;
}

bool CssMathFunctionValue::IsResolution() const {
  return Category() == CssCalcCategory::kResolution;
}

bool CssMathFunctionValue::IsPercentage() const {
  return Category() == CssCalcCategory::kPercent;
}

bool CssMathFunctionValue::HasPercentage() const {
  return function_.HasPercentage();
}

bool CssMathFunctionValue::IsComputationallyIndependent() const {
  return function_.IsComputationallyIndependent();
}

bool CssMathFunctionValue::IsElementDependent() const {
  return function_.IsElementDependent();
}

bool CssMathFunctionValue::HasRandomFunctions() const {
  return function_.HasRandomFunctions();
}

std::optional<double> CssMathFunctionValue::GetValueIfKnown() const {
  return function_.GetValueIfKnown();
}

double CssMathFunctionValue::ComputeValueInCanonicalUnit(
    const CssLengthResolver& resolver) const {
  return function_.ComputeValueInCanonicalUnit(resolver);
}

std::u16string CssMathFunctionValue::CssText() const {
  return function_.CssText();
}

bool CssMathFunctionValue::EqualsSameType(const CssValue& other) const {
  return function_ == To<CssMathFunctionValue>(other).function_;
}

}  // namespace mitto
