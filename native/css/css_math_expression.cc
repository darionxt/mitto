// Copyright (C) 2011, 2012 Google Inc. All rights reserved.
// Copyright (C) 2013 Google Inc. All rights reserved.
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
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc
// Upstream: third_party/blink/renderer/core/css/css_math_function_value.cc
// Upstream: third_party/blink/renderer/core/css/css_math_operator.cc
// Upstream: third_party/blink/renderer/core/css/css_math_operator.h
// Upstream: third_party/blink/renderer/core/css/css_to_length_conversion_data.cc

#include "mitto/css/css_math_expression.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numbers>
#include <set>
#include <utility>
#include <vector>

#include "base/check_op.h"
#include "base/memory/raw_ref.h"
#include "base/notreached.h"
#include "base/numerics/angle_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "mitto/bindings/runtime_feature_set.h"
#include "mitto/css/css_anchor_query.h"
#include "mitto/css/css_length_resolver.h"
#include "mitto/css/css_math_functions.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_parser_local_context.h"
#include "mitto/css/css_parsing_utils.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_random_key.h"
#include "mitto/css/css_serialization.h"
#include "mitto/css/css_token_stream.h"
#include "mitto/css/css_value_clamping.h"

namespace mitto {

namespace {

using Node = CssMathNode;
using NodePtr = std::shared_ptr<CssMathNode>;
using Operands = std::vector<NodePtr>;

// How deep an expression may nest, as in Blink.
constexpr int kMaxExpressionDepth = 100;

bool IsNumericLiteral(const Node& node) {
  return node.kind == Node::Kind::kLiteral;
}

bool IsOperation(const Node& node) {
  return node.kind == Node::Kind::kOperation;
}

bool IsInvert(const Node& node) {
  return IsOperation(node) && node.op == CssMathOperator::kInvert;
}

bool IsAddOrSubtract(const Node& node) {
  return IsOperation(node) && (node.op == CssMathOperator::kAdd ||
                               node.op == CssMathOperator::kSubtract);
}

bool IsMultiplyOrDivide(const Node& node) {
  return IsOperation(node) && (node.op == CssMathOperator::kMultiply ||
                               node.op == CssMathOperator::kDivide);
}

bool IsArithmetic(const Node& node) {
  return IsAddOrSubtract(node) || IsMultiplyOrDivide(node) || IsInvert(node);
}

bool IsCalcSize(const Node& node) {
  return IsOperation(node) && node.op == CssMathOperator::kCalcSize;
}

// Whether the node is written as a function of its own, with no calc() around
// it. Blink wraps the ones that its IsMathFunction() leaves out, such as
// sqrt() and sin().
bool IsMathFunction(const Node& node) {
  switch (node.kind) {
    case Node::Kind::kLiteral:
    case Node::Kind::kKeyword:
      return false;
    case Node::Kind::kAnchorQuery:
    case Node::Kind::kSiblingFunction:
    case Node::Kind::kRandom:
      return true;
    case Node::Kind::kOperation:
      break;
  }
  switch (node.op) {
    case CssMathOperator::kMin:
    case CssMathOperator::kMax:
    case CssMathOperator::kClamp:
    case CssMathOperator::kRoundNearest:
    case CssMathOperator::kRoundUp:
    case CssMathOperator::kRoundDown:
    case CssMathOperator::kRoundToZero:
    case CssMathOperator::kMod:
    case CssMathOperator::kRem:
    case CssMathOperator::kHypot:
    case CssMathOperator::kAbs:
    case CssMathOperator::kSign:
    case CssMathOperator::kProgress:
    case CssMathOperator::kCalcSize:
      return true;
    case CssMathOperator::kAdd:
    case CssMathOperator::kSubtract:
    case CssMathOperator::kMultiply:
    case CssMathOperator::kDivide:
    case CssMathOperator::kLog:
    case CssMathOperator::kExp:
    case CssMathOperator::kSqrt:
    case CssMathOperator::kPow:
    case CssMathOperator::kSin:
    case CssMathOperator::kCos:
    case CssMathOperator::kTan:
    case CssMathOperator::kAsin:
    case CssMathOperator::kAcos:
    case CssMathOperator::kAtan:
    case CssMathOperator::kAtan2:
    case CssMathOperator::kInvert:
      return false;
  }
}

bool IsKeyword(const Node& node, Node::KeywordContext context) {
  return node.kind == Node::Kind::kKeyword && node.keyword_context == context;
}

bool IsNone(const Node& node) {
  return IsKeyword(node, Node::KeywordContext::kClamp);
}

bool HasPercentage(const Node& node) {
  if (node.category == CssCalcCategory::kPercent) {
    return true;
  }
  if (node.category != CssCalcCategory::kLengthFunction || !IsOperation(node) ||
      node.op == CssMathOperator::kProgress) {
    return false;
  }
  if (node.op == CssMathOperator::kCalcSize) {
    return HasPercentage(*node.operands[0]);
  }
  return std::ranges::any_of(node.operands, [](const NodePtr& operand) {
    return HasPercentage(*operand);
  });
}

bool InvolvesLayout(const Node& node) {
  if (node.category == CssCalcCategory::kPercent ||
      node.category == CssCalcCategory::kLengthFunction) {
    return true;
  }
  // As Blink, which looks into the operands of operations alone.
  return IsOperation(node) &&
         std::ranges::any_of(node.operands, [](const NodePtr& operand) {
           return InvolvesLayout(*operand);
         });
}

bool AllOperandsAreNumeric(const Node& node) {
  return std::all_of(
      node.operands.begin(), node.operands.end(),
      [](const NodePtr& operand) { return IsNumericLiteral(*operand); });
}

// As the operator==() of Blink's nodes.
bool NodesEqual(const Node& a, const Node& b) {
  // Two values of one shorthand are the same node, even one that is NaN.
  if (&a == &b) {
    return true;
  }
  if (a.kind != b.kind) {
    return false;
  }
  switch (a.kind) {
    case Node::Kind::kLiteral:
      return a.unit == b.unit && a.value == b.value;
    case Node::Kind::kKeyword:
      return a.keyword == b.keyword;
    case Node::Kind::kAnchorQuery:
      return *a.anchor_query == *b.anchor_query;
    case Node::Kind::kSiblingFunction:
      return a.keyword == b.keyword;
    case Node::Kind::kRandom:
      if (!(*a.random_key == *b.random_key)) {
        return false;
      }
      break;
    case Node::Kind::kOperation:
      if (a.op != b.op) {
        return false;
      }
      break;
  }
  return std::ranges::equal(a.operands, b.operands,
                            [](const NodePtr& first, const NodePtr& second) {
                              return NodesEqual(*first, *second);
                            });
}

// A copy that stands in no parentheses, as Blink's Copy() makes one.
NodePtr Copy(const Node& node) {
  auto copy = std::make_shared<Node>(node);
  copy->is_nested_calc = false;
  return copy;
}

// As Blink's
// CSSMathExpressionNumericLiteral::CSSMathExpressionNumericLiteral().
NodePtr CreateLiteral(double value, CssUnit unit) {
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::kLiteral;
  node->category = CssCalcCategoryOf(unit);
  node->value = value;
  node->unit = CssNumericLiteralValue::PooledUnit(value, unit);
  // "If root is a dimension that is not expressed in its canonical unit, and
  // there is enough information available to convert it to the canonical
  // unit, do so." Numbers stay as they are.
  if (node->category != CssCalcCategory::kNumber &&
      !IsRelativeLengthUnit(unit)) {
    const CssUnit canonical = CanonicalUnitFor(CssUnitCategoryOf(unit));
    if (canonical != CssUnit::kUnknown) {
      node->value = value * ConversionToCanonicalUnits(unit);
      node->unit = canonical;
    }
  }
  return node;
}

// As Blink's DetermineKeywordCategory().
NodePtr CreateKeyword(CssValueId keyword, Node::KeywordContext context) {
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::kKeyword;
  node->keyword = keyword;
  node->keyword_context = context;
  switch (context) {
    case Node::KeywordContext::kClamp:
      // Any one but kOther, as clamp() does away with the keyword.
      node->category = CssCalcCategory::kIdent;
      break;
    case Node::KeywordContext::kCalcSize:
      node->category = CssCalcCategory::kLengthFunction;
      break;
    case Node::KeywordContext::kColorChannel:
      node->category = CssCalcCategory::kNumber;
      break;
  }
  return node;
}

NodePtr CreateOperation(CssMathOperator op,
                        Operands operands,
                        CssCalcCategory category,
                        CssMathType type = CssMathType()) {
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::kOperation;
  node->op = op;
  node->operands = std::move(operands);
  node->category = category;
  node->type = std::move(type);
  node->has_nested_intermediate_result = node->type.IsIntermediateResult();
  if (IsArithmetic(*node)) {
    node->has_nested_intermediate_result |=
        node->operands.front()->has_nested_intermediate_result ||
        node->operands.back()->has_nested_intermediate_result;
  }
  return node;
}

CssMathType TypeOf(const Node& node) {
  return IsArithmetic(node) ? node.type : CssMathType(node.category);
}

// What `op` gives, where a NaN has no special case: pow(NaN, 0) is 1 and
// hypot(infinity, NaN) is infinity, as in C. The parser folds its functions so.
double ApplyOperator(const std::vector<double>& operands, CssMathOperator op) {
  switch (op) {
    case CssMathOperator::kAdd:
      return operands[0] + operands[1];
    case CssMathOperator::kSubtract:
      return operands[0] - operands[1];
    case CssMathOperator::kMultiply:
      return operands[0] * operands[1];
    case CssMathOperator::kDivide:
      return operands[0] / operands[1];
    case CssMathOperator::kInvert:
      return 1.0 / operands[0];
    case CssMathOperator::kMin: {
      double minimum = operands[0];
      for (double operand : operands) {
        if (minimum == 0 && operand == 0 &&
            std::signbit(minimum) != std::signbit(operand)) {
          minimum = -0.0;
          continue;
        }
        minimum = std::min(minimum, operand);
      }
      return minimum;
    }
    case CssMathOperator::kMax: {
      double maximum = operands[0];
      for (double operand : operands) {
        if (maximum == 0 && operand == 0 &&
            std::signbit(maximum) != std::signbit(operand)) {
          maximum = 0.0;
          continue;
        }
        maximum = std::max(maximum, operand);
      }
      return maximum;
    }
    case CssMathOperator::kClamp: {
      const double min = operands[0];
      const double val = operands[1];
      const double max = operands[2];
      // clamp(MIN, VAL, MAX) is max(MIN, min(VAL, MAX)).
      return ApplyOperator(
          {min, ApplyOperator({val, max}, CssMathOperator::kMin)},
          CssMathOperator::kMax);
    }
    case CssMathOperator::kRoundNearest:
      return CssRound(CssRounding::kNearest, operands[0], operands[1]);
    case CssMathOperator::kRoundUp:
      return CssRound(CssRounding::kUp, operands[0], operands[1]);
    case CssMathOperator::kRoundDown:
      return CssRound(CssRounding::kDown, operands[0], operands[1]);
    case CssMathOperator::kRoundToZero:
      return CssRound(CssRounding::kToZero, operands[0], operands[1]);
    case CssMathOperator::kMod:
      return CssMod(operands[0], operands[1]);
    case CssMathOperator::kRem:
      return CssRem(operands[0], operands[1]);
    case CssMathOperator::kHypot: {
      double value = 0;
      for (double operand : operands) {
        value = std::hypot(value, operand);
      }
      return value;
    }
    case CssMathOperator::kAbs:
      return std::abs(operands[0]);
    case CssMathOperator::kSign:
      return CssSign(operands[0]);
    case CssMathOperator::kLog:
      return operands.size() == 2
                 ? std::log2(operands[0]) / std::log2(operands[1])
                 : std::log(operands[0]);
    case CssMathOperator::kExp:
      return std::exp(operands[0]);
    case CssMathOperator::kSqrt:
      return std::sqrt(operands[0]);
    case CssMathOperator::kPow:
      return std::pow(operands[0], operands[1]);
    case CssMathOperator::kProgress: {
      const double progress =
          (operands[0] - operands[1]) / (operands[2] - operands[1]);
      return std::isnan(progress) ? progress : std::clamp(progress, 0.0, 1.0);
    }
    case CssMathOperator::kCalcSize:
      // What layout makes of the basis is nothing to know here.
      return operands[1];
    case CssMathOperator::kSin:
      return CssSin(operands[0]);
    case CssMathOperator::kCos:
      return CssCos(operands[0]);
    case CssMathOperator::kTan:
      return CssTan(operands[0]);
    case CssMathOperator::kAsin:
      return CssAsin(operands[0]);
    case CssMathOperator::kAcos:
      return CssAcos(operands[0]);
    case CssMathOperator::kAtan:
      return CssAtan(operands[0]);
    case CssMathOperator::kAtan2:
      return CssAtan2(operands[0], operands[1]);
  }
}

// As Blink's CSSMathExpressionOperation::EvaluateOperator(): a NaN makes any
// other calculation NaN.
double EvaluateOperator(const std::vector<double>& operands,
                        CssMathOperator op) {
  for (double operand : operands) {
    if (std::isnan(operand)) {
      return operand;
    }
  }
  return ApplyOperator(operands, op);
}

// Whether the operator takes an angle, of which a plain number is in radians.
bool TakesAngle(CssMathOperator op) {
  return op == CssMathOperator::kSin || op == CssMathOperator::kCos ||
         op == CssMathOperator::kTan;
}

// What a percentage of a length or an angle counts as before layout.
enum class MixedPercentages {
  // Nothing has a value that mixes one with lengths, as in Blink's
  // ComputeValueInCanonicalUnit().
  kNeedLayout,
  // 10% + 10px are 20, as in Blink's ComputeDouble(), which a percentage or a
  // number gets to see through a function such as sign().
  kAsNumbers,
};

// The value of a node in its canonical unit, or nullopt if it needs an
// element, layout, or a resolver that is not there.
std::optional<double> ValueInCanonicalUnit(
    const Node& node,
    const CssLengthResolver* resolver,
    MixedPercentages percentages = MixedPercentages::kNeedLayout) {
  switch (node.kind) {
    case Node::Kind::kKeyword:
      return std::nullopt;
    case Node::Kind::kAnchorQuery: {
      if (!resolver) {
        return std::nullopt;
      }
      const CssAnchorQuery& query = *node.anchor_query;
      if (const std::optional<double> pixels = query.Evaluate(*resolver)) {
        return pixels;
      }
      if (!query.fallback || (percentages == MixedPercentages::kNeedLayout &&
                              !HasCanonicalUnit(node.category))) {
        return std::nullopt;
      }
      // As Blink's ComputeLength<double>(): the fallback is a value of its own.
      const auto* const math =
          DynamicTo<CssMathFunctionValue>(query.fallback.get());
      if (!math) {
        return ClampCssNumber(
            query.fallback->ComputeValueInCanonicalUnit(*resolver));
      }
      const std::optional<double> value =
          ValueInCanonicalUnit(math->function().root(), resolver, percentages);
      if (!value) {
        return std::nullopt;
      }
      return ClampCssNumber(math->function().ClampToPermittedRange(*value));
    }
    case Node::Kind::kSiblingFunction:
      if (!resolver) {
        return std::nullopt;
      }
      return node.keyword == CssValueId::kSiblingIndex
                 ? resolver->SiblingIndex()
                 : resolver->SiblingCount();
    case Node::Kind::kLiteral:
      if (!HasCanonicalUnit(node.category)) {
        return std::nullopt;
      }
      if (resolver && node.category == CssCalcCategory::kLength) {
        return resolver->ComputedPixels(node.value, node.unit);
      }
      if (IsRelativeLengthUnit(node.unit)) {
        return std::nullopt;
      }
      return node.value * ConversionToCanonicalUnits(node.unit);
    case Node::Kind::kOperation:
    case Node::Kind::kRandom:
      break;
  }
  if (percentages == MixedPercentages::kNeedLayout &&
      node.category != CssCalcCategory::kIntermediate &&
      !HasCanonicalUnit(node.category)) {
    return std::nullopt;
  }
  std::vector<double> values;
  values.reserve(node.operands.size());
  for (const NodePtr& operand : node.operands) {
    const std::optional<double> value =
        ValueInCanonicalUnit(*operand, resolver, percentages);
    if (!value) {
      return std::nullopt;
    }
    // Without a resolver, Blink takes a number in radians for degrees here.
    values.push_back(resolver && IsOperation(node) && TakesAngle(node.op) &&
                             operand->category == CssCalcCategory::kNumber
                         ? base::RadToDeg(*value)
                         : *value);
  }
  if (node.kind == Node::Kind::kRandom) {
    const std::optional<double> base_value =
        node.random_key->BaseValue(resolver);
    if (!base_value) {
      return std::nullopt;
    }
    return CssRandomValue(
        *base_value, values[0], values[1],
        values.size() == 3 ? std::optional(values[2]) : std::nullopt);
  }
  return EvaluateOperator(values, node.op);
}

// As Blink's CanEagerlySimplify().
bool CanEagerlySimplify(const Node& operand) {
  if (InvolvesLayout(operand) || IsOperation(operand)) {
    return false;
  }
  switch (operand.category) {
    case CssCalcCategory::kNumber:
    case CssCalcCategory::kAngle:
    case CssCalcCategory::kTime:
    case CssCalcCategory::kFrequency:
    case CssCalcCategory::kResolution:
    // Where Blink goes by the unit of a length, which a random() has too.
    case CssCalcCategory::kLength:
      return ValueInCanonicalUnit(operand, nullptr).has_value();
    case CssCalcCategory::kPercent:
    case CssCalcCategory::kLengthFunction:
    case CssCalcCategory::kIntermediate:
    case CssCalcCategory::kPercentAngle:
    case CssCalcCategory::kIdent:
    case CssCalcCategory::kOther:
      return false;
  }
}

bool CanEagerlySimplify(const Operands& operands) {
  return std::ranges::all_of(operands, [](const NodePtr& operand) {
    return CanEagerlySimplify(*operand);
  });
}

std::vector<double> KnownValues(const Operands& operands) {
  std::vector<double> values;
  values.reserve(operands.size());
  for (const NodePtr& operand : operands) {
    values.push_back(ValueInCanonicalUnit(*operand, nullptr).value());
  }
  return values;
}

// The unit that every one of the operands resolves to, or kUnknown. A small
// whole number is an integer to Blink, so from 1 to 4.5 there is none.
CssUnit ResolvedUnit(const Node& node);
CssUnit CommonResolvedUnit(const Operands& operands) {
  const CssUnit first = ResolvedUnit(*operands.front());
  return std::all_of(operands.begin() + 1, operands.end(),
                     [&](const NodePtr& operand) {
                       return ResolvedUnit(*operand) == first;
                     })
             ? first
             : CssUnit::kUnknown;
}

// The unit that a node's value is in where no part of it needs converting, or
// kUnknown. As Blink's ResolvedUnitType(), for what can have a value without
// an element.
CssUnit ResolvedUnit(const Node& node) {
  switch (node.kind) {
    case Node::Kind::kLiteral:
      return node.unit;
    case Node::Kind::kRandom:
      return CommonResolvedUnit(node.operands);
    case Node::Kind::kOperation:
      break;
    default:
      return node.category == CssCalcCategory::kNumber ? CssUnit::kNumber
                                                       : CssUnit::kUnknown;
  }
  if (node.category == CssCalcCategory::kNumber) {
    return CssUnit::kNumber;
  }
  if (!HasCanonicalUnit(node.category)) {
    return CssUnit::kUnknown;
  }
  switch (node.op) {
    case CssMathOperator::kMultiply:
      for (const size_t number : {0u, 1u}) {
        if (node.operands[number]->category == CssCalcCategory::kNumber) {
          return ResolvedUnit(*node.operands[1 - number]);
        }
      }
      return CssUnit::kUnknown;
    case CssMathOperator::kAsin:
    case CssMathOperator::kAcos:
    case CssMathOperator::kAtan:
    case CssMathOperator::kAtan2:
      return CssUnit::kDegrees;
    default:
      return CommonResolvedUnit(node.operands);
  }
}

// The canonical unit of the first operand's value, or kUnknown.
CssUnit CanonicalUnitOf(const Operands& operands) {
  const CssUnit unit = ResolvedUnit(*operands.front());
  return unit == CssUnit::kUnknown ? unit
                                   : CanonicalUnitFor(CssUnitCategoryOf(unit));
}

// The result of a function whose operands are known, or null without a unit,
// which Blink takes for no value either, or ends on.
NodePtr CreateLiteralIfUnitIsKnown(double value, CssUnit unit) {
  return unit == CssUnit::kUnknown ? nullptr : CreateLiteral(value, unit);
}

// The unit that a literal goes together with others by in a sum or a product.
// As Blink's ResolvedUnitTypeForSimplification().
CssUnit UnitForSimplification(const Node& literal) {
  return literal.unit == CssUnit::kInteger ? CssUnit::kNumber : literal.unit;
}

// The type of an arithmetic operation, as Blink's DetermineType().
CssMathType DetermineType(const Node& left,
                          const Node& right,
                          CssMathOperator op) {
  if (IsCalcSize(left) || IsCalcSize(right)) {
    return CssMathType::Invalid();
  }
  switch (op) {
    case CssMathOperator::kAdd:
    case CssMathOperator::kSubtract:
      return TypeOf(left) + TypeOf(right);
    case CssMathOperator::kMultiply:
      return TypeOf(left) * TypeOf(right);
    case CssMathOperator::kDivide:
      return TypeOf(left) / TypeOf(right);
    default:
      NOTREACHED();
  }
}

// The category of a function whose arguments have a consistent type, such as
// min(), hypot() or round(), or kOther where theirs do not go together. As
// Blink's DetermineComparisonCategory().
// https://drafts.csswg.org/css-values-4/#determine-the-type-of-a-calculation
CssCalcCategory DetermineComparisonCategory(const Operands& operands) {
  if (std::ranges::any_of(operands, [](const NodePtr& operand) {
        return IsCalcSize(*operand);
      })) {
    return CssCalcCategory::kOther;
  }
  if (operands.size() == 1) {
    return operands.front()->category;
  }
  for (const NodePtr& operand : operands) {
    if (operand->category == CssCalcCategory::kOther ||
        operand->category == CssCalcCategory::kIdent ||
        operand->category == CssCalcCategory::kIntermediate) {
      return CssCalcCategory::kOther;
    }
  }
  CssMathType type = TypeOf(*operands.front());
  for (size_t i = 1; i < operands.size(); ++i) {
    type = type + TypeOf(*operands[i]);
    if (!type.IsValid()) {
      return CssCalcCategory::kOther;
    }
  }
  return type.Category();
}

// As Blink's CSSMathExpressionOperation::CreateInvertFunction().
NodePtr CreateInvertFunction(const NodePtr& operand) {
  if (!IsOperation(*operand) && operand->category == CssCalcCategory::kNumber) {
    const std::optional<double> value = ValueInCanonicalUnit(*operand, nullptr);
    if (value && *value != 0) {
      return CreateLiteral(1.0 / *value, CssUnit::kNumber);
    }
  }
  if (IsInvert(*operand)) {
    return Copy(*operand->operands[0]);
  }
  // Such as 1 / 1px.
  if (operand->category != CssCalcCategory::kNumber) {
    return CreateOperation(CssMathOperator::kInvert, {operand},
                           CssCalcCategory::kIntermediate, -TypeOf(*operand));
  }
  return CreateOperation(CssMathOperator::kInvert, {operand},
                         CssCalcCategory::kNumber);
}

// As Blink's CSSMathExpressionOperation::CreateArithmeticOperation().
NodePtr CreateArithmeticOperation(const NodePtr& left,
                                  const NodePtr& right,
                                  CssMathOperator op) {
  CssMathType type = DetermineType(*left, *right, op);
  if (!type.IsValid()) {
    return nullptr;
  }
  const CssCalcCategory category = type.Category();
  if (category == CssCalcCategory::kOther) {
    return nullptr;
  }
  NodePtr right_side = right;
  if (op == CssMathOperator::kDivide) {
    NodePtr inverted = CreateInvertFunction(right);
    if (left->category == CssCalcCategory::kNumber && IsNumericLiteral(*left) &&
        left->value == 1.0) {
      return inverted;
    }
    op = CssMathOperator::kMultiply;
    right_side = std::move(inverted);
  }
  return CreateOperation(op, {left, right_side}, category, std::move(type));
}

NodePtr CreateArithmeticOperationSimplified(const NodePtr& left,
                                            const NodePtr& right,
                                            CssMathOperator op);

// As Blink's MaybeDistributeArithmeticOperation().
NodePtr MaybeDistributeArithmeticOperation(const NodePtr& left,
                                           const NodePtr& right,
                                           CssMathOperator op) {
  if (op != CssMathOperator::kMultiply && op != CssMathOperator::kDivide) {
    return nullptr;
  }
  if (left->category == CssCalcCategory::kIntermediate ||
      right->category == CssCalcCategory::kIntermediate) {
    return nullptr;
  }
  // Case (Op1 + Op2) * Num.
  if (IsAddOrSubtract(*left) && AllOperandsAreNumeric(*left) &&
      IsNumericLiteral(*right) && right->category == CssCalcCategory::kNumber) {
    NodePtr new_left =
        CreateArithmeticOperationSimplified(left->operands.front(), right, op);
    NodePtr new_right =
        CreateArithmeticOperationSimplified(left->operands.back(), right, op);
    if (!new_left || !new_right) {
      return nullptr;
    }
    NodePtr operation =
        CreateArithmeticOperationSimplified(new_left, new_right, left->op);
    if (operation) {
      operation->is_nested_calc = true;
    }
    return operation;
  }
  // Case Num * (Op1 + Op2), but not Num / (Op1 + Op2).
  if (IsAddOrSubtract(*right) && AllOperandsAreNumeric(*right) &&
      IsNumericLiteral(*left) && left->category == CssCalcCategory::kNumber &&
      op != CssMathOperator::kDivide) {
    NodePtr new_right =
        CreateArithmeticOperationSimplified(left, right->operands.front(), op);
    NodePtr new_left =
        CreateArithmeticOperationSimplified(left, right->operands.back(), op);
    if (!new_left || !new_right) {
      return nullptr;
    }
    NodePtr operation =
        CreateArithmeticOperationSimplified(new_right, new_left, right->op);
    if (operation) {
      operation->is_nested_calc = true;
    }
    return operation;
  }
  return nullptr;
}

// As Blink's CanArithmeticOperationBeSimplified().
bool CanArithmeticOperationBeSimplified(const Node& left,
                                        const Node& right,
                                        CssMathOperator op) {
  if (!IsNumericLiteral(left) || !IsNumericLiteral(right)) {
    return false;
  }
  if ((op == CssMathOperator::kMultiply || op == CssMathOperator::kDivide) &&
      left.category != CssCalcCategory::kNumber &&
      right.category != CssCalcCategory::kNumber) {
    return false;
  }
  return !DetermineType(left, right, op).IsIntermediateResult();
}

// As Blink's CSSMathExpressionOperation::CreateArithmeticOperationSimplified().
NodePtr CreateArithmeticOperationSimplified(const NodePtr& left,
                                            const NodePtr& right,
                                            CssMathOperator op) {
  // 'none' of clamp() stands only on its own.
  if (IsNone(*left) || IsNone(*right)) {
    return nullptr;
  }
  if (NodePtr result = MaybeDistributeArithmeticOperation(left, right, op)) {
    return result;
  }
  if (!CanArithmeticOperationBeSimplified(*left, *right, op)) {
    return CreateArithmeticOperation(left, right, op);
  }

  // Simplify numbers.
  if (left->category == CssCalcCategory::kNumber &&
      right->category == CssCalcCategory::kNumber) {
    return CreateLiteral(EvaluateOperator({left->value, right->value}, op),
                         CssUnit::kNumber);
  }

  if (op == CssMathOperator::kAdd || op == CssMathOperator::kSubtract) {
    // Simplify addition and subtraction between same types.
    if (left->category == right->category) {
      if (left->unit == right->unit) {
        return CreateLiteral(EvaluateOperator({left->value, right->value}, op),
                             left->unit);
      }
      const CssUnitCategory unit_category = CssUnitCategoryOf(left->unit);
      if (unit_category != CssUnitCategory::kOther &&
          unit_category == CssUnitCategoryOf(right->unit)) {
        const CssUnit canonical = CanonicalUnitFor(unit_category);
        if (canonical != CssUnit::kUnknown) {
          return CreateLiteral(
              EvaluateOperator(
                  {left->value * ConversionToCanonicalUnits(left->unit),
                   right->value * ConversionToCanonicalUnits(right->unit)},
                  op),
              canonical);
        }
      }
    }
  } else {
    // Simplify multiplying or dividing by a number.
    if (right->category != CssCalcCategory::kNumber &&
        op == CssMathOperator::kDivide) {
      return nullptr;
    }
    const NodePtr& number_side =
        left->category == CssCalcCategory::kNumber ? left : right;
    const NodePtr& other_side = number_side == left ? right : left;
    return CreateLiteral(
        EvaluateOperator({other_side->value, number_side->value}, op),
        other_side->unit);
  }
  return CreateArithmeticOperation(left, right, op);
}

struct NodeWithOperator {
  CssMathOperator op;
  NodePtr node;
};

// As Blink's MaybeNegateFirstNode().
NodePtr MaybeNegateFirstNode(CssMathOperator op, const NodePtr& node) {
  if (IsNumericLiteral(*node) && op == CssMathOperator::kSubtract) {
    return CreateLiteral(-node->value, node->unit);
  }
  return node;
}

// As Blink's MaybeChangeOperatorSignIfNesting().
CssMathOperator MaybeChangeOperatorSignIfNesting(bool is_in_nesting,
                                                 CssMathOperator outer_op,
                                                 CssMathOperator current_op) {
  if (is_in_nesting && outer_op == CssMathOperator::kSubtract &&
      current_op == CssMathOperator::kAdd) {
    return CssMathOperator::kSubtract;
  }
  if (is_in_nesting && outer_op == CssMathOperator::kSubtract &&
      current_op == CssMathOperator::kSubtract) {
    return CssMathOperator::kAdd;
  }
  return current_op;
}

// Calls `process_node` with each operand of the sum or product at `root`,
// flattened, and the operator in front of it.
// As Blink's TraverseNumericChildrenFromNode().
template <typename T>
void TraverseNumericChildrenFromNode(const NodePtr& root,
                                     CssMathOperator op,
                                     T&& process_node) {
  struct Pending {
    NodePtr node;
    CssMathOperator op;
    bool is_in_nesting;
  };
  std::vector<Pending> operation_nodes;
  // Not into 1rem * 1px / 1px and the like, whose parts have no unit to sort
  // them by.
  const auto should_traverse = [](const Node& node, CssMathOperator op) {
    return !node.has_nested_intermediate_result &&
           (op == CssMathOperator::kMultiply ? IsMultiplyOrDivide(node)
                                             : IsAddOrSubtract(node));
  };
  const auto push = [&](const NodePtr& node, CssMathOperator op,
                        bool is_in_nesting) {
    is_in_nesting |= node->is_nested_calc;
    const CssMathOperator back_op =
        MaybeChangeOperatorSignIfNesting(is_in_nesting, op, node->op);
    operation_nodes.push_back({node->operands.back(), back_op, is_in_nesting});
    operation_nodes.push_back({node->operands.front(), op, is_in_nesting});
  };
  if (!should_traverse(*root, op)) {
    process_node(root, op);
    return;
  }
  push(root, op, false);
  while (!operation_nodes.empty()) {
    Pending last = std::move(operation_nodes.back());
    operation_nodes.pop_back();
    if (!should_traverse(*last.node, last.op)) {
      process_node(last.node, last.op);
      continue;
    }
    push(last.node, last.op, last.is_in_nesting);
  }
}

// As Blink's MaybeSimplifySumOrProductNode().
NodePtr MaybeSimplifySumOrProductNode(const NodePtr& root) {
  const bool is_multiply = IsMultiplyOrDivide(*root);
  std::map<CssUnit, double> numeric_children;
  std::vector<NodeWithOperator> all_children;
  TraverseNumericChildrenFromNode(
      root, is_multiply ? CssMathOperator::kMultiply : CssMathOperator::kAdd,
      [&](const NodePtr& node, CssMathOperator op) {
        if (IsNumericLiteral(*node)) {
          const double value =
              op == CssMathOperator::kSubtract ? -node->value : node->value;
          auto it = numeric_children.find(UnitForSimplification(*node));
          if (it != numeric_children.end()) {
            if (op == CssMathOperator::kMultiply) {
              it->second *= value;
            } else {
              it->second += value;
            }
          } else {
            numeric_children.emplace(UnitForSimplification(*node), value);
          }
        }
        all_children.push_back({op, node});
      });

  double multiplicative_factor = 1.0;
  if (is_multiply) {
    auto it = numeric_children.find(CssUnit::kNumber);
    if (it != numeric_children.end()) {
      multiplicative_factor = it->second;
    }
  }

  std::set<CssUnit> used_units;
  NodePtr final_node;
  for (const NodeWithOperator& child : all_children) {
    if (is_multiply && IsNumericLiteral(*child.node) &&
        child.node->category == CssCalcCategory::kNumber) {
      continue;
    }
    CssMathOperator op = child.op;
    NodePtr node = child.node;
    // As Blink's MaybeReplaceNodeWithCombined().
    if (IsNumericLiteral(*node)) {
      auto it = numeric_children.find(UnitForSimplification(*node));
      if (it != numeric_children.end()) {
        double value = it->second;
        if (is_multiply) {
          value *= multiplicative_factor;
          multiplicative_factor = 1.0;
        } else {
          op = std::signbit(value) ? CssMathOperator::kSubtract
                                   : CssMathOperator::kAdd;
          value = std::abs(value);
        }
        node = CreateLiteral(value, UnitForSimplification(*node));
      }
      if (!used_units.insert(UnitForSimplification(*node)).second) {
        continue;
      }
    }
    if (!final_node) {
      final_node = Copy(*MaybeNegateFirstNode(op, node));
      continue;
    }
    final_node = CreateArithmeticOperationSimplified(final_node, node, op);
    if (!final_node) {
      return nullptr;
    }
  }

  if (is_multiply) {
    if (!final_node) {
      final_node = CreateLiteral(multiplicative_factor, CssUnit::kNumber);
    } else if (multiplicative_factor != 1.0) {
      final_node = CreateArithmeticOperationSimplified(
          final_node, CreateLiteral(multiplicative_factor, CssUnit::kNumber),
          CssMathOperator::kMultiply);
      if (!final_node) {
        return nullptr;
      }
    }
  }
  final_node->is_nested_calc = true;
  return final_node;
}

// As Blink's CSSMathExpressionOperation::CreateComparisonFunction().
NodePtr CreateComparisonFunction(Operands operands, CssMathOperator op) {
  if (op == CssMathOperator::kClamp) {
    // As Blink's MaybeSimplifyComparisonFunction().
    const NodePtr& min = operands[0];
    const NodePtr& val = operands[1];
    const NodePtr& max = operands[2];
    if (IsNone(*val)) {
      return nullptr;
    }
    if (IsNone(*min) && IsNone(*max)) {
      return Copy(*val);
    }
    if (IsNone(*min)) {
      return CreateComparisonFunction({Copy(*val), Copy(*max)},
                                      CssMathOperator::kMin);
    }
    if (IsNone(*max)) {
      return CreateComparisonFunction({Copy(*min), Copy(*val)},
                                      CssMathOperator::kMax);
    }
  }

  const CssCalcCategory category = DetermineComparisonCategory(operands);
  if (category == CssCalcCategory::kOther) {
    return nullptr;
  }
  if (CanEagerlySimplify(operands)) {
    return CreateLiteralIfUnitIsKnown(
        EvaluateOperator(KnownValues(operands), op), CanonicalUnitOf(operands));
  }
  if (operands.size() == 1) {
    return Copy(*operands.front());
  }
  return CreateOperation(op, std::move(operands), category);
}

// As Blink's CSSMathExpressionOperation::CreateTrigonometricFunction().
NodePtr CreateTrigonometricFunction(Operands operands, CssMathOperator op) {
  const bool gives_number = TakesAngle(op);
  const CssCalcCategory first = operands.front()->category;
  if (operands.size() == 1) {
    if (first != CssCalcCategory::kNumber &&
        !(gives_number && first == CssCalcCategory::kAngle)) {
      return nullptr;
    }
  } else if (first != operands.back()->category) {
    return nullptr;
  }
  if (!CanEagerlySimplify(operands)) {
    return CreateOperation(
        op, std::move(operands),
        gives_number ? CssCalcCategory::kNumber : CssCalcCategory::kAngle);
  }
  std::vector<double> values = KnownValues(operands);
  if (gives_number && first == CssCalcCategory::kNumber) {
    values[0] = base::RadToDeg(values[0]);
  }
  return CreateLiteral(ApplyOperator(values, op),
                       gives_number ? CssUnit::kNumber : CssUnit::kDegrees);
}

// round(), mod() and rem(), as Blink's
// CSSMathExpressionOperation::CreateSteppedValueFunction().
NodePtr CreateSteppedValueFunction(Operands operands, CssMathOperator op) {
  const CssCalcCategory category = DetermineComparisonCategory(operands);
  if (category == CssCalcCategory::kOther) {
    return nullptr;
  }
  if (!CanEagerlySimplify(operands)) {
    return CreateOperation(op, std::move(operands), category);
  }
  return CreateLiteralIfUnitIsKnown(ApplyOperator(KnownValues(operands), op),
                                    CanonicalUnitOf(operands));
}

// pow(), sqrt(), hypot(), log() and exp(), as Blink's
// CSSMathExpressionOperation::CreateExponentialFunction().
NodePtr CreateExponentialFunction(Operands operands, CssMathOperator op) {
  const CssCalcCategory first = operands.front()->category;
  if (IsCalcSize(*operands.front()) ||
      first == CssCalcCategory::kIntermediate) {
    return nullptr;
  }
  const bool is_known = CanEagerlySimplify(operands);
  CssCalcCategory category = CssCalcCategory::kNumber;
  switch (op) {
    case CssMathOperator::kPow:
      if (DetermineComparisonCategory(operands) != CssCalcCategory::kNumber) {
        return nullptr;
      }
      break;
    case CssMathOperator::kSqrt:
      // Blink lets a length through that is not known yet, such as that of
      // sqrt(1em), and takes the result for a length.
      if (is_known && first != CssCalcCategory::kNumber) {
        return nullptr;
      }
      category = first;
      break;
    case CssMathOperator::kHypot:
      category = DetermineComparisonCategory(operands);
      if (category == CssCalcCategory::kOther) {
        return nullptr;
      }
      break;
    case CssMathOperator::kLog:
      if (first != CssCalcCategory::kNumber ||
          operands.back()->category != CssCalcCategory::kNumber) {
        return nullptr;
      }
      break;
    case CssMathOperator::kExp:
      // Here too, only a value that is known has its type looked at.
      if (is_known && first != CssCalcCategory::kNumber) {
        return nullptr;
      }
      break;
    default:
      NOTREACHED();
  }
  if (!is_known) {
    return CreateOperation(op, std::move(operands), category);
  }
  return CreateLiteralIfUnitIsKnown(ApplyOperator(KnownValues(operands), op),
                                    op == CssMathOperator::kHypot
                                        ? CanonicalUnitOf(operands)
                                        : CssUnit::kNumber);
}

// abs() and sign(), as Blink's
// CSSMathExpressionOperation::CreateSignRelatedFunction().
NodePtr CreateSignRelatedFunction(Operands operands, CssMathOperator op) {
  const Node& operand = *operands.front();
  const bool is_abs = op == CssMathOperator::kAbs;
  // The type and not the category, which a quotient's is that of no value for
  // even where it is a length's, so sign(1 / (2 / 1px)) parses. Blink also
  // makes an abs() of one, which has no type then: alone it is no value, and
  // here it is none in a sum either (docs/runtime.md, Known Gaps).
  if (IsCalcSize(operand) || TypeOf(operand).IsIntermediateResult() ||
      (is_abs && operand.category == CssCalcCategory::kIntermediate)) {
    return nullptr;
  }
  if (CanEagerlySimplify(operand)) {
    // As in Blink, which writes abs(random(fixed 0.5, 1, 4)) as calc(2), for
    // it stays an integer.
    return CreateLiteralIfUnitIsKnown(
        ApplyOperator(KnownValues(operands), op),
        is_abs ? ResolvedUnit(operand) : CssUnit::kNumber);
  }
  const CssCalcCategory category =
      is_abs ? operand.category : CssCalcCategory::kNumber;
  return CreateOperation(op, std::move(operands), category);
}

// As Blink's CSSMathExpressionOperation::CreateCalcSizeOperation() and
// DetermineCalcSizeCategory().
NodePtr CreateCalcSizeOperation(NodePtr basis, NodePtr calculation) {
  const auto is_length = [](const Node& node) {
    return node.category == CssCalcCategory::kLength ||
           node.category == CssCalcCategory::kPercent ||
           node.category == CssCalcCategory::kLengthFunction;
  };
  if (!(is_length(*basis) || IsCalcSize(*basis)) || !is_length(*calculation) ||
      IsCalcSize(*calculation)) {
    return nullptr;
  }
  return CreateOperation(CssMathOperator::kCalcSize,
                         {std::move(basis), std::move(calculation)},
                         CssCalcCategory::kLengthFunction);
}

// progress(), with Blink's CheckProgressFunctionTypes() and
// CanEagerlySimplifyProgressArgs().
NodePtr CreateProgressFunction(Operands operands) {
  const CssCalcCategory category = operands[0]->category;
  if (IsCalcSize(*operands[0]) || category == CssCalcCategory::kIntermediate ||
      category != operands[1]->category || category != operands[2]->category) {
    return nullptr;
  }
  if (std::ranges::all_of(operands, [](const NodePtr& operand) {
        return IsNumericLiteral(*operand);
      })) {
    std::vector<double> values;
    if (std::ranges::all_of(operands, [](const NodePtr& operand) {
          return ValueInCanonicalUnit(*operand, nullptr).has_value();
        })) {
      values = KnownValues(operands);
    } else if (operands[0]->unit == operands[1]->unit &&
               operands[0]->unit == operands[2]->unit) {
      // The unit does not count, as in progress(1em, 0em, 2em).
      for (const NodePtr& operand : operands) {
        values.push_back(operand->value);
      }
    }
    if (!values.empty()) {
      double progress = (values[0] - values[1]) / (values[2] - values[1]);
      if (!std::isnan(progress)) {
        progress = std::clamp(progress, 0.0, 1.0);
      }
      return CreateLiteral(progress, CssUnit::kNumber);
    }
  }
  return CreateOperation(CssMathOperator::kProgress, std::move(operands),
                         CssCalcCategory::kNumber);
}

// As Blink's CSSMathExpressionRandomFunction::Create().
NodePtr CreateRandomFunction(scoped_refptr<const CssRandomKey> key,
                             Operands operands,
                             bool percentages_depend_on_used_value) {
  const CssCalcCategory category = DetermineComparisonCategory(operands);
  if (category == CssCalcCategory::kOther) {
    return nullptr;
  }
  auto node = std::make_shared<Node>();
  node->kind = Node::Kind::kRandom;
  node->category = category;
  node->operands = std::move(operands);
  node->random_key = std::move(key);
  node->is_unresolvable_percentage =
      category == CssCalcCategory::kPercent && percentages_depend_on_used_value;
  return node;
}

std::optional<CssMathOperator> ArithmeticOperatorOf(const CssToken& token) {
  if (token.type != CssTokenType::kDelimiter) {
    return std::nullopt;
  }
  switch (token.delimiter) {
    case '+':
      return CssMathOperator::kAdd;
    case '-':
      return CssMathOperator::kSubtract;
    case '*':
      return CssMathOperator::kMultiply;
    case '/':
      return CssMathOperator::kDivide;
    default:
      return std::nullopt;
  }
}

// The operator of a function whose arguments are all expressions, with how many
// it takes.
struct FunctionSyntax {
  CssMathOperator op;
  size_t min_arguments;
  size_t max_arguments;
};

std::optional<FunctionSyntax> FunctionSyntaxOf(CssValueId function_id) {
  constexpr size_t kAny = std::numeric_limits<size_t>::max();
  switch (function_id) {
    case CssValueId::kMin:
      return FunctionSyntax(CssMathOperator::kMin, 1, kAny);
    case CssValueId::kMax:
      return FunctionSyntax(CssMathOperator::kMax, 1, kAny);
    case CssValueId::kClamp:
      return FunctionSyntax(CssMathOperator::kClamp, 3, 3);
    case CssValueId::kMod:
      return FunctionSyntax(CssMathOperator::kMod, 2, 2);
    case CssValueId::kRem:
      return FunctionSyntax(CssMathOperator::kRem, 2, 2);
    case CssValueId::kHypot:
      return FunctionSyntax(CssMathOperator::kHypot, 1, kMaxExpressionDepth);
    case CssValueId::kAbs:
      return FunctionSyntax(CssMathOperator::kAbs, 1, 1);
    case CssValueId::kSign:
      return FunctionSyntax(CssMathOperator::kSign, 1, 1);
    case CssValueId::kLog:
      return FunctionSyntax(CssMathOperator::kLog, 1, 2);
    case CssValueId::kExp:
      return FunctionSyntax(CssMathOperator::kExp, 1, 1);
    case CssValueId::kSqrt:
      return FunctionSyntax(CssMathOperator::kSqrt, 1, 1);
    case CssValueId::kPow:
      return FunctionSyntax(CssMathOperator::kPow, 2, 2);
    case CssValueId::kSin:
      return FunctionSyntax(CssMathOperator::kSin, 1, 1);
    case CssValueId::kCos:
      return FunctionSyntax(CssMathOperator::kCos, 1, 1);
    case CssValueId::kTan:
      return FunctionSyntax(CssMathOperator::kTan, 1, 1);
    case CssValueId::kAsin:
      return FunctionSyntax(CssMathOperator::kAsin, 1, 1);
    case CssValueId::kAcos:
      return FunctionSyntax(CssMathOperator::kAcos, 1, 1);
    case CssValueId::kAtan:
      return FunctionSyntax(CssMathOperator::kAtan, 1, 1);
    case CssValueId::kAtan2:
      return FunctionSyntax(CssMathOperator::kAtan2, 2, 2);
    default:
      return std::nullopt;
  }
}

// Blink's CSSMathExpressionNodeParser.
class Parser {
  STACK_ALLOCATED();

