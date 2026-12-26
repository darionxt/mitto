// Copyright (c) 2013, Google Inc. All rights reserved.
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
// The tests of the easing functions, which are Blink's, but for those of the
// range of a function, which only its compositor asks for.
//
// Upstream: third_party/blink/renderer/platform/animation/timing_function_test.cc

#include "mitto/style/timing_function.h"

#include <cmath>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

using Function = scoped_refptr<const TimingFunction>;
using EaseType = CubicBezierTimingFunction::EaseType;
using StepPosition = StepsTimingFunction::StepPosition;
using enum TimingFunction::LimitDirection;

// Evaluate() where the function does not jump.
double Evaluate(const Function& function, double fraction) {
  return function->Evaluate(fraction, kRight);
}

bool IsNear(double expected, double value) {
  return std::abs(expected - value) <= 0.01;
}

void ExpectAllDiffer(const std::vector<Function>& functions) {
  for (const Function& a : functions) {
    for (const Function& b : functions) {
      if (a != b) {
        EXPECT_FALSE(*a == *b) << a->ToString() << b->ToString();
      }
    }
  }
}

TEST(TimingFunctionTest, LinearToString) {
  EXPECT_EQ(LinearTimingFunction::Shared()->ToString(), u"linear");
  EXPECT_EQ(
      LinearTimingFunction::Create({{0, 1}, {50, 2}, {100, 3}})->ToString(),
      u"linear(1 0%, 2 50%, 3 100%)");
}

TEST(TimingFunctionTest, CubicToString) {
  EXPECT_EQ(CubicBezierTimingFunction::Preset(EaseType::kEase)->ToString(),
            u"ease");
  EXPECT_EQ(CubicBezierTimingFunction::Preset(EaseType::kEaseIn)->ToString(),
            u"ease-in");
  EXPECT_EQ(CubicBezierTimingFunction::Preset(EaseType::kEaseOut)->ToString(),
            u"ease-out");
  EXPECT_EQ(CubicBezierTimingFunction::Preset(EaseType::kEaseInOut)->ToString(),
            u"ease-in-out");
  EXPECT_EQ(CubicBezierTimingFunction::Create(0.17, 0.67, 1, -1.73)->ToString(),
            u"cubic-bezier(0.17, 0.67, 1, -1.73)");
}

TEST(TimingFunctionTest, StepToString) {
  EXPECT_EQ(StepsTimingFunction::Create(1, StepPosition::kStart)->ToString(),
            u"steps(1, start)");
  EXPECT_EQ(StepsTimingFunction::Create(1, StepPosition::kEnd)->ToString(),
            u"steps(1)");
  EXPECT_EQ(StepsTimingFunction::Create(3, StepPosition::kStart)->ToString(),
            u"steps(3, start)");
  EXPECT_EQ(StepsTimingFunction::Create(5, StepPosition::kEnd)->ToString(),
            u"steps(5)");
}

TEST(TimingFunctionTest, Equality) {
  const std::vector<Function> functions = {
      LinearTimingFunction::Shared(),
      LinearTimingFunction::Create({{0, 1}, {100, 1}}),
      LinearTimingFunction::Create({{0, 1.1}, {100, 1}}),
      LinearTimingFunction::Create({{0, 1}, {50, .5}, {100, 1}}),
      CubicBezierTimingFunction::Preset(EaseType::kEaseIn),
      CubicBezierTimingFunction::Preset(EaseType::kEaseOut),
      CubicBezierTimingFunction::Preset(EaseType::kEaseInOut),
      // The numbers of ease-in.
      CubicBezierTimingFunction::Create(0.42, 0.0, 1.0, 1.0),
      CubicBezierTimingFunction::Create(0.17, 0.67, 1, -1.73),
      StepsTimingFunction::Create(1, StepPosition::kStart),
      StepsTimingFunction::Create(1, StepPosition::kEnd),
      StepsTimingFunction::Create(5, StepPosition::kStart),
      StepsTimingFunction::Create(5, StepPosition::kEnd),
      StepsTimingFunction::Create(7, StepPosition::kStart),
      StepsTimingFunction::Create(7, StepPosition::kEnd),
  };
  ExpectAllDiffer(functions);

  EXPECT_TRUE(*LinearTimingFunction::Shared() ==
              *LinearTimingFunction::Shared());
  EXPECT_TRUE(*LinearTimingFunction::Create({{0, 1}, {100, 1}}) ==
              *LinearTimingFunction::Create({{0, 1}, {100, 1}}));
  EXPECT_TRUE(*CubicBezierTimingFunction::Preset(EaseType::kEaseIn) ==
              *CubicBezierTimingFunction::Preset(EaseType::kEaseIn));
  EXPECT_TRUE(*CubicBezierTimingFunction::Create(0.17, 0.67, 1, -1.73) ==
              *CubicBezierTimingFunction::Create(0.17, 0.67, 1, -1.73));
  EXPECT_TRUE(*StepsTimingFunction::Create(5, StepPosition::kStart) ==
              *StepsTimingFunction::Create(5, StepPosition::kStart));
}

