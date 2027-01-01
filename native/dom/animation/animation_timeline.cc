// Copyright 2019 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/animation_timeline.h"

#include <algorithm>
#include <vector>

#include "base/check.h"
#include "base/check_op.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_animation_timeline.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/document.h"
#include "mitto/dom/window.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace mitto {

namespace {

// The timeline behind an object of an interface that has no behaviour yet.
class InactiveTimeline : public AnimationTimeline {
 public:
  explicit InactiveTimeline(Document& document) : AnimationTimeline(document) {}

  // AnimationTimeline:
  bool IsActive() const override { return false; }
  bool IsMonotonicallyIncreasing() const override { return false; }
  std::optional<base::TimeDelta> CurrentTimeDelta() override {
    return std::nullopt;
  }
  void ScheduleNextService() override {}
  bool WaitsToWake() const override { return false; }
};

}  // namespace

// static
bindings::ScriptWrappable* AnimationTimeline::CreateForKnownGap(
    const bindings::WrapperTypeInfo& info) {
  Document& document = Window::Current().GetDocument();
  bindings::ScriptWrappable* const timeline =
      bindings::MakeForKnownGap<InactiveTimeline>(
          info, bindings::V8AnimationTimeline::kWrapperTypeInfo, document);
  document.GetDocumentAnimations().AddTimeline(
      static_cast<AnimationTimeline&>(*timeline));
  return timeline;
}

// static
AnimationTimeline* AnimationTimeline::CreateInactive(Document& document) {
  auto* const timeline =
      bindings::MakeGarbageCollected<InactiveTimeline>(document);
  document.GetDocumentAnimations().AddTimeline(*timeline);
  return timeline;
}

AnimationTimeline::AnimationTimeline(Document& document)
    : document_(&document) {}

AnimationTimeline::~AnimationTimeline() = default;

const bindings::WrapperTypeInfo* AnimationTimeline::GetWrapperTypeInfo() const {
  return &bindings::V8AnimationTimeline::kWrapperTypeInfo;
}

void AnimationTimeline::Trace(cppgc::Visitor* visitor) const {
  bindings::ScriptWrappable::Trace(visitor);
  visitor->Trace(document_);
  visitor->Trace(animations_);
  visitor->Trace(animations_needing_update_);
}

v8::Local<v8::Value> AnimationTimeline::CurrentTime() {
  const std::optional<base::TimeDelta> time = CurrentTimeDelta();
  return bindings::ToV8NullableNumber(
      v8::Isolate::GetCurrent(),
      time ? std::optional(time->InMillisecondsF()) : std::nullopt);
}

v8::Local<v8::Value> AnimationTimeline::Duration() const {
  return v8::Null(v8::Isolate::GetCurrent());
}

std::optional<AnimationTimeDelta> AnimationTimeline::CurrentTimeInternal() {
  const std::optional<base::TimeDelta> time = CurrentTimeDelta();
  return time ? std::optional(AnimationTimeDelta(*time)) : std::nullopt;
}

void AnimationTimeline::AnimationAttached(Animation& animation) {
  if (animations_.size() >= compact_at_) {
    animations_.EraseIf([](const Animation* other) { return !other; });
    compact_at_ = std::max<size_t>(64, animations_.size() * 2);
  }
  animations_.push_back(&animation);
}

void AnimationTimeline::AnimationDetached(Animation& animation) {
  const auto is_animation = [&animation](const Animation* other) {
    return other == &animation;
  };
  animations_.EraseIf(is_animation);
  if (animation.NeedsTimelineUpdate()) {
    animation.SetNeedsTimelineUpdate(false);
    animations_needing_update_.EraseIf(is_animation);
  }
  if (animation.Outdated()) {
    ClearOutdatedAnimation();
  }
  // The frame works out anew whether the timeline is to wake up. As in Blink,
  // one comes when a script gives an animation another timeline.
  if (WaitsToWake()) {
    document_->GetDocumentAnimations().ScheduleFrame();
  }
}

HeapValueVector<cppgc::Member<Animation>> AnimationTimeline::GetAnimations()
    const {
  HeapValueVector<cppgc::Member<Animation>> animations = animations_.ToVector();
  animations.EraseIf([](const Animation* animation) { return !animation; });
  return animations;
}

void AnimationTimeline::SetOutdatedAnimation(Animation& animation) {
  DCHECK(animation.Outdated());
  ++outdated_animation_count_;
  if (!animation.NeedsTimelineUpdate()) {
    animation.SetNeedsTimelineUpdate(true);
    animations_needing_update_.push_back(&animation);
  }
  if (IsActive()) {
    document_->GetDocumentAnimations().ScheduleFrame();
  }
}

void AnimationTimeline::ClearOutdatedAnimation() {
  DCHECK_GT(outdated_animation_count_, 0u);
  --outdated_animation_count_;
}

bool AnimationTimeline::NeedsAnimationTimingUpdate() {
  if (outdated_animation_count_ > 0) {
    return true;
  }
  const std::optional<base::TimeDelta> current_time = CurrentTimeDelta();
  if (current_time == last_current_time_) {
    return false;
  }
  if (animations_needing_update_.empty()) {
    last_current_time_ = current_time;
    return false;
  }
  return true;
}

void AnimationTimeline::ServiceAnimations(TimingUpdateReason reason) {
  last_current_time_ = CurrentTimeDelta();
  CPPGC_PLUGIN_IGNORE(
      "|animations_needing_update_| holds them until all are up to date.")
  std::vector<Animation*> animations = animations_needing_update_.ToStdVector();
  std::ranges::sort(animations, &Animation::HasLowerCompositeOrderingByAddress);
  bool is_any_done = false;
  for (Animation* const animation : animations) {
    if (!animation->Update(reason)) {
      animation->SetNeedsTimelineUpdate(false);
      is_any_done = true;
    }
  }
  if (is_any_done) {
    animations_needing_update_.EraseIf([](const Animation* animation) {
      return !animation->NeedsTimelineUpdate();
    });
  }
  DCHECK_EQ(outdated_animation_count_, 0u);
}

Animation* AnimationTimeline::Play(AnimationEffect* effect,
                                   bindings::ExceptionState& exception_state) {
  Animation* const animation =
      bindings::MakeGarbageCollected<Animation>(*document_, this, effect);
  animation->Play(exception_state);
  return animation;
}

}  // namespace mitto
