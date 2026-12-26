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
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// CSS's math functions as Blink parses, simplifies, writes and computes them:
// calc() and the functions that stand beside it, from min() to random(), with
// sibling-index() and sibling-count(), the anchor queries of anchor
// positioning and calc-size().
//
// What only an element gives, such as its index, a random() value that is not
// fixed or an anchor's box, has no value here: whoever computes a style
// resolves those nodes. Blink's media-progress() and container-progress() are
// experimental and left out.
//
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.cc
// Upstream: third_party/blink/renderer/core/css/css_math_expression_node.h
// Upstream: third_party/blink/renderer/core/css/css_math_function_value.cc
// Upstream: third_party/blink/renderer/core/css/css_math_operator.cc
// Upstream: third_party/blink/renderer/core/css/css_math_operator.h

#ifndef MITTO_CSS_CSS_MATH_EXPRESSION_H_
#define MITTO_CSS_CSS_MATH_EXPRESSION_H_

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_math_type.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value_id.h"

namespace mitto {

class CssLengthResolver;
class CssParserContext;
class CssParserLocalContext;
class CssRandomKey;
class CssTokenStream;
struct CssAnchorQuery;

// In the order of Blink's CSSMathOperator.
enum class CssMathOperator {
  kAdd,
  kSubtract,
  kMultiply,
  // Only while parsing: a / b becomes a * (1 / b), with kInvert.
  kDivide,
  kMin,
  kMax,
  kClamp,
  kRoundNearest,
  kRoundUp,
  kRoundDown,
  kRoundToZero,
  kMod,
  kRem,
  kHypot,
  kAbs,
  kSign,
  kLog,
  kExp,
  kSqrt,
  kProgress,
  kCalcSize,
  kPow,
  kSin,
  kCos,
  kTan,
  kAsin,
  kAcos,
  kAtan,
  kAtan2,
  kInvert,
};

// A node of a math expression.
struct CssMathNode {
  enum class Kind {
    kLiteral,
    // none in clamp(), a size in calc-size(), or a color channel's name.
    kKeyword,
    // An operator or function of other nodes.
    kOperation,
    // anchor() or anchor-size().
    kAnchorQuery,
    // sibling-index() or sibling-count(), by `keyword`.
    kSiblingFunction,
    // random(), of two or three operands.
    kRandom,
  };
  enum class KeywordContext {
    kClamp,
    kCalcSize,
    kColorChannel,
  };

  CssMathNode();
  CssMathNode(const CssMathNode&);
  CssMathNode& operator=(const CssMathNode&);
  ~CssMathNode();

  Kind kind = Kind::kLiteral;
  CssCalcCategory category = CssCalcCategory::kNumber;

  // A literal's value and unit.
  double value = 0;
  CssUnit unit = CssUnit::kNumber;

  CssValueId keyword = CssValueId::kInvalid;
  KeywordContext keyword_context = KeywordContext::kClamp;

  // An operation's operator and operands, two for +, -, * and calc-size(),
  // and one for kInvert.
  CssMathOperator op = CssMathOperator::kAdd;
  std::vector<std::shared_ptr<CssMathNode>> operands;
  // An arithmetic operation's type, and whether a part of it is of one that
  // is no value yet, such as 1px * 1px, which nothing simplifies.
  CssMathType type;
  bool has_nested_intermediate_result = false;

  scoped_refptr<const CssAnchorQuery> anchor_query;
  scoped_refptr<const CssRandomKey> random_key;
  // Whether a random() gives a percentage of a size that only layout knows.
  bool is_unresolvable_percentage = false;

