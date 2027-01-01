// Copyright 2014 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// The event that an animation fires as it finishes, is canceled or is removed.
//
// Upstream: third_party/blink/renderer/core/events/animation_playback_event.h
// Upstream: third_party/blink/renderer/core/events/animation_playback_event.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_PLAYBACK_EVENT_H_
#define MITTO_DOM_ANIMATION_ANIMATION_PLAYBACK_EVENT_H_

#include <optional>
#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

class CSSNumericValue;

// https://drafts.csswg.org/web-animations-1/#the-animationplaybackevent-interface
class AnimationPlaybackEvent final : public Event {
 public:
  static AnimationPlaybackEvent* Create(
      const std::u16string& type,
      const bindings::AnimationPlaybackEventInit& init);
  // A trusted event with the times in milliseconds, if they are resolved.
  static AnimationPlaybackEvent* CreateTrusted(
      const std::u16string& type,
      std::optional<double> current_time,
      std::optional<double> timeline_time);

  AnimationPlaybackEvent(const std::u16string& type,
                         const bindings::AnimationPlaybackEventInit& init);
  ~AnimationPlaybackEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Value> CurrentTime() const { return TimeToV8(current_time_); }
  v8::Local<v8::Value> TimelineTime() const { return TimeToV8(timeline_time_); }

 private:
  // A number, a value of the Typed OM, or neither.
  struct Time {
    CPPGC_DISALLOW_NEW();

   public:
    explicit Time(const std::optional<bindings::DoubleOrCSSNumericValue>& time);

    void Trace(cppgc::Visitor* visitor) const;

    std::optional<double> number;
    cppgc::Member<CSSNumericValue> value;
  };

  static v8::Local<v8::Value> TimeToV8(const Time& time);

  const Time current_time_;
  const Time timeline_time_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_PLAYBACK_EVENT_H_
