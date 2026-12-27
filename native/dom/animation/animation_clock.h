// Copyright (C) 2013 Google Inc. All rights reserved.
// Copyright (c) 2014, Google Inc. All rights reserved.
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
// The clock of a document's animations. In a frame it stands still at the
// frame's time. Outside one it moves on from task to task, to the time of the
// frame that would have come last had the page needed one, and stands still
// while a task runs.
//
// Upstream: third_party/blink/renderer/core/animation/animation_clock.h
// Upstream: third_party/blink/renderer/core/animation/animation_clock.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_CLOCK_H_
#define MITTO_DOM_ANIMATION_ANIMATION_CLOCK_H_

#include <stdint.h>

#include <optional>

#include "base/memory/raw_ptr.h"
#include "base/time/tick_clock.h"
#include "base/time/time.h"

namespace mitto {

class AnimationClock {
 public:
  // A point in time, and the task of the page's main thread that it is in.
  struct Moment {
    base::TimeTicks time;
    uint32_t task = 0;
  };

  // How long Blink takes a frame to be, whatever the display's refresh rate.
  static constexpr base::TimeDelta kApproximateFrameTime =
      base::Seconds(1 / 60.0);

  AnimationClock();
  AnimationClock(const AnimationClock&) = delete;
  AnimationClock& operator=(const AnimationClock&) = delete;
  ~AnimationClock();

  // Moves the clock on to `time`. It never goes back.
  void UpdateTime(base::TimeTicks time);
  // Null before the first frame.
  base::TimeTicks CurrentTime();

  // Whether the clock moves on by itself, as it does between frames.
  void SetAllowedToDynamicallyUpdateTime(bool allowed) {
    can_dynamically_update_time_ = allowed;
  }

  // A task of the page's main thread starts. The number of the one that runs.
  static void NotifyTaskStart();
  static uint32_t CurrentTask();
  static Moment CurrentMoment();

  // `clock` outlives this one, which starts at its time.
  void OverrideDynamicClockForTesting(const base::TickClock* clock);

 private:
  base::TimeTicks time_;
  bool can_dynamically_update_time_ = false;
  raw_ptr<const base::TickClock> clock_;
  // The task in which the clock last moved on by itself.
  std::optional<uint32_t> task_of_last_update_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_CLOCK_H_
