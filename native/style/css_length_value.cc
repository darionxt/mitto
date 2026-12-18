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
//
// Copyright 2019 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// (C) 1999-2003 Lars Knoll (knoll@kde.org)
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
// Copyright (C) 2011 Andreas Kling (kling@webkit.org)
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
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc
// Upstream: third_party/blink/renderer/core/css/css_math_function_value.cc
// Upstream: third_party/blink/renderer/core/css/css_primitive_value.cc
// Upstream: third_party/blink/renderer/core/css/css_value.cc
// Upstream: third_party/blink/renderer/core/css/style_color.cc

#include "mitto/style/css_length_value.h"

#include <memory>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/containers/span.h"
#include "base/memory/ref_counted.h"
#include "base/notreached.h"
#include "mitto/css/css_identifier_value.h"
#include "mitto/css/css_math_expression.h"
#include "mitto/css/css_primitive_value.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/length.h"

namespace mitto {

namespace {

using NodePtr = std::shared_ptr<CssMathNode>;

CssMathOperator MathOperatorOf(CalculationOperator op) {
  switch (op) {
    case CalculationOperator::kAdd:
      return CssMathOperator::kAdd;
    case CalculationOperator::kSubtract:
      return CssMathOperator::kSubtract;
    case CalculationOperator::kMultiply:
      return CssMathOperator::kMultiply;
    case CalculationOperator::kInvert:
      return CssMathOperator::kInvert;
    case CalculationOperator::kMin:
      return CssMathOperator::kMin;
    case CalculationOperator::kMax:
      return CssMathOperator::kMax;
    case CalculationOperator::kClamp:
      return CssMathOperator::kClamp;
    case CalculationOperator::kRoundNearest:
      return CssMathOperator::kRoundNearest;
    case CalculationOperator::kRoundUp:
      return CssMathOperator::kRoundUp;
    case CalculationOperator::kRoundDown:
      return CssMathOperator::kRoundDown;
    case CalculationOperator::kRoundToZero:
      return CssMathOperator::kRoundToZero;
    case CalculationOperator::kMod:
      return CssMathOperator::kMod;
    case CalculationOperator::kRem:
      return CssMathOperator::kRem;
    case CalculationOperator::kLog:
      return CssMathOperator::kLog;
    case CalculationOperator::kExp:
      return CssMathOperator::kExp;
    case CalculationOperator::kSqrt:
      return CssMathOperator::kSqrt;
    case CalculationOperator::kHypot:
      return CssMathOperator::kHypot;
    case CalculationOperator::kAbs:
      return CssMathOperator::kAbs;
    case CalculationOperator::kSign:
      return CssMathOperator::kSign;
    case CalculationOperator::kProgress:
      return CssMathOperator::kProgress;
    case CalculationOperator::kCalcSize:
      return CssMathOperator::kCalcSize;
    case CalculationOperator::kPow:
      return CssMathOperator::kPow;
    case CalculationOperator::kSin:
      return CssMathOperator::kSin;
    case CalculationOperator::kCos:
      return CssMathOperator::kCos;
    case CalculationOperator::kTan:
      return CssMathOperator::kTan;
    case CalculationOperator::kAsin:
      return CssMathOperator::kAsin;
    case CalculationOperator::kAcos:
      return CssMathOperator::kAcos;
    case CalculationOperator::kAtan:
      return CssMathOperator::kAtan;
    case CalculationOperator::kAtan2:
      return CssMathOperator::kAtan2;
    // A node of its own kind.
    case CalculationOperator::kRandom:
      NOTREACHED();
  }
}

CssValueId KeywordOf(CalculationSizingKeywordNode::Keyword keyword) {
  using Keyword = CalculationSizingKeywordNode::Keyword;
  switch (keyword) {
    case Keyword::kSize:
      return CssValueId::kSize;
    case Keyword::kAny:
      return CssValueId::kAny;
    case Keyword::kAuto:
      return CssValueId::kAuto;
    case Keyword::kContent:
      return CssValueId::kContent;
    case Keyword::kMinContent:
      return CssValueId::kMinContent;
    case Keyword::kWebkitMinContent:
      return CssValueId::kWebkitMinContent;
    case Keyword::kMaxContent:
      return CssValueId::kMaxContent;
    case Keyword::kWebkitMaxContent:
      return CssValueId::kWebkitMaxContent;
    case Keyword::kFitContent:
      return CssValueId::kFitContent;
    case Keyword::kWebkitFitContent:
      return CssValueId::kWebkitFitContent;
    case Keyword::kStretch:
      return CssValueId::kStretch;
    case Keyword::kWebkitFillAvailable:
      return CssValueId::kWebkitFillAvailable;
  }
}

NodePtr MathNodeOf(const PixelsAndPercent& value) {
  if (!value.has_explicit_pixels) {
    return CreateMathLiteral(value.percent, CssUnit::kPercentage);
  }
  if (!value.has_explicit_percent) {
    return CreateMathLiteral(value.pixels, CssUnit::kPixels);
  }
  const bool is_difference = value.pixels < 0;
  return CreateMathOperation(
      is_difference ? CssMathOperator::kSubtract : CssMathOperator::kAdd,
      {CreateMathLiteral(value.percent, CssUnit::kPercentage),
       CreateMathLiteral(is_difference ? -value.pixels : value.pixels,
                         CssUnit::kPixels)});
}

// Null for an expression that Blink cannot make a value of either: the angle in
// sin(30deg * sign(50% - 1px)) has become pixels, which sin() does not take.
NodePtr MathNodeOf(const CalculationExpressionNode& node) {
  switch (node.kind()) {
    case CalculationExpressionNode::Kind::kNumber:
      return CreateMathLiteral(DynamicTo<CalculationNumberNode>(node)->value(),
                               CssUnit::kNumber);
    case CalculationExpressionNode::Kind::kSizingKeyword:
      return CreateMathKeyword(
          KeywordOf(DynamicTo<CalculationSizingKeywordNode>(node)->keyword()),
          CssMathNode::KeywordContext::kCalcSize);
    case CalculationExpressionNode::Kind::kPixelsAndPercent:
      return MathNodeOf(
          DynamicTo<CalculationPixelsAndPercentNode>(node)->value());
    case CalculationExpressionNode::Kind::kOperation:
      break;
    case CalculationExpressionNode::Kind::kColorChannelKeyword:
      return CreateMathKeyword(
          CssValueIdOf(DynamicTo<CalculationColorChannelNode>(node)->channel()),
          CssMathNode::KeywordContext::kColorChannel);
  }
  const auto& operation = *DynamicTo<CalculationOperationNode>(node);
  const bool is_random = operation.op() == CalculationOperator::kRandom;
  std::vector<NodePtr> operands;
  for (const auto& operand :
       base::span(operation.operands()).subspan(is_random ? 1u : 0u)) {
    NodePtr operand_node = MathNodeOf(*operand);
    if (!operand_node) {
      return nullptr;
    }
    operands.push_back(std::move(operand_node));
  }
  if (is_random) {
    return CreateMathRandom(
        DynamicTo<CalculationNumberNode>(*operation.operands().front())
            ->value(),
        std::move(operands));
  }
  return CreateMathOperation(MathOperatorOf(operation.op()),
                             std::move(operands));
}

CssValueRange RangeOf(Length::ValueRange range) {
  switch (range) {
    case Length::ValueRange::kAll:
      return CssValueRange::kAll;
    case Length::ValueRange::kNonNegative:
      return CssValueRange::kNonNegative;
  }
}

scoped_refptr<const CssValue> Keyword(CssValueId keyword) {
  return base::MakeRefCounted<CssIdentifierValue>(keyword);
}

scoped_refptr<const CssValue> ValueOfCalculation(const CalculationValue& value,
                                                 float zoom) {
  if (!value.IsExpression()) {
    const PixelsAndPercent sum = value.GetPixelsAndPercent();
    if (!sum.pixels) {
      const bool is_clamped =
          sum.percent < 0 && value.range() == Length::ValueRange::kNonNegative;
      return CssNumericLiteralValue::Create(is_clamped ? 0 : sum.percent,
                                            CssUnit::kPercentage);
    }
  }
  const scoped_refptr<const CalculationValue> unzoomed = value.Zoom(1.0 / zoom);
  NodePtr node = unzoomed->IsExpression()
                     ? MathNodeOf(*unzoomed->GetOrCreateExpression())
                     : MathNodeOf(unzoomed->GetPixelsAndPercent());
  if (!node) {
    // Chrome's page crashes here, so that no value is the right one.
    return CssNumericLiteralValue::Create(0, CssUnit::kPixels);
  }
  return base::MakeRefCounted<CssMathFunctionValue>(
      CssMathFunction(std::move(node), RangeOf(value.range())));
}

}  // namespace

scoped_refptr<const CssValue> CssValueOfLength(const Length& length,
                                               float zoom) {
  switch (length.GetType()) {
    case Length::kAuto:
      return Keyword(CssValueId::kAuto);
    case Length::kMinContent:
      return Keyword(CssValueId::kMinContent);
    case Length::kMaxContent:
      return Keyword(CssValueId::kMaxContent);
    case Length::kStretch:
      return Keyword(CssValueId::kStretch);
    case Length::kFitContent:
      return Keyword(CssValueId::kFitContent);
    case Length::kContent:
      return Keyword(CssValueId::kContent);
    case Length::kNone:
      return Keyword(CssValueId::kNone);
    case Length::kPercent:
      return CssNumericLiteralValue::Create(length.Percent(),
                                            CssUnit::kPercentage);
    case Length::kFixed:
      return CssNumericLiteralValue::Create(length.Pixels() / zoom,
                                            CssUnit::kPixels);
    case Length::kCalculated:
      return ValueOfCalculation(length.GetCalculationValue(), zoom);
    case Length::kFlex:
      return CssNumericLiteralValue::Create(length.Flex(), CssUnit::kFlex);
    case Length::kOverlapJoin:
      return Keyword(CssValueId::kOverlapJoin);
    // Of no property alone.
    case Length::kMinIntrinsic:
      NOTREACHED();
  }
}

scoped_refptr<const CssValue> CssValueOfColorChannel(
    const CalculationValue* channel) {
  if (!channel) {
    return Keyword(CssValueId::kNone);
  }
  if (!channel->IsExpression()) {
    const PixelsAndPercent sum = channel->GetPixelsAndPercent();
    return sum.has_explicit_percent
               ? CssNumericLiteralValue::Create(sum.percent,
                                                CssUnit::kPercentage)
               : CssNumericLiteralValue::Create(sum.pixels, CssUnit::kNumber);
  }
  const scoped_refptr<const CalculationExpressionNode> expression =
      channel->GetOrCreateExpression();
  if (const auto* const keyword =
          DynamicTo<CalculationColorChannelNode>(*expression)) {
    return Keyword(CssValueIdOf(keyword->channel()));
  }
  return ValueOfCalculation(*channel, /*zoom=*/1);
}

}  // namespace mitto
