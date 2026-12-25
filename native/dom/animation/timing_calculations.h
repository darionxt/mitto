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
//
// Copyright 2023 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The steps of the Web Animations timing model, from an animation's time to
// the progress that its keyframes go by:
// https://drafts.csswg.org/web-animations-1/#animation-effects
//
// Times that differ by a microsecond at most count as the same, as in Blink.
//
// Upstream: third_party/blink/renderer/core/animation/timing_calculations.h
// Upstream: third_party/blink/renderer/core/animation/timing_calculations.cc

#ifndef MITTO_DOM_ANIMATION_TIMING_CALCULATIONS_H_
#define MITTO_DOM_ANIMATION_TIMING_CALCULATIONS_H_

#include <optional>

#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/style/timing_function.h"

namespace mitto {

bool IsWithinAnimationTimeEpsilon(double a, double b);
bool IsWithinAnimationTimeTolerance(AnimationTimeDelta a, AnimationTimeDelta b);
bool LessThanOrEqualToWithinTimeTolerance(AnimationTimeDelta a,
                                          AnimationTimeDelta b);
bool GreaterThanOrEqualToWithinTimeTolerance(AnimationTimeDelta a,
                                             AnimationTimeDelta b);
bool GreaterThanWithinTimeTolerance(AnimationTimeDelta a, AnimationTimeDelta b);

// 0 for no time an infinite number of times, too.
AnimationTimeDelta MultiplyZeroAlwaysGivesZero(AnimationTimeDelta time,
                                               double factor);

// https://drafts.csswg.org/web-animations-1/#animation-effect-phases-and-states
// A local time within the tolerance of one of the phase's ends becomes that
// end.
Timing::Phase CalculatePhase(const Timing::NormalizedTiming& normalized,
                             std::optional<AnimationTimeDelta>& local_time,
                             Timing::AnimationDirection direction,
                             bool is_endpoint_inclusive = false);

// https://drafts.csswg.org/web-animations-1/#calculating-the-active-time
std::optional<AnimationTimeDelta> CalculateActiveTime(
    const Timing::NormalizedTiming& normalized,
    Timing::FillMode fill_mode,
    std::optional<AnimationTimeDelta> local_time,
    Timing::Phase phase);

// https://drafts.csswg.org/web-animations-1/#calculating-the-overall-progress
std::optional<double> CalculateOverallProgress(
    Timing::Phase phase,
    std::optional<AnimationTimeDelta> active_time,
    AnimationTimeDelta iteration_duration,
    double iteration_count,
    double iteration_start);

// https://drafts.csswg.org/web-animations-1/#calculating-the-simple-iteration-progress
std::optional<double> CalculateSimpleIterationProgress(
    Timing::Phase phase,
    std::optional<double> overall_progress,
    double iteration_start,
    std::optional<AnimationTimeDelta> active_time,
    AnimationTimeDelta active_duration,
    double iteration_count);

// https://drafts.csswg.org/web-animations-1/#calculating-the-current-iteration
std::optional<double> CalculateCurrentIteration(
    Timing::Phase phase,
    std::optional<AnimationTimeDelta> active_time,
    double iteration_count,
    std::optional<double> overall_progress,
    std::optional<double> simple_iteration_progress);

// https://drafts.csswg.org/web-animations-1/#calculating-the-directed-progress
bool IsCurrentDirectionForwards(std::optional<double> current_iteration,
                                Timing::PlaybackDirection direction);
std::optional<double> CalculateDirectedProgress(
    std::optional<double> simple_iteration_progress,
    std::optional<double> current_iteration,
    Timing::PlaybackDirection direction);

// https://drafts.csswg.org/web-animations-1/#calculating-the-transformed-progress
std::optional<double> CalculateTransformedProgress(
    Timing::Phase phase,
    std::optional<double> directed_progress,
    bool is_current_direction_forward,
    const TimingFunction& timing_function);
// The "before flag" of these steps.
TimingFunction::LimitDirection LimitDirectionForPhase(
    Timing::Phase phase,
    bool is_current_direction_forward);

// The two that follow are not in the standard: they tell how long it is until
// the next iteration, for which an animation has to be looked at again.

// The active time, moved by how far into the iterations the effect starts.
std::optional<AnimationTimeDelta> CalculateOffsetActiveTime(
    AnimationTimeDelta active_duration,
    std::optional<AnimationTimeDelta> active_time,
    AnimationTimeDelta start_offset);

// How far that is into the iteration it is in.
// https://drafts.csswg.org/web-animations-1/#iteration-time-space
std::optional<AnimationTimeDelta> CalculateIterationTime(
    AnimationTimeDelta iteration_duration,
    AnimationTimeDelta active_duration,
    std::optional<AnimationTimeDelta> offset_active_time,
    AnimationTimeDelta start_offset,
    Timing::Phase phase,
    const Timing& specified);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_TIMING_CALCULATIONS_H_