 public:
  struct State {
    int depth = 0;
    bool allow_size_keyword = false;
    bool allow_clamp_none = false;
  };

  Parser(const CssParserContext& context,
         CssParserLocalContext& local_context,
         const CssMathOptions& options)
      : context_(context), local_context_(local_context), options_(options) {}

  // `function_id` is the function that the stream is inside.
  NodePtr ParseMathFunction(CssValueId function_id,
                            CssTokenStream& stream,
                            State state) {
    state.allow_clamp_none = false;
    switch (function_id) {
      case CssValueId::kCalc:
      case CssValueId::kWebkitCalc: {
        Operands nodes = ParseArguments(stream, state, 1, 1);
        if (nodes.empty() || IsCalcSize(*nodes.front())) {
          return nullptr;
        }
        return nodes.front();
      }
      case CssValueId::kAnchor:
        return ParseAnchorQuery(CssAnchorQuery::Type::kAnchor, stream);
      case CssValueId::kAnchorSize:
        return ParseAnchorQuery(CssAnchorQuery::Type::kAnchorSize, stream);
      case CssValueId::kProgress: {
        if (!context_.features().IsEnabled(
                bindings::RuntimeFeature::kCSSProgressNotation)) {
          return nullptr;
        }
        Operands nodes = ParseArguments(stream, state, 3, 3);
        return nodes.empty() ? nullptr
                             : CreateProgressFunction(std::move(nodes));
      }
      case CssValueId::kCalcSize:
        return ParseCalcSize(stream, state);
      case CssValueId::kSiblingCount:
      case CssValueId::kSiblingIndex:
        return ParseSiblingFunction(function_id, stream);
      case CssValueId::kRound:
        return ParseRound(stream, state);
      case CssValueId::kRandom:
        return ParseRandom(stream, state);
      case CssValueId::kClamp:
        state.allow_clamp_none = true;
        break;
      default:
        break;
    }
    const std::optional<FunctionSyntax> syntax = FunctionSyntaxOf(function_id);
    if (!syntax) {
      return nullptr;
    }
    Operands nodes = ParseArguments(stream, state, syntax->min_arguments,
                                    syntax->max_arguments);
    if (nodes.empty()) {
      return nullptr;
    }
    switch (syntax->op) {
      case CssMathOperator::kMin:
      case CssMathOperator::kMax:
      case CssMathOperator::kClamp:
        return CreateComparisonFunction(std::move(nodes), syntax->op);
      case CssMathOperator::kMod:
      case CssMathOperator::kRem:
        return CreateSteppedValueFunction(std::move(nodes), syntax->op);
      case CssMathOperator::kAbs:
      case CssMathOperator::kSign:
        return CreateSignRelatedFunction(std::move(nodes), syntax->op);
      case CssMathOperator::kHypot:
      case CssMathOperator::kLog:
      case CssMathOperator::kExp:
      case CssMathOperator::kSqrt:
      case CssMathOperator::kPow:
        return CreateExponentialFunction(std::move(nodes), syntax->op);
      default:
        return CreateTrigonometricFunction(std::move(nodes), syntax->op);
    }
  }

