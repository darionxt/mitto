// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// Copyright (C) 2013 Google Inc. All rights reserved.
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

#include "mitto/dom/animation/timing_calculations.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"

namespace mitto {

namespace {

// Room for two bits of error, by how exact fmod() turned out to be.
constexpr double kEpsilon = 2.0 * std::numeric_limits<double>::epsilon();

constexpr AnimationTimeDelta kTimeTolerance =
    AnimationTimeDelta::FromSeconds(0.000001);

bool EndsOnIterationBoundary(double iteration_count, double iteration_start) {
  DCHECK(std::isfinite(iteration_count));
  return std::fmod(iteration_count + iteration_start, 1) == 0;
}

}  // namespace

bool IsWithinAnimationTimeEpsilon(double a, double b) {
  return std::abs(a - b) <= kEpsilon;
}

bool IsWithinAnimationTimeTolerance(AnimationTimeDelta a,
                                    AnimationTimeDelta b) {
  if (a.is_inf() || b.is_inf()) {
    return a == b;
  }
  const AnimationTimeDelta difference = a >= b ? a - b : b - a;
  return difference <= kTimeTolerance;
}

bool LessThanOrEqualToWithinTimeTolerance(AnimationTimeDelta a,
                                          AnimationTimeDelta b) {
  return a <= b + kTimeTolerance;
}

bool GreaterThanOrEqualToWithinTimeTolerance(AnimationTimeDelta a,
                                             AnimationTimeDelta b) {
  return a >= b - kTimeTolerance;
}

bool GreaterThanWithinTimeTolerance(AnimationTimeDelta a,
                                    AnimationTimeDelta b) {
  return a > b - kTimeTolerance;
}

AnimationTimeDelta MultiplyZeroAlwaysGivesZero(AnimationTimeDelta time,
                                               double factor) {
  DCHECK(!std::isnan(factor));
  return time.is_zero() || factor == 0 ? AnimationTimeDelta() : time * factor;
}

Timing::Phase CalculatePhase(const Timing::NormalizedTiming& normalized,
                             std::optional<AnimationTimeDelta>& local_time,
                             Timing::AnimationDirection direction,
                             bool is_endpoint_inclusive) {
  DCHECK(GreaterThanOrEqualToWithinTimeTolerance(normalized.active_duration,
                                                 AnimationTimeDelta()));
  if (!local_time) {
    return Timing::Phase::kNone;
  }

  const AnimationTimeDelta before_active_boundary_time =
      std::max(std::min(normalized.start_delay, normalized.end_time),
               AnimationTimeDelta());
  if (IsWithinAnimationTimeTolerance(*local_time,
                                     before_active_boundary_time)) {
    local_time = before_active_boundary_time;
  }
  if (*local_time < before_active_boundary_time) {
    return Timing::Phase::kBefore;
  }
  if (direction == Timing::AnimationDirection::kBackwards &&
      *local_time == before_active_boundary_time && !is_endpoint_inclusive) {
    return Timing::Phase::kBefore;
  }

  const AnimationTimeDelta active_after_boundary_time =
      std::max(std::min(normalized.start_delay + normalized.active_duration,
                        normalized.end_time),
               AnimationTimeDelta());
  if (IsWithinAnimationTimeTolerance(*local_time, active_after_boundary_time)) {
    local_time = active_after_boundary_time;
  }
  if (*local_time > active_after_boundary_time) {
    return Timing::Phase::kAfter;
  }
  if (direction == Timing::AnimationDirection::kForwards &&
      *local_time == active_after_boundary_time && !is_endpoint_inclusive) {
    return Timing::Phase::kAfter;
  }
  return Timing::Phase::kActive;
}

std::optional<AnimationTimeDelta> CalculateActiveTime(
    const Timing::NormalizedTiming& normalized,
    Timing::FillMode fill_mode,
    std::optional<AnimationTimeDelta> local_time,
    Timing::Phase phase) {
  DCHECK(GreaterThanOrEqualToWithinTimeTolerance(normalized.active_duration,
                                                 AnimationTimeDelta()));
  DCHECK_EQ(phase == Timing::Phase::kNone, !local_time);
  switch (phase) {
    case Timing::Phase::kBefore:
      if (fill_mode == Timing::FillMode::kBackwards ||
          fill_mode == Timing::FillMode::kBoth) {
        return std::max(*local_time - normalized.start_delay,
                        AnimationTimeDelta());
      }
      return std::nullopt;
    case Timing::Phase::kActive:
      return *local_time - normalized.start_delay;
    case Timing::Phase::kAfter:
      if (fill_mode == Timing::FillMode::kForwards ||
          fill_mode == Timing::FillMode::kBoth) {
        return std::max(AnimationTimeDelta(),
                        std::min(normalized.active_duration,
                                 *local_time - normalized.start_delay));
      }
      return std::nullopt;
    case Timing::Phase::kNone:
      return std::nullopt;
  }
  NOTREACHED();
}

std::optional<double> CalculateOverallProgress(
    Timing::Phase phase,
    std::optional<AnimationTimeDelta> active_time,
    AnimationTimeDelta iteration_duration,
    double iteration_count,
    double iteration_start) {
  // 1. Unresolved without an active time.
  if (!active_time) {
    return std::nullopt;
  }

  // 2. The number of iterations so far.
  double overall_progress = 0;
  if (IsWithinAnimationTimeTolerance(iteration_duration,
                                     AnimationTimeDelta())) {
    if (phase != Timing::Phase::kBefore) {
      overall_progress = iteration_count;
    }
  } else {
    overall_progress = *active_time / iteration_duration;
  }

  // 3. From where the effect starts.
  return overall_progress + iteration_start;
}

std::optional<double> CalculateSimpleIterationProgress(
    Timing::Phase phase,
    std::optional<double> overall_progress,
    double iteration_start,
    std::optional<AnimationTimeDelta> active_time,
    AnimationTimeDelta active_duration,
    double iteration_count) {
  // 1. Unresolved without an overall progress.
  if (!overall_progress) {
    return std::nullopt;
  }

  // 2. The part of the iteration, which for an infinite progress is that at
  // the start.
  double simple_iteration_progress = std::isinf(*overall_progress)
                                         ? std::fmod(iteration_start, 1.0)
                                         : std::fmod(*overall_progress, 1.0);

  // 3. At the end of the last iteration it is 1, and not 0 of one after it.
  // Only an active time gives an overall progress.
  DCHECK(active_time);
  if (IsWithinAnimationTimeEpsilon(simple_iteration_progress, 0.0) &&
      (phase == Timing::Phase::kActive || phase == Timing::Phase::kAfter) &&
      IsWithinAnimationTimeTolerance(*active_time, active_duration) &&
      !IsWithinAnimationTimeEpsilon(iteration_count, 0.0)) {
    simple_iteration_progress = 1.0;
  }

  // 4.
  return simple_iteration_progress;
}

std::optional<double> CalculateCurrentIteration(
    Timing::Phase phase,
    std::optional<AnimationTimeDelta> active_time,
    double iteration_count,
    std::optional<double> overall_progress,
    std::optional<double> simple_iteration_progress) {
  // 1. Unresolved without an active time.
  if (!active_time) {
    return std::nullopt;
  }

  // 2. After an infinite number of iterations, infinity.
  if (phase == Timing::Phase::kAfter && std::isinf(iteration_count)) {
    return std::numeric_limits<double>::infinity();
  }

  if (!overall_progress) {
    return std::nullopt;
  }
  DCHECK(simple_iteration_progress);

  // 3. At the end of an iteration, that one. An effect that takes no time may
  // have none before it.
  if (*simple_iteration_progress == 1.0) {
    return std::fmax(0, std::floor(*overall_progress) - 1);
  }

  // 4.
  return std::floor(*overall_progress);
}

bool IsCurrentDirectionForwards(std::optional<double> current_iteration,
                                Timing::PlaybackDirection direction) {
  const bool current_iteration_is_even =
      current_iteration &&
      (std::isinf(*current_iteration) ||
       IsWithinAnimationTimeEpsilon(std::fmod(*current_iteration, 2), 0));
  switch (direction) {
    case Timing::PlaybackDirection::kNormal:
      return true;
    case Timing::PlaybackDirection::kReverse:
      return false;
    case Timing::PlaybackDirection::kAlternate:
      return current_iteration_is_even;
    case Timing::PlaybackDirection::kAlternateReverse:
      return !current_iteration_is_even;
  }
  NOTREACHED();
}

std::optional<double> CalculateDirectedProgress(
    std::optional<double> simple_iteration_progress,
    std::optional<double> current_iteration,
    Timing::PlaybackDirection direction) {
  if (!simple_iteration_progress) {
    return std::nullopt;
  }
  return IsCurrentDirectionForwards(current_iteration, direction)
             ? *simple_iteration_progress
             : 1 - *simple_iteration_progress;
}

std::optional<double> CalculateTransformedProgress(
    Timing::Phase phase,
    std::optional<double> directed_progress,
    bool is_current_direction_forward,
    const TimingFunction& timing_function) {
  if (!directed_progress) {
    return std::nullopt;
  }

  // A steps() function jumps at the ends, so the progress has to be right on
  // them (https://crbug.com/949373).
  if (phase == Timing::Phase::kAfter) {
    if (is_current_direction_forward &&
        IsWithinAnimationTimeEpsilon(*directed_progress, 1)) {
      directed_progress = 1;
    } else if (!is_current_direction_forward &&
               IsWithinAnimationTimeEpsilon(*directed_progress, 0)) {
      directed_progress = 0;
    }
  }

  return timing_function.Evaluate(
      *directed_progress,
      LimitDirectionForPhase(phase, is_current_direction_forward));
}

TimingFunction::LimitDirection LimitDirectionForPhase(
    Timing::Phase phase,
    bool is_current_direction_forward) {
  const bool before = is_current_direction_forward
                          ? phase == Timing::Phase::kBefore
                          : phase == Timing::Phase::kAfter;
  return before ? TimingFunction::LimitDirection::kLeft
                : TimingFunction::LimitDirection::kRight;
}

std::optional<AnimationTimeDelta> CalculateOffsetActiveTime(
    AnimationTimeDelta active_duration,
    std::optional<AnimationTimeDelta> active_time,
    AnimationTimeDelta start_offset) {
  DCHECK(GreaterThanOrEqualToWithinTimeTolerance(active_duration,
                                                 AnimationTimeDelta()));
  DCHECK(GreaterThanOrEqualToWithinTimeTolerance(start_offset,
                                                 AnimationTimeDelta()));
  if (!active_time) {
    return std::nullopt;
  }
  DCHECK(GreaterThanOrEqualToWithinTimeTolerance(*active_time,
                                                 AnimationTimeDelta()) &&
         LessThanOrEqualToWithinTimeTolerance(*active_time, active_duration));
  if (active_time->is_max()) {
    return AnimationTimeDelta::Max();
  }
  return *active_time + start_offset;
}

std::optional<AnimationTimeDelta> CalculateIterationTime(
    AnimationTimeDelta iteration_duration,
    AnimationTimeDelta active_duration,
    std::optional<AnimationTimeDelta> offset_active_time,
    AnimationTimeDelta start_offset,
    Timing::Phase phase,
    const Timing& specified) {
  DCHECK(
      GreaterThanWithinTimeTolerance(iteration_duration, AnimationTimeDelta()));
  DCHECK(IsWithinAnimationTimeTolerance(
      active_duration, MultiplyZeroAlwaysGivesZero(iteration_duration,
                                                   specified.iteration_count)));
  if (!offset_active_time) {
    return std::nullopt;
  }
  DCHECK(GreaterThanWithinTimeTolerance(*offset_active_time,
                                        AnimationTimeDelta()));
  DCHECK(LessThanOrEqualToWithinTimeTolerance(*offset_active_time,
                                              active_duration + start_offset));

  if (offset_active_time->is_max() ||
      (IsWithinAnimationTimeTolerance(*offset_active_time - start_offset,
                                      active_duration) &&
       specified.iteration_count != 0 &&
       EndsOnIterationBoundary(specified.iteration_count,
                               specified.iteration_start))) {
    return iteration_duration;
  }

  const AnimationTimeDelta iteration_time =
      AnimationTimeDelta::FromSeconds(std::fmod(
          offset_active_time->InSecondsF(), iteration_duration.InSecondsF()));
  // Step 3 of the simple iteration progress.
  if (iteration_time.is_zero() && phase == Timing::Phase::kAfter &&
      !active_duration.is_zero() && !offset_active_time->is_zero()) {
    return iteration_duration;
  }
  return iteration_time;
}

}  // namespace mitto
