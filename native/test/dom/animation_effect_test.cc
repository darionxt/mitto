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
// What an effect comes to as its time goes on, by Blink's tests. Those of its
// events come with the CSS animations that have them, and those of
// updateTiming() are the Page's.
//
// Upstream: third_party/blink/renderer/core/animation/animation_effect_test.cc

#include <cmath>
#include <limits>
#include <optional>

#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/test/unit_test.h"

namespace mitto {

namespace {

constexpr AnimationTimeDelta Seconds(double seconds) {
  return AnimationTimeDelta::FromSeconds(seconds);
}

bool IsNear(double expected, double value) {
  return std::abs(expected - value) <= 0.000000000000001;
}

// What an effect of `timing` comes to at one time after another.
class TestEffect {
 public:
  explicit TestEffect(const Timing& timing)
      : timing_(ResolveFillMode(timing)), normalized_(timing_.Normalize()) {}

  // `time` is in seconds.
  void Update(double time) {
    calculated_ = timing_.CalculateTimings(Seconds(time), normalized_,
                                           /*playback_rate=*/1,
                                           /*is_endpoint_inclusive=*/false);
  }

  const Timing::NormalizedTiming& Normalized() const { return normalized_; }
  Timing::Phase Phase() const { return calculated_.phase; }
  bool IsInPlay() const { return calculated_.is_in_play; }
  bool IsCurrent() const { return calculated_.is_current; }
  bool IsInEffect() const { return calculated_.is_in_effect; }
  std::optional<double> CurrentIteration() const {
    return calculated_.current_iteration;
  }
  std::optional<double> Progress() const { return calculated_.progress; }
  std::optional<AnimationTimeDelta> LocalTime() const {
    return calculated_.local_time;
  }
  AnimationTimeDelta TimeToNextIteration() const {
    return calculated_.time_to_next_iteration;
  }

 private:
  // The effect of Blink's tests has no keyframes, and `auto` is `both` to it.
  static Timing ResolveFillMode(Timing timing) {
    if (timing.fill_mode == Timing::FillMode::kAuto) {
      timing.fill_mode = Timing::FillMode::kBoth;
    }
    return timing;
  }

  const Timing timing_;
  const Timing::NormalizedTiming normalized_;
  Timing::CalculatedTiming calculated_;
};

TEST(AnimationEffectTest, Sanity) {
  Timing timing;
  timing.iteration_duration = Seconds(2);
  TestEffect effect(timing);

  effect.Update(0);

  EXPECT_EQ(Timing::Phase::kActive, effect.Phase());
  EXPECT_TRUE(effect.IsInPlay());
  EXPECT_TRUE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(Seconds(2), effect.Normalized().active_duration);
  EXPECT_EQ(0, effect.Progress());

  effect.Update(1);

  EXPECT_EQ(Timing::Phase::kActive, effect.Phase());
  EXPECT_TRUE(effect.IsInPlay());
  EXPECT_TRUE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(Seconds(2), effect.Normalized().active_duration);
  EXPECT_EQ(0.5, effect.Progress());

  effect.Update(2);

  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_FALSE(effect.IsInPlay());
  EXPECT_FALSE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(Seconds(2), effect.Normalized().active_duration);
  EXPECT_EQ(1, effect.Progress());

  effect.Update(3);

  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_FALSE(effect.IsInPlay());
  EXPECT_FALSE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(Seconds(2), effect.Normalized().active_duration);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, FillForwards) {
  Timing timing;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kForwards;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_FALSE(effect.Progress());

  effect.Update(2);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, FillBackwards) {
  Timing timing;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kBackwards;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(0, effect.Progress());

  effect.Update(2);
  EXPECT_FALSE(effect.Progress());
}

TEST(AnimationEffectTest, FillBoth) {
  Timing timing;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kBoth;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(0, effect.Progress());

  effect.Update(2);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, StartDelay) {
  Timing timing;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.start_delay = Seconds(0.5);
  TestEffect effect(timing);

  effect.Update(0);
  EXPECT_FALSE(effect.Progress());

  effect.Update(0.5);
  EXPECT_EQ(0, effect.Progress());

  effect.Update(1.5);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, ZeroIteration) {
  Timing timing;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.iteration_count = 0;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(AnimationTimeDelta(), effect.Normalized().active_duration);
  EXPECT_FALSE(effect.CurrentIteration());
  EXPECT_FALSE(effect.Progress());

  effect.Update(0);
  EXPECT_EQ(AnimationTimeDelta(), effect.Normalized().active_duration);
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());
}

TEST(AnimationEffectTest, InfiniteIteration) {
  Timing timing;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.iteration_count = std::numeric_limits<double>::infinity();
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_FALSE(effect.CurrentIteration());
  EXPECT_FALSE(effect.Progress());

  EXPECT_EQ(AnimationTimeDelta::Max(), effect.Normalized().active_duration);

  effect.Update(0);
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());
}

