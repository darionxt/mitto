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
// The tests of the steps of the timing model, which are Blink's.
//
// Upstream: third_party/blink/renderer/core/animation/timing_calculations_test.cc

#include "mitto/dom/animation/timing_calculations.h"

#include <cmath>
#include <limits>
#include <optional>

#include "base/memory/scoped_refptr.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/style/timing_function.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr AnimationTimeDelta Seconds(double seconds) {
  return AnimationTimeDelta::FromSeconds(seconds);
}

bool IsNear(double expected, double value) {
  return std::abs(expected - value) <= std::numeric_limits<float>::epsilon();
}

TEST(TimingCalculationsTest, ActiveTime) {
  Timing::NormalizedTiming normalized_timing;

  // calculateActiveTime(
  //     activeDuration, fillMode, localTime, parentPhase, phase, timing)

  // Before Phase
  normalized_timing.start_delay = Seconds(10);
  normalized_timing.active_duration = Seconds(20);
  EXPECT_FALSE(
      CalculateActiveTime(normalized_timing, Timing::FillMode::kForwards,
                          AnimationTimeDelta(), Timing::Phase::kBefore));
  EXPECT_FALSE(CalculateActiveTime(normalized_timing, Timing::FillMode::kNone,
                                   AnimationTimeDelta(),
                                   Timing::Phase::kBefore));
  EXPECT_EQ(AnimationTimeDelta(),
            CalculateActiveTime(normalized_timing, Timing::FillMode::kBackwards,
                                AnimationTimeDelta(), Timing::Phase::kBefore));
  EXPECT_EQ(AnimationTimeDelta(),
            CalculateActiveTime(normalized_timing, Timing::FillMode::kBoth,
                                AnimationTimeDelta(), Timing::Phase::kBefore));
  normalized_timing.start_delay = Seconds(-10);
  EXPECT_EQ(Seconds(5),
            CalculateActiveTime(normalized_timing, Timing::FillMode::kBackwards,
                                Seconds(-5), Timing::Phase::kBefore));

  // Active Phase
  normalized_timing.start_delay = Seconds(10);
  EXPECT_EQ(Seconds(5),
            CalculateActiveTime(normalized_timing, Timing::FillMode::kForwards,
                                Seconds(15), Timing::Phase::kActive));

  // After Phase
  normalized_timing.start_delay = Seconds(10);
  normalized_timing.active_duration = Seconds(21);
  EXPECT_EQ(Seconds(21),
            CalculateActiveTime(normalized_timing, Timing::FillMode::kForwards,
                                Seconds(45), Timing::Phase::kAfter));
  EXPECT_EQ(Seconds(21),
            CalculateActiveTime(normalized_timing, Timing::FillMode::kBoth,
                                Seconds(45), Timing::Phase::kAfter));
  EXPECT_FALSE(CalculateActiveTime(normalized_timing,
                                   Timing::FillMode::kBackwards, Seconds(45),
                                   Timing::Phase::kAfter));
  EXPECT_FALSE(CalculateActiveTime(normalized_timing, Timing::FillMode::kNone,
                                   Seconds(45), Timing::Phase::kAfter));

  // None
  normalized_timing.active_duration = Seconds(32);
  EXPECT_FALSE(CalculateActiveTime(normalized_timing, Timing::FillMode::kNone,
                                   std::nullopt, Timing::Phase::kNone));
}

TEST(TimingCalculationsTest, OffsetActiveTime) {
  // if the active time is null
  EXPECT_FALSE(CalculateOffsetActiveTime(Seconds(4), std::nullopt, Seconds(5)));

  // normal case
  EXPECT_EQ(Seconds(15),
            CalculateOffsetActiveTime(Seconds(40), Seconds(10), Seconds(5)));

  // infinite activeTime
  EXPECT_TRUE(CalculateOffsetActiveTime(AnimationTimeDelta::Max(),
                                        AnimationTimeDelta::Max(),
                                        AnimationTimeDelta())
                  ->is_max());

  // Edge case for active_time being within epsilon of active_duration.
  // https://crbug.com/962138
  auto active_time = Seconds(1.3435713716800004);
  const auto active_duration = Seconds(1.3435713716800002);
  EXPECT_EQ(active_time, CalculateOffsetActiveTime(active_duration, active_time,
                                                   AnimationTimeDelta()));
}

