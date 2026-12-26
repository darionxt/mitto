// Copyright (C) 2011 Google Inc. All rights reserved.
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
//
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// A calculated length: pixels and a percentage, or an expression whose value
// waits for layout.
//
// Upstream: third_party/blink/renderer/platform/geometry/calculation_value.h
// Upstream: third_party/blink/renderer/platform/geometry/calculation_value.cc

#ifndef MITTO_STYLE_CALCULATION_VALUE_H_
#define MITTO_STYLE_CALCULATION_VALUE_H_

#include "base/check.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/length.h"

namespace mitto {

class CalculationValue : public base::RefCounted<CalculationValue> {
 public:
  // The value that `expression` gives, without the expression where it is only
  // pixels and a percentage.
  static scoped_refptr<const CalculationValue> Create(
      scoped_refptr<const CalculationExpressionNode> expression,
      Length::ValueRange range);

  CalculationValue(const PixelsAndPercent& value, Length::ValueRange range);
  CalculationValue(const CalculationValue&) = delete;
  CalculationValue& operator=(const CalculationValue&) = delete;

  bool operator==(const CalculationValue& other) const;

  // In pixels, where 100% is `max_value`. NaN is 0, as CSS has it.
  float Evaluate(float max_value, const EvaluationInput& input = {}) const;

  bool IsExpression() const { return !!expression_; }
  Length::ValueRange range() const { return range_; }
  PixelsAndPercent GetPixelsAndPercent() const {
    DCHECK(!IsExpression());
    return value_;
  }
  // The expression, made from pixels and a percentage if that is the value.
  scoped_refptr<const CalculationExpressionNode> GetOrCreateExpression() const;

  bool HasAuto() const;
  bool HasContentOrIntrinsicSize() const;
  bool HasPercent() const;
  bool HasStretch() const;
  bool HasMinContent() const;
  bool HasMaxContent() const;
  bool HasFitContent() const;
  bool HasOnlyFixedAndPercent() const;

  scoped_refptr<const CalculationValue> SubtractFromOneHundredPercent() const;
  scoped_refptr<const CalculationValue> Add(
      const CalculationValue& other) const;
  // The value at `progress` of the way from `from` to this one.
  scoped_refptr<const CalculationValue> Blend(const CalculationValue& from,
                                              double progress,
                                              Length::ValueRange range) const;
  scoped_refptr<const CalculationValue> Zoom(double factor) const;

 private:
  friend class base::RefCounted<CalculationValue>;
  template <typename T, typename... Args>
  friend scoped_refptr<T> base::MakeRefCounted(Args&&... args);

  CalculationValue(scoped_refptr<const CalculationExpressionNode> expression,
                   Length::ValueRange range);
  ~CalculationValue();

  // Only one of the two.
  const PixelsAndPercent value_;
  const scoped_refptr<const CalculationExpressionNode> expression_;
  const Length::ValueRange range_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CALCULATION_VALUE_H_