TEST(AnimationEffectTest, Iteration) {
  Timing timing;
  timing.iteration_count = 2;
  timing.iteration_duration = Seconds(2);
  TestEffect effect(timing);

  effect.Update(0);
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());

  effect.Update(1);
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0.5, effect.Progress());

  effect.Update(2);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());

  effect.Update(2);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());

  effect.Update(5);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, IterationStart) {
  Timing timing;
  timing.iteration_start = 1.2;
  timing.iteration_count = 2.2;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kBoth;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_TRUE(IsNear(0.2, effect.Progress().value()));

  effect.Update(0);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_TRUE(IsNear(0.2, effect.Progress().value()));

  effect.Update(10);
  EXPECT_EQ(3, effect.CurrentIteration());
  EXPECT_TRUE(IsNear(0.4, effect.Progress().value()));
}

TEST(AnimationEffectTest, IterationAlternate) {
  Timing timing;
  timing.iteration_count = 10;
  timing.iteration_duration = Seconds(1);
  timing.direction = Timing::PlaybackDirection::kAlternate;
  TestEffect effect(timing);

  effect.Update(0.75);
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0.75, effect.Progress());

  effect.Update(1.75);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(0.25, effect.Progress());

  effect.Update(2.75);
  EXPECT_EQ(2, effect.CurrentIteration());
  EXPECT_EQ(0.75, effect.Progress());
}

TEST(AnimationEffectTest, IterationAlternateReverse) {
  Timing timing;
  timing.iteration_count = 10;
  timing.iteration_duration = Seconds(1);
  timing.direction = Timing::PlaybackDirection::kAlternateReverse;
  TestEffect effect(timing);

  effect.Update(0.75);
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0.25, effect.Progress());

  effect.Update(1.75);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(0.75, effect.Progress());

  effect.Update(2.75);
  EXPECT_EQ(2, effect.CurrentIteration());
  EXPECT_EQ(0.25, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationSanity) {
  Timing timing;
  TestEffect effect(timing);

  effect.Update(0);

  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_FALSE(effect.IsInPlay());
  EXPECT_FALSE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(AnimationTimeDelta(), effect.Normalized().active_duration);
  EXPECT_EQ(1, effect.Progress());

  effect.Update(1);

  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_FALSE(effect.IsInPlay());
  EXPECT_FALSE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(AnimationTimeDelta(), effect.Normalized().active_duration);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationFillForwards) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kForwards;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_FALSE(effect.Progress());

  effect.Update(0);
  EXPECT_EQ(1, effect.Progress());

  effect.Update(1);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationFillBackwards) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kBackwards;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(0, effect.Progress());

  effect.Update(0);
  EXPECT_FALSE(effect.Progress());

  effect.Update(1);
  EXPECT_FALSE(effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationFillBoth) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kBoth;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(0, effect.Progress());

  effect.Update(0);
  EXPECT_EQ(1, effect.Progress());

  effect.Update(1);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationStartDelay) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.start_delay = Seconds(0.5);
  TestEffect effect(timing);

  effect.Update(0);
  EXPECT_FALSE(effect.Progress());

  effect.Update(0.5);
  EXPECT_EQ(1, effect.Progress());

  effect.Update(1.5);
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationIterationStartAndCount) {
  Timing timing;
  timing.iteration_start = 0.1;
  timing.iteration_count = 0.2;
  timing.fill_mode = Timing::FillMode::kBoth;
  timing.start_delay = Seconds(0.3);
  TestEffect effect(timing);

  effect.Update(0);
  EXPECT_EQ(0.1, effect.Progress());

  effect.Update(0.3);
  EXPECT_DOUBLE_EQ(0.3, effect.Progress().value());

  effect.Update(1);
  EXPECT_DOUBLE_EQ(0.3, effect.Progress().value());
}

