// Copyright 2022 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The tests of the nodes of a calculated length, which are Blink's.
//
// Upstream: third_party/blink/renderer/platform/geometry/calculation_expression_node_test.cc

#include "mitto/style/calculation_expression_node.h"

#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/style/length.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Operands = CalculationOperationNode::Operands;

constexpr float kMaxFloat = std::numeric_limits<float>::max();

scoped_refptr<const CalculationOperationNode> BuildOperationNode(
    const std::vector<float>& numbers,
    CalculationOperator op) {
  Operands operands;
  for (const float number : numbers) {
    operands.push_back(base::MakeRefCounted<CalculationNumberNode>(number));
  }
  return base::MakeRefCounted<CalculationOperationNode>(std::move(operands),
                                                        op);
}

}  // namespace

TEST(CalculationOperationNodeTest, Comparison) {
  const auto operation1 =
      BuildOperationNode({13.f, 17.f}, CalculationOperator::kMax);
  const auto operation2 =
      BuildOperationNode({17.f, 13.f}, CalculationOperator::kMax);
  const auto operation3 =
      BuildOperationNode({17.f, 13.f}, CalculationOperator::kMax);

  EXPECT_EQ(operation1->Evaluate(kMaxFloat, {}),
            operation2->Evaluate(kMaxFloat, {}));
  EXPECT_EQ(*operation2, *operation3);
}

TEST(CalculationOperationNodeTest, SteppedValueFunctions) {
  const auto operation_nearest_1_1 =
      BuildOperationNode({1, 1}, CalculationOperator::kRoundNearest);
  const auto operation_mod_1_1 =
      BuildOperationNode({1, 1}, CalculationOperator::kMod);
  const auto operation_rem_1_1 =
      BuildOperationNode({1, 1}, CalculationOperator::kRem);
  const auto operation_mod_18_5 =
      BuildOperationNode({18, 5}, CalculationOperator::kMod);
  const auto operation_mod_17_5 =
      BuildOperationNode({17, 5}, CalculationOperator::kMod);

  Operands operands_rem_two_mods;
  operands_rem_two_mods.push_back(operation_mod_18_5);
  operands_rem_two_mods.push_back(operation_mod_17_5);
  const auto operation_rem_two_mods =
      base::MakeRefCounted<CalculationOperationNode>(
          std::move(operands_rem_two_mods), CalculationOperator::kRem);

  EXPECT_EQ(operation_nearest_1_1->Evaluate(kMaxFloat, {}), 1.f);
  EXPECT_EQ(operation_mod_1_1->Evaluate(kMaxFloat, {}), 0.f);
  EXPECT_EQ(operation_rem_1_1->Evaluate(kMaxFloat, {}), 0.f);
  EXPECT_EQ(operation_rem_two_mods->Evaluate(kMaxFloat, {}), 1.f);
}

TEST(CalculationOperationNodeTest, ExponentialFunctions) {
  EXPECT_EQ(BuildOperationNode({3.f, 4.f}, CalculationOperator::kHypot)
                ->Evaluate(kMaxFloat, {}),
            5.f);
  EXPECT_EQ(BuildOperationNode({3e37f, 4e37f}, CalculationOperator::kHypot)
                ->Evaluate(kMaxFloat, {}),
            5e37f);
  EXPECT_EQ(BuildOperationNode({8e-46f, 15e-46f}, CalculationOperator::kHypot)
                ->Evaluate(kMaxFloat, {}),
            17e-46f);
  EXPECT_EQ(
      BuildOperationNode({6e37f, 6e37f, 17e37}, CalculationOperator::kHypot)
          ->Evaluate(kMaxFloat, {}),
      19e37f);
  EXPECT_EQ(BuildOperationNode({-3.f, 4.f}, CalculationOperator::kHypot)
                ->Evaluate(kMaxFloat, {}),
            5.f);
  EXPECT_EQ(BuildOperationNode({-3.f, -4.f}, CalculationOperator::kHypot)
                ->Evaluate(kMaxFloat, {}),
            5.f);
  EXPECT_EQ(BuildOperationNode({-0.f, +0.f}, CalculationOperator::kHypot)
                ->Evaluate(kMaxFloat, {}),
            +0.f);
  EXPECT_EQ(
      BuildOperationNode({6e37f, -6e37f, -17e37}, CalculationOperator::kHypot)
          ->Evaluate(kMaxFloat, {}),
      19e37f);
}

