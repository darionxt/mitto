// Copyright (c) 2014, Google Inc. All rights reserved.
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

#include "mitto/dom/animation/animation_clock.h"

#include "base/check_op.h"
#include "base/time/default_tick_clock.h"

namespace mitto {

namespace {

// Only the main thread has documents, and counts its tasks.
constinit uint32_t g_current_task = 0;

}  // namespace

AnimationClock::AnimationClock()
    : clock_(base::DefaultTickClock::GetInstance()) {}

AnimationClock::~AnimationClock() = default;

void AnimationClock::UpdateTime(base::TimeTicks time) {
  task_of_last_update_ = g_current_task;
  if (time > time_) {
    time_ = time;
  }
}

base::TimeTicks AnimationClock::CurrentTime() {
  if (!can_dynamically_update_time_ || task_of_last_update_ == g_current_task) {
    return time_;
  }
  const base::TimeTicks now = clock_->NowTicks();
  base::TimeTicks new_time = time_;
  if (time_ < now) {
    // The time of the last frame, had they gone on since the last one that
    // came.
    new_time = now - (now - time_) % kApproximateFrameTime;
    DCHECK_GE(new_time, time_);
  }
  UpdateTime(new_time);
  return time_;
}

// static
void AnimationClock::NotifyTaskStart() {
  ++g_current_task;
}

// static
uint32_t AnimationClock::CurrentTask() {
  return g_current_task;
}

void AnimationClock::OverrideDynamicClockForTesting(
    const base::TickClock* clock) {
  clock_ = clock;
  time_ = base::TimeTicks();
  UpdateTime(clock_->NowTicks());
}

}  // namespace mitto
