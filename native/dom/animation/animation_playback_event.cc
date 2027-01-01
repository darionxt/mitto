// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/animation_playback_event.h"

#include <variant>

#include "mitto/bindings/script_wrappable.h"
#include "mitto/bindings/v8_animation_playback_event.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-value.h"

namespace mitto {

// static
AnimationPlaybackEvent* AnimationPlaybackEvent::Create(
    const std::u16string& type,
    const bindings::AnimationPlaybackEventInit& init) {
  return bindings::MakeGarbageCollected<AnimationPlaybackEvent>(type, init);
}

// static
AnimationPlaybackEvent* AnimationPlaybackEvent::CreateTrusted(
    const std::u16string& type,
    std::optional<double> current_time,
    std::optional<double> timeline_time) {
  bindings::AnimationPlaybackEventInit init;
  init.current_time = current_time;
  init.timeline_time = timeline_time;
  AnimationPlaybackEvent* const event = Create(type, init);
  event->SetTrusted(true);
  return event;
}

AnimationPlaybackEvent::AnimationPlaybackEvent(
    const std::u16string& type,
    const bindings::AnimationPlaybackEventInit& init)
    : Event(type, init),
      current_time_(init.current_time),
      timeline_time_(init.timeline_time) {}

AnimationPlaybackEvent::~AnimationPlaybackEvent() = default;

const bindings::WrapperTypeInfo* AnimationPlaybackEvent::GetWrapperTypeInfo()
    const {
  return &bindings::V8AnimationPlaybackEvent::kWrapperTypeInfo;
}

void AnimationPlaybackEvent::Trace(cppgc::Visitor* visitor) const {
  Event::Trace(visitor);
  visitor->Trace(current_time_);
  visitor->Trace(timeline_time_);
}

AnimationPlaybackEvent::Time::Time(
    const std::optional<bindings::DoubleOrCSSNumericValue>& time) {
  if (!time) {
    return;
  }
  if (const double* const milliseconds = std::get_if<double>(&*time)) {
    number = *milliseconds;
  } else {
    value = std::get<CSSNumericValue*>(*time);
  }
}

void AnimationPlaybackEvent::Time::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(value);
}

// static
v8::Local<v8::Value> AnimationPlaybackEvent::TimeToV8(const Time& time) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  if (time.value) {
    return bindings::ToV8(isolate, time.value.Get());
  }
  return bindings::ToV8NullableNumber(isolate, time.number);
}

}  // namespace mitto