TEST(CalculationOperationNodeTest, SignRelatedFunctionsPixelsAndPercent) {
  const auto pixels_and_percent_node =
      base::MakeRefCounted<CalculationPixelsAndPercentNode>(
          PixelsAndPercent{-100.0f, -100.0f, true, true});
  Operands children;
  children.push_back(pixels_and_percent_node);
  const auto pixels_and_percent_operation_abs =
      CalculationOperationNode::CreateSimplified(std::move(children),
                                                 CalculationOperator::kAbs);
  EXPECT_TRUE(pixels_and_percent_operation_abs->kind() ==
              CalculationExpressionNode::Kind::kOperation);
  EXPECT_EQ(pixels_and_percent_operation_abs->Evaluate(100.0f, {}), 200.0f);
}

TEST(CalculationOperationNodeTest, SignRelatedFunctionsPixelsAndZeroPercent) {
  const auto pixels_and_zero_percent_node =
      base::MakeRefCounted<CalculationPixelsAndPercentNode>(
          PixelsAndPercent{-100.0f, 0.0f, true, false});
  Operands children;
  children.push_back(pixels_and_zero_percent_node);
  const auto pixels_and_zero_percent_operation_sign =
      CalculationOperationNode::CreateSimplified(std::move(children),
                                                 CalculationOperator::kSign);
  EXPECT_TRUE(pixels_and_zero_percent_operation_sign->kind() ==
              CalculationExpressionNode::Kind::kNumber);
  EXPECT_EQ(pixels_and_zero_percent_operation_sign->Evaluate(kMaxFloat, {}),
            -1.0f);
}

TEST(CalculationOperationNodeTest, SignRelatedFunctionsPixelsOnly) {
  const auto pixels_node = base::MakeRefCounted<CalculationNumberNode>(-0.0f);
  Operands children;
  children.push_back(pixels_node);
  const auto pixels_operation_sign = CalculationOperationNode::CreateSimplified(
      std::move(children), CalculationOperator::kSign);
  EXPECT_TRUE(pixels_operation_sign->kind() ==
              CalculationExpressionNode::Kind::kOperation);
  EXPECT_TRUE(std::signbit(pixels_operation_sign->Evaluate(kMaxFloat, {})));
}

TEST(CalculationOperationNodeTest, SignRelatedFunctions) {
  const auto operation_abs_1 =
      BuildOperationNode({1.0f}, CalculationOperator::kAbs);
  const auto operation_abs_minus_1 =
      BuildOperationNode({-1.0f}, CalculationOperator::kAbs);
  const auto operation_abs_minus_0 =
      BuildOperationNode({-0.0f}, CalculationOperator::kAbs);
  const auto operation_sign_1 =
      BuildOperationNode({1.0f}, CalculationOperator::kSign);
  const auto operation_sign_minus_1 =
      BuildOperationNode({-1.0f}, CalculationOperator::kSign);
  const auto operation_sign_0 =
      BuildOperationNode({0.0f}, CalculationOperator::kSign);
  const auto operation_sign_minus_0 =
      BuildOperationNode({-0.0f}, CalculationOperator::kSign);

  EXPECT_EQ(operation_abs_1->Evaluate(kMaxFloat, {}), 1.0f);
  EXPECT_EQ(operation_abs_minus_1->Evaluate(kMaxFloat, {}), 1.0f);
  EXPECT_EQ(operation_abs_minus_0->Evaluate(kMaxFloat, {}), 0.0f);
  EXPECT_EQ(operation_sign_1->Evaluate(kMaxFloat, {}), 1.0f);
  EXPECT_EQ(operation_sign_minus_1->Evaluate(kMaxFloat, {}), -1.0f);
  EXPECT_EQ(operation_sign_0->Evaluate(kMaxFloat, {}), 0.0f);
  EXPECT_TRUE(std::signbit(operation_sign_minus_0->Evaluate(kMaxFloat, {})));
}