TEST(TimingCalculationsTest, IterationTime) {
  Timing timing;

  // calculateIterationTime(
  //     iterationDuration, activeDuration, scaledActiveTime, startOffset,
  //     phase, timing)

  // if the scaled active time is null
  EXPECT_FALSE(CalculateIterationTime(Seconds(1), Seconds(1), std::nullopt,
                                      Seconds(1), Timing::Phase::kActive,
                                      timing));

  // if (complex-conditions)...
  EXPECT_EQ(Seconds(12),
            CalculateIterationTime(Seconds(12), Seconds(12), Seconds(12),
                                   AnimationTimeDelta(), Timing::Phase::kActive,
                                   timing));

  // otherwise
  timing.iteration_count = 10;
  EXPECT_EQ(Seconds(5),
            CalculateIterationTime(Seconds(10), Seconds(100), Seconds(25),
                                   Seconds(4), Timing::Phase::kActive, timing));
  EXPECT_EQ(Seconds(7),
            CalculateIterationTime(Seconds(11), Seconds(110), Seconds(29),
                                   Seconds(1), Timing::Phase::kActive, timing));
  timing.iteration_start = 1.1;
  EXPECT_EQ(Seconds(8),
            CalculateIterationTime(Seconds(12), Seconds(120), Seconds(20),
                                   Seconds(7), Timing::Phase::kActive, timing));

  // Edge case for offset_active_time being within epsilon of (active_duration
  // + start_offset). https://crbug.com/962138
  timing.iteration_count = 1;
  const AnimationTimeDelta offset_active_time = Seconds(1.3435713716800004);
  const AnimationTimeDelta iteration_duration = Seconds(1.3435713716800002);
  const AnimationTimeDelta active_duration = Seconds(1.3435713716800002);
  EXPECT_TRUE(IsNear(
      2.22045e-16, CalculateIterationTime(
                       iteration_duration, active_duration, offset_active_time,
                       AnimationTimeDelta(), Timing::Phase::kActive, timing)
                       ->InSecondsF()));
}

TEST(TimingCalculationsTest, OverallProgress) {
  // If the active time is null.
  EXPECT_FALSE(CalculateOverallProgress(Timing::Phase::kAfter,
                                        /*active_time=*/std::nullopt,
                                        /*iteration_duration=*/Seconds(1.0),
                                        /*iteration_count=*/1.0,
                                        /*iteration_start=*/1.0));

  // If iteration duration is zero, calculate progress based on iteration count.
  EXPECT_EQ(
      3, CalculateOverallProgress(Timing::Phase::kActive,
                                  /*active_time=*/Seconds(3.0),
                                  /*iteration_duration=*/AnimationTimeDelta(),
                                  /*iteration_count=*/3.0,
                                  /*iteration_start=*/0.0));
  // ...unless in before phase, in which case progress is zero.
  EXPECT_EQ(
      0, CalculateOverallProgress(Timing::Phase::kBefore,
                                  /*active_time=*/Seconds(3.0),
                                  /*iteration_duration=*/AnimationTimeDelta(),
                                  /*iteration_count=*/3.0,
                                  /*iteration_start=*/0.0));
  // Edge case for duration being within Epsilon of zero.
  // crbug.com/954558
  EXPECT_EQ(1, CalculateOverallProgress(Timing::Phase::kActive,
                                        /*active_time=*/Seconds(3.0),
                                        /*iteration_duration=*/Seconds(1e-18),
                                        /*iteration_count=*/1.0,
                                        /*iteration_start=*/0.0));

  // Otherwise.
  EXPECT_EQ(3.0, CalculateOverallProgress(Timing::Phase::kAfter,
                                          /*active_time=*/Seconds(2.5),
                                          /*iteration_duration=*/Seconds(1.0),
                                          /*iteration_count=*/0.0,
                                          /*iteration_start=*/0.5));
}

TEST(TimingCalculationsTest, CalculateSimpleIterationProgress) {
  // If the overall progress is null.
  EXPECT_FALSE(
      CalculateSimpleIterationProgress(Timing::Phase::kAfter,
                                       /*overall_progress=*/std::nullopt,
                                       /*iteration_start=*/1.0,
                                       /*active_time=*/std::nullopt,
                                       /*active_duration=*/Seconds(1.0),
                                       /*iteration_count=*/1.0));

  // If the overall progress is infinite.
  const double inf = std::numeric_limits<double>::infinity();
  EXPECT_EQ(0.5, CalculateSimpleIterationProgress(
                     Timing::Phase::kAfter,
                     /*overall_progress=*/inf,
                     /*iteration_start=*/1.5,
                     /*active_time=*/AnimationTimeDelta(),
                     /*active_duration=*/AnimationTimeDelta(),
                     /*iteration_count=*/inf));

  // Precisely on an iteration boundary.
  EXPECT_EQ(1.0,
            CalculateSimpleIterationProgress(Timing::Phase::kAfter,
                                             /*overall_progress=*/3.0,
                                             /*iteration_start=*/0.0,
                                             /*active_time=*/Seconds(3.0),
                                             /*active_duration=*/Seconds(3.0),
                                             /*iteration_count=*/3.0));

  // Otherwise.
  EXPECT_EQ(0.5, CalculateSimpleIterationProgress(
                     Timing::Phase::kAfter,
                     /*overall_progress=*/2.5,
                     /*iteration_start=*/0.0,
                     /*active_time=*/Seconds(2.5),
                     /*active_duration=*/AnimationTimeDelta(),
                     /*iteration_count=*/0.0));
}