TEST(TimingFunctionTest, LinearEvaluate) {
  for (const Function& function :
       {Function(LinearTimingFunction::Shared()),
        Function(LinearTimingFunction::Create({{0, 0}, {100, 1}}))}) {
    EXPECT_EQ(0.2, Evaluate(function, 0.2));
    EXPECT_EQ(0.6, Evaluate(function, 0.6));
    EXPECT_EQ(-0.2, Evaluate(function, -0.2));
    EXPECT_EQ(1.6, Evaluate(function, 1.6));
  }
  const Function complex =
      LinearTimingFunction::Create({{0, 0}, {50, 1}, {60, .5}, {100, 1}});
  EXPECT_EQ(.5, Evaluate(complex, .25));
  EXPECT_EQ(.5, Evaluate(complex, .6));
  EXPECT_EQ(.75, Evaluate(complex, .80));
  EXPECT_EQ(-.5, Evaluate(complex, -.25));
}

TEST(TimingFunctionTest, CubicEvaluate) {
  const Function ease = CubicBezierTimingFunction::Preset(EaseType::kEase);
  EXPECT_TRUE(IsNear(0.409, Evaluate(ease, 0.25)));
  EXPECT_TRUE(IsNear(0.802, Evaluate(ease, 0.50)));
  EXPECT_TRUE(IsNear(0.960, Evaluate(ease, 0.75)));

  const Function ease_in = CubicBezierTimingFunction::Preset(EaseType::kEaseIn);
  EXPECT_TRUE(IsNear(0.093, Evaluate(ease_in, 0.25)));
  EXPECT_TRUE(IsNear(0.315, Evaluate(ease_in, 0.50)));
  EXPECT_TRUE(IsNear(0.622, Evaluate(ease_in, 0.75)));

  const Function ease_out =
      CubicBezierTimingFunction::Preset(EaseType::kEaseOut);
  EXPECT_TRUE(IsNear(0.378, Evaluate(ease_out, 0.25)));
  EXPECT_TRUE(IsNear(0.685, Evaluate(ease_out, 0.50)));
  EXPECT_TRUE(IsNear(0.907, Evaluate(ease_out, 0.75)));

  const Function ease_in_out =
      CubicBezierTimingFunction::Preset(EaseType::kEaseInOut);
  EXPECT_TRUE(IsNear(0.129, Evaluate(ease_in_out, 0.25)));
  EXPECT_TRUE(IsNear(0.500, Evaluate(ease_in_out, 0.50)));
  EXPECT_TRUE(IsNear(0.871, Evaluate(ease_in_out, 0.75)));

  const Function custom =
      CubicBezierTimingFunction::Create(0.17, 0.67, 1, -1.73);
  EXPECT_TRUE(IsNear(0.034, Evaluate(custom, 0.25)));
  EXPECT_TRUE(IsNear(-0.217, Evaluate(custom, 0.50)));
  EXPECT_TRUE(IsNear(-0.335, Evaluate(custom, 0.75)));
}