  // Whether the node stands in parentheses of its own, which changes the
  // signs of what a subtraction in front of it subtracts.
  bool is_nested_calc = false;
};

// Nodes for a value that no one wrote, such as a computed one, which simplify
// as far as those of a parsed one do.
std::shared_ptr<CssMathNode> CreateMathLiteral(double value, CssUnit unit);
std::shared_ptr<CssMathNode> CreateMathKeyword(
    CssValueId keyword,
    CssMathNode::KeywordContext context);
// Null if the operator takes no operands of these types.
std::shared_ptr<CssMathNode> CreateMathOperation(
    CssMathOperator op,
    std::vector<std::shared_ptr<CssMathNode>> operands);
// The same for an arithmetic operator, worked out as far as the units allow.
std::shared_ptr<CssMathNode> CreateSimplifiedMathOperation(
    CssMathOperator op,
    const std::shared_ptr<CssMathNode>& left,
    const std::shared_ptr<CssMathNode>& right);
// The same for a sum, a difference or a product where either side may be a
// calc-size(), which the result is then one of. Null also for two whose bases
// do not go together, or whose calculation would grow too large.
// https://drafts.csswg.org/css-values-5/#interp-calc-size
std::shared_ptr<CssMathNode> CreateSimplifiedMathOperationOfSizes(
    CssMathOperator op,
    const std::shared_ptr<CssMathNode>& left,
    const std::shared_ptr<CssMathNode>& right);
// Blink's CSSMathExpressionNode::SimplifyCalculationTree(): the tree of a value
// that the Typed OM makes, with its sums and products worked out as far as the
// units allow, where one that becomes a single value stays in a calc().
// https://github.com/w3c/csswg-drafts/issues/9451
std::shared_ptr<const CssMathNode> SimplifyCalculationTree(
    const std::shared_ptr<const CssMathNode>& node);
// random(fixed `base_value`, ...).
std::shared_ptr<CssMathNode> CreateMathRandom(
    double base_value,
    std::vector<std::shared_ptr<CssMathNode>> operands);

// The value of a node in its category's canonical unit, or nullopt if it waits
// for layout or for an element that `resolver` does not have.
std::optional<double> ComputeValueInCanonicalUnit(
    const CssMathNode& node,
    const CssLengthResolver& resolver);

// The values that a number may have where it stands, as Blink's
// CSSPrimitiveValue::ValueRange. A math function's result is held to them, and
// rounded for the integers.
enum class CssValueRange {
  kAll,
  kNonNegative,
  kInteger,
  kNonNegativeInteger,
  kPositiveInteger,
};

// Which anchor queries a property takes, as Blink's CSSAnchorQueryTypes.
enum class CssAnchorQueryTypes {
  kNone,
  kAnchorSize,
  kAll,
};

// Whether calc-size() may stand where a length does, and with which keywords
// beside the sizing ones.
enum class CssCalcSizeKeywords {
  kNoCalcSize,
  kWithoutAuto,
  kWithAuto,
  kWithAutoAndContent,
};

// What a relative color's channels are worth, or nullopt while unknown, by
// their names.
using CssColorChannelMap = std::map<CssValueId, std::optional<double>>;

// What a math function may hold where it stands.
struct CssMathOptions {
  STACK_ALLOCATED();

 public:
  bool allow_percent = false;
  CssCalcSizeKeywords calc_size = CssCalcSizeKeywords::kNoCalcSize;
  CssAnchorQueryTypes anchor_queries = CssAnchorQueryTypes::kNone;
  const CssColorChannelMap* color_channels = nullptr;
};

// The unit that a node's value has without anything else to resolve it
// against, or kUnknown.
CssUnit ResolvedMathUnit(const CssMathNode& node);

// A math function's value, as Blink's CSSMathFunctionValue holds one.
class CssMathFunction {
 public:
  // Parses the math function that starts at the next token and consumes it, or
  // returns nullopt and consumes nothing.
  static std::optional<CssMathFunction> Consume(
      CssTokenStream& stream,
      const CssParserContext& context,
      CssParserLocalContext& local_context,
      CssValueRange range,
      const CssMathOptions& options = {});
  // The same outside a style sheet, as for an attribute, with no percentages.
  static std::optional<CssMathFunction> Consume(CssTokenStream& stream,
                                                CssValueRange range);
  // Parses the calculation that a calc() could hold up to the end of the
  // stream, of any type, or returns nullopt and leaves the stream anywhere.
  static std::optional<CssMathFunction> ConsumeCalculation(
      CssTokenStream& stream,
      const CssParserContext& context,
      CssParserLocalContext& local_context,
      CssValueRange range,
      const CssMathOptions& options = {});

  CssMathFunction(std::shared_ptr<const CssMathNode> root, CssValueRange range);
  CssMathFunction(const CssMathFunction&);
  CssMathFunction& operator=(const CssMathFunction&);
  ~CssMathFunction();

  // Whether both are the same expression, whatever their ranges.
  bool operator==(const CssMathFunction& other) const;

  const CssMathNode& root() const { return *root_; }
  CssValueRange range() const { return range_; }
  CssCalcCategory Category() const { return root_->category; }
  bool HasPercentage() const;
  // Whether a random() gives a percentage of a size that only layout knows,
  // which the percentage waits for.
  bool HasUnresolvablePercentages() const;
  // Whether a percentage, an anchor query or a keyword of calc-size() is
  // anywhere in the expression, also where only its sign counts.
  bool InvolvesLayout() const;
  // Whether the value is the same whatever the element.
  bool IsComputationallyIndependent() const;
  bool IsElementDependent() const;
  bool HasSiblingFunctions() const;
  bool HasRandomFunctions() const;

  // As Blink writes it: "calc(3dppx)" or "min(1px, 2em)".
  std::u16string CssText() const;
  // The value in its category's canonical unit, if it needs nothing to
  // resolve relative lengths against.
  std::optional<double> GetValueIfKnown() const;
  // Before layout, when a percentage next to a length counts as a number.
  double ComputeValueInCanonicalUnit(const CssLengthResolver& resolver) const;
  // The same before ClampToPermittedRange(), which may be a NaN.
  double ComputeUnclampedValue(const CssLengthResolver& resolver) const;
  // `value` as the function gives it, in its range and 0 for a NaN.
  double ClampToPermittedRange(double value) const;

  // The expression times -1, simplified, which may take any value.
  CssMathFunction Negated() const;
  // The function with SimplifyCalculationTree() of its expression, which is the
  // same node where nothing simplifies.
  CssMathFunction Simplified() const;

 private:
  std::shared_ptr<const CssMathNode> root_;
  CssValueRange range_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_MATH_EXPRESSION_H_
