// Copyright 2019 The Chromium Authors
// Copyright 2020 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of lengths and of what they are in pixels, which are Blink's.
//
// Upstream: third_party/blink/renderer/platform/geometry/length_test.cc
// Upstream: third_party/blink/renderer/platform/geometry/length_functions_test.cc

#include "mitto/style/length.h"

#include <cmath>
#include <limits>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "mitto/geometry/layout_unit.h"
#include "mitto/style/calculation_expression_node.h"
#include "mitto/style/calculation_value.h"
#include "mitto/style/length_functions.h"
#include "mitto/style/length_types.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"

namespace mitto {

namespace {

using Node = scoped_refptr<const CalculationExpressionNode>;
using Operands = CalculationOperationNode::Operands;

constexpr PixelsAndPercent Both(float pixels, float percent) {
  return {.pixels = pixels,
          .percent = percent,
          .has_explicit_pixels = true,
          .has_explicit_percent = true};
}

constexpr PixelsAndPercent ten_px = Both(10, 0);
constexpr PixelsAndPercent twenty_px = Both(20, 0);
constexpr PixelsAndPercent thirty_px = Both(30, 0);
constexpr PixelsAndPercent ten_percent = Both(0, 10);
constexpr PixelsAndPercent twenty_percent = Both(0, 20);
constexpr PixelsAndPercent thirty_percent = Both(0, 30);
constexpr PixelsAndPercent twenty_px_ten_percent = Both(20, 10);

Node Value(const PixelsAndPercent& value) {
  return base::MakeRefCounted<CalculationPixelsAndPercentNode>(value);
}

Node Operation(CalculationOperator op, Operands operands) {
  return base::MakeRefCounted<CalculationOperationNode>(std::move(operands),
                                                        op);
}

Node Add(Node lhs, Node rhs) {
  return Operation(CalculationOperator::kAdd, {std::move(lhs), std::move(rhs)});
}

Node Subtract(Node lhs, Node rhs) {
  return Operation(CalculationOperator::kSubtract,
                   {std::move(lhs), std::move(rhs)});
}

Node Multiply(Node node, float factor) {
  return Operation(
      CalculationOperator::kMultiply,
      {std::move(node), base::MakeRefCounted<CalculationNumberNode>(factor)});
}

Node Min(Operands operands) {
  return Operation(CalculationOperator::kMin, std::move(operands));
}

Node Max(Operands operands) {
  return Operation(CalculationOperator::kMax, std::move(operands));
}

Node Clamp(Operands operands) {
  return Operation(CalculationOperator::kClamp, std::move(operands));
}

Node RoundUp(Operands operands) {
  return Operation(CalculationOperator::kRoundUp, std::move(operands));
}

Length CreateLength(Node expression) {
  return Length(CalculationValue::Create(std::move(expression),
                                         Length::ValueRange::kAll));
}

}  // namespace

TEST(LengthTest, EvaluateSimpleComparison) {
  // min(10px, 20px)
  {
    Length length = CreateLength(Min({Value(ten_px), Value(twenty_px)}));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(-200));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(-100));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(0));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(200));
  }

  // min(10%, 20%)
  {
    Length length =
        CreateLength(Min({Value(ten_percent), Value(twenty_percent)}));
    EXPECT_EQ(-40.0f, length.GetCalculationValue().Evaluate(-200));
    EXPECT_EQ(-20.0f, length.GetCalculationValue().Evaluate(-100));
    EXPECT_EQ(0.0f, length.GetCalculationValue().Evaluate(0));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(200));
  }

  // min(10px, 10%)
  {
    Length length = CreateLength(Min({Value(ten_px), Value(twenty_percent)}));
    EXPECT_EQ(-40.0f, length.GetCalculationValue().Evaluate(-200));
    EXPECT_EQ(-20.0f, length.GetCalculationValue().Evaluate(-100));
    EXPECT_EQ(0.0f, length.GetCalculationValue().Evaluate(0));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(200));
  }

  // max(10px, 20px)
  {
    Length length = CreateLength(Max({Value(ten_px), Value(twenty_px)}));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(-200));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(-100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(0));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(200));
  }

  // max(10%, 20%)
  {
    Length length =
        CreateLength(Max({Value(ten_percent), Value(twenty_percent)}));
    EXPECT_EQ(-20.0f, length.GetCalculationValue().Evaluate(-200));
    EXPECT_EQ(-10.0f, length.GetCalculationValue().Evaluate(-100));
    EXPECT_EQ(0.0f, length.GetCalculationValue().Evaluate(0));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(40.0f, length.GetCalculationValue().Evaluate(200));
  }

  // max(10px, 10%)
  {
    Length length = CreateLength(Max({Value(ten_px), Value(ten_percent)}));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(-200));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(-100));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(0));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(200));
  }
}

