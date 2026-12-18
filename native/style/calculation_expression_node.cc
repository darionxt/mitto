// Copyright 2019 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/style/calculation_expression_node.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "base/check_op.h"
#include "base/containers/span.h"
#include "base/notreached.h"
#include "base/numerics/angle_conversions.h"
#include "mitto/css/css_math_functions.h"
#include "mitto/geometry/layout_unit.h"

namespace mitto {

namespace {

// The value of an operation whose operands are all known, with angles in
// degrees.
float Calculate(CalculationOperator op, base::span<const float> values) {
  switch (op) {
    case CalculationOperator::kAdd:
      return values[0] + values[1];
    case CalculationOperator::kSubtract:
      return values[0] - values[1];
    case CalculationOperator::kMultiply:
      return values[0] * values[1];
    case CalculationOperator::kInvert:
      return 1.0 / values[0];
    case CalculationOperator::kMin:
      return *std::ranges::min_element(values);
    case CalculationOperator::kMax: {
      float maximum = values[0];
      for (float value : values) {
        maximum = std::max(maximum, value);
      }
      return maximum;
    }
    case CalculationOperator::kClamp:
      // The least value wins over the greatest.
      return std::max(values[0], std::min(values[1], values[2]));
    case CalculationOperator::kRoundNearest:
      return CssRound(CssRounding::kNearest, values[0], values[1]);
    case CalculationOperator::kRoundUp:
      return CssRound(CssRounding::kUp, values[0], values[1]);
    case CalculationOperator::kRoundDown:
      return CssRound(CssRounding::kDown, values[0], values[1]);
    case CalculationOperator::kRoundToZero:
      return CssRound(CssRounding::kToZero, values[0], values[1]);
    case CalculationOperator::kMod:
      return CssMod(values[0], values[1]);
    case CalculationOperator::kRem:
      return CssRem(values[0], values[1]);
    case CalculationOperator::kLog:
      return values.size() == 1 ? std::log(values[0])
                                : std::log2(values[0]) / std::log2(values[1]);
    case CalculationOperator::kExp:
      return std::exp(values[0]);
    case CalculationOperator::kSqrt:
      return std::sqrt(values[0]);
    case CalculationOperator::kHypot: {
      float result = 0;
      for (float value : values) {
        result = std::hypot(result, value);
      }
      return result;
    }
    case CalculationOperator::kAbs:
      return std::abs(values[0]);
    case CalculationOperator::kSign:
      return CssSign(values[0]);
    case CalculationOperator::kProgress: {
      const float progress = (values[0] - values[1]) / (values[2] - values[1]);
      return std::isnan(progress) ? progress : std::clamp(progress, 0.f, 1.f);
    }
    case CalculationOperator::kPow:
      return std::pow(values[0], values[1]);
    case CalculationOperator::kSin:
      return CssSin(values[0]);
    case CalculationOperator::kCos:
      return CssCos(values[0]);
    case CalculationOperator::kTan:
      return CssTan(values[0]);
    case CalculationOperator::kAsin:
      return CssAsin(values[0]);
    case CalculationOperator::kAcos:
      return CssAcos(values[0]);
    case CalculationOperator::kAtan:
      return CssAtan(values[0]);
    case CalculationOperator::kAtan2:
      return CssAtan2(values[0], values[1]);
    case CalculationOperator::kRandom:
      return CssRandomValue(
          values[0], values[1], values[2],
          values.size() == 4 ? std::optional<double>(values[3]) : std::nullopt);
    case CalculationOperator::kCalcSize:
      NOTREACHED();
  }
}

// The values of operands that are all pixels, with no percentage.
std::optional<std::vector<float>> PixelsOf(
    const CalculationOperationNode::Operands& operands) {
  std::vector<float> pixels;
  pixels.reserve(operands.size());
  for (const auto& operand : operands) {
    const auto* node = DynamicTo<CalculationPixelsAndPercentNode>(*operand);
    if (!node || node->value().percent) {
      return std::nullopt;
    }
    pixels.push_back(node->value().pixels);
  }
  return pixels;
}

scoped_refptr<const CalculationExpressionNode> Number(float value) {
  return base::MakeRefCounted<CalculationNumberNode>(value);
}

scoped_refptr<const CalculationExpressionNode> Sum(
    const PixelsAndPercent& value) {
  return base::MakeRefCounted<CalculationPixelsAndPercentNode>(value);
}

}  // namespace

ColorChannelKeyword ConvertColorChannelKeyword(CssValueId keyword) {
  switch (keyword) {
    case CssValueId::kA:
      return ColorChannelKeyword::kA;
    case CssValueId::kAlpha:
      return ColorChannelKeyword::kAlpha;
    case CssValueId::kB:
      return ColorChannelKeyword::kB;
    case CssValueId::kC:
      return ColorChannelKeyword::kC;
    case CssValueId::kG:
      return ColorChannelKeyword::kG;
    case CssValueId::kH:
      return ColorChannelKeyword::kH;
    case CssValueId::kL:
      return ColorChannelKeyword::kL;
    case CssValueId::kR:
      return ColorChannelKeyword::kR;
    case CssValueId::kS:
      return ColorChannelKeyword::kS;
    case CssValueId::kW:
      return ColorChannelKeyword::kW;
    case CssValueId::kX:
      return ColorChannelKeyword::kX;
    case CssValueId::kY:
      return ColorChannelKeyword::kY;
    case CssValueId::kZ:
      return ColorChannelKeyword::kZ;
    default:
      NOTREACHED();
  }
}

CssValueId CssValueIdOf(ColorChannelKeyword keyword) {
  switch (keyword) {
    case ColorChannelKeyword::kA:
      return CssValueId::kA;
    case ColorChannelKeyword::kAlpha:
      return CssValueId::kAlpha;
    case ColorChannelKeyword::kB:
      return CssValueId::kB;
    case ColorChannelKeyword::kC:
      return CssValueId::kC;
    case ColorChannelKeyword::kG:
      return CssValueId::kG;
    case ColorChannelKeyword::kH:
      return CssValueId::kH;
    case ColorChannelKeyword::kL:
      return CssValueId::kL;
    case ColorChannelKeyword::kR:
      return CssValueId::kR;
    case ColorChannelKeyword::kS:
      return CssValueId::kS;
    case ColorChannelKeyword::kW:
      return CssValueId::kW;
    case ColorChannelKeyword::kX:
      return CssValueId::kX;
    case ColorChannelKeyword::kY:
      return CssValueId::kY;
    case ColorChannelKeyword::kZ:
      return CssValueId::kZ;
  }
}

CalculationExpressionNode::CalculationExpressionNode(Kind kind) : kind_(kind) {}

CalculationExpressionNode::~CalculationExpressionNode() = default;

scoped_refptr<const CalculationExpressionNode> CalculationExpressionNode::Zoom(
    double factor) const {
  return this;
}

bool CalculationExpressionNode::HasMinContent() const {
  return false;
}

bool CalculationExpressionNode::HasMaxContent() const {
  return false;
}

bool CalculationExpressionNode::HasFitContent() const {
  return false;
}

// CalculationNumberNode

CalculationNumberNode::CalculationNumberNode(float value)
    : CalculationExpressionNode(kKind), value_(value) {}

CalculationNumberNode::~CalculationNumberNode() = default;

float CalculationNumberNode::Evaluate(float max_value,
                                      const EvaluationInput& input) const {
  return value_;
}

bool CalculationNumberNode::EvaluatesToNumber() const {
  return true;
}

bool CalculationNumberNode::EqualsSameKind(
    const CalculationExpressionNode& other) const {
  return value_ == static_cast<const CalculationNumberNode&>(other).value_;
}

// CalculationSizingKeywordNode

CalculationSizingKeywordNode::CalculationSizingKeywordNode(Keyword keyword)
    : CalculationExpressionNode(kKind), keyword_(keyword) {
  switch (keyword) {
    case Keyword::kSize:
    case Keyword::kAny:
      break;
    case Keyword::kAuto:
      has_auto_ = true;
      break;
    case Keyword::kStretch:
    case Keyword::kWebkitFillAvailable:
      has_stretch_ = true;
      break;
    case Keyword::kContent:
    case Keyword::kMinContent:
    case Keyword::kWebkitMinContent:
    case Keyword::kMaxContent:
    case Keyword::kWebkitMaxContent:
    case Keyword::kFitContent:
    case Keyword::kWebkitFitContent:
      has_content_or_intrinsic_ = true;
      break;
  }
}

CalculationSizingKeywordNode::~CalculationSizingKeywordNode() = default;

float CalculationSizingKeywordNode::Evaluate(
    float max_value,
    const EvaluationInput& input) const {
  const bool as_auto =
      input.calc_size_keyword_behavior == CalcSizeKeywordBehavior::kAsAuto;
  Length::Type type = Length::kAuto;
  switch (keyword_) {
    case Keyword::kSize:
      CHECK(input.size_keyword_basis);
      return *input.size_keyword_basis;
    case Keyword::kAny:
      return 0;
    case Keyword::kAuto:
      break;
    case Keyword::kContent:
      type = as_auto ? Length::kAuto : Length::kContent;
      break;
    case Keyword::kMinContent:
    case Keyword::kWebkitMinContent:
      CHECK(!as_auto);
      type = Length::kMinContent;
      break;
    case Keyword::kMaxContent:
    case Keyword::kWebkitMaxContent:
      CHECK(!as_auto);
      type = Length::kMaxContent;
      break;
    case Keyword::kFitContent:
    case Keyword::kWebkitFitContent:
      type = as_auto ? Length::kAuto : Length::kFitContent;
      break;
    case Keyword::kStretch:
    case Keyword::kWebkitFillAvailable:
      type = as_auto ? Length::kAuto : Length::kStretch;
      break;
  }
  return input.intrinsic_evaluator ? (*input.intrinsic_evaluator)(Length(type))
                                   : 0;
}

bool CalculationSizingKeywordNode::EvaluatesToNumber() const {
  return false;
}

bool CalculationSizingKeywordNode::HasMinContent() const {
  return keyword_ == Keyword::kMinContent ||
         keyword_ == Keyword::kWebkitMinContent;
}

bool CalculationSizingKeywordNode::HasMaxContent() const {
  return keyword_ == Keyword::kMaxContent ||
         keyword_ == Keyword::kWebkitMaxContent;
}

bool CalculationSizingKeywordNode::HasFitContent() const {
  return keyword_ == Keyword::kFitContent ||
         keyword_ == Keyword::kWebkitFitContent;
}

bool CalculationSizingKeywordNode::EqualsSameKind(
    const CalculationExpressionNode& other) const {
  return keyword_ ==
         static_cast<const CalculationSizingKeywordNode&>(other).keyword_;
}

// CalculationColorChannelNode

CalculationColorChannelNode::CalculationColorChannelNode(
    ColorChannelKeyword channel)
    : CalculationExpressionNode(kKind), channel_(channel) {
  has_color_channel_keyword_ = true;
}

CalculationColorChannelNode::~CalculationColorChannelNode() = default;

float CalculationColorChannelNode::Evaluate(
    float max_value,
    const EvaluationInput& input) const {
  if (input.color_channels.empty()) {
    return 0;
  }
  return input.color_channels.at(channel_).value_or(0);
}

bool CalculationColorChannelNode::EvaluatesToNumber() const {
  return true;
}

bool CalculationColorChannelNode::EqualsSameKind(
    const CalculationExpressionNode& other) const {
  return channel_ ==
         static_cast<const CalculationColorChannelNode&>(other).channel_;
}

// CalculationPixelsAndPercentNode

CalculationPixelsAndPercentNode::CalculationPixelsAndPercentNode(
    const PixelsAndPercent& value)
    : CalculationExpressionNode(kKind), value_(value) {
  has_percent_ = value.has_explicit_percent;
}

CalculationPixelsAndPercentNode::~CalculationPixelsAndPercentNode() = default;

float CalculationPixelsAndPercentNode::Evaluate(
    float max_value,
    const EvaluationInput& input) const {
  return value_.pixels + value_.percent / 100 * max_value;
}

bool CalculationPixelsAndPercentNode::EvaluatesToNumber() const {
  return false;
}

scoped_refptr<const CalculationExpressionNode>
CalculationPixelsAndPercentNode::Zoom(double factor) const {
  PixelsAndPercent zoomed = value_;
  zoomed.pixels *= factor;
  return Sum(zoomed);
}

bool CalculationPixelsAndPercentNode::EqualsSameKind(
    const CalculationExpressionNode& other) const {
  const PixelsAndPercent& other_value =
      static_cast<const CalculationPixelsAndPercentNode&>(other).value_;
  return value_.pixels == other_value.pixels &&
         value_.percent == other_value.percent;
}

// CalculationOperationNode

// static
scoped_refptr<const CalculationExpressionNode>
CalculationOperationNode::CreateSimplified(Operands operands,
                                           CalculationOperator op) {
  switch (op) {
    case CalculationOperator::kAdd:
    case CalculationOperator::kSubtract: {
      DCHECK_EQ(operands.size(), 2u);
      const auto* left =
          DynamicTo<CalculationPixelsAndPercentNode>(*operands[0]);
      const auto* right =
          DynamicTo<CalculationPixelsAndPercentNode>(*operands[1]);
      if (!left || !right) {
        break;
      }
      PixelsAndPercent value = left->value();
      if (op == CalculationOperator::kAdd) {
        value += right->value();
      } else {
        value -= right->value();
      }
      return Sum(value);
    }
    case CalculationOperator::kMultiply: {
      DCHECK_EQ(operands.size(), 2u);
      const bool number_first = operands[0]->kind() == Kind::kNumber;
      const auto* number =
          DynamicTo<CalculationNumberNode>(*operands[number_first ? 0 : 1]);
      const auto* sum = DynamicTo<CalculationPixelsAndPercentNode>(
          *operands[number_first ? 1 : 0]);
      if (!number || !sum) {
        break;
      }
      PixelsAndPercent value = sum->value();
      value *= number->value();
      return Sum(value);
    }
    case CalculationOperator::kInvert: {
      DCHECK_EQ(operands.size(), 1u);
      const auto* number = DynamicTo<CalculationNumberNode>(*operands[0]);
      if (!number) {
        break;
      }
      return Number(1.0 / number->value());
    }
    case CalculationOperator::kPow: {
      DCHECK_EQ(operands.size(), 2u);
      const auto* base = DynamicTo<CalculationNumberNode>(*operands[0]);
      const auto* exponent = DynamicTo<CalculationNumberNode>(*operands[1]);
      if (!base || !exponent) {
        break;
      }
      return Number(std::pow(base->value(), exponent->value()));
    }
    case CalculationOperator::kMin:
    case CalculationOperator::kMax:
    case CalculationOperator::kClamp:
    case CalculationOperator::kRoundNearest:
    case CalculationOperator::kRoundUp:
    case CalculationOperator::kRoundDown:
    case CalculationOperator::kRoundToZero:
    case CalculationOperator::kMod:
    case CalculationOperator::kRem:
    case CalculationOperator::kLog:
    case CalculationOperator::kHypot:
    case CalculationOperator::kAbs:
    case CalculationOperator::kAtan2:
      if (const auto pixels = PixelsOf(operands)) {
        return Sum(
            {.pixels = Calculate(op, *pixels), .has_explicit_pixels = true});
      }
      break;
    case CalculationOperator::kExp:
    case CalculationOperator::kSqrt:
    case CalculationOperator::kSign:
    case CalculationOperator::kProgress:
    case CalculationOperator::kSin:
    case CalculationOperator::kCos:
    case CalculationOperator::kTan:
    case CalculationOperator::kAsin:
    case CalculationOperator::kAcos:
    case CalculationOperator::kAtan:
      if (const auto pixels = PixelsOf(operands)) {
        return Number(Calculate(op, *pixels));
      }
      break;
    case CalculationOperator::kCalcSize:
    case CalculationOperator::kRandom:
      break;
  }
  return base::MakeRefCounted<CalculationOperationNode>(std::move(operands),
                                                        op);
}

CalculationOperationNode::CalculationOperationNode(Operands operands,
                                                   CalculationOperator op)
    : CalculationExpressionNode(kKind),
      operands_(std::move(operands)),
      op_(op) {
  CHECK(!operands_.empty());
  if (op == CalculationOperator::kCalcSize) {
    // "A calc-size() is treated, in all respects, as if it were its calc-size
    // basis": https://drafts.csswg.org/css-values-5/#calc-size
    CHECK_EQ(operands_.size(), 2u);
    const CalculationExpressionNode& basis = *operands_[0];
    has_auto_ = basis.HasAuto();
    has_content_or_intrinsic_ = basis.HasContentOrIntrinsicSize();
    has_stretch_ = basis.HasStretch();
    has_percent_ = basis.HasPercent();
    return;
  }
  for (const auto& operand : operands_) {
    has_percent_ |= operand->HasPercent();
    has_color_channel_keyword_ |= operand->HasColorChannelKeyword();
  }
}

CalculationOperationNode::~CalculationOperationNode() = default;

float CalculationOperationNode::Evaluate(float max_value,
                                         const EvaluationInput& input) const {
  if (op_ == CalculationOperator::kCalcSize) {
    EvaluationInput calculation_input = input;
    calculation_input.size_keyword_basis =
        operands_[0]->Evaluate(max_value, input);
    // "When evaluating the calc-size calculation, if percentages are not
    // definite in the given context, they resolve to 0px":
    // https://drafts.csswg.org/css-values-5/#resolving-calc-size
    return operands_[1]->Evaluate(
        max_value == kIndefiniteSize.ToFloat() ? 0 : max_value,
        calculation_input);
  }
  std::vector<float> values;
  values.reserve(operands_.size());
  for (const auto& operand : operands_) {
    values.push_back(operand->Evaluate(max_value, input));
  }
  if ((op_ == CalculationOperator::kSin || op_ == CalculationOperator::kCos ||
       op_ == CalculationOperator::kTan) &&
      operands_[0]->EvaluatesToNumber()) {
    // A number is an angle in radians.
    values[0] = base::RadToDeg(values[0]);
  }
  return Calculate(op_, values);
}

bool CalculationOperationNode::EvaluatesToNumber() const {
  switch (op_) {
    case CalculationOperator::kLog:
    case CalculationOperator::kExp:
    case CalculationOperator::kSqrt:
    case CalculationOperator::kSign:
    case CalculationOperator::kPow:
    case CalculationOperator::kSin:
    case CalculationOperator::kCos:
    case CalculationOperator::kTan:
    case CalculationOperator::kProgress:
      return true;
    case CalculationOperator::kCalcSize:
    case CalculationOperator::kAsin:
    case CalculationOperator::kAcos:
    case CalculationOperator::kAtan:
    case CalculationOperator::kAtan2:
      return false;
    case CalculationOperator::kMultiply:
      return operands_[0]->EvaluatesToNumber() &&
             operands_[1]->EvaluatesToNumber();
    case CalculationOperator::kRandom:
      // The first is the base value, which is always a number.
      return operands_[1]->EvaluatesToNumber();
    case CalculationOperator::kAdd:
    case CalculationOperator::kSubtract:
    case CalculationOperator::kInvert:
    case CalculationOperator::kMin:
    case CalculationOperator::kMax:
    case CalculationOperator::kClamp:
    case CalculationOperator::kRoundNearest:
    case CalculationOperator::kRoundUp:
    case CalculationOperator::kRoundDown:
    case CalculationOperator::kRoundToZero:
    case CalculationOperator::kMod:
    case CalculationOperator::kRem:
    case CalculationOperator::kHypot:
    case CalculationOperator::kAbs:
      // All operands are of one type.
      return operands_[0]->EvaluatesToNumber();
  }
}

scoped_refptr<const CalculationExpressionNode> CalculationOperationNode::Zoom(
    double factor) const {
  Operands zoomed;
  zoomed.reserve(operands_.size());
  for (const auto& operand : operands_) {
    zoomed.push_back(operand->Zoom(factor));
  }
  return CreateSimplified(std::move(zoomed), op_);
}

bool CalculationOperationNode::HasMinContent() const {
  return op_ == CalculationOperator::kCalcSize && operands_[0]->HasMinContent();
}

bool CalculationOperationNode::HasMaxContent() const {
  return op_ == CalculationOperator::kCalcSize && operands_[0]->HasMaxContent();
}

bool CalculationOperationNode::HasFitContent() const {
  return op_ == CalculationOperator::kCalcSize && operands_[0]->HasFitContent();
}

bool CalculationOperationNode::EqualsSameKind(
    const CalculationExpressionNode& other) const {
  const auto& operation = static_cast<const CalculationOperationNode&>(other);
  return op_ == operation.op_ &&
         std::ranges::equal(
             operands_, operation.operands_,
             [](const auto& a, const auto& b) { return *a == *b; });
}

}  // namespace mitto
