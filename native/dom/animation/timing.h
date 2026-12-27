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
// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The timing of an animation effect: what a page gives it, and what it comes
// to at a time.
//
// Left out: everything of a timeline that has a duration, as a scroll timeline
// does, which a Page has none of.
//
// Upstream: third_party/blink/renderer/core/animation/timing.h
// Upstream: third_party/blink/renderer/core/animation/timing.cc

#ifndef MITTO_DOM_ANIMATION_TIMING_H_
#define MITTO_DOM_ANIMATION_TIMING_H_

#include <stdint.h>

#include <optional>
#include <string>

#include "base/containers/enum_set.h"
#include "base/memory/scoped_refptr.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/style/timing_function.h"
#include "v8/include/v8-local-handle.h"
#include "v8/include/v8-object.h"

namespace mitto {

// https://drafts.csswg.org/web-animations-1/#timing-model
struct Timing {
  // The order counts: the events of a CSS animation go by it.
  enum class Phase : uint8_t { kBefore, kActive, kAfter, kNone };

  // https://drafts.csswg.org/web-animations-1/#animation-direction
  enum class AnimationDirection : uint8_t { kForwards, kBackwards };

  enum class FillMode : uint8_t { kNone, kForwards, kBackwards, kBoth, kAuto };

  enum class PlaybackDirection : uint8_t {
    kNormal,
    kReverse,
    kAlternate,
    kAlternateReverse,
  };

  // What updateTiming() can change.
  enum class Member : uint8_t {
    kDirection,
    kDuration,
    kEndDelay,
    kFillMode,
    kIterationCount,
    kIterationStart,
    kStartDelay,
    kTimingFunction,
  };
  using Members =
      base::EnumSet<Member, Member::kDirection, Member::kTimingFunction>;

  // The effect's times once they are resolved.
  struct NormalizedTiming {
    AnimationTimeDelta start_delay;
    AnimationTimeDelta end_delay;
    AnimationTimeDelta iteration_duration;
    // The iteration duration times the number of iterations.
    AnimationTimeDelta active_duration;
    // The delays and the active duration together, and at least 0.
    AnimationTimeDelta end_time;
  };

  // What the effect comes to at a time.
  struct CalculatedTiming {
    Phase phase = Phase::kNone;
    std::optional<double> current_iteration = 0;
    std::optional<double> progress = 0;
    bool is_current_direction_forward = true;
    bool is_current = false;
    bool is_in_effect = false;
    bool is_in_play = false;
    std::optional<AnimationTimeDelta> local_time;
    AnimationTimeDelta time_to_forwards_effect_change =
        AnimationTimeDelta::Max();
    AnimationTimeDelta time_to_reverse_effect_change =
        AnimationTimeDelta::Max();
    AnimationTimeDelta time_to_next_iteration = AnimationTimeDelta::Max();
  };

  Timing();
  Timing(const Timing&);
  Timing& operator=(const Timing&);
  ~Timing();

  // Whether the timing is the same, whoever set it.
  bool operator==(const Timing& other) const;

  void AssertValid() const;

  // The fill mode, where `auto` is that of a keyframe effect:
  // https://drafts.csswg.org/web-animations-1/#the-effecttiming-dictionaries
  FillMode ResolvedFillMode() const;

  NormalizedTiming Normalize() const;

  // What the effect comes to at `local_time`, which is unresolved for an
  // animation that has no time. `playback_rate` is the animation's.
  // `is_endpoint_inclusive` keeps the effect in its active phase at both of
  // its ends, as commitStyles() has it.
  CalculatedTiming CalculateTimings(
      std::optional<AnimationTimeDelta> local_time,
      const NormalizedTiming& normalized_timing,
      double playback_rate,
      bool is_endpoint_inclusive) const;

  // The EffectTiming that getTiming() gives, as the page wrote it, and the
  // ComputedEffectTiming of getComputedTiming().
  v8::Local<v8::Object> ToEffectTiming(v8::Isolate* isolate) const;
  v8::Local<v8::Object> ToComputedEffectTiming(
      v8::Isolate* isolate,
      const CalculatedTiming& calculated_timing,
      const NormalizedTiming& normalized_timing) const;

  AnimationTimeDelta start_delay;
  AnimationTimeDelta end_delay;
  FillMode fill_mode = FillMode::kAuto;
  double iteration_start = 0;
  double iteration_count = 1;
  // Empty for `auto`.
  std::optional<AnimationTimeDelta> iteration_duration;
  PlaybackDirection direction = PlaybackDirection::kNormal;
  // Never null.
  scoped_refptr<const TimingFunction> timing_function;
  // What a script has set, which the style of a CSS animation no longer does.
  Members overrides;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_TIMING_H_