TEST(TimingCalculationsTest, CurrentIteration) {
  // If the active time is null.
  EXPECT_FALSE(CalculateCurrentIteration(Timing::Phase::kAfter,
                                         /*active_time=*/std::nullopt,
                                         /*iteration_count=*/1.0,
                                         /*overall_progress=*/std::nullopt,
                                         /*simple_iteration_progress=*/0));

  // If the iteration count is infinite.
  const double inf = std::numeric_limits<double>::infinity();
  EXPECT_EQ(inf, CalculateCurrentIteration(Timing::Phase::kAfter,
                                           /*active_time=*/Seconds(1.0),
                                           /*iteration_count=*/inf,
                                           /*overall_progress=*/inf,
                                           /*simple_iteration_progress=*/0.0));

  // Hold the endpoint of the final iteration of ending precisely on an
  // iteration boundary.
  EXPECT_EQ(2, CalculateCurrentIteration(Timing::Phase::kAfter,
                                         /*active_time=*/Seconds(3.0),
                                         /*iteration_count=*/3.0,
                                         /*overall_progress=*/3.0,
                                         /*simple_iteration_progress=*/1.0));

  // Edge case for zero-duration animation.
  // crbug.com/954558
  EXPECT_EQ(0, CalculateCurrentIteration(Timing::Phase::kAfter,
                                         /*active_time=*/AnimationTimeDelta(),
                                         /*iteration_count=*/1.0,
                                         /*overall_progress=*/0.0,
                                         /*simple_iteration_progress=*/1.0));

  // Otherwise.
  EXPECT_EQ(2, CalculateCurrentIteration(Timing::Phase::kAfter,
                                         /*active_time=*/Seconds(2.5),
                                         /*iteration_count=*/0.0,
                                         /*overall_progress=*/2.5,
                                         /*simple_iteration_progress=*/0.5));
}

TEST(TimingCalculationsTest, IsCurrentDirectionForwards) {
  // IsCurrentDirectionForwards(current_iteration,
  //                            direction);

  EXPECT_TRUE(
      IsCurrentDirectionForwards(0, Timing::PlaybackDirection::kNormal));
  EXPECT_TRUE(
      IsCurrentDirectionForwards(1, Timing::PlaybackDirection::kNormal));
  EXPECT_TRUE(
      IsCurrentDirectionForwards(0, Timing::PlaybackDirection::kAlternate));
  EXPECT_TRUE(IsCurrentDirectionForwards(
      1, Timing::PlaybackDirection::kAlternateReverse));

  EXPECT_FALSE(
      IsCurrentDirectionForwards(0, Timing::PlaybackDirection::kReverse));
  EXPECT_FALSE(
      IsCurrentDirectionForwards(1, Timing::PlaybackDirection::kReverse));
  EXPECT_FALSE(IsCurrentDirectionForwards(
      0, Timing::PlaybackDirection::kAlternateReverse));
  EXPECT_FALSE(
      IsCurrentDirectionForwards(1, Timing::PlaybackDirection::kAlternate));
}

TEST(TimingCalculationsTest, CalculateDirectedProgress) {
  // CalculateDirectedProgress(simple_iteration_progress,
  //                           current_iteration,
  //                           direction);

  // if the simple iteration progress is null
  EXPECT_FALSE(CalculateDirectedProgress(std::nullopt, std::nullopt,
                                         Timing::PlaybackDirection::kNormal));

  // forwards
  EXPECT_EQ(
      0, CalculateDirectedProgress(0, 8, Timing::PlaybackDirection::kNormal));
  EXPECT_EQ(
      1, CalculateDirectedProgress(1, 8, Timing::PlaybackDirection::kNormal));
  EXPECT_EQ(
      0, CalculateDirectedProgress(0, 9, Timing::PlaybackDirection::kNormal));
  EXPECT_EQ(
      1, CalculateDirectedProgress(1, 9, Timing::PlaybackDirection::kNormal));
  EXPECT_EQ(0, CalculateDirectedProgress(
                   0, 8, Timing::PlaybackDirection::kAlternate));
  EXPECT_EQ(1, CalculateDirectedProgress(
                   1, 8, Timing::PlaybackDirection::kAlternate));
  EXPECT_EQ(0, CalculateDirectedProgress(
                   0, 9, Timing::PlaybackDirection::kAlternateReverse));
  EXPECT_EQ(1, CalculateDirectedProgress(
                   1, 9, Timing::PlaybackDirection::kAlternateReverse));

  // reverse
  EXPECT_EQ(
      1, CalculateDirectedProgress(0, 8, Timing::PlaybackDirection::kReverse));
  EXPECT_EQ(
      0, CalculateDirectedProgress(1, 8, Timing::PlaybackDirection::kReverse));
  EXPECT_EQ(
      1, CalculateDirectedProgress(0, 9, Timing::PlaybackDirection::kReverse));
  EXPECT_EQ(
      0, CalculateDirectedProgress(1, 9, Timing::PlaybackDirection::kReverse));
  EXPECT_EQ(1, CalculateDirectedProgress(
                   0, 9, Timing::PlaybackDirection::kAlternate));
  EXPECT_EQ(0, CalculateDirectedProgress(
                   1, 9, Timing::PlaybackDirection::kAlternate));
  EXPECT_EQ(1, CalculateDirectedProgress(
                   0, 8, Timing::PlaybackDirection::kAlternateReverse));
  EXPECT_EQ(0, CalculateDirectedProgress(
                   1, 8, Timing::PlaybackDirection::kAlternateReverse));
}