 private:
  // The comma-separated expressions up to the function's end, or none if they
  // are too few, too many or invalid.
  Operands ParseArguments(CssTokenStream& stream,
                          State state,
                          size_t min_count,
                          size_t max_count) {
    Operands nodes;
    while (!stream.AtEnd() && nodes.size() < max_count) {
      if (!nodes.empty() &&
          !css_parsing_utils::ConsumeCommaIncludingWhitespace(stream)) {
        return {};
      }
      stream.ConsumeWhitespace();
      NodePtr node = ParseValueExpression(stream, state);
      if (!node) {
        return {};
      }
      nodes.push_back(std::move(node));
    }
    if (!stream.AtEnd() || nodes.size() < min_count) {
      return {};
    }
    return nodes;
  }

  NodePtr ParseAnchorQuery(CssAnchorQuery::Type type, CssTokenStream& stream) {
    const bool is_anchor = type == CssAnchorQuery::Type::kAnchor;
    if (options_.anchor_queries == CssAnchorQueryTypes::kNone ||
        (is_anchor && options_.anchor_queries != CssAnchorQueryTypes::kAll)) {
      return nullptr;
    }
    // Without a specifier, the query is for the default anchor. It can come
    // before the side or size or after it.
    scoped_refptr<const CssValue> anchor_specifier =
        css_parsing_utils::ConsumeDashedIdent(stream, context_, local_context_);
    stream.ConsumeWhitespace();
    scoped_refptr<const CssValue> value;
    if (is_anchor) {
      value = css_parsing_utils::ConsumeIdent<
          CssValueId::kInside, CssValueId::kOutside, CssValueId::kTop,
          CssValueId::kLeft, CssValueId::kRight, CssValueId::kBottom,
          CssValueId::kStart, CssValueId::kEnd, CssValueId::kSelfStart,
          CssValueId::kSelfEnd, CssValueId::kCenter>(stream);
      if (!value) {
        value = css_parsing_utils::ConsumePercent(
            stream, context_, local_context_, CssValueRange::kAll);
      }
      if (!value) {
        return nullptr;
      }
    } else {
      value = css_parsing_utils::ConsumeIdent<
          CssValueId::kWidth, CssValueId::kHeight, CssValueId::kBlock,
          CssValueId::kInline, CssValueId::kSelfBlock, CssValueId::kSelfInline>(
          stream);
    }
    stream.ConsumeWhitespace();
    if (!anchor_specifier) {
      anchor_specifier = css_parsing_utils::ConsumeDashedIdent(stream, context_,
                                                               local_context_);
    }

    const bool expect_comma = anchor_specifier || value;
    scoped_refptr<const CssPrimitiveValue> fallback;
    if (!expect_comma ||
        css_parsing_utils::ConsumeCommaIncludingWhitespace(stream)) {
      fallback = css_parsing_utils::ConsumeLengthOrPercent(
          stream, context_, local_context_, CssValueRange::kAll,
          css_parsing_utils::UnitlessQuirk::kForbid, options_.anchor_queries);
      if (expect_comma && !fallback) {
        return nullptr;
      }
    }
    stream.ConsumeWhitespace();
    if (!stream.AtEnd()) {
      return nullptr;
    }
    auto query = base::MakeRefCounted<CssAnchorQuery>(
        type, std::move(anchor_specifier), std::move(value),
        std::move(fallback));
    auto node = std::make_shared<Node>();
    node->kind = Node::Kind::kAnchorQuery;
    node->category = query->Category();
    node->anchor_query = std::move(query);
    return node;
  }

