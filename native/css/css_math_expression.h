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

class CssParserContext;
class CssParserLocalContext;
class CssRandomKey;
class CssTokenStream;
struct CssAnchorQuery;

// What relative lengths resolve against, as Blink's CSSLengthResolver gives
// them, in pixels.
struct CssLengthResolver {
  double em = 16;
  double rem = 16;
  double ex = 8;
  double rex = 8;
  double ch = 8;
  double rch = 8;
  double ic = 16;
  double ric = 16;
  double cap = 0;
  double rcap = 0;
  double lh = 0;
  double rlh = 0;
  // The viewport, which the small, large and dynamic viewports and a media
  // query's container all equal in a desktop window.
  double viewport_width = 0;
  double viewport_height = 0;
  // What sibling-index() and sibling-count() are for the element that the
  // value is for, if it has one.
  std::optional<double> sibling_index;
  std::optional<double> sibling_count;

  // A length in `unit` in pixels, as Blink's ZoomedComputedPixels() gives it
  // at a zoom of 1.
  double ComputedPixels(double value, CssUnit unit) const;
};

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

  // Whether the node stands in parentheses of its own, which changes the
  // signs of what a subtraction in front of it subtracts.
  bool is_nested_calc = false;
};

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

  CssMathFunction(const CssMathFunction&);
  CssMathFunction& operator=(const CssMathFunction&);
  ~CssMathFunction();

  // Whether both are the same expression, whatever their ranges.
  bool operator==(const CssMathFunction& other) const;

  const CssMathNode& root() const { return *root_; }
  CssValueRange range() const { return range_; }
  CssCalcCategory Category() const { return root_->category; }
  bool HasPercentage() const;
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
  double ComputeValueInCanonicalUnit(const CssLengthResolver& resolver) const;

  // The expression times -1, simplified, which may take any value.
  CssMathFunction Negated() const;

 private:
  CssMathFunction(std::shared_ptr<const CssMathNode> root, CssValueRange range);

  double ClampToPermittedRange(double value) const;

  std::shared_ptr<const CssMathNode> root_;
  CssValueRange range_;
};

}  // namespace mitto

#endif  // MITTO_CSS_CSS_MATH_EXPRESSION_H_