TEST(CalculationOperationNodeTest, ExplicitPixelsAndPercent) {
  const auto node_1 = base::MakeRefCounted<CalculationPixelsAndPercentNode>(
      PixelsAndPercent{0.0f, -100.0f, false, true});
  const auto node_2 = base::MakeRefCounted<CalculationPixelsAndPercentNode>(
      PixelsAndPercent{100.0f, 0, true, false});
  const auto operation_node = CalculationOperationNode::CreateSimplified(
      {node_1, node_2}, CalculationOperator::kAdd);
  const auto* pixels_and_percent_node =
      DynamicTo<CalculationPixelsAndPercentNode>(*operation_node);
  EXPECT_TRUE(operation_node->kind() ==
              CalculationExpressionNode::Kind::kPixelsAndPercent);
  EXPECT_TRUE(pixels_and_percent_node->value().has_explicit_pixels);
  EXPECT_TRUE(pixels_and_percent_node->value().has_explicit_percent);
}

TEST(CalculationOperationNodeTest, NonExplicitPixelsAndPercent) {
  const auto node_1 = base::MakeRefCounted<CalculationPixelsAndPercentNode>(
      PixelsAndPercent{10.0f, 0, true, false});
  const auto node_2 = base::MakeRefCounted<CalculationPixelsAndPercentNode>(
      PixelsAndPercent{100.0f, 0, true, false});
  const auto operation_node = CalculationOperationNode::CreateSimplified(
      {node_1, node_2}, CalculationOperator::kAdd);
  const auto* pixels_and_percent_node =
      DynamicTo<CalculationPixelsAndPercentNode>(*operation_node);
  EXPECT_TRUE(operation_node->kind() ==
              CalculationExpressionNode::Kind::kPixelsAndPercent);
  EXPECT_TRUE(pixels_and_percent_node->value().has_explicit_pixels);
  EXPECT_FALSE(pixels_and_percent_node->value().has_explicit_percent);
}

TEST(CalculationOperationNodeTest, ProgressNotation) {
  EXPECT_EQ(BuildOperationNode({3.f, 0.f, 1.f}, CalculationOperator::kProgress)
                ->Evaluate(kMaxFloat, {}),
            1.f);
  EXPECT_EQ(
      BuildOperationNode({10.f, 5.f, 10.f}, CalculationOperator::kProgress)
          ->Evaluate(kMaxFloat, {}),
      1.f);
  EXPECT_TRUE(std::isnan(
      BuildOperationNode({0.f, 0.f, 0.f}, CalculationOperator::kProgress)
          ->Evaluate(kMaxFloat, {})));
}

TEST(CalculationOperationNodeTest, ColorChannelKeywordNode) {
  const auto node = base::MakeRefCounted<CalculationColorChannelNode>(
      ColorChannelKeyword::kAlpha);
  EXPECT_TRUE(node->kind() ==
              CalculationExpressionNode::Kind::kColorChannelKeyword);
  EXPECT_EQ(node->channel(), ColorChannelKeyword::kAlpha);
  EXPECT_EQ(node->Zoom(1), node);
}

TEST(CalculationOperationNodeTest, ColorChannelKeywordNode_Equals) {
  const auto node_1 = base::MakeRefCounted<CalculationColorChannelNode>(
      ColorChannelKeyword::kS);
  const auto node_1a = base::MakeRefCounted<CalculationColorChannelNode>(
      ColorChannelKeyword::kS);
  const auto node_2 = base::MakeRefCounted<CalculationColorChannelNode>(
      ColorChannelKeyword::kL);
  const auto node_3 = base::MakeRefCounted<CalculationNumberNode>(-0.5f);

  EXPECT_TRUE(*node_1 == *node_1a);
  EXPECT_FALSE(*node_1 == *node_2);
  EXPECT_FALSE(*node_1 == *node_3);
}

TEST(CalculationOperationNodeTest, ColorChannelKeywordNode_Evaluate) {
  const auto node_1 = base::MakeRefCounted<CalculationColorChannelNode>(
      ColorChannelKeyword::kH);
  const auto node_2 = base::MakeRefCounted<CalculationNumberNode>(0.5f);

  const auto operation_node = CalculationOperationNode::CreateSimplified(
      {node_1, node_2}, CalculationOperator::kMultiply);
  EvaluationInput evaluation_input;
  evaluation_input.color_channels = {{ColorChannelKeyword::kH, 120},
                                     {ColorChannelKeyword::kS, 0.3},
                                     {ColorChannelKeyword::kL, 0.6}};
  EXPECT_EQ(operation_node->Evaluate(kMaxFloat, evaluation_input), 60.f);

  // Test behavior when channel values are missing.
  EXPECT_EQ(operation_node->Evaluate(kMaxFloat, {}), 0.f);
}

}  // namespace mitto