TEST(TimingCalculationsTest, TransformedProgress) {
  // CalculateTransformedProgress(
  //     phase, directed_progress,
  //     is_current_direction_forward, timing_function)

  const scoped_refptr<const TimingFunction> timing_function =
      StepsTimingFunction::Create(4, StepsTimingFunction::StepPosition::kEnd);

  // directed_progress is null.
  EXPECT_FALSE(CalculateTransformedProgress(
      Timing::Phase::kActive, std::nullopt, true, *timing_function));

  // At step boundaries.
  // Forward direction.
  EXPECT_EQ(0, CalculateTransformedProgress(Timing::Phase::kBefore, 0, true,
                                            *timing_function));
  EXPECT_EQ(0, CalculateTransformedProgress(Timing::Phase::kBefore, 0.25, true,
                                            *timing_function));
  EXPECT_EQ(0.25, CalculateTransformedProgress(Timing::Phase::kAfter, 0.25,
                                               true, *timing_function));
  EXPECT_EQ(0.25, CalculateTransformedProgress(Timing::Phase::kBefore, 0.5,
                                               true, *timing_function));
  EXPECT_EQ(0.5, CalculateTransformedProgress(Timing::Phase::kAfter, 0.5, true,
                                              *timing_function));
  EXPECT_EQ(0.5, CalculateTransformedProgress(Timing::Phase::kBefore, 0.75,
                                              true, *timing_function));
  EXPECT_EQ(0.75, CalculateTransformedProgress(Timing::Phase::kAfter, 0.75,
                                               true, *timing_function));
  EXPECT_EQ(0.75, CalculateTransformedProgress(Timing::Phase::kBefore, 1, true,
                                               *timing_function));
  EXPECT_EQ(1, CalculateTransformedProgress(Timing::Phase::kAfter, 1, true,
                                            *timing_function));
  // Reverse direction.
  EXPECT_EQ(1, CalculateTransformedProgress(Timing::Phase::kBefore, 1, false,
                                            *timing_function));
  EXPECT_EQ(0.75, CalculateTransformedProgress(Timing::Phase::kAfter, 1, false,
                                               *timing_function));
  EXPECT_EQ(0.75, CalculateTransformedProgress(Timing::Phase::kBefore, 0.75,
                                               false, *timing_function));
  EXPECT_EQ(0.5, CalculateTransformedProgress(Timing::Phase::kAfter, 0.75,
                                              false, *timing_function));
  EXPECT_EQ(0.5, CalculateTransformedProgress(Timing::Phase::kBefore, 0.5,
                                              false, *timing_function));
  EXPECT_EQ(0.25, CalculateTransformedProgress(Timing::Phase::kAfter, 0.5,
                                               false, *timing_function));
  EXPECT_EQ(0.25, CalculateTransformedProgress(Timing::Phase::kBefore, 0.25,
                                               false, *timing_function));
  EXPECT_EQ(0, CalculateTransformedProgress(Timing::Phase::kAfter, 0.25, false,
                                            *timing_function));

  // Edges cases
  EXPECT_EQ(1, CalculateTransformedProgress(Timing::Phase::kAfter, 1 - 1e-16,
                                            true, *timing_function));
  const scoped_refptr<const TimingFunction> step_start_timing_function =
      StepsTimingFunction::Create(4, StepsTimingFunction::StepPosition::kStart);
  EXPECT_EQ(0, CalculateTransformedProgress(Timing::Phase::kAfter, 1e-16, false,
                                            *step_start_timing_function));
}

}  // namespace

}  // namespace mitto
