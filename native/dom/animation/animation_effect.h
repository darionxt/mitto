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
// What an animation does at a time of its own: the timing that every effect
// has.
//
// Upstream: third_party/blink/renderer/core/animation/animation_effect.h
// Upstream: third_party/blink/renderer/core/animation/animation_effect.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_EFFECT_H_
#define MITTO_DOM_ANIMATION_ANIMATION_EFFECT_H_

#include <optional>

#include "mitto/bindings/dictionaries.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/animation/timing.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Animation;
enum class TimingUpdateReason;

// https://drafts.csswg.org/web-animations-1/#the-animationeffect-interface
class AnimationEffect : public bindings::ScriptWrappable {
 public:
  // What fires the events of a CSS animation or transition as its effect goes
  // on.
  class EventDelegate : public cppgc::GarbageCollected<EventDelegate> {
   public:
    enum class Kind { kCssAnimation, kCssTransition };

    EventDelegate(const EventDelegate&) = delete;
    EventDelegate& operator=(const EventDelegate&) = delete;
    virtual ~EventDelegate();

    virtual void Trace(cppgc::Visitor* visitor) const;

    // A script can move an effect to an animation of the other kind.
    Kind GetKind() const { return kind_; }

    // Whether it wants to know of each iteration of the effect.
    virtual bool RequiresIterationEvents() const = 0;
    // Looks at the effect, which is in `phase` now. LastCalculated() has the
    // time that it is at, or for one that is being cancelled the time before.
    virtual void OnEventCondition(const AnimationEffect& effect,
                                  Timing::Phase phase) = 0;

   protected:
    explicit EventDelegate(Kind kind);

   private:
    const Kind kind_;
  };

  ~AnimationEffect() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Object> GetTiming();
  v8::Local<v8::Object> GetComputedTiming();
  void UpdateTiming(const bindings::OptionalEffectTiming& timing,
                    bindings::ExceptionState& exception_state);

  // The animation that has the effect, or null.
  Animation* GetAnimation() const { return animation_.Get(); }
  virtual void Attach(Animation& animation);
  virtual void Detach();

  const Timing& SpecifiedTiming() const { return timing_; }
  const Timing::NormalizedTiming& NormalizedTiming() const {
    return normalized_timing_;
  }
  // Takes the timing that the style of a CSS animation gives, but for what a
  // script has set.
  void UpdateSpecifiedTiming(const Timing& timing);
  // From now on that gives nothing.
  void SetIgnoreCssTiming() { timing_.overrides = Timing::Members::All(); }

  // Null for an effect without events.
  EventDelegate* GetEventDelegate() const { return event_delegate_.Get(); }
  void SetEventDelegate(EventDelegate* delegate) { event_delegate_ = delegate; }

  // The animation's time when it was last cancelled.
  AnimationTimeDelta CancelTime() const { return cancel_time_; }
  void SetCancelTime(AnimationTimeDelta time) { cancel_time_ = time; }

  // What the effect comes to at the time of its animation, which updates it
  // first where that has changed.
  const Timing::CalculatedTiming& Calculated();
  // The same without an update.
  const Timing::CalculatedTiming& LastCalculated() const { return calculated_; }

  // For the animation: works out what the effect comes to at `time`, which
  // moves on at `playback_rate`, and has it do that.
  void UpdateInheritedTime(std::optional<AnimationTimeDelta> time,
                           double playback_rate,
                           TimingUpdateReason reason);
  // Has the next UpdateInheritedTime() work it out, though no time has passed.
  void Invalidate() { needs_update_ = true; }

 protected:
  explicit AnimationEffect(const Timing& timing);

  bool RequiresIterationEvents() const;

  // The same at once, for an effect that a script changed.
  void InvalidateAndNotifyOwner();

  // Has the effect do what LastCalculated() says, which has just changed. It
  // has an animation.
  virtual void UpdateChildrenAndEffects() = 0;

  // How long it is from `local_time`, which is that of Calculated(), until the
  // effect needs another look as time runs on or back, or Max() if it does not.
  virtual AnimationTimeDelta CalculateTimeToEffectChange(
      bool forwards,
      std::optional<AnimationTimeDelta> local_time) const = 0;

 private:
  cppgc::Member<Animation> animation_;
  cppgc::Member<EventDelegate> event_delegate_;
  Timing timing_;
  Timing::NormalizedTiming normalized_timing_;
  Timing::CalculatedTiming calculated_;
  AnimationTimeDelta cancel_time_;
  bool needs_update_ = true;
  // As of the last update.
  bool last_requires_iteration_events_ = false;
  std::optional<AnimationTimeDelta> last_update_time_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_EFFECT_H_