  // Whether `id` can be what calc-size() starts from.
  bool IsCalcSizeBasis(CssValueId id) const {
    const bool allows_content =
        options_.calc_size == CssCalcSizeKeywords::kWithAutoAndContent;
    switch (id) {
      case CssValueId::kAny:
        return true;
      case CssValueId::kAuto:
        return allows_content ||
               options_.calc_size == CssCalcSizeKeywords::kWithAuto;
      case CssValueId::kContent:
        return allows_content;
      case CssValueId::kMinContent:
      case CssValueId::kMaxContent:
      case CssValueId::kFitContent:
      case CssValueId::kStretch:
        return true;
      default:
        // flex-basis, which takes `content`, does not take the prefixed ones.
        return !allows_content && css_parsing_utils::IsWidthOrHeightKeyword(id);
    }
  }

  NodePtr ParseCalcSize(CssTokenStream& stream, State state) {
    if (options_.calc_size == CssCalcSizeKeywords::kNoCalcSize) {
      return nullptr;
    }
    stream.ConsumeWhitespace();
    const CssValueId id = stream.Peek().Id();
    NodePtr basis;
    if (IsCalcSizeBasis(id)) {
      stream.ConsumeIncludingWhitespace();
      basis = CreateKeyword(id, Node::KeywordContext::kCalcSize);
    } else {
      basis = ParseValueExpression(stream, state);
    }
    if (!basis || !css_parsing_utils::ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
    state.allow_size_keyword = id != CssValueId::kAny;
    NodePtr calculation = ParseValueExpression(stream, state);
    if (!calculation) {
      return nullptr;
    }
    return CreateCalcSizeOperation(std::move(basis), std::move(calculation));
  }

  NodePtr ParseSiblingFunction(CssValueId function_id, CssTokenStream& stream) {
    if (!context_.InElementContext() || !stream.AtEnd()) {
      return nullptr;
    }
    auto node = std::make_shared<Node>();
    node->kind = Node::Kind::kSiblingFunction;
    node->keyword = function_id;
    return node;
  }

  NodePtr ParseRound(CssTokenStream& stream, State state) {
    CssMathOperator op = CssMathOperator::kRoundNearest;
    bool has_strategy = true;
    switch (stream.Peek().Id()) {
      case CssValueId::kNearest:
        break;
      case CssValueId::kUp:
        op = CssMathOperator::kRoundUp;
        break;
      case CssValueId::kDown:
        op = CssMathOperator::kRoundDown;
        break;
      case CssValueId::kToZero:
        op = CssMathOperator::kRoundToZero;
        break;
      default:
        has_strategy = false;
        break;
    }
    if (has_strategy) {
      stream.ConsumeIncludingWhitespace();
      if (!css_parsing_utils::ConsumeCommaIncludingWhitespace(stream)) {
        return nullptr;
      }
    }
    Operands nodes = ParseArguments(stream, state, 1, 2);
    if (nodes.empty()) {
      return nullptr;
    }
    if (nodes.size() == 1) {
      // Only a number has a step to go by, which is 1.
      if (nodes.front()->category != CssCalcCategory::kNumber) {
        return nullptr;
      }
      nodes.push_back(CreateLiteral(1, CssUnit::kNumber));
    }
    return CreateSteppedValueFunction(std::move(nodes), op);
  }

  NodePtr ParseRandom(CssTokenStream& stream, State state) {
    if (!context_.features().IsEnabled(
            bindings::RuntimeFeature::kCSSRandomFunction)) {
      return nullptr;
    }
    scoped_refptr<const CssRandomKey> key =
        CssRandomKey::Consume(stream, context_, local_context_);
    if (!key) {
      key = CssRandomKey::Auto(local_context_);
    } else if (!css_parsing_utils::ConsumeCommaIncludingWhitespace(stream)) {
      return nullptr;
    }
    Operands nodes = ParseArguments(stream, state, 2, 3);
    if (nodes.empty() || !context_.InElementContext()) {
      return nullptr;
    }
    local_context_.IncrementRandomValueCount();
    return CreateRandomFunction(std::move(key), std::move(nodes),
                                local_context_.PercentagesDependOnUsedValue());
  }

  NodePtr ParseValue(CssTokenStream& stream,
                     State state,
                     bool& whitespace_after_token) {
    const CssToken token = stream.Consume();
    whitespace_after_token = stream.Peek().type == CssTokenType::kWhitespace;
    stream.ConsumeWhitespace();
    const CssValueId id = token.Id();
    switch (id) {
      case CssValueId::kInfinity:
        return CreateLiteral(std::numeric_limits<double>::infinity(),
                             CssUnit::kNumber);
      case CssValueId::kNegativeInfinity:
        return CreateLiteral(-std::numeric_limits<double>::infinity(),
                             CssUnit::kNumber);
      case CssValueId::kNan:
        return CreateLiteral(std::numeric_limits<double>::quiet_NaN(),
                             CssUnit::kNumber);
      case CssValueId::kPi:
        return CreateLiteral(std::numbers::pi, CssUnit::kNumber);
      case CssValueId::kE:
        return CreateLiteral(std::numbers::e, CssUnit::kNumber);
      case CssValueId::kSize:
        if (state.allow_size_keyword) {
          return CreateKeyword(id, Node::KeywordContext::kCalcSize);
        }
        break;
      case CssValueId::kNone:
        if (state.allow_clamp_none) {
          return CreateKeyword(id, Node::KeywordContext::kClamp);
        }
        break;
      default:
        break;
    }
    if (token.type != CssTokenType::kNumber &&
        token.type != CssTokenType::kDimension &&
        !(token.type == CssTokenType::kPercentage && options_.allow_percent)) {
      // A channel of a relative color, such as the r of
      // color(from red srgb calc(r * 2) 0 0).
      if (options_.color_channels) {
        if (const auto it = options_.color_channels->find(id);
            it != options_.color_channels->end()) {
          return it->second
                     ? CreateLiteral(*it->second, CssUnit::kNumber)
                     : CreateKeyword(id, Node::KeywordContext::kColorChannel);
        }
      }
      return nullptr;
    }
    if (CssCalcCategoryOf(token.unit) == CssCalcCategory::kOther) {
      return nullptr;
    }
    return CreateLiteral(token.numeric_value, token.unit);
  }

  NodePtr ParseValueTerm(CssTokenStream& stream,
                         State state,
                         bool& whitespace_after_token) {
    if (stream.AtEnd()) {
      return nullptr;
    }
    const CssToken& next = stream.Peek();
    if (next.type == CssTokenType::kLeftParenthesis ||
        next.type == CssTokenType::kFunction) {
      // The guard moves the stream on, and with it what `next` refers to.
      const bool is_function = next.type == CssTokenType::kFunction;
      const CssValueId function_id = next.FunctionId();
      NodePtr result;
      {
        CssTokenStream::BlockGuard guard(stream);
        stream.ConsumeWhitespace();
        if (is_function && function_id != CssValueId::kCalc) {
          result = ParseMathFunction(function_id, stream, state);
        } else {
          result = ParseValueExpression(stream, state);
          // clamp() takes none by itself, not in parentheses.
          if (!result || !stream.AtEnd() || IsNone(*result)) {
            return nullptr;
          }
          result->is_nested_calc = true;
        }
      }
      whitespace_after_token = stream.Peek().type == CssTokenType::kWhitespace;
      stream.ConsumeWhitespace();
      return result;
    }
    if (next.block_type != CssBlockType::kNotBlock) {
      return nullptr;
    }
    return ParseValue(stream, state, whitespace_after_token);
  }

  NodePtr ParseValueMultiplicativeExpression(CssTokenStream& stream,
                                             State state,
                                             bool& whitespace_after_last) {
    if (stream.AtEnd()) {
      return nullptr;
    }
    NodePtr result = ParseValueTerm(stream, state, whitespace_after_last);
    if (!result) {
      return nullptr;
    }
    int result_depth = state.depth + 1;
    while (!stream.AtEnd()) {
      const std::optional<CssMathOperator> op =
          ArithmeticOperatorOf(stream.Peek());
      if (op != CssMathOperator::kMultiply && op != CssMathOperator::kDivide) {
        break;
      }
      stream.ConsumeIncludingWhitespace();
      NodePtr rhs = ParseValueTerm(stream, state, whitespace_after_last);
      if (!rhs) {
        return nullptr;
      }
      result = CreateArithmeticOperationSimplified(result, rhs, *op);
      if (!result) {
        return nullptr;
      }
      if (IsOperation(*result)) {
        if (++result_depth > kMaxExpressionDepth) {
          return nullptr;
        }
      } else {
        result_depth = state.depth + 1;
      }
    }
    if (IsMultiplyOrDivide(*result) &&
        !result->has_nested_intermediate_result) {
      result = MaybeSimplifySumOrProductNode(result);
    }
    return result;
  }

  NodePtr ParseAdditiveValueExpression(CssTokenStream& stream, State state) {
    if (stream.AtEnd()) {
      return nullptr;
    }
    bool whitespace_after_expr = false;
    NodePtr result = ParseValueMultiplicativeExpression(stream, state,
                                                        whitespace_after_expr);
    if (!result) {
      return nullptr;
    }
    int result_depth = state.depth + 1;
    while (!stream.AtEnd()) {
      const std::optional<CssMathOperator> op =
          ArithmeticOperatorOf(stream.Peek());
      if (op != CssMathOperator::kAdd && op != CssMathOperator::kSubtract) {
        break;
      }
      if (!whitespace_after_expr) {
        // calc(1px+ 2px) is invalid.
        return nullptr;
      }
      stream.Consume();
      if (stream.Peek().type != CssTokenType::kWhitespace) {
        // calc(1px +2px) is invalid.
        return nullptr;
      }
      stream.ConsumeIncludingWhitespace();
      NodePtr rhs = ParseValueMultiplicativeExpression(stream, state,
                                                       whitespace_after_expr);
      if (!rhs) {
        return nullptr;
      }
      result = CreateArithmeticOperationSimplified(result, rhs, *op);
      if (!result) {
        return nullptr;
      }
      if (IsOperation(*result)) {
        if (++result_depth > kMaxExpressionDepth) {
          return nullptr;
        }
      } else {
        result_depth = state.depth + 1;
      }
    }
    if (IsAddOrSubtract(*result) && !result->has_nested_intermediate_result) {
      result = MaybeSimplifySumOrProductNode(result);
    }
    return result;
  }

  NodePtr ParseValueExpression(CssTokenStream& stream, State state) {
    if (++state.depth > kMaxExpressionDepth) {
      return nullptr;
    }
    return ParseAdditiveValueExpression(stream, state);
  }

  const CssParserContext& context_;
  CssParserLocalContext& local_context_;
  const CssMathOptions& options_;
};

std::u16string NodeCssText(const Node& node);

// As Blink's CollectSumOrProductInOrder().
std::vector<NodeWithOperator> CollectSumOrProductInOrder(const NodePtr& root) {
  std::map<CssUnit, std::vector<NodeWithOperator>> numeric_children;
  std::vector<NodeWithOperator> complex_children;
  TraverseNumericChildrenFromNode(
      root,
      IsAddOrSubtract(*root) ? CssMathOperator::kAdd
                             : CssMathOperator::kMultiply,
      [&](const NodePtr& node, CssMathOperator op) {
        if (IsNumericLiteral(*node)) {
          numeric_children[UnitForSimplification(*node)].push_back({op, node});
          return;
        }
        complex_children.push_back({op, node});
      });
  std::vector<NodeWithOperator> ret;
  const auto take = [&](CssUnit unit) {
    auto it = numeric_children.find(unit);
    if (it != numeric_children.end()) {
      ret.insert(ret.end(), it->second.begin(), it->second.end());
      numeric_children.erase(it);
    }
  };
  take(CssUnit::kNumber);
  take(CssUnit::kPercentage);
  std::vector<CssUnit> keys;
  for (const auto& [unit, nodes] : numeric_children) {
    keys.push_back(unit);
  }
  std::sort(keys.begin(), keys.end(), [](CssUnit a, CssUnit b) {
    return CssUnitName(a) < CssUnitName(b);
  });
  for (CssUnit unit : keys) {
    take(unit);
  }
  ret.insert(ret.end(), complex_children.begin(), complex_children.end());
  return ret;
}

std::u16string_view OperatorName(CssMathOperator op) {
  switch (op) {
    case CssMathOperator::kAdd:
      return u"+";
    case CssMathOperator::kSubtract:
      return u"-";
    case CssMathOperator::kMultiply:
      return u"*";
    case CssMathOperator::kDivide:
      return u"/";
    case CssMathOperator::kMin:
      return u"min";
    case CssMathOperator::kMax:
      return u"max";
    case CssMathOperator::kClamp:
      return u"clamp";
    case CssMathOperator::kRoundNearest:
    case CssMathOperator::kRoundUp:
    case CssMathOperator::kRoundDown:
    case CssMathOperator::kRoundToZero:
      return u"round";
    case CssMathOperator::kMod:
      return u"mod";
    case CssMathOperator::kRem:
      return u"rem";
    case CssMathOperator::kHypot:
      return u"hypot";
    case CssMathOperator::kAbs:
      return u"abs";
    case CssMathOperator::kSign:
      return u"sign";
    case CssMathOperator::kLog:
      return u"log";
    case CssMathOperator::kExp:
      return u"exp";
    case CssMathOperator::kSqrt:
      return u"sqrt";
    case CssMathOperator::kProgress:
      return u"progress";
    case CssMathOperator::kCalcSize:
      return u"calc-size";
    case CssMathOperator::kPow:
      return u"pow";
    case CssMathOperator::kSin:
      return u"sin";
    case CssMathOperator::kCos:
      return u"cos";
    case CssMathOperator::kTan:
      return u"tan";
    case CssMathOperator::kAsin:
      return u"asin";
    case CssMathOperator::kAcos:
      return u"acos";
    case CssMathOperator::kAtan:
      return u"atan";
    case CssMathOperator::kAtan2:
      return u"atan2";
    case CssMathOperator::kInvert:
      NOTREACHED();
  }
}

// Whether round() needs its step written, which is 1 for a number without.
bool HasRoundingStep(const Operands& operands) {
  return operands[0]->category != CssCalcCategory::kNumber ||
         !IsNumericLiteral(*operands[1]) ||
         operands[1]->category != CssCalcCategory::kNumber ||
         operands[1]->value != 1;
}

// "If a result of this serialization starts with a "(" (open parenthesis)
// and ends with a ")" (close parenthesis), remove those characters from the
// result."
void SerializeTopLevelNode(const Node& node, std::u16string& result) {
  const std::u16string text = NodeCssText(node);
  if (text.starts_with(u'(')) {
    result.append(text, 1, text.size() - 2);
  } else {
    result += text;
  }
}

// As Blink's CSSMathExpressionOperation::CustomCSSText().
std::u16string NodeCssText(const Node& node) {
  switch (node.kind) {
    case Node::Kind::kLiteral:
      return NumericLiteralCssText(node.value, node.unit);
    case Node::Kind::kKeyword:
      return base::ASCIIToUTF16(CssValueName(node.keyword));
    case Node::Kind::kAnchorQuery:
      return node.anchor_query->CssText();
    case Node::Kind::kSiblingFunction:
      return node.keyword == CssValueId::kSiblingIndex ? u"sibling-index()"
                                                       : u"sibling-count()";
    case Node::Kind::kRandom: {
      // Its operands keep their parentheses, as Blink has it.
      std::u16string result = u"random(" + node.random_key->CssText();
      for (const NodePtr& operand : node.operands) {
        result += u", ";
        result += NodeCssText(*operand);
      }
      result += u')';
      return result;
    }
    case Node::Kind::kOperation:
      break;
  }
  switch (node.op) {
    case CssMathOperator::kAdd:
    case CssMathOperator::kSubtract:
    case CssMathOperator::kMultiply: {
      std::vector<NodeWithOperator> terms =
          CollectSumOrProductInOrder(std::make_shared<Node>(node));
      if (terms.size() == 1) {
        terms = {{CssMathOperator::kMultiply, node.operands.front()},
                 {node.op, node.operands.back()}};
      }
      std::u16string result = u"(";
      result += NodeCssText(*MaybeNegateFirstNode(terms[0].op, terms[0].node));
      for (size_t i = 1; i < terms.size(); ++i) {
        CssMathOperator op = terms[i].op;
        NodePtr term = terms[i].node;
        if (op == CssMathOperator::kMultiply && IsInvert(*term)) {
          result += u" / ";
          result += NodeCssText(*term->operands.front());
          continue;
        }
        if (IsNumericLiteral(*term) &&
            (op == CssMathOperator::kAdd || op == CssMathOperator::kSubtract) &&
            term->value < 0.0) {
          op = op == CssMathOperator::kAdd ? CssMathOperator::kSubtract
                                           : CssMathOperator::kAdd;
          term = CreateLiteral(-term->value, term->unit);
        }
        result += u' ';
        result += OperatorName(op);
        result += u' ';
        result += NodeCssText(*term);
      }
      result += u')';
      return result;
    }
    case CssMathOperator::kInvert:
      return u"(1 / " + NodeCssText(*node.operands.front()) + u")";
    case CssMathOperator::kDivide:
      NOTREACHED();
    default:
      break;
  }
  std::u16string result(OperatorName(node.op));
  result += u'(';
  size_t operand_count = node.operands.size();
  switch (node.op) {
    case CssMathOperator::kRoundUp:
      result += u"up, ";
      break;
    case CssMathOperator::kRoundDown:
      result += u"down, ";
      break;
    case CssMathOperator::kRoundToZero:
      result += u"to-zero, ";
      break;
    default:
      break;
  }
  if (OperatorName(node.op) == u"round" && !HasRoundingStep(node.operands)) {
    operand_count = 1;
  }
  SerializeTopLevelNode(*node.operands.front(), result);
  for (size_t i = 1; i < operand_count; ++i) {
    result += u", ";
    SerializeTopLevelNode(*node.operands[i], result);
  }
  result += u')';
  return result;
}

// Whether the node gives the same value for each element, as Blink's
// IsComputationallyIndependent().
bool IsComputationallyIndependentNode(const Node& node) {
  switch (node.kind) {
    case Node::Kind::kLiteral:
      return IsComputationallyIndependentUnit(node.unit);
    case Node::Kind::kKeyword:
      return true;
    case Node::Kind::kAnchorQuery:
    case Node::Kind::kSiblingFunction:
      return false;
    case Node::Kind::kRandom:
      if (!node.random_key->fixed()) {
        return false;
      }
      break;
    case Node::Kind::kOperation:
      break;
  }
  return std::ranges::all_of(node.operands, [](const NodePtr& operand) {
    return IsComputationallyIndependentNode(*operand);
  });
}

bool AnyNode(const Node& node, bool (*predicate)(const Node&)) {
  return predicate(node) ||
         std::ranges::any_of(node.operands, [&](const NodePtr& operand) {
           return AnyNode(*operand, predicate);
         });
}

}  // namespace

NodePtr CreateMathLiteral(double value, CssUnit unit) {
  return CreateLiteral(value, unit);
}

NodePtr CreateMathKeyword(CssValueId keyword, Node::KeywordContext context) {
  return CreateKeyword(keyword, context);
}

NodePtr CreateMathOperation(CssMathOperator op, Operands operands) {
  switch (op) {
    case CssMathOperator::kAdd:
    case CssMathOperator::kSubtract:
    case CssMathOperator::kMultiply:
    case CssMathOperator::kDivide:
      DCHECK_EQ(operands.size(), 2u);
      return CreateArithmeticOperation(operands[0], operands[1], op);
    case CssMathOperator::kInvert:
      DCHECK_EQ(operands.size(), 1u);
      return CreateInvertFunction(operands[0]);
    case CssMathOperator::kMin:
    case CssMathOperator::kMax:
    case CssMathOperator::kClamp:
      return CreateComparisonFunction(std::move(operands), op);
    case CssMathOperator::kRoundNearest:
    case CssMathOperator::kRoundUp:
    case CssMathOperator::kRoundDown:
    case CssMathOperator::kRoundToZero:
    case CssMathOperator::kMod:
    case CssMathOperator::kRem:
      return CreateSteppedValueFunction(std::move(operands), op);
    case CssMathOperator::kHypot:
    case CssMathOperator::kLog:
    case CssMathOperator::kExp:
    case CssMathOperator::kSqrt:
    case CssMathOperator::kPow:
      return CreateExponentialFunction(std::move(operands), op);
    case CssMathOperator::kAbs:
    case CssMathOperator::kSign:
      return CreateSignRelatedFunction(std::move(operands), op);
    case CssMathOperator::kProgress:
      // As in Blink, with no look at the operands' types and values.
      DCHECK_EQ(operands.size(), 3u);
      return CreateOperation(op, std::move(operands), CssCalcCategory::kNumber);
    case CssMathOperator::kCalcSize:
      DCHECK_EQ(operands.size(), 2u);
      return CreateCalcSizeOperation(std::move(operands[0]),
                                     std::move(operands[1]));
    case CssMathOperator::kSin:
    case CssMathOperator::kCos:
    case CssMathOperator::kTan:
    case CssMathOperator::kAsin:
    case CssMathOperator::kAcos:
    case CssMathOperator::kAtan:
    case CssMathOperator::kAtan2:
      return CreateTrigonometricFunction(std::move(operands), op);
  }
}

NodePtr CreateMathRandom(double base_value, Operands operands) {
  return CreateRandomFunction(
      base::MakeRefCounted<CssRandomKey>(
          CssNumericLiteralValue::Create(base_value, CssUnit::kNumber)),
      std::move(operands), /*percentages_depend_on_used_value=*/false);
}

std::optional<double> ComputeValueInCanonicalUnit(
    const CssMathNode& node,
    const CssLengthResolver& resolver) {
  return ValueInCanonicalUnit(node, &resolver);
}

CssMathNode::CssMathNode() = default;
CssMathNode::CssMathNode(const CssMathNode&) = default;
CssMathNode& CssMathNode::operator=(const CssMathNode&) = default;
CssMathNode::~CssMathNode() {
  // Blink's nodes are on the garbage-collected heap. Here each owns its
  // operands, and a tree as deep as a page can make, such as that of sums
  // nested in a loop, would release each node inside the release of the one
  // above it. The operands that nothing else holds go one at a time instead.
  std::vector<std::shared_ptr<CssMathNode>> released = std::move(operands);
  while (!released.empty()) {
    std::shared_ptr<CssMathNode> node = std::move(released.back());
    released.pop_back();
    if (node && node.use_count() == 1) {
      for (std::shared_ptr<CssMathNode>& operand : node->operands) {
        released.push_back(std::move(operand));
      }
      node->operands.clear();
    }
  }
}

NodePtr CreateSimplifiedMathOperation(CssMathOperator op,
                                      const NodePtr& left,
                                      const NodePtr& right) {
  return CreateArithmeticOperationSimplified(left, right, op);
}

namespace {

bool IsSumOrProduct(const Node& node) {
  return IsAddOrSubtract(node) || IsMultiplyOrDivide(node);
}

// As Blink's MaybeSimplifyIfSumOrProductNode().
NodePtr MaybeSimplifyIfSumOrProduct(const NodePtr& node) {
  return node && IsSumOrProduct(*node) && !node->has_nested_intermediate_result
             ? MaybeSimplifySumOrProductNode(node)
             : node;
}

bool IsCalcSizeKeyword(const Node& node, CssValueId keyword) {
  return node.kind == Node::Kind::kKeyword &&
         node.keyword_context == Node::KeywordContext::kCalcSize &&
         node.keyword == keyword;
}

// The most places of a calculation that another one may take.
constexpr size_t kMaxSubstitutions = 1u << 16;

struct Substitution {
  // Null where there are too many places.
  NodePtr node;
  // In how many places `size` stands in it now, with those inside of `size`.
  size_t count = 0;
};

// `source` with `size` in place of the keyword `size`. As Blink's
// SubstituteForSizeKeyword().
Substitution SubstituteForSize(const NodePtr& source,
                               const NodePtr& size,
                               size_t count_in_size) {
  if (IsCalcSizeKeyword(*source, CssValueId::kSize)) {
    return {.node = size, .count = count_in_size};
  }
  if (!IsOperation(*source)) {
    return {.node = source};
  }
  Operands operands;
  operands.reserve(source->operands.size());
  size_t count = 0;
  for (const NodePtr& operand : source->operands) {
    Substitution substitution = SubstituteForSize(operand, size, count_in_size);
    count += substitution.count;
    if (!substitution.node || count > kMaxSubstitutions) {
      return {.count = count};
    }
    operands.push_back(std::move(substitution.node));
  }
  if (count == 0) {
    return {.node = source};
  }
  return {.node = MaybeSimplifyIfSumOrProduct(CreateOperation(
              source->op, std::move(operands), source->category, source->type)),
          .count = count};
}

// `source` with a share of `size` in place of each percentage. As Blink's
// SubstituteForPercentages().
// https://drafts.csswg.org/css-values-5/#de-percentify-a-calc-size-calculation
NodePtr SubstituteForPercentages(const NodePtr& source) {
  if (IsOperation(*source)) {
    Operands operands;
    operands.reserve(source->operands.size());
    for (const NodePtr& operand : source->operands) {
      operands.push_back(SubstituteForPercentages(operand));
    }
    return CreateOperation(source->op, std::move(operands), source->category,
                           source->type);
  }
  if (IsNumericLiteral(*source) && source->unit == CssUnit::kPercentage) {
    return CreateArithmeticOperation(
        CreateKeyword(CssValueId::kSize, Node::KeywordContext::kCalcSize),
        CreateLiteral(source->value / 100, CssUnit::kNumber),
        CssMathOperator::kMultiply);
  }
  return source;
}

// Whether the basis is a keyword or 100%.
bool IsCanonicalBasis(const Node& basis) {
  return IsNumericLiteral(basis)
             ? basis.unit == CssUnit::kPercentage && basis.value == 100
             : basis.kind == Node::Kind::kKeyword &&
                   basis.keyword_context == Node::KeywordContext::kCalcSize;
}

// The calc-size() of the same value that has such a basis, or null if it would
// grow too large. As Blink's MakeBasisCanonical().
NodePtr WithCanonicalBasis(const NodePtr& calc_size) {
  // Of a calc-size() in the basis of another, from the outermost one in.
  Operands calculations;
  const Node* innermost = calc_size.get();
  while (IsCalcSize(*innermost->operands[0])) {
    calculations.push_back(innermost->operands[1]);
    innermost = innermost->operands[0].get();
  }
  NodePtr basis = innermost->operands[0];
  Substitution result{.node = innermost->operands[1], .count = 1};
  if (IsCanonicalBasis(*basis)) {
    if (calculations.empty()) {
      return calc_size;
    }
  } else {
    // A sum, which goes into the calculation.
    NodePtr size = basis;
    if (HasPercentage(*basis)) {
      size = SubstituteForPercentages(basis);
      basis = CreateLiteral(100, CssUnit::kPercentage);
    } else {
      basis = CreateKeyword(CssValueId::kAny, Node::KeywordContext::kCalcSize);
    }
    result = SubstituteForSize(result.node, size, /*count_in_size=*/1);
  }
  while (result.node && !calculations.empty()) {
    result = SubstituteForSize(calculations.back(), result.node,
                               std::max<size_t>(result.count, 1));
    calculations.pop_back();
  }
  return result.node
             ? CreateCalcSizeOperation(std::move(basis), std::move(result.node))
             : nullptr;
}

// The basis that a sum of two sizes has, or null if theirs do not go together.
NodePtr CommonBasis(const NodePtr& left, const NodePtr& right) {
  if (NodesEqual(*left, *right) ||
      IsCalcSizeKeyword(*right, CssValueId::kAny)) {
    return left;
  }
  return IsCalcSizeKeyword(*left, CssValueId::kAny) ? right : nullptr;
}

// A sum or a product of two operands, rebuilt of the operands simplified,
// which combines terms of one category in other units: 0rad + 0deg is 0deg.
// Null if it does not simplify.
NodePtr SimplifiedOperation(const Node& operation,
                            const NodePtr& left,
                            const NodePtr& right) {
  NodePtr result =
      CreateArithmeticOperationSimplified(left, right, operation.op);
  // One that becomes a single value keeps its calc(), so that the Typed OM
  // gives it as a CSSMathSum, as it gives a parsed one.
  if (result && !IsOperation(*result)) {
    result->is_nested_calc = true;
  }
  return result;
}

}  // namespace

// As Blink's
// CSSMathExpressionOperation::CreateArithmeticOperationAndSimplifyCalcSize().
NodePtr CreateSimplifiedMathOperationOfSizes(CssMathOperator op,
                                             const NodePtr& left,
                                             const NodePtr& right) {
  DCHECK(op == CssMathOperator::kAdd || op == CssMathOperator::kSubtract ||
         op == CssMathOperator::kMultiply);
  const auto combine = [op](const NodePtr& a, const NodePtr& b) {
    return MaybeSimplifyIfSumOrProduct(
        CreateArithmeticOperationSimplified(a, b, op));
  };
  // The result has its calc-size() at the top.
  const auto create_calc_size = [](const NodePtr& basis,
                                   const NodePtr& calculation) {
    return calculation ? CreateCalcSizeOperation(basis, calculation) : nullptr;
  };

  if (!IsCalcSize(*left)) {
    return IsCalcSize(*right)
               ? create_calc_size(right->operands[0],
                                  combine(left, right->operands[1]))
               : combine(left, right);
  }
  if (!IsCalcSize(*right)) {
    return create_calc_size(left->operands[0],
                            combine(left->operands[1], right));
  }
  if (op == CssMathOperator::kMultiply) {
    return nullptr;
  }
  // The bases go into the calculations first, as the values in between would
  // not be on a line otherwise.
  const NodePtr left_size = WithCanonicalBasis(left);
  const NodePtr right_size = WithCanonicalBasis(right);
  if (!left_size || !right_size) {
    return nullptr;
  }
  const NodePtr basis =
      CommonBasis(left_size->operands[0], right_size->operands[0]);
  return basis ? create_calc_size(basis, combine(left_size->operands[1],
                                                 right_size->operands[1]))
               : nullptr;
}

std::shared_ptr<const CssMathNode> SimplifyCalculationTree(
    const std::shared_ptr<const CssMathNode>& node) {
  if (!IsSumOrProduct(*node)) {
    return node;
  }
  // Blink recurses into the operands, bottom up. A stack of its own keeps a sum
  // of many operands, a tree as deep, from running out of the thread's.
  struct Pending {
    raw_ref<const Node> operation;
    std::array<NodePtr, 2> operands;
    size_t simplified = 0;
  };
  std::vector<Pending> stack;
  stack.push_back({raw_ref(*node)});
  while (true) {
    Pending& top = stack.back();
    if (top.simplified < 2) {
      CHECK_EQ(top.operation->operands.size(), 2u);
      const NodePtr& operand = top.operation->operands[top.simplified];
      if (IsSumOrProduct(*operand)) {
        stack.push_back({raw_ref<const Node>(*operand)});
      } else {
        top.operands[top.simplified++] = operand;
      }
      continue;
    }
    NodePtr result =
        SimplifiedOperation(*top.operation, top.operands[0], top.operands[1]);
    stack.pop_back();
    if (stack.empty()) {
      if (!result) {
        return node;
      }
      return result;
    }
    // An operand that does not simplify stays as it is.
    Pending& parent = stack.back();
    parent.operands[parent.simplified] =
        result ? std::move(result)
               : parent.operation->operands[parent.simplified];
    ++parent.simplified;
  }
}

CssUnit ResolvedMathUnit(const CssMathNode& node) {
  return ResolvedUnit(node);
}

// As Blink's MathFunctionParser.
std::optional<CssMathFunction> CssMathFunction::Consume(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range,
    const CssMathOptions& options) {
  const CssValueId function_id = stream.Peek().FunctionId();
  if (function_id == CssValueId::kInvalid) {
    return std::nullopt;
  }
  NodePtr root;
  {
    // Going back at once, and not past the block first, keeps a nested
    // color-mix() that does not parse from being read again at each level.
    CssTokenStream::RestoringBlockGuard guard(stream);
    stream.ConsumeWhitespace();
    root = Parser(context, local_context, options)
               .ParseMathFunction(function_id, stream, Parser::State());
    if (!root) {
      return std::nullopt;
    }
    // Blink passes over what calc-size() leaves, as in
    // calc-size(auto, size, 3).
    stream.SkipUntilPeekedTypeIs<>();
    CHECK(guard.Release());
  }
  stream.ConsumeWhitespace();
  return CssMathFunction(std::move(root), range);
}

// static
std::optional<CssMathFunction> CssMathFunction::Consume(CssTokenStream& stream,
                                                        CssValueRange range) {
  CssParserLocalContext local_context =
      CssParserLocalContext::WithoutProperty();
  return Consume(stream, *DefaultCssParserContext(), local_context, range);
}

// static
std::optional<CssMathFunction> CssMathFunction::ConsumeCalculation(
    CssTokenStream& stream,
    const CssParserContext& context,
    CssParserLocalContext& local_context,
    CssValueRange range,
    const CssMathOptions& options) {
  NodePtr root =
      Parser(context, local_context, options)
          .ParseMathFunction(CssValueId::kCalc, stream, Parser::State());
  return root ? std::optional(CssMathFunction(std::move(root), range))
              : std::nullopt;
}

CssMathFunction::CssMathFunction(std::shared_ptr<const CssMathNode> root,
                                 CssValueRange range)
    : root_(std::move(root)), range_(range) {}

CssMathFunction::CssMathFunction(const CssMathFunction&) = default;
CssMathFunction& CssMathFunction::operator=(const CssMathFunction&) = default;
CssMathFunction::~CssMathFunction() = default;

bool CssMathFunction::operator==(const CssMathFunction& other) const {
  return NodesEqual(*root_, *other.root_);
}

// As Blink's CSSMathFunctionValue::CustomCSSText().
std::u16string CssMathFunction::CssText() const {
  const std::u16string text = NodeCssText(*root_);
  if (IsMathFunction(*root_)) {
    return text;
  }
  if (text.starts_with(u'(')) {
    return u"calc" + text;
  }
  return u"calc(" + text + u")";
}

CssMathFunction CssMathFunction::Negated() const {
  NodePtr root = CreateArithmeticOperationSimplified(
      std::make_shared<CssMathNode>(*root_),
      CreateLiteral(-1, CssUnit::kNumber), CssMathOperator::kMultiply);
  // Only clamp()'s 'none' gives null, and no function is that alone.
  CHECK(root);
  return CssMathFunction(std::move(root), CssValueRange::kAll);
}

CssMathFunction CssMathFunction::Simplified() const {
  return CssMathFunction(SimplifyCalculationTree(root_), range_);
}

bool CssMathFunction::HasPercentage() const {
  return mitto::HasPercentage(*root_);
}

bool CssMathFunction::HasUnresolvablePercentages() const {
  return AnyNode(
      *root_, [](const Node& node) { return node.is_unresolvable_percentage; });
}

bool CssMathFunction::InvolvesLayout() const {
  return mitto::InvolvesLayout(*root_);
}

bool CssMathFunction::IsComputationallyIndependent() const {
  return IsComputationallyIndependentNode(*root_);
}

bool CssMathFunction::IsElementDependent() const {
  return AnyNode(*root_, [](const Node& node) {
    return node.kind == Node::Kind::kSiblingFunction ||
           node.kind == Node::Kind::kRandom;
  });
}

bool CssMathFunction::HasSiblingFunctions() const {
  return AnyNode(*root_, [](const Node& node) {
    if (node.kind != Node::Kind::kRandom) {
      return node.kind == Node::Kind::kSiblingFunction;
    }
    // The number that `fixed` gives is none of the node's operands.
    const auto* const fixed =
        DynamicTo<CssMathFunctionValue>(node.random_key->fixed());
    return fixed && fixed->function().HasSiblingFunctions();
  });
}

bool CssMathFunction::HasRandomFunctions() const {
  return AnyNode(*root_, [](const Node& node) {
    return node.kind == Node::Kind::kRandom;
  });
}

std::optional<double> CssMathFunction::GetValueIfKnown() const {
  // Blink never takes a random() for known by itself, only within a sum or
  // another function.
  if (root_->kind == Node::Kind::kRandom) {
    return std::nullopt;
  }
  const std::optional<double> value = ValueInCanonicalUnit(*root_, nullptr);
  if (!value) {
    return std::nullopt;
  }
  // As CSSValueClampingUtils::ClampDouble() holds it to finite values.
  return ClampToPermittedRange(std::clamp(*value,
                                          std::numeric_limits<double>::lowest(),
                                          std::numeric_limits<double>::max()));
}

double CssMathFunction::ComputeValueInCanonicalUnit(
    const CssLengthResolver& resolver) const {
  return ClampToPermittedRange(ComputeUnclampedValue(resolver));
}

double CssMathFunction::ComputeUnclampedValue(
    const CssLengthResolver& resolver) const {
  return ValueInCanonicalUnit(*root_, &resolver, MixedPercentages::kAsNumbers)
      .value_or(0);
}

// As Blink's CSSMathFunctionValue::ClampToPermittedRange().
double CssMathFunction::ClampToPermittedRange(double value) const {
  if (std::isnan(value)) {
    value = 0;
  }
  switch (range_) {
    case CssValueRange::kAll:
      return value;
    case CssValueRange::kNonNegative:
      return std::max(value, 0.0);
    case CssValueRange::kInteger:
      return std::floor(value + 0.5);
    case CssValueRange::kNonNegativeInteger:
      return std::floor(std::max(value, 0.0) + 0.5);
    case CssValueRange::kPositiveInteger:
      return std::floor(std::max(value, 1.0) + 0.5);
  }
}

}  // namespace mitto
