// Copyright 2014 The Chromium Authors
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

#include "mitto/dom/animation/timing.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "base/memory/values_equivalent.h"
#include "base/notreached.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/animation/timing_calculations.h"
#include "mitto/dom/script_values.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// The names and values of a dictionary's members.
using MemberValues =
    std::vector<std::pair<std::string_view, v8::Local<v8::Value>>>;

std::u16string_view FillModeName(Timing::FillMode fill_mode) {
  switch (fill_mode) {
    case Timing::FillMode::kNone:
      return u"none";
    case Timing::FillMode::kForwards:
      return u"forwards";
    case Timing::FillMode::kBackwards:
      return u"backwards";
    case Timing::FillMode::kBoth:
      return u"both";
    case Timing::FillMode::kAuto:
      return u"auto";
  }
  NOTREACHED();
}

std::u16string_view PlaybackDirectionName(Timing::PlaybackDirection direction) {
  switch (direction) {
    case Timing::PlaybackDirection::kNormal:
      return u"normal";
    case Timing::PlaybackDirection::kReverse:
      return u"reverse";
    case Timing::PlaybackDirection::kAlternate:
      return u"alternate";
    case Timing::PlaybackDirection::kAlternateReverse:
      return u"alternate-reverse";
  }
  NOTREACHED();
}

v8::Local<v8::Value> Milliseconds(v8::Isolate* isolate,
                                  AnimationTimeDelta time) {
  return v8::Number::New(isolate, time.InMillisecondsF());
}

v8::Local<v8::Value> NumberOrNull(v8::Isolate* isolate,
                                  std::optional<double> number) {
  if (!number) {
    return v8::Null(isolate);
  }
  return v8::Number::New(isolate, *number);
}

// The members of EffectTiming, in the order of Blink's generated code. A
// duration of nullopt is `auto`.
MemberValues EffectTimingMembers(v8::Isolate* isolate,
                                 const Timing& timing,
                                 Timing::FillMode fill_mode,
                                 std::optional<AnimationTimeDelta> duration) {
  MemberValues members;
  members.emplace_back("delay", Milliseconds(isolate, timing.start_delay));
  members.emplace_back(
      "direction",
      bindings::ToV8String(isolate, PlaybackDirectionName(timing.direction)));
  members.emplace_back("duration",
                       duration ? Milliseconds(isolate, *duration)
                                : bindings::ToV8String(isolate, u"auto"));
  members.emplace_back(
      "easing",
      bindings::ToV8String(isolate, timing.timing_function->ToString()));
  members.emplace_back("endDelay", Milliseconds(isolate, timing.end_delay));
  members.emplace_back("fill",
                       bindings::ToV8String(isolate, FillModeName(fill_mode)));
  members.emplace_back("iterationStart",
                       v8::Number::New(isolate, timing.iteration_start));
  members.emplace_back("iterations",
                       v8::Number::New(isolate, timing.iteration_count));
  return members;
}

}  // namespace

Timing::Timing() : timing_function(LinearTimingFunction::Shared()) {}

Timing::Timing(const Timing&) = default;

Timing& Timing::operator=(const Timing&) = default;

Timing::~Timing() = default;

bool Timing::operator==(const Timing& other) const {
  return start_delay == other.start_delay && end_delay == other.end_delay &&
         fill_mode == other.fill_mode &&
         iteration_start == other.iteration_start &&
         iteration_count == other.iteration_count &&
         iteration_duration == other.iteration_duration &&
         direction == other.direction &&
         base::ValuesEquivalent(timing_function, other.timing_function);
}

void Timing::AssertValid() const {
  DCHECK(!start_delay.is_inf());
  DCHECK(!end_delay.is_inf());
  DCHECK(std::isfinite(iteration_start));
  DCHECK_GE(iteration_start, 0);
  DCHECK_GE(iteration_count, 0);
  DCHECK(!iteration_duration || *iteration_duration >= AnimationTimeDelta());
  DCHECK(timing_function);
}

Timing::FillMode Timing::ResolvedFillMode() const {
  return fill_mode == FillMode::kAuto ? FillMode::kNone : fill_mode;
}

Timing::NormalizedTiming Timing::Normalize() const {
  NormalizedTiming normalized;
  normalized.start_delay = start_delay;
  normalized.end_delay = end_delay;
  normalized.iteration_duration =
      iteration_duration.value_or(AnimationTimeDelta());
  normalized.active_duration = MultiplyZeroAlwaysGivesZero(
      normalized.iteration_duration, iteration_count);
  // https://drafts.csswg.org/web-animations-1/#end-time
  normalized.end_time =
      std::max(normalized.start_delay + normalized.active_duration +
                   normalized.end_delay,
               AnimationTimeDelta());
  return normalized;
}

