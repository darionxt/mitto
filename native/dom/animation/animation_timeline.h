// Copyright 2017 The Chromium Authors
// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// What animations go by the time of.
//
// Upstream: third_party/blink/renderer/core/animation/animation_timeline.h
// Upstream: third_party/blink/renderer/core/animation/animation_timeline.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_TIMELINE_H_
#define MITTO_DOM_ANIMATION_ANIMATION_TIMELINE_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "base/time/time.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Animation;
class AnimationEffect;
class Document;
enum class TimingUpdateReason;

// https://drafts.csswg.org/web-animations-1/#the-animationtimeline-interface
class AnimationTimeline : public bindings::ScriptWrappable {
 public:
  // The one a Known Gap gives, such as `new ScrollTimeline()`, whose wrapper is
  // of `info`. It is never active, as a scroll timeline of nothing that scrolls
  // is, so an animation of it waits to start.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);
  // One like that for a style that names a timeline without behaviour.
  static AnimationTimeline* CreateInactive(Document& document);

  ~AnimationTimeline() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  v8::Local<v8::Value> CurrentTime();
  // Null, as only a timeline of progress has one.
  v8::Local<v8::Value> Duration() const;

  Document& GetDocument() const { return *document_; }
  virtual bool IsActive() const = 0;
  // Whether its time only grows, as a scroll timeline's does not.
  virtual bool IsMonotonicallyIncreasing() const = 0;
  // Unresolved while it is inactive.
  virtual std::optional<base::TimeDelta> CurrentTimeDelta() = 0;
  std::optional<AnimationTimeDelta> CurrentTimeInternal();

  // Asks for the frame in which one of its animations next changes, if any
  // does.
  virtual void ScheduleNextService() = 0;
  // Whether it is to ask for that frame once a delay has passed.
  virtual bool WaitsToWake() const = 0;

  // An animation of the timeline comes or goes.
  void AnimationAttached(Animation& animation);
  void AnimationDetached(Animation& animation);
  // Those there are, which neither the timeline nor the list keeps alive: the
  // caller allocates nothing until something holds them.
  std::vector<Animation*> GetAnimations() const;

  // An animation has become outdated, and the next frame brings it up to
  // date, or has been brought up to date.
  void SetOutdatedAnimation(Animation& animation);
  void ClearOutdatedAnimation();

  // Whether time has passed for one of its animations, or something else
  // changed it.
  bool NeedsAnimationTimingUpdate();
  // Brings the animations that wait for it up to date, in composite order.
  void ServiceAnimations(TimingUpdateReason reason);

  // A new animation of `effect`, which plays.
  Animation* Play(AnimationEffect* effect,
                  bindings::ExceptionState& exception_state);

 protected:
  explicit AnimationTimeline(Document& document);

  // The animations that time may change, which the timeline keeps alive.
  const HeapVector<Animation>& AnimationsNeedingUpdate() const {
    return animations_needing_update_;
  }

 private:
  const cppgc::Member<Document> document_;
  WeakHeapVector<Animation> animations_;
  // How many `animations_` has when those that are gone are next taken out.
  size_t compact_at_ = 64;
  HeapVector<Animation> animations_needing_update_;
  size_t outdated_animation_count_ = 0;
  std::optional<base::TimeDelta> last_current_time_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_TIMELINE_H_