TEST(AnimationEffectTest, ZeroDurationInfiniteIteration) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.iteration_count = std::numeric_limits<double>::infinity();
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(AnimationTimeDelta(), effect.Normalized().active_duration);
  EXPECT_FALSE(effect.CurrentIteration());
  EXPECT_FALSE(effect.Progress());

  effect.Update(0);
  EXPECT_EQ(AnimationTimeDelta(), effect.Normalized().active_duration);
  EXPECT_EQ(std::numeric_limits<double>::infinity(), effect.CurrentIteration());
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationIteration) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.iteration_count = 2;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_FALSE(effect.CurrentIteration());
  EXPECT_FALSE(effect.Progress());

  effect.Update(0);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(1, effect.Progress());

  effect.Update(1);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationIterationStart) {
  Timing timing;
  timing.iteration_start = 1.2;
  timing.iteration_count = 2.2;
  timing.fill_mode = Timing::FillMode::kBoth;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_TRUE(IsNear(0.2, effect.Progress().value()));

  effect.Update(0);
  EXPECT_EQ(3, effect.CurrentIteration());
  EXPECT_TRUE(IsNear(0.4, effect.Progress().value()));

  effect.Update(10);
  EXPECT_EQ(3, effect.CurrentIteration());
  EXPECT_TRUE(IsNear(0.4, effect.Progress().value()));
}

TEST(AnimationEffectTest, ZeroDurationIterationAlternate) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.iteration_count = 2;
  timing.direction = Timing::PlaybackDirection::kAlternate;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_FALSE(effect.CurrentIteration());
  EXPECT_FALSE(effect.Progress());

  effect.Update(0);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());

  effect.Update(1);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());
}

TEST(AnimationEffectTest, ZeroDurationIterationAlternateReverse) {
  Timing timing;
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.iteration_count = 2;
  timing.direction = Timing::PlaybackDirection::kAlternateReverse;
  TestEffect effect(timing);

  effect.Update(-1);
  EXPECT_FALSE(effect.CurrentIteration());
  EXPECT_FALSE(effect.Progress());

  effect.Update(0);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(1, effect.Progress());

  effect.Update(1);
  EXPECT_EQ(1, effect.CurrentIteration());
  EXPECT_EQ(1, effect.Progress());
}

TEST(AnimationEffectTest, InfiniteDurationSanity) {
  Timing timing;
  timing.iteration_duration = AnimationTimeDelta::Max();
  timing.iteration_count = 1;
  TestEffect effect(timing);

  effect.Update(0);

  EXPECT_EQ(AnimationTimeDelta::Max(), effect.Normalized().active_duration);
  EXPECT_EQ(Timing::Phase::kActive, effect.Phase());
  EXPECT_TRUE(effect.IsInPlay());
  EXPECT_TRUE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());

  effect.Update(1);

  EXPECT_EQ(AnimationTimeDelta::Max(), effect.Normalized().active_duration);
  EXPECT_EQ(Timing::Phase::kActive, effect.Phase());
  EXPECT_TRUE(effect.IsInPlay());
  EXPECT_TRUE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());
}