TEST(TimingFunctionTest, StepsEvaluate) {
  const Function steps_timing_start =
      StepsTimingFunction::Create(1, StepPosition::kStart);
  EXPECT_EQ(-1.00, steps_timing_start->Evaluate(-1.10, kRight));
  EXPECT_EQ(0.00, steps_timing_start->Evaluate(-0.10, kRight));
  EXPECT_EQ(0.00, steps_timing_start->Evaluate(0.00, kLeft));
  EXPECT_EQ(1.00, steps_timing_start->Evaluate(0.00, kRight));
  EXPECT_EQ(1.00, steps_timing_start->Evaluate(0.20, kRight));
  EXPECT_EQ(1.00, steps_timing_start->Evaluate(0.60, kRight));
  EXPECT_EQ(1.00, steps_timing_start->Evaluate(1.00, kLeft));
  EXPECT_EQ(1.00, steps_timing_start->Evaluate(1.00, kRight));
  EXPECT_EQ(2.00, steps_timing_start->Evaluate(2.00, kLeft));
  EXPECT_EQ(3.00, steps_timing_start->Evaluate(2.00, kRight));

  const Function steps_timing_end =
      StepsTimingFunction::Create(1, StepPosition::kEnd);
  EXPECT_EQ(-2.00, steps_timing_end->Evaluate(-2.00, kRight));
  EXPECT_EQ(0.00, steps_timing_end->Evaluate(0.00, kLeft));
  EXPECT_EQ(0.00, steps_timing_end->Evaluate(0.00, kRight));
  EXPECT_EQ(0.00, steps_timing_end->Evaluate(0.20, kRight));
  EXPECT_EQ(0.00, steps_timing_end->Evaluate(0.60, kRight));
  EXPECT_EQ(0.00, steps_timing_end->Evaluate(1.00, kLeft));
  EXPECT_EQ(1.00, steps_timing_end->Evaluate(1.00, kRight));
  EXPECT_EQ(2.00, steps_timing_end->Evaluate(2.00, kRight));

  const Function steps_timing_custom_start =
      StepsTimingFunction::Create(4, StepPosition::kStart);
  EXPECT_EQ(-0.50, steps_timing_custom_start->Evaluate(-0.50, kLeft));
  EXPECT_EQ(-0.25, steps_timing_custom_start->Evaluate(-0.50, kRight));
  EXPECT_EQ(0.00, steps_timing_custom_start->Evaluate(0.00, kLeft));
  EXPECT_EQ(0.25, steps_timing_custom_start->Evaluate(0.00, kRight));
  EXPECT_EQ(0.25, steps_timing_custom_start->Evaluate(0.24, kRight));
  EXPECT_EQ(0.25, steps_timing_custom_start->Evaluate(0.25, kLeft));
  EXPECT_EQ(0.50, steps_timing_custom_start->Evaluate(0.25, kRight));
  EXPECT_EQ(0.50, steps_timing_custom_start->Evaluate(0.49, kRight));
  EXPECT_EQ(0.50, steps_timing_custom_start->Evaluate(0.50, kLeft));
  EXPECT_EQ(0.75, steps_timing_custom_start->Evaluate(0.50, kRight));
  EXPECT_EQ(0.75, steps_timing_custom_start->Evaluate(0.74, kRight));
  EXPECT_EQ(0.75, steps_timing_custom_start->Evaluate(0.75, kLeft));
  EXPECT_EQ(1.00, steps_timing_custom_start->Evaluate(0.75, kRight));
  EXPECT_EQ(1.00, steps_timing_custom_start->Evaluate(1.00, kLeft));
  EXPECT_EQ(1.00, steps_timing_custom_start->Evaluate(1.00, kRight));
  EXPECT_EQ(1.75, steps_timing_custom_start->Evaluate(1.50, kRight));

  const Function steps_timing_custom_end =
      StepsTimingFunction::Create(4, StepPosition::kEnd);
  EXPECT_EQ(-2.25, steps_timing_custom_end->Evaluate(-2.00, kLeft));
  EXPECT_EQ(-2.00, steps_timing_custom_end->Evaluate(-2.00, kRight));
  EXPECT_EQ(0.00, steps_timing_custom_end->Evaluate(0.00, kLeft));
  EXPECT_EQ(0.00, steps_timing_custom_end->Evaluate(0.00, kRight));
  EXPECT_EQ(0.00, steps_timing_custom_end->Evaluate(0.24, kRight));
  EXPECT_EQ(0.00, steps_timing_custom_end->Evaluate(0.25, kLeft));
  EXPECT_EQ(0.25, steps_timing_custom_end->Evaluate(0.25, kRight));
  EXPECT_EQ(0.25, steps_timing_custom_end->Evaluate(0.49, kRight));
  EXPECT_EQ(0.25, steps_timing_custom_end->Evaluate(0.50, kLeft));
  EXPECT_EQ(0.50, steps_timing_custom_end->Evaluate(0.50, kRight));
  EXPECT_EQ(0.50, steps_timing_custom_end->Evaluate(0.74, kRight));
  EXPECT_EQ(0.50, steps_timing_custom_end->Evaluate(0.75, kLeft));
  EXPECT_EQ(0.75, steps_timing_custom_end->Evaluate(0.75, kRight));
  EXPECT_EQ(0.75, steps_timing_custom_end->Evaluate(0.99, kRight));
  EXPECT_EQ(0.75, steps_timing_custom_end->Evaluate(1.00, kLeft));
  EXPECT_EQ(1.00, steps_timing_custom_end->Evaluate(1.00, kRight));
  EXPECT_EQ(1.75, steps_timing_custom_end->Evaluate(2.00, kLeft));
  EXPECT_EQ(2.00, steps_timing_custom_end->Evaluate(2.00, kRight));
}

}  // namespace

}  // namespace mitto
