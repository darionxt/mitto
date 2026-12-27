// Copyright 2016 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2014 Google Inc. All rights reserved.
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
// THIS SOFTWARE IS PROVIDED BY APPLE INC. AND ITS CONTRIBUTORS ``AS IS''
// AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
// THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL APPLE INC. OR ITS CONTRIBUTORS
// BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
// CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
// SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
// INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
// CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
// ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF
// THE POSSIBILITY OF SUCH DAMAGE.
//
// The tests of rotations and of lists of transform functions that go over into
// each other or add up, most of which are Blink's.
//
// Upstream: third_party/blink/renderer/platform/transforms/rotation_test.cc
// Upstream: third_party/blink/renderer/platform/transforms/transform_operations_test.cc

#include "mitto/style/transform_blending.h"

#include <cmath>
#include <variant>

#include "base/numerics/angle_conversions.h"
#include "mitto/css/css_value.h"
#include "mitto/css/css_value_id.h"
#include "mitto/style/length.h"
#include "mitto/style/rotation.h"
#include "mitto/style/transform_operations.h"
#include "mitto/test/unit_test.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/size_f.h"
#include "ui/gfx/geometry/transform.h"
#include "ui/gfx/geometry/vector3d_f.h"

namespace mitto {

namespace {

using Operation = TransformOperation;

constexpr gfx::SizeF kBox(100, 100);

void ExpectRotation(const Rotation& actual,
                    const gfx::Vector3dF& axis,
                    double angle) {
  SCOPED_TRACE(actual.axis.ToString());
  EXPECT_TRUE((actual.axis - axis).Length() < 1e-6);
  EXPECT_TRUE(std::abs(actual.angle - angle) < 1e-4);
}

gfx::Vector3dF Normalized(float x, float y, float z) {
  gfx::Vector3dF axis(x, y, z);
  axis.GetNormalized(&axis);
  return axis;
}

Operation Translate(const Length& x, const Length& y) {
  return Operation(CssValueId::kTranslate,
                   Operation::Translate{.x = x, .y = y});
}

Operation Rotate(double angle) {
  return Operation(CssValueId::kRotate, Operation::Rotate{.angle = angle});
}

Operation Scale(double factor) {
  return Operation(CssValueId::kScale,
                   Operation::Scale{.x = factor, .y = factor});
}

Operation Matrix(double a, double b, double c, double d, double e, double f) {
  return Operation(
      CssValueId::kMatrix,
      Operation::Matrix{.matrix = gfx::Transform::Affine(a, b, c, d, e, f)});
}

}  // namespace

TEST(RotationTest, CommonAxis) {
  const Rotation third = {.axis = {1, 2, 3}, .angle = 100};
  const gfx::Vector3dF axis = Normalized(1, 2, 3);
  // One without an axis or an angle takes the other's.
  ExpectRotation(Slerp(Rotation(), third, 0.25), axis, 25);
  ExpectRotation(Slerp(third, Rotation(), 0.25), axis, 75);
  ExpectRotation(Slerp({.axis = {0, 0, 0}, .angle = 100}, third, 0.25), axis,
                 25);
  ExpectRotation(Slerp({.axis = {3, 2, 1}, .angle = 0}, third, 0.25), axis, 25);
  ExpectRotation(Slerp({.axis = {1, 2, 3}, .angle = 50}, third, 0.5), axis, 75);
  ExpectRotation(Slerp({.axis = {2, 4, 6}, .angle = 50}, third, 0.5), axis, 75);
}

TEST(RotationTest, Add) {
  ExpectRotation(AddRotations({.axis = {1, 0, 0}, .angle = 60},
                              {.axis = {1, 0, 0}, .angle = 30}),
                 {1, 0, 0}, 90);
  ExpectRotation(AddRotations({.axis = {0, 0, 1}, .angle = 60},
                              {.axis = {0, 0, 1}, .angle = 30}),
                 {0, 0, 1}, 90);

  const gfx::Vector3dF axis = Normalized(1, 1, 1);
  ExpectRotation(AddRotations({.axis = {1, 0, 0}, .angle = 90},
                              {.axis = {0, 1, 0}, .angle = 90}),
                 axis, 120);
  ExpectRotation(AddRotations({.axis = {0, 1, 0}, .angle = 90},
                              {.axis = {0, 0, 1}, .angle = 90}),
                 axis, 120);
  ExpectRotation(AddRotations({.axis = {0, 0, 1}, .angle = 90},
                              {.axis = {1, 0, 0}, .angle = 90}),
                 axis, 120);
}

TEST(RotationTest, Slerp) {
  ExpectRotation(Slerp({.axis = {1, 0, 0}, .angle = 30},
                       {.axis = {1, 0, 0}, .angle = 60}, 0.5),
                 {1, 0, 0}, 45);
  ExpectRotation(Slerp({.axis = {1, 0, 0}, .angle = 90},
                       {.axis = {0, 1, 0}, .angle = 90}, 0.5),
                 Normalized(1, 1, 0), base::RadToDeg(std::acos(1.0 / 3.0)));
}

// Two lists that end in different functions, one of which goes by the box, only
// have a matrix for a box.
TEST(TransformBlendingTest, MatricesThatWaitForTheBox) {
  const TransformOperations from = {
      Translate(Length::Percent(100), Length::Fixed(0))};
  const TransformOperations to = {Rotate(90)};

  // As translateX(50%) rotate(45deg).
  const TransformOperations blended = BlendTransforms(from, to, 0.5);
  ASSERT_EQ(blended.size(), 1u);
  EXPECT_TRUE(
      std::holds_alternative<Operation::Interpolated>(blended[0].parts));
  EXPECT_TRUE(blended[0].DependsOnBoxSize());
  EXPECT_TRUE(blended[0].Is3dFunction());

  // Its value is the matrix for a box, which has no translation if it is empty.
  EXPECT_EQ(blended[0].Value(/*zoom=*/1, kBox)->CssText(),
            MatrixValue(TransformOf(blended, kBox), /*zoom=*/1)->CssText());
  EXPECT_EQ(blended[0].Value(/*zoom=*/1, gfx::SizeF())->CssText(),
            MatrixValue(TransformOf(TransformOperations{Rotate(45)}, kBox),
                        /*zoom=*/1)
                ->CssText());

  // It goes over into nothing as any other does, in both directions.
  const gfx::Transform expected = TransformOf(
      TransformOperations{Translate(Length::Percent(12.5), Length::Fixed(0)),
                          Rotate(11.25)},
      kBox);
  EXPECT_TRUE(TransformOf(BlendTransforms({}, blended, 0.25), kBox)
                  .ApproximatelyEqual(expected, 1e-5f));
  EXPECT_TRUE(TransformOf(BlendTransforms(blended, {}, 0.75), kBox)
                  .ApproximatelyEqual(expected, 1e-5f));
}

// Animations that add to one another each put what is below into both of their
// lists. A copy of it for each would be 2 to the power of 40 of them here.
TEST(TransformBlendingTest, MatricesThatWaitForTheBoxAreShared) {
  const auto stack = [](int layers) {
    TransformOperations result = BlendTransforms(
        {Translate(Length::Percent(100), Length::Fixed(0))}, {Scale(2)}, 0.5);
    for (int i = 0; i < layers; ++i) {
      TransformOperations from = result;
      from.push_back(Rotate(0));
      TransformOperations to = std::move(result);
      to.push_back(Rotate(90));
      result = {BlendTransforms(from, to, 0.5)[0]};
    }
    return result;
  };
  const TransformOperations high = stack(40);
  const TransformOperations copy = high;
  EXPECT_TRUE(copy == high);
  EXPECT_TRUE(copy[0].DependsOnBoxSize());

  EXPECT_TRUE(stack(3) == stack(3));
  EXPECT_FALSE(stack(3) == stack(4));
  // What goes over into itself stays as it is.
  EXPECT_TRUE(TransformOf(stack(3), kBox)
                  .ApproximatelyEqual(TransformOf(stack(0), kBox), 1e-5f));
}

TEST(TransformBlendingTest, OnlyWhatDoesNotMatchWaitsForTheBox) {
  const TransformOperations from = {
      Translate(Length::Percent(100), Length::Fixed(0)), Rotate(180)};
  const TransformOperations to = {
      Translate(Length::Fixed(0), Length::Percent(50)), Scale(2)};
  const TransformOperations blended = BlendTransforms(from, to, 0.5);
  ASSERT_EQ(blended.size(), 2u);
  EXPECT_TRUE(blended[0] ==
              Translate(Length::Percent(50), Length::Percent(25)));

  // scale(1.5) rotate(90deg)
  EXPECT_EQ(blended[1].function, CssValueId::kMatrix3d);
  EXPECT_FALSE(blended[1].DependsOnBoxSize());
  EXPECT_TRUE(std::get<Operation::Matrix>(blended[1].parts)
                  .matrix.ApproximatelyEqual(
                      gfx::Transform::Affine(0, 1.5, -1.5, 0, 0, 0), 1e-5f));
}

TEST(TransformBlendingTest, MatricesThatCannotBeTakenApart) {
  const TransformOperations flat = {Matrix(0, 0, 0, 0, 10, 0)};
  const TransformOperations plain = {Matrix(1, 0, 0, 1, 20, 0)};
  EXPECT_TRUE(BlendTransforms(flat, plain, 0.4) == flat);
  EXPECT_TRUE(BlendTransforms(flat, plain, 0.5) == plain);
  EXPECT_TRUE(BlendTransforms(flat, {Scale(2)}, 0.4) == flat);
  EXPECT_TRUE(AccumulateTransforms(flat, plain) == plain);
}

TEST(TransformBlendingTest, ListsThatBlendWithoutAJump) {
  const TransformOperations flat = {Matrix(0, 0, 0, 0, 10, 0)};
  const TransformOperations plain = {Matrix(1, 0, 0, 1, 20, 0)};
  EXPECT_TRUE(CanSmoothlyBlendTransforms({}, plain));
  EXPECT_TRUE(CanSmoothlyBlendTransforms({Rotate(90)}, plain));
  EXPECT_FALSE(CanSmoothlyBlendTransforms(flat, plain));
  EXPECT_FALSE(CanSmoothlyBlendTransforms({}, flat));
  // Functions that match need no matrix, but others make one.
  EXPECT_TRUE(CanSmoothlyBlendTransforms({Scale(0)}, {Scale(2)}));
  EXPECT_FALSE(CanSmoothlyBlendTransforms({Scale(0)}, {Rotate(90)}));
}

TEST(TransformBlendingTest, ZoomedLengths) {
  EXPECT_TRUE(
      ZoomTransforms({Translate(Length::Fixed(10), Length::Percent(5)),
                      Rotate(90), Matrix(1, 0, 0, 1, 20, 0)},
                     2) ==
      TransformOperations({Translate(Length::Fixed(20), Length::Percent(5)),
                           Rotate(90), Matrix(1, 0, 0, 1, 40, 0)}));

  // Of a matrix that waits for the box, those in its lists.
  const auto halfway = [](float x) {
    return BlendTransforms({Translate(Length::Fixed(x), Length::Percent(5))},
                           {Rotate(90)}, 0.5);
  };
  ASSERT_TRUE(halfway(10)[0].DependsOnBoxSize());
  EXPECT_TRUE(ZoomTransforms(halfway(10), 2) == halfway(20));
}

TEST(TransformBlendingTest, VeryLargeMatrixShouldNotCrash) {
  BlendTransforms({Matrix(1.8e+300, 1.8e+300, 0, -1, 0, -1)}, {}, 0.5);
}

// Only the transform attribute of SVG has such functions.
TEST(TransformBlendingTest, RotationsAroundAPoint) {
  const auto rotate = [](double angle, float x, float y) {
    return Operation(
        CssValueId::kRotate,
        Operation::Rotate{.angle = angle, .origin = gfx::PointF(x, y)});
  };
  EXPECT_TRUE(BlendTransforms({rotate(0, 0, 0)}, {rotate(90, 10, 20)}, 0.5) ==
              TransformOperations{rotate(45, 5, 10)});
  // One without a point is of another kind.
  EXPECT_EQ(BlendTransforms({Rotate(0)}, {rotate(90, 10, 20)}, 0.5)[0].function,
            CssValueId::kMatrix3d);
}

}  // namespace mitto