TEST(AnimationEffectTest, InfiniteDurationZeroIterations) {
  Timing timing;
  timing.iteration_duration = AnimationTimeDelta::Max();
  timing.iteration_count = 0;
  TestEffect effect(timing);

  effect.Update(0);

  EXPECT_EQ(AnimationTimeDelta(), effect.Normalized().active_duration);
  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_FALSE(effect.IsInPlay());
  EXPECT_FALSE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());

  effect.Update(1);

  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_FALSE(effect.IsInPlay());
  EXPECT_FALSE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());
}

TEST(AnimationEffectTest, InfiniteDurationInfiniteIterations) {
  Timing timing;
  timing.iteration_duration = AnimationTimeDelta::Max();
  timing.iteration_count = std::numeric_limits<double>::infinity();
  TestEffect effect(timing);

  effect.Update(0);

  EXPECT_EQ(AnimationTimeDelta::Max(), effect.Normalized().active_duration);
  EXPECT_EQ(Timing::Phase::kActive, effect.Phase());
  EXPECT_TRUE(effect.IsInPlay());
  EXPECT_TRUE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());

  effect.Update(1);

  EXPECT_EQ(AnimationTimeDelta::Max(), effect.Normalized().active_duration);
  EXPECT_EQ(Timing::Phase::kActive, effect.Phase());
  EXPECT_TRUE(effect.IsInPlay());
  EXPECT_TRUE(effect.IsCurrent());
  EXPECT_TRUE(effect.IsInEffect());
  EXPECT_EQ(0, effect.CurrentIteration());
  EXPECT_EQ(0, effect.Progress());
}

TEST(AnimationEffectTest, EndTime) {
  Timing timing;
  timing.start_delay = Seconds(1);
  timing.end_delay = Seconds(2);
  timing.iteration_duration = Seconds(4);
  timing.iteration_count = 2;
  TestEffect effect(timing);
  EXPECT_EQ(Seconds(11), effect.Normalized().end_time);
}

TEST(AnimationEffectTest, TimeToEffectChange) {
  Timing timing;
  timing.iteration_duration = Seconds(1);
  timing.fill_mode = Timing::FillMode::kForwards;
  timing.iteration_start = 0.2;
  timing.iteration_count = 2.5;
  timing.start_delay = Seconds(1);
  timing.direction = Timing::PlaybackDirection::kAlternate;
  TestEffect effect(timing);

  effect.Update(0);
  EXPECT_EQ(Seconds(0), effect.LocalTime());
  EXPECT_TRUE(effect.TimeToNextIteration().is_max());

  // Normal iteration.
  effect.Update(1.75);
  EXPECT_EQ(Seconds(1.75), effect.LocalTime());
  EXPECT_TRUE(IsNear(0.05, effect.TimeToNextIteration().InSecondsF()));

  // Reverse iteration.
  effect.Update(2.75);
  EXPECT_EQ(Seconds(2.75), effect.LocalTime());
  EXPECT_TRUE(IsNear(0.05, effect.TimeToNextIteration().InSecondsF()));

  // Item ends before iteration finishes.
  effect.Update(3.4);
  EXPECT_EQ(Timing::Phase::kActive, effect.Phase());
  EXPECT_EQ(Seconds(3.4), effect.LocalTime());
  EXPECT_TRUE(effect.TimeToNextIteration().is_max());

  // Item has finished.
  effect.Update(3.5);
  EXPECT_EQ(Timing::Phase::kAfter, effect.Phase());
  EXPECT_EQ(Seconds(3.5), effect.LocalTime());
  EXPECT_TRUE(effect.TimeToNextIteration().is_max());
}

}  // namespace

}  // namespace mitto