TEST(LengthTest, EvaluateNestedComparisons) {
  // max(10px, min(10%, 20px))
  {
    Length length = CreateLength(
        Max({Value(ten_px), Min({Value(ten_percent), Value(twenty_px)})}));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(15.0f, length.GetCalculationValue().Evaluate(150));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(250));
  }

  // max(10%, min(10px, 20%))
  {
    Length length = CreateLength(
        Max({Value(ten_percent), Min({Value(ten_px), Value(twenty_percent)})}));
    EXPECT_EQ(5.0f, length.GetCalculationValue().Evaluate(25));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(75));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(12.5f, length.GetCalculationValue().Evaluate(125));
  }

  // min(max(10px, 10%), 20px)
  {
    Length length = CreateLength(
        Min({Max({Value(ten_px), Value(ten_percent)}), Value(twenty_px)}));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(15.0f, length.GetCalculationValue().Evaluate(150));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(250));
  }

  // min(max(10%, 10px), 20%)
  {
    Length length = CreateLength(
        Min({Max({Value(ten_percent), Value(ten_px)}), Value(twenty_percent)}));
    EXPECT_EQ(5.0f, length.GetCalculationValue().Evaluate(25));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(75));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(12.5f, length.GetCalculationValue().Evaluate(125));
  }
}

