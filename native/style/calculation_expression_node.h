// Copyright 2019 The Chromium Authors
// Copyright 2024 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The expression of a calculated length, whose percentages wait for what they
// are of, or of a channel of a relative color, whose keywords wait for the
// color that it starts from.
//
// Upstream: third_party/blink/renderer/core/css/css_color_channel_keywords.cc
// Upstream: third_party/blink/renderer/platform/geometry/calculation_expression_node.h
// Upstream: third_party/blink/renderer/platform/geometry/calculation_expression_node.cc
// Upstream: third_party/blink/renderer/platform/geometry/color_channel_keyword.h
// Upstream: third_party/blink/renderer/platform/geometry/evaluation_input.h

#ifndef MITTO_STYLE_CALCULATION_EXPRESSION_NODE_H_
#define MITTO_STYLE_CALCULATION_EXPRESSION_NODE_H_

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "base/check.h"
#include "base/functional/function_ref.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/length.h"

namespace mitto {

enum class CalculationOperator {
  kAdd,
  kSubtract,
  // A division is a multiplication by kInvert's value.
  kMultiply,
  kInvert,
  kMin,
  kMax,
  kClamp,
  kRoundNearest,
  kRoundUp,
  kRoundDown,
  kRoundToZero,
  kMod,
  kRem,
  kLog,
  kExp,
  kSqrt,
  kHypot,
  kAbs,
  kSign,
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
  // Of a base value between 0 and 1, the least and greatest result, and maybe
  // a step.
  kRandom,
};

enum class ColorChannelKeyword {
  kA,
  kB,
  kC,
  kG,
  kH,
  kL,
  kR,
  kS,
  kW,
  kX,
  kY,
  kZ,
  kAlpha,
};

// Of r, alpha and the like, the names that a color function with from takes.
ColorChannelKeyword ConvertColorChannelKeyword(CssValueId keyword);
CssValueId CssValueIdOf(ColorChannelKeyword keyword);

// A missing channel has no value.
using ColorChannelKeywordMap =
    std::map<ColorChannelKeyword, std::optional<float>>;

// Whether a fit-content or stretch in calc-size() counts as auto, as it does
// where layout asks what a box adds to its container's content size.
enum class CalcSizeKeywordBehavior { kAsSpecified, kAsAuto };

// What an expression needs beside the size that its percentages are of.
struct EvaluationInput {
  STACK_ALLOCATED();

 public:
  // What `size` is in the calculation of a calc-size().
  std::optional<float> size_keyword_basis;
  // Gives the size that a keyword such as min-content stands for, if there is
  // a layout to ask.
  std::optional<base::FunctionRef<float(const Length&)>> intrinsic_evaluator;
  CalcSizeKeywordBehavior calc_size_keyword_behavior =
      CalcSizeKeywordBehavior::kAsSpecified;
  ColorChannelKeywordMap color_channels;
};

// The size that stands for an indefinite one, whose percentages have no value.
inline constexpr float kIndefiniteSize = -1;

class CalculationExpressionNode
    : public base::RefCounted<CalculationExpressionNode> {
 public:
  enum class Kind {
    kNumber,
    kSizingKeyword,
    kColorChannelKeyword,
    kPixelsAndPercent,
    kOperation,
  };

  CalculationExpressionNode(const CalculationExpressionNode&) = delete;
  CalculationExpressionNode& operator=(const CalculationExpressionNode&) =
      delete;

  Kind kind() const { return kind_; }

  bool operator==(const CalculationExpressionNode& other) const {
    return kind_ == other.kind_ && EqualsSameKind(other);
  }

  virtual float Evaluate(float max_value,
                         const EvaluationInput& input) const = 0;
  // Whether the value is a number rather than a length.
  virtual bool EvaluatesToNumber() const = 0;
  virtual scoped_refptr<const CalculationExpressionNode> Zoom(
      double factor) const;

  // A calc-size() has what its basis has, so a percentage in its calculation
  // does not count.
  bool HasAuto() const { return has_auto_; }
  bool HasContentOrIntrinsicSize() const { return has_content_or_intrinsic_; }
  bool HasStretch() const { return has_stretch_; }
  bool HasPercent() const { return has_percent_; }
  bool HasColorChannelKeyword() const { return has_color_channel_keyword_; }
  virtual bool HasMinContent() const;
  virtual bool HasMaxContent() const;
  virtual bool HasFitContent() const;

 protected:
  explicit CalculationExpressionNode(Kind kind);
  virtual ~CalculationExpressionNode();

  virtual bool EqualsSameKind(const CalculationExpressionNode& other) const = 0;

  bool has_auto_ = false;
  bool has_content_or_intrinsic_ = false;
  bool has_stretch_ = false;
  bool has_percent_ = false;
  bool has_color_channel_keyword_ = false;

 private:
  friend class base::RefCounted<CalculationExpressionNode>;

  const Kind kind_;
};

// Null if `node` is no `T`.
template <typename T>
const T* DynamicTo(const CalculationExpressionNode& node) {
  return node.kind() == T::kKind ? static_cast<const T*>(&node) : nullptr;
}

class CalculationNumberNode final : public CalculationExpressionNode {
 public:
  static constexpr Kind kKind = Kind::kNumber;