Timing::CalculatedTiming Timing::CalculateTimings(
    std::optional<AnimationTimeDelta> local_time,
    const NormalizedTiming& normalized_timing,
    double playback_rate,
    bool is_endpoint_inclusive) const {
  const AnimationTimeDelta active_duration = normalized_timing.active_duration;
  const AnimationTimeDelta duration = normalized_timing.iteration_duration;

  const Phase phase =
      CalculatePhase(normalized_timing, local_time,
                     playback_rate < 0 ? AnimationDirection::kBackwards
                                       : AnimationDirection::kForwards,
                     is_endpoint_inclusive);
  const std::optional<AnimationTimeDelta> active_time = CalculateActiveTime(
      normalized_timing, ResolvedFillMode(), local_time, phase);
  const std::optional<double> overall_progress = CalculateOverallProgress(
      phase, active_time, duration, iteration_count, iteration_start);
  const std::optional<double> simple_iteration_progress =
      CalculateSimpleIterationProgress(phase, overall_progress, iteration_start,
                                       active_time, active_duration,
                                       iteration_count);
  const std::optional<double> current_iteration =
      CalculateCurrentIteration(phase, active_time, iteration_count,
                                overall_progress, simple_iteration_progress);
  const bool is_current_direction_forward =
      IsCurrentDirectionForwards(current_iteration, direction);
  const std::optional<double> directed_progress = CalculateDirectedProgress(
      simple_iteration_progress, current_iteration, direction);
  const std::optional<double> progress = CalculateTransformedProgress(
      phase, directed_progress, is_current_direction_forward, *timing_function);

  // Only an iteration that takes time has a next one to wait for.
  AnimationTimeDelta time_to_next_iteration = AnimationTimeDelta::Max();
  if (!duration.is_zero()) {
    const AnimationTimeDelta start_offset =
        MultiplyZeroAlwaysGivesZero(duration, iteration_start);
    DCHECK_GE(start_offset, AnimationTimeDelta());
    const std::optional<AnimationTimeDelta> offset_active_time =
        CalculateOffsetActiveTime(active_duration, active_time, start_offset);
    const std::optional<AnimationTimeDelta> iteration_time =
        CalculateIterationTime(duration, active_duration, offset_active_time,
                               start_offset, phase, *this);
    if (iteration_time) {
      // Only an active time gives one.
      DCHECK(active_time);
      time_to_next_iteration = duration - *iteration_time;
      if (active_duration - *active_time < time_to_next_iteration) {
        time_to_next_iteration = AnimationTimeDelta::Max();
      }
    }
  }

  CalculatedTiming calculated;
  calculated.phase = phase;
  calculated.current_iteration = current_iteration;
  calculated.progress = progress;
  calculated.is_current_direction_forward = is_current_direction_forward;
  calculated.is_in_effect = active_time.has_value();
  // An active time gives both of them.
  DCHECK(!calculated.is_in_effect || (current_iteration && progress));
  calculated.is_in_play = phase == Phase::kActive;
  // https://drafts.csswg.org/web-animations-1/#current
  calculated.is_current = calculated.is_in_play ||
                          (playback_rate > 0 && phase == Phase::kBefore) ||
                          (playback_rate < 0 && phase == Phase::kAfter);
  calculated.local_time = local_time;
  calculated.time_to_next_iteration = time_to_next_iteration;
  return calculated;
}

v8::Local<v8::Object> Timing::ToEffectTiming(v8::Isolate* isolate) const {
  return PlainObject(isolate, EffectTimingMembers(isolate, *this, fill_mode,
                                                  iteration_duration));
}

v8::Local<v8::Object> Timing::ToComputedEffectTiming(
    v8::Isolate* isolate,
    const CalculatedTiming& calculated_timing,
    const NormalizedTiming& normalized_timing) const {
  // Those of getTiming(), but that the fill mode and the duration are resolved:
  // https://drafts.csswg.org/web-animations-1/#dom-animationeffect-getcomputedtiming
  MemberValues members = EffectTimingMembers(
      isolate, *this, ResolvedFillMode(), normalized_timing.iteration_duration);
  const bool is_in_effect = calculated_timing.is_in_effect;
  members.emplace_back(
      "activeDuration",
      Milliseconds(isolate, normalized_timing.active_duration));
  members.emplace_back(
      "currentIteration",
      NumberOrNull(isolate, is_in_effect ? calculated_timing.current_iteration
                                         : std::nullopt));
  members.emplace_back("endTime",
                       Milliseconds(isolate, normalized_timing.end_time));
  members.emplace_back(
      "localTime", calculated_timing.local_time
                       ? Milliseconds(isolate, *calculated_timing.local_time)
                       : v8::Local<v8::Value>(v8::Null(isolate)));
  members.emplace_back(
      "progress",
      NumberOrNull(isolate,
                   is_in_effect ? calculated_timing.progress : std::nullopt));
  return PlainObject(isolate, members);
}

}  // namespace mitto