TEST(LengthTest, EvaluateAdditive) {
  // min(10%, 10px) + 10px
  {
    Length length = CreateLength(
        Add(Min({Value(ten_percent), Value(ten_px)}), Value(ten_px)));
    EXPECT_EQ(15.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(150));
  }

  // min(10%, 10px) - 10px
  {
    Length length = CreateLength(
        Subtract(Min({Value(ten_percent), Value(ten_px)}), Value(ten_px)));
    EXPECT_EQ(-5.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(0.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(0.0f, length.GetCalculationValue().Evaluate(150));
  }

  // 10px + max(10%, 10px)
  {
    Length length = CreateLength(
        Add(Value(ten_px), Max({Value(ten_percent), Value(ten_px)})));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(25.0f, length.GetCalculationValue().Evaluate(150));
  }

  // 10px - max(10%, 10px)
  {
    Length length = CreateLength(
        Subtract(Value(ten_px), Max({Value(ten_percent), Value(ten_px)})));
    EXPECT_EQ(0.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(0.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(-5.0f, length.GetCalculationValue().Evaluate(150));
  }
}

TEST(LengthTest, EvaluateMultiplicative) {
  // min(10px, 10%) * 2
  {
    Length length =
        CreateLength(Multiply(Min({Value(ten_px), Value(ten_percent)}), 2));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(150));
  }

  // max(10px, 10%) * 0.5
  {
    Length length =
        CreateLength(Multiply(Max({Value(ten_px), Value(ten_percent)}), 0.5));
    EXPECT_EQ(5.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(5.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(200));
  }
}

TEST(LengthTest, EvaluateClamp) {
  // clamp(10px, 20px, 30px)
  {
    Length length = CreateLength(
        Clamp({Value(ten_px), Value(twenty_px), Value(thirty_px)}));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(150));
  }
  // clamp(20px, 10px, 30px)
  {
    Length length = CreateLength(
        Clamp({Value(twenty_px), Value(ten_px), Value(thirty_px)}));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(150));
  }
  // clamp(30px, 10px, 20px)
  {
    Length length = CreateLength(
        Clamp({Value(thirty_px), Value(ten_px), Value(twenty_px)}));
    EXPECT_EQ(30.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(30.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(30.0f, length.GetCalculationValue().Evaluate(150));
  }

  // clamp(10%, 20%, 30%)
  {
    Length length = CreateLength(Clamp(
        {Value(ten_percent), Value(twenty_percent), Value(thirty_percent)}));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(30.0f, length.GetCalculationValue().Evaluate(150));
  }

  // clamp(20%, 10%, 30%)
  {
    Length length = CreateLength(Clamp(
        {Value(twenty_percent), Value(ten_percent), Value(thirty_percent)}));
    EXPECT_EQ(10.0f, length.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(20.0f, length.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(30.0f, length.GetCalculationValue().Evaluate(150));
  }

  // clamp(30%, 10%, 20%)
  {
    Length length = CreateLength(Clamp(
        {Value(thirty_percent), Value(ten_percent), Value(twenty_percent)}));
    EXPECT_EQ(45.0f, length.GetCalculationValue().Evaluate(150));
    EXPECT_EQ(90.0f, length.GetCalculationValue().Evaluate(300));
    EXPECT_EQ(135.0f, length.GetCalculationValue().Evaluate(450));
  }

  // clamp(20px + 10%, 20%, 30%)
  {
    Length length =
        CreateLength(Clamp({Value(twenty_px_ten_percent), Value(twenty_percent),
                            Value(thirty_percent)}));
    EXPECT_EQ(35.0f, length.GetCalculationValue().Evaluate(150));
    EXPECT_EQ(60.0f, length.GetCalculationValue().Evaluate(300));
    EXPECT_EQ(90.0f, length.GetCalculationValue().Evaluate(450));
  }
}

TEST(LengthTest, BlendExpressions) {
  // From min(10px, 20%) to max(20px, 10%).
  const Length from = CreateLength(Min({Value(ten_px), Value(twenty_percent)}));
  const Length to = CreateLength(Max({Value(twenty_px), Value(ten_percent)}));
  const Length blended = to.Blend(from, 0.25, Length::ValueRange::kAll);

  EXPECT_EQ(8.75f, blended.GetCalculationValue().Evaluate(25));
  EXPECT_EQ(12.5f, blended.GetCalculationValue().Evaluate(50));
  EXPECT_EQ(12.5f, blended.GetCalculationValue().Evaluate(100));
  EXPECT_EQ(12.5f, blended.GetCalculationValue().Evaluate(200));
  EXPECT_EQ(17.5f, blended.GetCalculationValue().Evaluate(400));
}

TEST(LengthTest, BlendPixelsAndPercent) {
  constexpr auto kAll = Length::ValueRange::kAll;
  const Length pixels = Length::Fixed(10);
  const Length percent = Length::Percent(40);
  EXPECT_EQ(Length::Fixed(30).Blend(pixels, 0.25, kAll), Length::Fixed(15));
  EXPECT_EQ(percent.Blend(pixels, 0, kAll), pixels);
  EXPECT_EQ(percent.Blend(pixels, 1, kAll), percent);

  const Length both = percent.Blend(pixels, 0.25, kAll);
  EXPECT_EQ(both.GetPixelsAndPercent().pixels, 7.5f);
  EXPECT_EQ(both.GetPixelsAndPercent().percent, 10.0f);

  // Nothing is of either unit.
  EXPECT_EQ(percent.Blend(Length::Fixed(0), 0.25, kAll), Length::Percent(10));
  EXPECT_EQ(Length::Fixed(0).Blend(percent, 0.25, kAll), Length::Percent(30));

  EXPECT_EQ(Length::Fixed(20).Blend(pixels, -2, kAll), Length::Fixed(-10));
  EXPECT_EQ(
      Length::Fixed(20).Blend(pixels, -2, Length::ValueRange::kNonNegative),
      Length::Fixed(0));
}

TEST(LengthTest, BlendWithInfiniteProgressShouldNotCrash) {
  const Length result = Length::Fixed(100).Blend(
      Length::Fixed(0), std::numeric_limits<double>::infinity(),
      Length::ValueRange::kAll);
  EXPECT_TRUE(std::isfinite(result.Pixels()));
}

TEST(LengthTest, ZoomExpression) {
  // Original: min(10px, 10%)
  // Factor: 2.0
  {
    Length original = CreateLength(Min({Value(ten_px), Value(ten_percent)}));
    Length zoomed = original.Zoom(2);
    EXPECT_EQ(10.0f, zoomed.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(20.0f, zoomed.GetCalculationValue().Evaluate(200));
    EXPECT_EQ(20.0f, zoomed.GetCalculationValue().Evaluate(400));
  }

  // Original: max(10px, 10%)
  // Factor: 0.5
  {
    Length original = CreateLength(Max({Value(ten_px), Value(ten_percent)}));
    Length zoomed = original.Zoom(0.5);
    EXPECT_EQ(5.0f, zoomed.GetCalculationValue().Evaluate(25));
    EXPECT_EQ(5.0f, zoomed.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(10.0f, zoomed.GetCalculationValue().Evaluate(100));
  }
}

TEST(LengthTest, SubtractExpressionFromOneHundredPercent) {
  // min(10px, 20%)
  {
    Length original = CreateLength(Min({Value(ten_px), Value(twenty_percent)}));
    Length result = original.SubtractFromOneHundredPercent();
    EXPECT_EQ(20.0f, result.GetCalculationValue().Evaluate(25));
    EXPECT_EQ(40.0f, result.GetCalculationValue().Evaluate(50));
    EXPECT_EQ(90.0f, result.GetCalculationValue().Evaluate(100));
  }

  // max(20px, 10%)
  {
    Length original = CreateLength(Max({Value(twenty_px), Value(ten_percent)}));
    Length result = original.SubtractFromOneHundredPercent();
    EXPECT_EQ(80.0f, result.GetCalculationValue().Evaluate(100));
    EXPECT_EQ(180.0f, result.GetCalculationValue().Evaluate(200));
    EXPECT_EQ(360.0f, result.GetCalculationValue().Evaluate(400));
  }
}

TEST(LengthTest, SimplifiedExpressionFromComparisonCreation) {
  // min(10px, 20px, 30px)
  {
    Length original =
        CreateLength(Min({Value(ten_px), Value(twenty_px), Value(thirty_px)}));
    Length zoomed = original.Zoom(1);
    // If it was not simplified, DCHECK fails in
    // CalculationValue::GetPixelsAndPercent.
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(10.0f, result.pixels);
  }

  // max(10px, 20px, 30px)
  {
    Length original =
        CreateLength(Max({Value(ten_px), Value(twenty_px), Value(thirty_px)}));
    Length zoomed = original.Zoom(1);
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(30.0f, result.pixels);
  }
}

// Non-simplified and simplified CalculationOperationNode creation
// with CalculationOperator::kMultiply should return the same evaluation result.
TEST(LengthTest, MultiplyPixelsAndPercent) {
  // Multiply (20px + 10%) by 2
  Length non_simplified =
      CreateLength(Multiply(Value(twenty_px_ten_percent), 2));
  const auto& non_simplified_calc_value = non_simplified.GetCalculationValue();
  EXPECT_TRUE(non_simplified_calc_value.IsExpression());
  float result_for_non_simplified =
      non_simplified_calc_value.GetOrCreateExpression()->Evaluate(100, {});
  EXPECT_EQ(60.0f, result_for_non_simplified);

  Length simplified = CreateLength(CalculationOperationNode::CreateSimplified(
      Operands({Value(twenty_px_ten_percent),
                base::MakeRefCounted<CalculationNumberNode>(2)}),
      CalculationOperator::kMultiply));
  const auto& simplified_calc_value = simplified.GetCalculationValue();
  EXPECT_FALSE(simplified_calc_value.IsExpression());
  float result_for_simplified = simplified_calc_value.Evaluate(100);
  EXPECT_EQ(60.0f, result_for_simplified);
}

TEST(LengthTest, ZoomToOperation) {
  // Add 10px + 20px
  {
    Length original = CreateLength(Add(Value(ten_px), Value(twenty_px)));
    Length zoomed = original.Zoom(1);
    // If it was not simplified, DCHECK fails in
    // CalculationValue::GetPixelsAndPercent.
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(30.0f, result.pixels);
  }

  // Subtract 20px - 10px
  {
    Length original = CreateLength(Subtract(Value(twenty_px), Value(ten_px)));
    Length zoomed = original.Zoom(1);
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(10.0f, result.pixels);
  }

  // Multiply 30px by 3
  {
    Length original = CreateLength(Multiply(Value(thirty_px), 3));
    Length zoomed = original.Zoom(1);
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(90.0f, result.pixels);
  }

  // min(10px, 20px, 30px) with zoom by 2
  {
    Length original =
        CreateLength(Min({Value(ten_px), Value(twenty_px), Value(thirty_px)}));
    Length zoomed = original.Zoom(2);
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(20.0f, result.pixels);
  }

  // max(10px, 20px, 30px) with zoom by 2
  {
    Length original =
        CreateLength(Max({Value(ten_px), Value(twenty_px), Value(thirty_px)}));
    Length zoomed = original.Zoom(2);
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(60.0f, result.pixels);
  }

  // clamp(10px, 20px, 30px) with zoom by 2
  {
    Length original = CreateLength(
        Clamp({Value(ten_px), Value(twenty_px), Value(thirty_px)}));
    Length zoomed = original.Zoom(2);
    auto result = zoomed.GetCalculationValue().GetPixelsAndPercent();
    EXPECT_EQ(40.0f, result.pixels);
  }
}

TEST(LengthTest, Add) {
  // 1px + 1px = 2px
  EXPECT_EQ(2.0f, Length::Fixed(1).Add(Length::Fixed(1)).Pixels());

  // 1px + 0px = 1px
  EXPECT_EQ(1.0f, Length::Fixed(1).Add(Length::Fixed(0)).Pixels());

  // 0px + 1px = 1px
  EXPECT_EQ(1.0f, Length::Fixed(0).Add(Length::Fixed(1)).Pixels());

  // 1% + 1% = 2%
  EXPECT_EQ(2.0f, Length::Percent(1).Add(Length::Percent(1)).Percent());

  // 1% + 0% = 1%
  EXPECT_EQ(1.0f, Length::Percent(1).Add(Length::Percent(0)).Percent());

  // 0% + 1% = 1%
  EXPECT_EQ(1.0f, Length::Percent(0).Add(Length::Percent(1)).Percent());

  // 1px + 10% = calc(1px + 10%) = 2px (for a max_value of 10)
  EXPECT_EQ(2.0f, Length::Fixed(1)
                      .Add(Length::Percent(10))
                      .GetCalculationValue()
                      .Evaluate(10));

  // 10% + 1px = calc(10% + 1px) = 2px (for a max_value of 10)
  EXPECT_EQ(2.0f, Length::Percent(10)
                      .Add(Length::Fixed(1))
                      .GetCalculationValue()
                      .Evaluate(10));

  // 1px + calc(10px * 3) = 31px
  const Length non_simplified = CreateLength(Multiply(Value(ten_px), 3));
  EXPECT_EQ(
      31.0f,
      Length::Fixed(1).Add(non_simplified).GetCalculationValue().Evaluate(123));

  // calc(10px * 3) + 1px = 31px
  EXPECT_EQ(
      31.0f,
      non_simplified.Add(Length::Fixed(1)).GetCalculationValue().Evaluate(123));
}

TEST(LengthTest, NanCensoring) {
  // round(up,1px,100%) resolved against a reference length of 0 will yield a
  // NaN. CalculationValue::Evaluate() will censor that NaN to zero since it's
  // the "top-level calculation".
  Length round_expr = CreateLength(
      RoundUp({Value(Length::Fixed(1).GetPixelsAndPercent()),
               Value(Length::Percent(100).GetPixelsAndPercent())}));
  float expr_result = round_expr.GetCalculationValue().Evaluate(0);
  EXPECT_TRUE(std::isfinite(expr_result));
  EXPECT_EQ(0.f, expr_result);
}

TEST(LengthTest, MoveConstructor) {
  // Move non-calculated length.
  {
    Length original = Length::Fixed(42.0f);
    Length moved(std::move(original));
    EXPECT_TRUE(moved.IsFixed());
    EXPECT_EQ(42.0f, moved.Pixels());
    EXPECT_FALSE(moved.Quirk());
    EXPECT_TRUE(original.IsAuto());
    EXPECT_FALSE(original.Quirk());
  }

  // Move calculated length.
  {
    Length original = CreateLength(Value(ten_px));
    EXPECT_TRUE(original.IsCalculated());
    EXPECT_TRUE(original.GetCalculationValue().HasOneRef());

    Length moved(std::move(original));
    EXPECT_TRUE(moved.IsCalculated());
    EXPECT_TRUE(moved.GetCalculationValue().HasOneRef());
    EXPECT_TRUE(original.IsAuto());
    EXPECT_FALSE(original.Quirk());
  }
}

TEST(LengthTest, MoveAssignment) {
  // Self-move.
  {
    Length len = Length::Fixed(42.0f);
    len = std::move(*&len);
    EXPECT_TRUE(len.IsFixed());
    EXPECT_EQ(42.0f, len.Pixels());

    Length calc = CreateLength(Value(ten_px));
    EXPECT_TRUE(calc.GetCalculationValue().HasOneRef());
    calc = std::move(*&calc);
    EXPECT_TRUE(calc.IsCalculated());
    EXPECT_TRUE(calc.GetCalculationValue().HasOneRef());
  }

  // Move primitive into primitive.
  {
    Length dst = Length::Auto();
    Length src = Length::Percent(50.0f);
    dst = std::move(src);
    EXPECT_TRUE(dst.IsPercent());
    EXPECT_EQ(50.0f, dst.Percent());
    EXPECT_TRUE(src.IsAuto());
  }

  // Move calculated into primitive.
  {
    Length dst = Length::Fixed(10.0f);
    Length src = CreateLength(Value(ten_px));
    EXPECT_TRUE(src.GetCalculationValue().HasOneRef());

    dst = std::move(src);
    EXPECT_TRUE(dst.IsCalculated());
    EXPECT_TRUE(dst.GetCalculationValue().HasOneRef());
    EXPECT_TRUE(src.IsAuto());
  }

  // Move primitive into calculated (releases old calculation handle).
  {
    Length dst = CreateLength(Value(ten_px));
    Length extra_ref = dst;
    EXPECT_FALSE(dst.GetCalculationValue().HasOneRef());

    Length src = Length::Fixed(20.0f);
    dst = std::move(src);
    EXPECT_TRUE(dst.IsFixed());
    EXPECT_EQ(20.0f, dst.Pixels());
    EXPECT_TRUE(extra_ref.GetCalculationValue().HasOneRef());
    EXPECT_TRUE(src.IsAuto());
  }

  // Move calculated into calculated (releases old handle, transfers new).
  {
    Length dst = CreateLength(Value(ten_px));
    Length dst_ref = dst;
    EXPECT_FALSE(dst.GetCalculationValue().HasOneRef());

    Length src = CreateLength(Value(twenty_px));
    EXPECT_TRUE(src.GetCalculationValue().HasOneRef());

    dst = std::move(src);
    EXPECT_TRUE(dst.IsCalculated());
    EXPECT_TRUE(dst.GetCalculationValue().HasOneRef());
    EXPECT_TRUE(dst_ref.GetCalculationValue().HasOneRef());
    EXPECT_TRUE(src.IsAuto());
  }
}

TEST(LengthTest, CopyAssignment) {
  // Self-copy.
  {
    Length len = Length::Fixed(42.0f);
    len = *&len;
    EXPECT_TRUE(len.IsFixed());
    EXPECT_EQ(42.0f, len.Pixels());

    Length calc = CreateLength(Value(ten_px));
    EXPECT_TRUE(calc.GetCalculationValue().HasOneRef());
    calc = *&calc;
    EXPECT_TRUE(calc.IsCalculated());
    EXPECT_TRUE(calc.GetCalculationValue().HasOneRef());
  }

  // Fast path (primitive to primitive).
  {
    Length a = Length::Fixed(10.0f);
    Length b = Length::Percent(20.0f);
    a = b;
    EXPECT_TRUE(a.IsPercent());
    EXPECT_EQ(20.0f, a.Percent());
  }

  // Slow path (calculated refcount maintenance).
  {
    Length c1 = CreateLength(Value(ten_px));
    EXPECT_TRUE(c1.GetCalculationValue().HasOneRef());

    Length c2 = Length::Fixed(5.0f);
    c2 = c1;
    EXPECT_TRUE(c2.IsCalculated());
    EXPECT_FALSE(c1.GetCalculationValue().HasOneRef());
    EXPECT_FALSE(c2.GetCalculationValue().HasOneRef());

    c2 = Length::Auto();
    EXPECT_TRUE(c1.GetCalculationValue().HasOneRef());
  }
}

TEST(LengthTest, GeometryEquality) {
  // LengthBox equality including self-identity fast-path.
  {
    LengthBox box1(Length::Fixed(1), Length::Fixed(2), Length::Fixed(3),
                   Length::Fixed(4));
    EXPECT_TRUE(box1 == box1);

    LengthBox box2(Length::Fixed(1), Length::Fixed(2), Length::Fixed(3),
                   Length::Fixed(4));
    EXPECT_TRUE(box1 == box2);

    LengthBox box3(Length::Fixed(1), Length::Fixed(2), Length::Fixed(3),
                   Length::Fixed(5));
    EXPECT_FALSE(box1 == box3);
  }

  // LengthSize equality including self-identity fast-path.
  {
    LengthSize size1(Length::Fixed(10), Length::Percent(20));
    EXPECT_TRUE(size1 == size1);

    LengthSize size2(Length::Fixed(10), Length::Percent(20));
    EXPECT_TRUE(size1 == size2);

    LengthSize size3(Length::Fixed(10), Length::Percent(30));
    EXPECT_FALSE(size1 == size3);
  }
}

TEST(LengthFunctionsTest, OutOfRangePercentage) {
  const Length max = Length::Percent(std::numeric_limits<float>::max());
  EXPECT_TRUE(std::isfinite(FloatValueForLength(max, 800)));
}

TEST(LengthFunctionsTest, OutOfRangeValuesStayFinite) {
  constexpr float kMax = std::numeric_limits<float>::max();
  EXPECT_EQ(Length::Fixed(1e300).Pixels(), kMax);
  EXPECT_EQ(Length::Fixed(-1e300).Pixels(), -kMax);
  const Length calculated(base::MakeRefCounted<CalculationValue>(
      PixelsAndPercent{.pixels = kMax,
                       .percent = 100,
                       .has_explicit_pixels = true,
                       .has_explicit_percent = true},
      Length::ValueRange::kAll));
  EXPECT_EQ(FloatValueForLength(calculated, kMax), kMax);
}

TEST(LengthFunctionsTest, TruncateToLayoutUnit) {
  EXPECT_EQ(TruncateToLayoutUnit(16), 16.0f);
  EXPECT_EQ(TruncateToLayoutUnit(16.1f), 16.09375f);
  EXPECT_EQ(TruncateToLayoutUnit(-16.1f), -16.09375f);
  EXPECT_EQ(TruncateToLayoutUnit(0.015f), 0.0f);
}

TEST(LengthFunctionsTest, LayoutUnitsOfEachLength) {
  const LayoutUnit size(200);
  EXPECT_EQ(ValueForLength(Length::Fixed(3.5), size), LayoutUnit(3.5));
  EXPECT_EQ(ValueForLength(Length::Percent(25), size), LayoutUnit(50));
  EXPECT_EQ(ValueForLength(Length::Auto(), size), size);
  EXPECT_EQ(ValueForLength(Length::Stretch(), size), size);
  EXPECT_EQ(MinimumValueForLength(Length::Auto(), size), LayoutUnit());
  EXPECT_EQ(MinimumValueForLength(Length::Stretch(), size), LayoutUnit());
  EXPECT_EQ(MinimumValueForLength(Length::Percent(25), size), LayoutUnit(50));
  EXPECT_EQ(
      ValueForLength(CreateLength(Min({Value(twenty_px), Value(ten_percent)})),
                     LayoutUnit(100)),
      LayoutUnit(10));
  // What is less than a 64th of a pixel is cut off, towards zero.
  EXPECT_EQ(ValueForLength(Length::Fixed(0.999), size),
            LayoutUnit::FromRawValue(63));
  EXPECT_EQ(ValueForLength(Length::Fixed(-0.999), size),
            LayoutUnit::FromRawValue(-63));
}

TEST(LengthFunctionsTest, PixelsOfEachLength) {
  EXPECT_EQ(FloatValueForLength(Length::Fixed(3), 200), 3.0f);
  EXPECT_EQ(FloatValueForLength(Length::Percent(25), 200), 50.0f);
  EXPECT_EQ(FloatValueForLength(Length::Auto(), 200), 200.0f);
  EXPECT_EQ(FloatValueForLength(Length::Stretch(), 200), 200.0f);
  EXPECT_EQ(FloatValueForLength(
                CreateLength(Min({Value(twenty_px), Value(ten_percent)})), 100),
            10.0f);
  EXPECT_TRUE(
      SizeForLengthSize(LengthSize(Length::Percent(50), Length::Fixed(5)),
                        gfx::SizeF(10, 20)) == gfx::SizeF(5, 5));
  EXPECT_TRUE(
      PointForLengthPoint(LengthPoint(Length::Percent(50), Length::Percent(10)),
                          gfx::SizeF(10, 20)) == gfx::PointF(5, 2));
}

}  // namespace mitto
