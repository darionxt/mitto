// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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

#include "mitto/style/calculation_value.h"

#include <cmath>
#include <utility>

#include "base/memory/values_equivalent.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/blend.h"

namespace mitto {

// static
scoped_refptr<const CalculationValue> CalculationValue::Create(
    scoped_refptr<const CalculationExpressionNode> expression,
    Length::ValueRange range) {
  if (const auto* sum =
          DynamicTo<CalculationPixelsAndPercentNode>(*expression)) {
    return base::MakeRefCounted<CalculationValue>(sum->value(), range);
  }
  return base::WrapRefCounted(
      new CalculationValue(std::move(expression), range));
}

CalculationValue::CalculationValue(const PixelsAndPercent& value,
                                   Length::ValueRange range)
    : value_(value), range_(range) {}

CalculationValue::CalculationValue(
    scoped_refptr<const CalculationExpressionNode> expression,
    Length::ValueRange range)
    : expression_(std::move(expression)), range_(range) {
  CHECK(expression_);
}

CalculationValue::~CalculationValue() = default;

bool CalculationValue::operator==(const CalculationValue& other) const {
  return value_.pixels == other.value_.pixels &&
         value_.percent == other.value_.percent &&
         base::ValuesEquivalent(expression_, other.expression_) &&
         range_ == other.range_;
}

float CalculationValue::Evaluate(float max_value,
                                 const EvaluationInput& input) const {
  float value = expression_ ? expression_->Evaluate(max_value, input)
                            : value_.pixels + value_.percent / 100 * max_value;
  if (std::isnan(value) ||
      (range_ == Length::ValueRange::kNonNegative && value < 0)) {
    value = 0;
  }
  return ClampToFloat(value);
}

scoped_refptr<const CalculationExpressionNode>
CalculationValue::GetOrCreateExpression() const {
  if (expression_) {
    return expression_;
  }
  return base::MakeRefCounted<CalculationPixelsAndPercentNode>(value_);
}

bool CalculationValue::HasAuto() const {
  return expression_ && expression_->HasAuto();
}

bool CalculationValue::HasContentOrIntrinsicSize() const {
  return expression_ && expression_->HasContentOrIntrinsicSize();
}

bool CalculationValue::HasPercent() const {
  return expression_ ? expression_->HasPercent() : value_.has_explicit_percent;
}

bool CalculationValue::HasStretch() const {
  return expression_ && expression_->HasStretch();
}

bool CalculationValue::HasMinContent() const {
  return expression_ && expression_->HasMinContent();
}

bool CalculationValue::HasMaxContent() const {
  return expression_ && expression_->HasMaxContent();
}

bool CalculationValue::HasFitContent() const {
  return expression_ && expression_->HasFitContent();
}

bool CalculationValue::HasOnlyFixedAndPercent() const {
  return !HasAuto() && !HasContentOrIntrinsicSize() && !HasStretch();
}

scoped_refptr<const CalculationValue>
CalculationValue::SubtractFromOneHundredPercent() const {
  if (!expression_) {
    return base::MakeRefCounted<CalculationValue>(
        PixelsAndPercent{.pixels = -value_.pixels,
                         .percent = 100 - value_.percent,
                         .has_explicit_pixels = value_.has_explicit_pixels,
                         .has_explicit_percent = true},
        Length::ValueRange::kAll);
  }
  return Create(
      CalculationOperationNode::CreateSimplified(
          {base::MakeRefCounted<CalculationPixelsAndPercentNode>(
               PixelsAndPercent{.percent = 100, .has_explicit_percent = true}),
           expression_},
          CalculationOperator::kSubtract),
      Length::ValueRange::kAll);
}

scoped_refptr<const CalculationValue> CalculationValue::Add(
    const CalculationValue& other) const {
  return Create(CalculationOperationNode::CreateSimplified(
                    {GetOrCreateExpression(), other.GetOrCreateExpression()},
                    CalculationOperator::kAdd),
                Length::ValueRange::kAll);
}

scoped_refptr<const CalculationValue> CalculationValue::Blend(
    const CalculationValue& from,
    double progress,
    Length::ValueRange range) const {
  if (!expression_ && !from.expression_) {
    return base::MakeRefCounted<CalculationValue>(
        PixelsAndPercent{
            .pixels = mitto::Blend(from.value_.pixels, value_.pixels, progress),
            .percent =
                mitto::Blend(from.value_.percent, value_.percent, progress),
            .has_explicit_pixels =
                from.value_.has_explicit_pixels || value_.has_explicit_pixels,
            .has_explicit_percent = from.value_.has_explicit_percent ||
                                    value_.has_explicit_percent},
        range);
  }
  const auto share_of = [](const CalculationValue& value, double share) {
    return CalculationOperationNode::CreateSimplified(
        {value.GetOrCreateExpression(),
         base::MakeRefCounted<CalculationNumberNode>(
             static_cast<float>(share))},
        CalculationOperator::kMultiply);
  };
  return Create(CalculationOperationNode::CreateSimplified(
                    {share_of(from, 1 - progress), share_of(*this, progress)},
                    CalculationOperator::kAdd),
                range);
}

scoped_refptr<const CalculationValue> CalculationValue::Zoom(
    double factor) const {
  if (expression_) {
    return Create(expression_->Zoom(factor), range_);
  }
  PixelsAndPercent zoomed = value_;
  zoomed.pixels *= factor;
  return base::MakeRefCounted<CalculationValue>(zoomed, range_);
}

}  // namespace mitto