  explicit CalculationNumberNode(float value);

  float value() const { return value_; }

  float Evaluate(float max_value, const EvaluationInput& input) const override;
  bool EvaluatesToNumber() const override;

 private:
  ~CalculationNumberNode() override;

  bool EqualsSameKind(const CalculationExpressionNode& other) const override;

  const float value_;
};

// A size in calc-size(): the `size` of its calculation, or its basis.
class CalculationSizingKeywordNode final : public CalculationExpressionNode {
 public:
  static constexpr Kind kKind = Kind::kSizingKeyword;

  enum class Keyword {
    kSize,
    kAny,
    kAuto,
    kContent,
    kMinContent,
    kWebkitMinContent,
    kMaxContent,
    kWebkitMaxContent,
    kFitContent,
    kWebkitFitContent,
    kStretch,
    kWebkitFillAvailable,
  };

  explicit CalculationSizingKeywordNode(Keyword keyword);

  Keyword keyword() const { return keyword_; }

  float Evaluate(float max_value, const EvaluationInput& input) const override;
  bool EvaluatesToNumber() const override;
  bool HasMinContent() const override;
  bool HasMaxContent() const override;
  bool HasFitContent() const override;

 private:
  ~CalculationSizingKeywordNode() override;

  bool EqualsSameKind(const CalculationExpressionNode& other) const override;

  const Keyword keyword_;
};

class CalculationColorChannelNode final : public CalculationExpressionNode {
 public:
  static constexpr Kind kKind = Kind::kColorChannelKeyword;

  explicit CalculationColorChannelNode(ColorChannelKeyword channel);

  ColorChannelKeyword channel() const { return channel_; }

  // Zero for a missing channel, and where `input` has no channels.
  float Evaluate(float max_value, const EvaluationInput& input) const override;
  bool EvaluatesToNumber() const override;

 private:
  ~CalculationColorChannelNode() override;

  bool EqualsSameKind(const CalculationExpressionNode& other) const override;

  const ColorChannelKeyword channel_;
};

class CalculationPixelsAndPercentNode final : public CalculationExpressionNode {
 public:
  static constexpr Kind kKind = Kind::kPixelsAndPercent;

  explicit CalculationPixelsAndPercentNode(const PixelsAndPercent& value);

  const PixelsAndPercent& value() const { return value_; }

  float Evaluate(float max_value, const EvaluationInput& input) const override;
  bool EvaluatesToNumber() const override;
  scoped_refptr<const CalculationExpressionNode> Zoom(
      double factor) const override;

 private:
  ~CalculationPixelsAndPercentNode() override;

  bool EqualsSameKind(const CalculationExpressionNode& other) const override;

  const PixelsAndPercent value_;
};

class CalculationOperationNode final : public CalculationExpressionNode {
 public:
  static constexpr Kind kKind = Kind::kOperation;

  using Operands = std::vector<scoped_refptr<const CalculationExpressionNode>>;

  // The operation, or its value where nothing in it waits for layout.
  static scoped_refptr<const CalculationExpressionNode> CreateSimplified(
      Operands operands,
      CalculationOperator op);

  CalculationOperationNode(Operands operands, CalculationOperator op);

  const Operands& operands() const { return operands_; }
  CalculationOperator op() const { return op_; }

  float Evaluate(float max_value, const EvaluationInput& input) const override;
  bool EvaluatesToNumber() const override;
  scoped_refptr<const CalculationExpressionNode> Zoom(
      double factor) const override;
  bool HasMinContent() const override;
  bool HasMaxContent() const override;
  bool HasFitContent() const override;

 private:
  ~CalculationOperationNode() override;

  bool EqualsSameKind(const CalculationExpressionNode& other) const override;

  const Operands operands_;
  const CalculationOperator op_;
};

}  // namespace mitto

#endif  // MITTO_STYLE_CALCULATION_EXPRESSION_NODE_H_
