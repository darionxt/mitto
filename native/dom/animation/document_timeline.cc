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

#include "mitto/dom/animation/document_timeline.h"

#include <algorithm>

#include "base/check.h"
#include "base/functional/bind.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_document_timeline.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/document.h"
#include "mitto/dom/document_load_timing.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "v8/include/cppgc/persistent.h"

namespace mitto {

namespace {

// A frame at 30 Hz and a little more: what changes sooner takes the next
// frame, and what changes later has a task ask for the frame this long before.
constexpr base::TimeDelta kMinimumDelay = base::Milliseconds(40);

}  // namespace

// static
DocumentTimeline* DocumentTimeline::Create(
    const bindings::DocumentTimelineOptions& options) {
  Document& document = Window::Current().GetDocument();
  auto* const timeline = bindings::MakeGarbageCollected<DocumentTimeline>(
      document, base::Milliseconds(options.origin_time));
  document.GetDocumentAnimations().AddTimeline(*timeline);
  return timeline;
}

DocumentTimeline::DocumentTimeline(Document& document,
                                   base::TimeDelta origin_time)
    : AnimationTimeline(document), origin_time_(origin_time) {}

DocumentTimeline::~DocumentTimeline() = default;

const bindings::WrapperTypeInfo* DocumentTimeline::GetWrapperTypeInfo() const {
  return &bindings::V8DocumentTimeline::kWrapperTypeInfo;
}

bool DocumentTimeline::IsActive() const {
  const Window* const window = GetDocument().DefaultView();
  return window && !window->LostFrame() &&
         GetDocument().IsCurrentDocumentOfItsWindow();
}

bool DocumentTimeline::IsMonotonicallyIncreasing() const {
  return true;
}

base::TimeTicks DocumentTimeline::ZeroTime() const {
  DCHECK(IsActive());
  return GetDocument().DefaultView()->GetDocumentLoadTiming().navigation_start +
         origin_time_;
}

std::optional<base::TimeDelta> DocumentTimeline::CurrentTimeDelta() {
  if (!IsActive()) {
    return std::nullopt;
  }
  // The clock has no time yet before the document's first frame. As in Blink,
  // that is the zero time of the document's own timeline.
  DocumentAnimations& animations = GetDocument().GetDocumentAnimations();
  const base::TimeTicks time =
      std::max(animations.CurrentTime(), animations.Timeline().ZeroTime());
  return time - ZeroTime();
}

bool DocumentTimeline::WaitsToWake() const {
  return wake_up_time_.has_value();
}

void DocumentTimeline::ScheduleNextService() {
  std::optional<AnimationTimeDelta> time_to_next_effect;
  for (Animation* const animation : AnimationsNeedingUpdate().ToVector()) {
    const std::optional<AnimationTimeDelta> time =
        animation->TimeToEffectChange();
    if (time) {
      time_to_next_effect =
          time_to_next_effect ? std::min(*time_to_next_effect, *time) : *time;
    }
  }
  const base::TimeDelta delay =
      time_to_next_effect ? base::Seconds(time_to_next_effect->InSecondsF())
                          : base::TimeDelta::Max();
  if (delay.is_max()) {
    // Nothing is to change by itself. Blink leaves the timer for a change that
    // no longer comes, whose frame finds nothing to do, while here the end of a
    // script on the command line would wait for it.
    CancelWakeUp();
  } else if (delay < kMinimumDelay) {
    GetDocument().GetDocumentAnimations().ScheduleFrame();
  } else {
    WakeAfter(delay - kMinimumDelay);
  }
}

void DocumentTimeline::WakeAfter(base::TimeDelta delay) {
  const base::TimeTicks time = base::TimeTicks::Now() + delay;
  if (wake_up_time_ && *wake_up_time_ < time) {
    return;
  }
  wake_up_time_ = time;
  PostDelayedTaskInContext(
      GetDocument().ExecutionContextWindow(), TaskType::kInternalDefault,
      base::BindOnce(
          [](const cppgc::WeakPersistent<DocumentTimeline>& timeline,
             uint64_t wake_up) {
            if (timeline) {
              timeline->Wake(wake_up);
            }
          },
          cppgc::WeakPersistent<DocumentTimeline>(this), ++last_wake_up_),
      delay);
}

void DocumentTimeline::CancelWakeUp() {
  ++last_wake_up_;
  wake_up_time_ = std::nullopt;
}

void DocumentTimeline::Wake(uint64_t wake_up) {
  if (wake_up != last_wake_up_) {
    return;
  }
  wake_up_time_ = std::nullopt;
  GetDocument().GetDocumentAnimations().ScheduleFrame();
}

}  // namespace mitto
