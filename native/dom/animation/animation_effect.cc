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

#include "mitto/dom/animation/animation_effect.h"

#include "base/check.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/per_context_data.h"
#include "mitto/bindings/v8_animation_effect.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/timing_input.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"

namespace mitto {

AnimationEffect::EventDelegate::EventDelegate(Kind kind) : kind_(kind) {}

AnimationEffect::EventDelegate::~EventDelegate() = default;

void AnimationEffect::EventDelegate::Trace(cppgc::Visitor* visitor) const {}

AnimationEffect::AnimationEffect(const Timing& timing)
    : timing_(timing), normalized_timing_(timing.Normalize()) {
  timing_.AssertValid();
}

AnimationEffect::~AnimationEffect() = default;

const bindings::WrapperTypeInfo* AnimationEffect::GetWrapperTypeInfo() const {
  return &bindings::V8AnimationEffect::kWrapperTypeInfo;
}

void AnimationEffect::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(animation_);
  visitor->Trace(event_delegate_);
}

v8::Local<v8::Object> AnimationEffect::GetTiming() {
  if (animation_) {
    animation_->FlushPendingUpdates();
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope context_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  return timing_.ToEffectTiming(isolate);
}

v8::Local<v8::Object> AnimationEffect::GetComputedTiming() {
  // The animation may have moved on since the last frame.
  if (animation_ && (animation_->CurrentTimeInternal() != last_update_time_ ||
                     animation_->Outdated())) {
    animation_->Update(TimingUpdateReason::kOnDemand);
  }
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::Context::Scope context_scope(
      bindings::ReceiverRealmScope::CreationContext(isolate));
  return timing_.ToComputedEffectTiming(isolate, Calculated(),
                                        normalized_timing_);
}

void AnimationEffect::UpdateTiming(const bindings::OptionalEffectTiming& timing,
                                   bindings::ExceptionState& exception_state) {
  // As in Blink, a length in the easing goes by no document.
  if (!mitto::UpdateTiming(timing_, timing, /*document=*/nullptr,
                           exception_state)) {
    return;
  }
  normalized_timing_ = timing_.Normalize();
  InvalidateAndNotifyOwner();
}

void AnimationEffect::UpdateSpecifiedTiming(const Timing& timing) {
  const Timing::Members overrides = timing_.overrides;
  const auto update = [overrides](Timing::Member member, auto& target,
                                  const auto& value) {
    if (!overrides.Has(member)) {
      target = value;
    }
  };
  using enum Timing::Member;
  update(kStartDelay, timing_.start_delay, timing.start_delay);
  update(kDirection, timing_.direction, timing.direction);
  update(kDuration, timing_.iteration_duration, timing.iteration_duration);
  update(kEndDelay, timing_.end_delay, timing.end_delay);
  update(kFillMode, timing_.fill_mode, timing.fill_mode);
  update(kIterationCount, timing_.iteration_count, timing.iteration_count);
  update(kIterationStart, timing_.iteration_start, timing.iteration_start);
  update(kTimingFunction, timing_.timing_function, timing.timing_function);
  normalized_timing_ = timing_.Normalize();
  InvalidateAndNotifyOwner();
}

void AnimationEffect::Attach(Animation& animation) {
  animation_ = &animation;
}

void AnimationEffect::Detach() {
  DCHECK(animation_);
  // Its timing stays as it was last calculated, as in Blink.
  animation_ = nullptr;
}

const Timing::CalculatedTiming& AnimationEffect::Calculated() {
  if (animation_) {
    animation_->UpdateIfNecessary();
  }
  return calculated_;
}

void AnimationEffect::UpdateInheritedTime(
    std::optional<AnimationTimeDelta> time,
    double playback_rate,
    TimingUpdateReason reason) {
  // As in Blink, another playback rate alone changes nothing.
  const bool needs_update = needs_update_ || last_update_time_ != time;
  needs_update_ = false;
  last_update_time_ = time;
  if (needs_update) {
    const Timing::CalculatedTiming calculated =
        timing_.CalculateTimings(time, normalized_timing_, playback_rate,
                                 /*is_endpoint_inclusive=*/reason ==
                                     TimingUpdateReason::kForCommitStyles);
    const bool was_cancelled = calculated.phase == Timing::Phase::kNone &&
                               calculated_.phase != Timing::Phase::kNone;
    if (was_cancelled && event_delegate_) {
      event_delegate_->OnEventCondition(*this, calculated.phase);
    }
    calculated_ = calculated;
  }
  // Also where the effect stays as it was, as the animation may have a start
  // time only now.
  if (event_delegate_ && reason == TimingUpdateReason::kForAnimationFrame &&
      (!animation_ || animation_->IsEventDispatchAllowed())) {
    event_delegate_->OnEventCondition(*this, calculated_.phase);
  }
  // A listener for the iterations can come without any other change.
  const bool requires_iteration_events = RequiresIterationEvents();
  if (needs_update ||
      last_requires_iteration_events_ != requires_iteration_events) {
    last_requires_iteration_events_ = requires_iteration_events;
    calculated_.time_to_forwards_effect_change =
        CalculateTimeToEffectChange(/*forwards=*/true, time);
    calculated_.time_to_reverse_effect_change =
        CalculateTimeToEffectChange(/*forwards=*/false, time);
  }
  if (needs_update) {
    UpdateChildrenAndEffects();
  }
}

bool AnimationEffect::RequiresIterationEvents() const {
  return event_delegate_ && event_delegate_->RequiresIterationEvents();
}

void AnimationEffect::InvalidateAndNotifyOwner() {
  Invalidate();
  if (animation_) {
    animation_->EffectInvalidated();
  }
}

}  // namespace mitto
