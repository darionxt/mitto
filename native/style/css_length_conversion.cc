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

#include "mitto/style/css_length_conversion.h"

#include <stdint.h>

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/numerics/angle_conversions.h"
#include "base/numerics/safe_conversions.h"
#include "mitto/css/css_anchor_query.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/css_value_clamping.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/calculation_value.h"

namespace mitto {

namespace {

using Node = CssMathNode;
using ExpressionNode = scoped_refptr<const CalculationExpressionNode>;

PixelsAndPercent Pixels(float pixels) {
  return {.pixels = pixels, .has_explicit_pixels = true};
}

PixelsAndPercent Percent(float percent) {
  return {.percent = percent, .has_explicit_percent = true};
}

bool IsArithmetic(CssMathOperator op) {
  return op == CssMathOperator::kAdd || op == CssMathOperator::kSubtract ||
         op == CssMathOperator::kMultiply || op == CssMathOperator::kInvert;
}

std::optional<PixelsAndPercent> LiteralToPixelsAndPercent(
    const Node& node,
    const CssLengthResolver& resolver) {
  switch (node.category) {
    case CssCalcCategory::kLength:
      return Pixels(resolver.ComputedPixels(node.value, node.unit));
    case CssCalcCategory::kPercent:
      return Percent(node.value);
    // A number counts as pixels here, which border-image-width needs.
    case CssCalcCategory::kNumber:
      return Pixels(ClampToFloat(ClampCssNumber(node.value)) * resolver.zoom());
    // As does an angle, which the hue of a relative color can be.
    case CssCalcCategory::kAngle:
      return Pixels(ClampToFloat(ClampCssNumber(node.value)));
    default:
      return std::nullopt;
  }
}

// Pixels and a percentage, if the node is a sum of them, or else nullopt.
std::optional<PixelsAndPercent> ToPixelsAndPercent(
    const Node& node,
    const CssLengthResolver& resolver) {
  if (node.kind == Node::Kind::kLiteral) {
    return LiteralToPixelsAndPercent(node, resolver);
  }
  if (node.kind != Node::Kind::kOperation) {
    return std::nullopt;
  }
  if (node.op == CssMathOperator::kAdd ||
      node.op == CssMathOperator::kSubtract) {
    std::optional<PixelsAndPercent> result =
        ToPixelsAndPercent(*node.operands[0], resolver);
    if (!result) {
      return std::nullopt;
    }
    const std::optional<PixelsAndPercent> other_side =
        ToPixelsAndPercent(*node.operands[1], resolver);
    if (!other_side) {
      return std::nullopt;
    }
    if (node.op == CssMathOperator::kAdd) {
      *result += *other_side;
    } else {
      *result -= *other_side;
    }
    return result;
  }
  if (node.op == CssMathOperator::kMultiply) {
    const auto is_number = [](const Node& operand) {
      return operand.kind == Node::Kind::kLiteral &&
             operand.category == CssCalcCategory::kNumber;
    };
    const bool number_first = is_number(*node.operands[0]);
    const Node& number = *node.operands[number_first ? 0 : 1];
    if (!is_number(number)) {
      return std::nullopt;
    }
    std::optional<PixelsAndPercent> result =
        ToPixelsAndPercent(*node.operands[number_first ? 1 : 0], resolver);
    if (result) {
      *result *= number.value;
    }
    return result;
  }
  return std::nullopt;
}

CalculationOperator ConvertOperator(CssMathOperator op) {
  switch (op) {
    case CssMathOperator::kAdd:
      return CalculationOperator::kAdd;
    case CssMathOperator::kSubtract:
      return CalculationOperator::kSubtract;
    case CssMathOperator::kMultiply:
      return CalculationOperator::kMultiply;
    case CssMathOperator::kInvert:
      return CalculationOperator::kInvert;
    case CssMathOperator::kMin:
      return CalculationOperator::kMin;
    case CssMathOperator::kMax:
      return CalculationOperator::kMax;
    case CssMathOperator::kClamp:
      return CalculationOperator::kClamp;
    case CssMathOperator::kRoundNearest:
      return CalculationOperator::kRoundNearest;
    case CssMathOperator::kRoundUp:
      return CalculationOperator::kRoundUp;
    case CssMathOperator::kRoundDown:
      return CalculationOperator::kRoundDown;
    case CssMathOperator::kRoundToZero:
      return CalculationOperator::kRoundToZero;
    case CssMathOperator::kMod:
      return CalculationOperator::kMod;
    case CssMathOperator::kRem:
      return CalculationOperator::kRem;
    case CssMathOperator::kHypot:
      return CalculationOperator::kHypot;
    case CssMathOperator::kAbs:
      return CalculationOperator::kAbs;
    case CssMathOperator::kSign:
      return CalculationOperator::kSign;
    case CssMathOperator::kLog:
      return CalculationOperator::kLog;
    case CssMathOperator::kExp:
      return CalculationOperator::kExp;
    case CssMathOperator::kSqrt:
      return CalculationOperator::kSqrt;
    case CssMathOperator::kProgress:
      return CalculationOperator::kProgress;
    case CssMathOperator::kCalcSize:
      return CalculationOperator::kCalcSize;
    case CssMathOperator::kPow:
      return CalculationOperator::kPow;
    case CssMathOperator::kSin:
      return CalculationOperator::kSin;
    case CssMathOperator::kCos:
      return CalculationOperator::kCos;
    case CssMathOperator::kTan:
      return CalculationOperator::kTan;
    case CssMathOperator::kAsin:
      return CalculationOperator::kAsin;
    case CssMathOperator::kAcos:
      return CalculationOperator::kAcos;
    case CssMathOperator::kAtan:
      return CalculationOperator::kAtan;
    case CssMathOperator::kAtan2:
      return CalculationOperator::kAtan2;
    // Gone once parsed.
    case CssMathOperator::kDivide:
      NOTREACHED();
  }
}

CalculationSizingKeywordNode::Keyword SizingKeywordOf(CssValueId keyword) {
  using Keyword = CalculationSizingKeywordNode::Keyword;
  switch (keyword) {
    case CssValueId::kAny:
      return Keyword::kAny;
    case CssValueId::kSize:
      return Keyword::kSize;
    case CssValueId::kAuto:
      return Keyword::kAuto;
    case CssValueId::kContent:
      return Keyword::kContent;
    case CssValueId::kMinContent:
      return Keyword::kMinContent;
    case CssValueId::kWebkitMinContent:
      return Keyword::kWebkitMinContent;
    case CssValueId::kMaxContent:
      return Keyword::kMaxContent;
    case CssValueId::kWebkitMaxContent:
      return Keyword::kWebkitMaxContent;
    case CssValueId::kFitContent:
      return Keyword::kFitContent;
    case CssValueId::kWebkitFitContent:
      return Keyword::kWebkitFitContent;
    case CssValueId::kStretch:
      return Keyword::kStretch;
    case CssValueId::kWebkitFillAvailable:
      return Keyword::kWebkitFillAvailable;
    default:
      NOTREACHED();
  }
}

ExpressionNode NumberNode(double value) {
  return base::MakeRefCounted<CalculationNumberNode>(static_cast<float>(value));
}

ExpressionNode SumNode(const PixelsAndPercent& value) {
  return base::MakeRefCounted<CalculationPixelsAndPercentNode>(value);
}

// Whether an expression is nothing but +, -, * and / of literals, and whether
// one of them has a unit that no calculated length has, as in 1s * (1px / 1s).
struct ArithmeticTree {
  bool is_pure_arithmetic = true;
  bool contains_typed_literal = false;
};

ArithmeticTree ArithmeticTreeOf(const Node& node) {
  switch (node.kind) {
    case Node::Kind::kKeyword:
    case Node::Kind::kAnchorQuery:
    case Node::Kind::kRandom:
      return {.is_pure_arithmetic = false};
    case Node::Kind::kSiblingFunction:
      return {};
    case Node::Kind::kLiteral:
      return {.contains_typed_literal =
                  node.category == CssCalcCategory::kAngle ||
                  node.category == CssCalcCategory::kTime ||
                  node.category == CssCalcCategory::kFrequency ||
                  node.category == CssCalcCategory::kResolution};
    case Node::Kind::kOperation:
      break;
  }
  if (!IsArithmetic(node.op)) {
    return {.is_pure_arithmetic = false};
  }
  ArithmeticTree result;
  for (const std::shared_ptr<Node>& operand : node.operands) {
    const ArithmeticTree tree = ArithmeticTreeOf(*operand);
    if (!tree.is_pure_arithmetic) {
      return {.is_pure_arithmetic = false};
    }
    result.contains_typed_literal |= tree.contains_typed_literal;
  }
  return result;
}

// The value of an operation whose operands cannot each become a node, or null.
ExpressionNode CollapseTypedArithmetic(const Node& node,
                                       const CssLengthResolver& resolver) {
  const ArithmeticTree tree = ArithmeticTreeOf(node);
  if (!tree.is_pure_arithmetic || !tree.contains_typed_literal) {
    return nullptr;
  }
  const bool is_number = node.category == CssCalcCategory::kNumber;
  const bool is_percent = node.category == CssCalcCategory::kPercent;
  if (!is_number && !is_percent && node.category != CssCalcCategory::kLength &&
      node.category != CssCalcCategory::kAngle) {
    return nullptr;
  }
  const std::optional<double> value =
      ComputeValueInCanonicalUnit(node, resolver);
  if (!value) {
    return nullptr;
  }
  if (is_number) {
    return NumberNode(ClampToFloat(*value));
  }
  return SumNode(is_percent ? Percent(ClampToFloat(*value))
                            : Pixels(ClampToFloat(*value)));
}

ExpressionNode ToExpression(const Node& node,
                            const CssLengthResolver& resolver);

ExpressionNode OperationToExpression(const Node& node,
                                     const CssLengthResolver& resolver) {
  if (ExpressionNode value = CollapseTypedArithmetic(node, resolver)) {
    return value;
  }
  CalculationOperationNode::Operands operands;
  operands.reserve(node.operands.size());
  for (const std::shared_ptr<Node>& operand : node.operands) {
    operands.push_back(ToExpression(*operand, resolver));
  }
  const CalculationOperator op = ConvertOperator(node.op);
  if (IsArithmetic(node.op) && node.has_nested_intermediate_result) {
    return base::MakeRefCounted<CalculationOperationNode>(std::move(operands),
                                                          op);
  }
  return CalculationOperationNode::CreateSimplified(std::move(operands), op);
}

ExpressionNode RandomToExpression(const Node& node,
                                  const CssLengthResolver& resolver) {
  CalculationOperationNode::Operands operands;
  operands.reserve(node.operands.size() + 1);
  operands.push_back(
      NumberNode(node.random_key->BaseValue(&resolver).value_or(0)));
  for (const std::shared_ptr<Node>& operand : node.operands) {
    operands.push_back(ToExpression(*operand, resolver));
  }
  return CalculationOperationNode::CreateSimplified(
      std::move(operands), CalculationOperator::kRandom);
}

ExpressionNode ToExpression(const Node& node,
                            const CssLengthResolver& resolver) {
  switch (node.kind) {
    case Node::Kind::kLiteral:
      switch (node.category) {
        case CssCalcCategory::kNumber:
          return NumberNode(node.value);
        case CssCalcCategory::kTime:
        case CssCalcCategory::kFrequency:
        case CssCalcCategory::kResolution:
          return NumberNode(node.value * ConversionToCanonicalUnits(node.unit));
        default:
          return SumNode(*LiteralToPixelsAndPercent(node, resolver));
      }
    case Node::Kind::kKeyword:
      // none in clamp() is gone once parsed.
      CHECK(node.keyword_context != Node::KeywordContext::kClamp);
      if (node.keyword_context == Node::KeywordContext::kColorChannel) {
        return base::MakeRefCounted<CalculationColorChannelNode>(
            ConvertColorChannelKeyword(node.keyword));
      }
      return base::MakeRefCounted<CalculationSizingKeywordNode>(
          SizingKeywordOf(node.keyword));
    case Node::Kind::kOperation:
      return OperationToExpression(node, resolver);
    case Node::Kind::kAnchorQuery: {
      const std::optional<double> pixels =
          node.anchor_query->Evaluate(resolver);
      // HasInvalidAnchorFunctions() has told the others.
      CHECK(pixels || node.anchor_query->fallback);
      return (pixels ? Length::Fixed(*pixels)
                     : ConvertToLength(*node.anchor_query->fallback, resolver))
          .AsCalculationValue()
          ->GetOrCreateExpression();
    }
    case Node::Kind::kSiblingFunction:
      return NumberNode(
          ComputeValueInCanonicalUnit(node, resolver).value_or(0));
    case Node::Kind::kRandom:
      return RandomToExpression(node, resolver);
  }
}

float ClampLength(float value) {
  return ClampToFloat(CensorNaN(value));
}

scoped_refptr<const CalculationValue> ToCalculationValue(
    const CssMathFunctionValue& value,
    const CssLengthResolver& resolver) {
  const CssMathFunction& function = value.function();
  DCHECK(function.range() == CssValueRange::kAll ||
         function.range() == CssValueRange::kNonNegative);
  const Length::ValueRange range =
      function.range() == CssValueRange::kNonNegative
          ? Length::ValueRange::kNonNegative
          : Length::ValueRange::kAll;

  std::optional<PixelsAndPercent> sum =
      ToPixelsAndPercent(function.root(), resolver);
  if (!sum) {
    return CalculationValue::Create(ToExpression(function.root(), resolver),
                                    range);
  }
  // Infinite pixels less an infinite percentage are no number, which counts as
  // 0, also where only a negative size makes the percentage negative.
  if (std::isnan(sum->pixels + sum->percent) ||
      (value.percentage_base() == CssMathFunctionValue::PercentageBase::kAny &&
       std::isinf(sum->percent))) {
    sum = PixelsAndPercent{.has_explicit_pixels = true,
                           .has_explicit_percent = true};
  } else {
    sum->pixels = ClampLength(sum->pixels);
    sum->percent = ClampLength(sum->percent);
  }
  return base::MakeRefCounted<CalculationValue>(*sum, range);
}

bool HasAnchorFunctions(const Node& node) {
  return node.kind == Node::Kind::kAnchorQuery ||
         std::ranges::any_of(node.operands,
                             [](const std::shared_ptr<Node>& operand) {
                               return HasAnchorFunctions(*operand);
                             });
}

bool HasInvalidAnchorFunctions(const Node& node,
                               const CssLengthResolver& resolver) {
  if (node.kind == Node::Kind::kAnchorQuery) {
    const CssAnchorQuery& query = *node.anchor_query;
    return !query.Evaluate(resolver) &&
           (!query.fallback ||
            HasInvalidAnchorFunctions(*query.fallback, resolver));
  }
  return std::ranges::any_of(
      node.operands, [&](const std::shared_ptr<Node>& operand) {
        return HasInvalidAnchorFunctions(*operand, resolver);
      });
}

// The node with what its functions that ask a tree come to in their place.
std::shared_ptr<Node> ResolveTreeFunctions(const Node& node,
                                           const CssLengthResolver& resolver) {
  if (node.kind == Node::Kind::kSiblingFunction) {
    return CreateMathLiteral(
        ComputeValueInCanonicalUnit(node, resolver).value_or(0),
        CssUnit::kNumber);
  }
  if (node.kind == Node::Kind::kAnchorQuery) {
    const CssAnchorQuery& query = *node.anchor_query;
    if (const std::optional<double> pixels = query.Evaluate(resolver)) {
      return CreateMathLiteral(*pixels / resolver.zoom(), CssUnit::kPixels);
    }
    // HasInvalidAnchorFunctions() has told the others.
    CHECK(query.fallback);
    if (const auto* const math =
            DynamicTo<CssMathFunctionValue>(query.fallback.get())) {
      return ResolveTreeFunctions(math->function().root(), resolver);
    }
    const auto& literal = To<CssNumericLiteralValue>(*query.fallback);
    return CreateMathLiteral(literal.DoubleValue(), literal.unit());
  }
  auto resolved = std::make_shared<Node>(node);
  for (std::shared_ptr<Node>& operand : resolved->operands) {
    operand = ResolveTreeFunctions(*operand, resolver);
  }
  return resolved;
}

// The nearest integer if the value is within a hundredth of it, as the
// conversion of units is not exact, and else the one toward zero.
template <std::integral T>
T RoundForImpreciseConversion(double value) {
  value += value < 0 ? -0.01 : 0.01;
  return std::isnan(value) || value > std::numeric_limits<T>::max() ||
                 value < std::numeric_limits<T>::min()
             ? 0
             : static_cast<T>(value);
}

}  // namespace

bool HasAnchorFunctions(const CssMathFunctionValue& value) {
  return HasAnchorFunctions(value.function().root());
}

bool HasInvalidAnchorFunctions(const CssPrimitiveValue& value,
                               const CssLengthResolver& resolver) {
  const auto* math = DynamicTo<CssMathFunctionValue>(&value);
  return math && HasInvalidAnchorFunctions(math->function().root(), resolver);
}

bool HasTreeFunctions(const CssMathFunctionValue& value) {
  return HasAnchorFunctions(value) || value.function().HasSiblingFunctions();
}

scoped_refptr<const CssMathFunctionValue> ResolveTreeFunctions(
    const CssMathFunctionValue& value,
    const CssLengthResolver& resolver) {
  return base::MakeRefCounted<CssMathFunctionValue>(
      CssMathFunction(ResolveTreeFunctions(value.function().root(), resolver),
                      value.function().range()),
      value.percentage_base());
}

Length ConvertToLength(const CssPrimitiveValue& value,
                       const CssLengthResolver& resolver) {
  const auto* math = DynamicTo<CssMathFunctionValue>(&value);
  if (value.IsLength() && !(math && math->function().InvolvesLayout())) {
    return ComputeLength<Length>(value, resolver);
  }
  if (value.IsPercentage() &&
      !(math && (math->function().HasUnresolvablePercentages() ||
                 math->percentage_base() ==
                     CssMathFunctionValue::PercentageBase::kAny))) {
    return Length::Percent(ComputePercentage(value, resolver));
  }
  CHECK(math);
  return Length(ToCalculationValue(*math, resolver));
}

scoped_refptr<const CalculationValue> ConvertToCalculationValue(
    const CssMathFunctionValue& value,
    const CssLengthResolver& resolver) {
  return ToCalculationValue(value, resolver);
}

template <typename T>
T ComputeLength(const CssPrimitiveValue& value,
                const CssLengthResolver& resolver) {
  DCHECK(value.IsLength());
  const double pixels = value.ComputeValueInCanonicalUnit(resolver);
  if constexpr (std::is_same_v<T, Length>) {
    return Length::Fixed(ClampToCssLengthRange(pixels));
  } else if constexpr (std::is_same_v<T, float>) {
    return ClampToFloat(ClampCssNumber(pixels));
  } else if constexpr (std::is_same_v<T, double>) {
    return ClampCssNumber(pixels);
  } else {
    return RoundForImpreciseConversion<T>(pixels);
  }
}

template Length ComputeLength(const CssPrimitiveValue& value,
                              const CssLengthResolver& resolver);
template float ComputeLength(const CssPrimitiveValue& value,
                             const CssLengthResolver& resolver);
template double ComputeLength(const CssPrimitiveValue& value,
                              const CssLengthResolver& resolver);
template int ComputeLength(const CssPrimitiveValue& value,
                           const CssLengthResolver& resolver);
template unsigned ComputeLength(const CssPrimitiveValue& value,
                                const CssLengthResolver& resolver);
template int16_t ComputeLength(const CssPrimitiveValue& value,
                               const CssLengthResolver& resolver);
template uint16_t ComputeLength(const CssPrimitiveValue& value,
                                const CssLengthResolver& resolver);
template uint8_t ComputeLength(const CssPrimitiveValue& value,
                               const CssLengthResolver& resolver);

int ComputeInteger(const CssPrimitiveValue& value,
                   const CssLengthResolver& resolver) {
  DCHECK(value.IsNumber());
  return base::saturated_cast<int>(value.ComputeValueInCanonicalUnit(resolver));
}

double ComputeNumber(const CssPrimitiveValue& value,
                     const CssLengthResolver& resolver) {
  DCHECK(value.IsNumber() || value.IsPercentage());
  const double number = value.ComputeValueInCanonicalUnit(resolver);
  return ClampCssNumber(value.IsPercentage() ? number / 100 : number);
}

double ComputePercentage(const CssPrimitiveValue& value,
                         const CssLengthResolver& resolver) {
  DCHECK(value.IsPercentage());
  return ClampCssNumber(value.ComputeValueInCanonicalUnit(resolver));
}

double ComputeDegrees(const CssPrimitiveValue& value,
                      const CssLengthResolver& resolver) {
  return ClampCssAngle(ComputeUnclampedDegrees(value, resolver));
}

double ComputeUnclampedDegrees(const CssPrimitiveValue& value,
                               const CssLengthResolver& resolver) {
  DCHECK(value.IsAngle());
  const auto* literal = DynamicTo<CssNumericLiteralValue>(&value);
  return literal && literal->unit() == CssUnit::kRadians
             ? base::RadToDeg(literal->DoubleValue())
             : value.ComputeValueInCanonicalUnit(resolver);
}

double ComputeSeconds(const CssPrimitiveValue& value,
                      const CssLengthResolver& resolver) {
  DCHECK(value.IsTime());
  const auto* literal = DynamicTo<CssNumericLiteralValue>(&value);
  return ClampCssNumber(literal && literal->unit() == CssUnit::kMilliseconds
                            ? literal->DoubleValue() / 1000
                            : value.ComputeValueInCanonicalUnit(resolver));
}

double ComputeDotsPerPixel(const CssPrimitiveValue& value,
                           const CssLengthResolver& resolver) {
  DCHECK(value.IsResolution());
  return ClampCssNumber(value.ComputeValueInCanonicalUnit(resolver));
}

}  // namespace mitto
