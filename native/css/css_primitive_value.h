// (C) 1999-2003 Lars Knoll (knoll@kde.org)
// Copyright (C) 2004, 2005, 2006, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2007 Alexey Proskuryakov <ap@webkit.org>
// Copyright (C) 2004, 2005, 2006, 2007, 2008, 2012 Apple Inc. All rights
// reserved.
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
//
// A number, percentage or dimension, as written or as a math function's
// result.
//
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.h
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.cc
// Upstream: third_party/blink/renderer/core/css/css_numeric_literal_value.h
// Upstream: third_party/blink/renderer/core/css/css_numeric_literal_value.cc
// Upstream: third_party/blink/renderer/core/css/css_math_function_value.h
// Upstream: third_party/blink/renderer/core/css/css_math_function_value.cc
// Upstream: third_party/blink/renderer/core/css/css_value_pool.h

#ifndef MITTO_CSS_CSS_PRIMITIVE_VALUE_H_
#define MITTO_CSS_CSS_PRIMITIVE_VALUE_H_

#include <optional>
#include <string>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"

namespace mitto {

class CssPrimitiveValue : public CssValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kNumericLiteral ||
           value.type() == Type::kMathFunction;
  }

  virtual bool IsNumber() const = 0;
  // Where an integer goes, a math function of a number counts as one.
  virtual bool IsInteger() const = 0;
  virtual bool IsLength() const = 0;
  virtual bool IsAngle() const = 0;
  virtual bool IsTime() const = 0;
  virtual bool IsResolution() const = 0;
  virtual bool IsPercentage() const = 0;
  // Whether a percentage is anywhere in the value.
  virtual bool HasPercentage() const = 0;
  bool IsComputationallyIndependent() const override = 0;
  // Whether sibling-index(), sibling-count() or random() is in the value.
  virtual bool IsElementDependent() const = 0;
  virtual bool HasRandomFunctions() const = 0;
  bool IsCalculated() const { return type() == Type::kMathFunction; }

  // The value in its canonical unit, if it needs nothing to resolve relative
  // lengths against.
  virtual std::optional<double> GetValueIfKnown() const = 0;
  virtual double ComputeValueInCanonicalUnit(
      const CssLengthResolver& resolver) const = 0;

 protected:
  using CssValue::CssValue;
  ~CssPrimitiveValue() override;
};

// Whether Blink has one object for both values, or no value for both, which
// some of its comparisons go by. Beside an object that is in both places, those
// are the keywords and the numbers, percentages and pixels that it has in a
// cache.
bool AreOneCssValue(const CssValue* a, const CssValue* b);

class CssNumericLiteralValue final : public CssPrimitiveValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kNumericLiteral;
  }

  // As Blink makes one: a whole number from 0 to 255 is an integer, even where
  // a number is asked for, as it comes from the cache of them.
  static scoped_refptr<const CssNumericLiteralValue> Create(double value,
                                                            CssUnit unit);
  // The unit that Create() makes the value with.
  static CssUnit PooledUnit(double value, CssUnit unit);

  CssNumericLiteralValue(double value, CssUnit unit);

  double DoubleValue() const { return value_; }
  // Finite, as a computed value is.
  double ClampedDoubleValue() const;
  CssUnit unit() const { return unit_; }

  bool IsNumber() const override;
  bool IsInteger() const override;
  bool IsLength() const override;
  bool IsAngle() const override;
  bool IsTime() const override;
  bool IsResolution() const override;
  bool IsPercentage() const override;
  bool HasPercentage() const override;
  bool IsComputationallyIndependent() const override;
  bool IsElementDependent() const override;
  bool HasRandomFunctions() const override;
  std::optional<double> GetValueIfKnown() const override;
  double ComputeValueInCanonicalUnit(
      const CssLengthResolver& resolver) const override;
  std::u16string CssText() const override;

 private:
  ~CssNumericLiteralValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const double value_;
  const CssUnit unit_;
};

class CssMathFunctionValue final : public CssPrimitiveValue {
 public:
  static bool Is(const CssValue& value) {
    return value.type() == Type::kMathFunction;
  }

  // Whether what its percentages are of may be less than zero, as it is for
  // background-position, where a calculated percentage stays a calculation.
  enum class PercentageBase { kNonNegative, kAny };

  explicit CssMathFunctionValue(
      CssMathFunction function,
      PercentageBase percentage_base = PercentageBase::kNonNegative);

  const CssMathFunction& function() const { return function_; }
  PercentageBase percentage_base() const { return percentage_base_; }
  // The value times -1, which is a literal if it is known.
  scoped_refptr<const CssPrimitiveValue> Negated() const;
  CssCalcCategory Category() const { return function_.Category(); }

  bool IsNumber() const override;
  bool IsInteger() const override;
  bool IsLength() const override;
  bool IsAngle() const override;
  bool IsTime() const override;
  bool IsResolution() const override;
  bool IsPercentage() const override;
  bool HasPercentage() const override;
  bool IsComputationallyIndependent() const override;
  bool IsElementDependent() const override;
  bool HasRandomFunctions() const override;
  std::optional<double> GetValueIfKnown() const override;
  double ComputeValueInCanonicalUnit(
      const CssLengthResolver& resolver) const override;
  std::u16string CssText() const override;

 private:
  ~CssMathFunctionValue() override;

  bool EqualsSameType(const CssValue& other) const override;

  const CssMathFunction function_;
  const PercentageBase percentage_base_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_PRIMITIVE_VALUE_H_
