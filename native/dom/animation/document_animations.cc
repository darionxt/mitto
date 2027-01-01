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

#include "mitto/dom/animation/document_animations.h"

#include <algorithm>
#include <map>
#include <ranges>

#include "base/functional/bind.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/css_property.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/animation_timeline.h"
#include "mitto/dom/animation/document_timeline.h"
#include "mitto/dom/animation/keyframe_effect.h"
#include "mitto/dom/animation_frame_controller.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/frame.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/script_forbidden_scope.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/layout/casting.h"
#include "mitto/layout/svg/layout_svg_transformable_container.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-microtask-queue.h"

namespace mitto {

namespace {

// The documents that `frame` and the frames inside it show.
void AppendDocuments(Frame& frame, std::vector<Document*>& documents) {
  const Window* const window = frame.DomWindow();
  if (window && window->HasDocument()) {
    documents.push_back(&window->GetDocument());
  }
  for (size_t i = 0; i < frame.ChildCount(); ++i) {
    if (Frame* const child = frame.ChildAt(i)) {
      AppendDocuments(*child, documents);
    }
  }
}

}  // namespace

DocumentAnimations::DocumentAnimations(Document& document)
    : document_(&document) {}

DocumentAnimations::~DocumentAnimations() = default;

void DocumentAnimations::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(document_);
  visitor->Trace(timeline_);
  visitor->Trace(timelines_of_scripts_);
  visitor->Trace(pending_);
  visitor->Trace(kept_alive_);
}

DocumentTimeline& DocumentAnimations::Timeline() {
  if (!timeline_) {
    timeline_ = bindings::MakeGarbageCollected<DocumentTimeline>(*document_);
  }
  return *timeline_;
}

void DocumentAnimations::AddTimeline(AnimationTimeline& timeline) {
  timelines_of_scripts_.EraseIf(
      [](const AnimationTimeline* other) { return !other; });
  timelines_of_scripts_.push_back(&timeline);
}

std::vector<cppgc::Persistent<AnimationTimeline>>
DocumentAnimations::Timelines() const {
  std::vector<cppgc::Persistent<AnimationTimeline>> timelines;
  if (timeline_) {
    timelines.emplace_back(timeline_.Get());
  }
  for (AnimationTimeline* const timeline :
       timelines_of_scripts_.ToStdVector()) {
    if (timeline) {
      timelines.emplace_back(timeline);
    }
  }
  return timelines;
}

base::TimeTicks DocumentAnimations::CurrentTime() {
  // Chrome begins a document's first frame as soon as it can, after which the
  // clock moves on by itself, while the Page begins none until something waits
  // for one. A task asks once, so that the time stands still while it runs.
  if (clock_.CurrentTime().is_null() &&
      task_of_first_frame_check_ != AnimationClock::CurrentTask()) {
    task_of_first_frame_check_ = AnimationClock::CurrentTask();
    const AnimationFrameController* const frames = GetAnimationFrames();
    if (frames && frames->HasHadTimeForFrame()) {
      clock_.SetAllowedToDynamicallyUpdateTime(true);
    }
  }
  return clock_.CurrentTime();
}

AnimationFrameController* DocumentAnimations::GetAnimationFrames() const {
  return document_->IsCurrentDocumentOfItsWindow()
             ? document_->DefaultView()->GetAnimationFrames()
             : nullptr;
}

void DocumentAnimations::ScheduleFrame() {
  if (AnimationFrameController* const frames = GetAnimationFrames()) {
    frames->RequestFrameForAnimations();
  }
}

bool DocumentAnimations::WaitsToWake() const {
  return std::ranges::any_of(Timelines(), &AnimationTimeline::WaitsToWake);
}

void DocumentAnimations::AddPending(Animation& animation) {
  document_->StyleAnimationUse()->DidUseAnimation();
  pending_.push_back(&animation);
  ScheduleFrame();
  // A page that nobody sees gets no frames.
  Window* const window = document_->ExecutionContextWindow();
  if (window && document_->Hidden() && !has_task_for_pending_) {
    has_task_for_pending_ = true;
    PostTaskInContext(
        window, TaskType::kInternalDefault,
        base::BindOnce(
            [](const cppgc::WeakPersistent<DocumentAnimations>& animations) {
              if (animations) {
                animations->has_task_for_pending_ = false;
                animations->StartPendingAnimations(/*is_in_frame=*/false);
              }
            },
            cppgc::WeakPersistent<DocumentAnimations>(this)));
  }
}

void DocumentAnimations::SetKeptAlive(Animation& animation,
                                      bool is_kept_alive) {
  if (is_kept_alive) {
    kept_alive_.push_back(&animation);
  } else {
    kept_alive_.EraseIf(
        [&animation](const Animation* other) { return other == &animation; });
  }
}

void DocumentAnimations::UpdateAnimationTiming(TimingUpdateReason reason) {
  for (AnimationTimeline* const timeline : Timelines()) {
    timeline->ServiceAnimations(reason);
  }
}

void DocumentAnimations::UpdateAnimationTimingForAnimationFrame() {
  UpdateAnimationTiming(TimingUpdateReason::kForAnimationFrame);
  RemoveReplacedAnimations();
  v8::MicrotasksScope::PerformCheckpoint(v8::Isolate::GetCurrent());
}

void DocumentAnimations::UpdateAnimationTimingIfNeeded() {
  const std::vector<cppgc::Persistent<AnimationTimeline>> timelines =
      Timelines();
  if (std::ranges::any_of(timelines,
                          &AnimationTimeline::NeedsAnimationTimingUpdate)) {
    UpdateAnimationTiming(TimingUpdateReason::kOnDemand);
  }
}

void DocumentAnimations::UpdateAnimations() {
  // What the frame's callbacks changed, which the update of the styles that
  // comes before this in Blink's frame takes in. It can start animations.
  if (document_->MayAnimateStyles()) {
    document_->UpdateStyleAndLayoutTree();
  }
  UpdateAnimationTimingIfNeeded();
  {
    // The promises that this settles wait for a task, so that no script runs
    // before the frame ends.
    const ScriptForbiddenScope forbid_script;
    StartPendingAnimations(/*is_in_frame=*/true);
  }
  for (AnimationTimeline* const timeline : Timelines()) {
    timeline->ScheduleNextService();
  }
  if (HasFinishOnCompositor()) {
    ScheduleFrame();
  }
}

void DocumentAnimations::StartPendingAnimations(bool is_in_frame) {
  CPPGC_PLUGIN_IGNORE("|pending_| holds them until all of them have started.")
  const std::vector<Animation*> pending = pending_.ToStdVector();
  CPPGC_PLUGIN_IGNORE("|pending_| holds them until all of them have started.")
  std::vector<Animation*> waiting_for_start_time;
  for (Animation* const animation : pending) {
    animation->DidLeavePendingAnimations();
    AnimationTimeline* const timeline = animation->TimelineInternal();
    if (!timeline || !timeline->IsActive()) {
      continue;
    }
    // Those that wait for a start time get theirs after the others.
    if (animation->Playing() && !animation->StartTimeInternal()) {
      waiting_for_start_time.push_back(animation);
    } else if (animation->PendingInternal()) {
      animation->NotifyReady(*timeline->CurrentTimeInternal());
    }
  }
  const bool start_at_frame_time =
      is_in_frame && StartAtFrameTime(waiting_for_start_time);
  for (Animation* const animation : waiting_for_start_time) {
    AnimationTimeline* const timeline = animation->TimelineInternal();
    if (!timeline || !timeline->IsActive()) {
      continue;
    }
    if (start_at_frame_time && timeline->IsMonotonicallyIncreasing()) {
      const auto& document_timeline =
          static_cast<const DocumentTimeline&>(*timeline);
      // As PendingAnimations::NotifyCompositorAnimationStarted() works it out.
      // The rounding of the two shows in `startTime`.
      animation->NotifyReady(
          AnimationTimeDelta(frame_time_.since_origin()) -
          AnimationTimeDelta(document_timeline.ZeroTime().since_origin()));
    } else {
      animation->NotifyReady(*timeline->CurrentTimeInternal());
    }
  }
  size_t started = pending.size();
  pending_.EraseIf(
      [&started](const Animation*) { return started > 0 && started--; });
}

// An animation that Chrome's compositor runs starts at the time that the frame
// has there, and all others that start in the same frame wait for that time. A
// document that loads between two vsyncs gets a first frame that has the time
// of the earlier one, which its timeline does not go back to.
bool DocumentAnimations::StartAtFrameTime(
    const std::vector<Animation*>& animations) {
  if (animations.empty() || !Timeline().IsActive()) {
    return false;
  }
  const auto can_start = [&](const Animation* animation) {
    KeyframeEffect* const effect = animation->GetKeyframeEffect();
    return effect &&
           animation->TimelineInternal()->IsMonotonicallyIncreasing() &&
           animation->EffectivePlaybackRate() != 0 &&
           effect->CanStartOnCompositor() &&
           !HasIncompatibleAnimations(*animation);
  };
  // An inner `svg` or a `use` may still have the transform of an `x` that is
  // gone.
  const auto waits_for_layout = [](const Animation* animation) {
    const KeyframeEffect* const effect = animation->GetKeyframeEffect();
    const Element* const target = effect ? effect->EffectTarget() : nullptr;
    const auto* const container =
        target ? DynamicTo<LayoutSVGTransformableContainer>(
                     target->GetLayoutObject())
               : nullptr;
    return container && container->NeedsLayout() &&
           container->HasAdditionalTransform();
  };
  document_->UpdateStyleAndLayoutTree();
  if (std::ranges::none_of(animations, [&](const Animation* animation) {
        return can_start(animation) || waits_for_layout(animation);
      })) {
    return false;
  }
  // Blink asks once the frame is painted.
  document_->UpdateStyleAndLayout();
  return std::ranges::any_of(animations, [&](const Animation* animation) {
    return can_start(animation) &&
           animation->GetKeyframeEffect()->IsTargetPainted();
  });
}

// cc's KeyframeModel has finished once its active time is up, also backwards,
// and LayerTreeHostImpl::UpdateAnimationState() asks for a commit so as to send
// that event. All other animations that end have their frame or need none.
bool DocumentAnimations::HasFinishOnCompositor() {
  std::vector<cppgc::Persistent<Animation>> ending;
  for (AnimationTimeline* const timeline : Timelines()) {
    if (!timeline->IsMonotonicallyIncreasing()) {
      continue;
    }
    for (Animation* const animation : timeline->GetAnimations()) {
      if (animation->IsReversedAtEndOfDelay()) {
        ending.emplace_back(animation);
      }
    }
  }
  if (ending.empty()) {
    return false;
  }
  document_->UpdateStyleAndLayout();
  return std::ranges::any_of(ending, [this](const auto& animation) {
    const KeyframeEffect* const effect = animation->GetKeyframeEffect();
    return effect && effect->IsForCompositor() && effect->IsTargetPainted() &&
           !HasIncompatibleAnimations(*animation);
  });
}

// HasIncompatibleAnimations() of Blink's compositor_animations.cc: the
// compositor runs no animation beside another one of the same property. A
// paused or finished one below it does not count, as the keyframes that the
// compositor takes replace what that comes to.
bool DocumentAnimations::HasIncompatibleAnimations(
    const Animation& animation) const {
  const KeyframeEffect& effect = *animation.GetKeyframeEffect();
  const std::vector<CssPropertyName> properties = effect.Model().Properties();
  for (AnimationTimeline* const timeline : Timelines()) {
    for (const Animation* const other : timeline->GetAnimations()) {
      const KeyframeEffect* const other_effect = other->GetKeyframeEffect();
      if (other == &animation || !other_effect ||
          other_effect->EffectTarget() != effect.EffectTarget()) {
        continue;
      }
      if (!other->Pending() && !other->Playing() &&
          (other->CalculatePlayState() ==
               Animation::AnimationPlayState::kIdle ||
           Animation::HasLowerCompositeOrderingByAddress(other, &animation))) {
        continue;
      }
      if (std::ranges::any_of(other_effect->Model().Properties(),
                              [&](const CssPropertyName& property) {
                                return std::ranges::contains(properties,
                                                             property);
                              })) {
        return true;
      }
    }
  }
  return false;
}

HeapValueVector<cppgc::Member<Animation>> DocumentAnimations::GetAnimations(
    const Node& tree_scope,
    base::FunctionRef<bool(const Animation&)> is_wanted) {
  document_->UpdateStyleAndLayoutTree();
  HeapValueVector<cppgc::Member<Animation>> animations;
  if (Frame* const frame = document_->GetFrame()) {
    CPPGC_PLUGIN_IGNORE(
        "The windows of the page's frames hold their documents.")
    std::vector<Document*> documents;
    AppendDocuments(frame->Top(), documents);
    for (Document* const document : documents) {
      if (const DocumentAnimations* const of_document =
              document->GetDocumentAnimationsIfExists()) {
        of_document->AppendAnimationsTargeting(tree_scope, animations);
      }
    }
  } else {
    AppendAnimationsTargeting(tree_scope, animations);
  }
  animations.EraseIf(
      [&](const Animation* animation) { return !is_wanted(*animation); });
  std::ranges::sort(animations, &Animation::HasLowerCompositeOrdering);
  return animations;
}

void DocumentAnimations::AppendAnimationsTargeting(
    const Node& tree_scope,
    HeapValueVector<cppgc::Member<Animation>>& animations) const {
  for (AnimationTimeline* const timeline : Timelines()) {
    for (Animation* const animation : timeline->GetAnimations()) {
      KeyframeEffect* const effect = animation->GetKeyframeEffect();
      if (animation->IsReplaceStateRemoved() || !effect) {
        continue;
      }
      const Timing::CalculatedTiming& timing = effect->Calculated();
      if (!timing.is_current && !timing.is_in_effect) {
        continue;
      }
      const Element* const target = effect->Target();
      if (target && target->IsConnected() &&
          &target->TreeRoot() == &tree_scope) {
        animations.push_back(animation);
      }
    }
  }
}

void DocumentAnimations::RemoveReplacedAnimations() {
  // The replaceable animations of each target, which come in the order in
  // which their first ones do.
  HeapValueVector<HeapValueVector<cppgc::Member<Animation>>> replaceable;
  CPPGC_PLUGIN_IGNORE(
      "|replaceable| holds the animations, whose effects hold them.")
  std::map<const Element*, size_t> index_of_target;
  for (AnimationTimeline* const timeline : Timelines()) {
    for (Animation* const animation : timeline->GetAnimations()) {
      if (!animation->IsReplaceable()) {
        continue;
      }
      const Element* const target =
          animation->GetKeyframeEffect()->EffectTarget();
      if (&target->GetDocument() != &animation->GetDocument()) {
        continue;
      }
      const auto [found, is_new] =
          index_of_target.try_emplace(target, replaceable.size());
      if (is_new) {
        replaceable.emplace_back();
      }
      replaceable[found->second].push_back(animation);
    }
  }

  CPPGC_PLUGIN_IGNORE("|replaceable| holds them.")
  std::vector<Animation*> to_remove;
  for (HeapValueVector<cppgc::Member<Animation>>& animations : replaceable) {
    if (animations.size() == 1) {
      continue;
    }
    std::ranges::sort(animations, &Animation::HasLowerCompositeOrdering);
    // From the top down: one goes if those above it have all its properties.
    std::vector<CssPropertyName> replaced_properties;
    for (Animation* const animation : std::views::reverse(animations)) {
      bool is_replaced = animation->IsReplaceStateActive();
      for (const CssPropertyName& property :
           animation->GetKeyframeEffect()->Model().Properties()) {
        if (!std::ranges::contains(replaced_properties, property)) {
          replaced_properties.push_back(property);
          is_replaced = false;
        }
      }
      if (is_replaced) {
        to_remove.push_back(animation);
      }
    }
  }
  // In composite order, each in a microtask, so that an animation's finish
  // event comes before its remove event. A microtask takes an allocation, which
  // may do away with an animation of a later one.
  const std::vector<cppgc::WeakPersistent<Animation>> weak_animations(
      to_remove.rbegin(), to_remove.rend());
  for (const cppgc::WeakPersistent<Animation>& weak_animation :
       weak_animations) {
    EnqueueMicrotask(v8::Isolate::GetCurrent(),
                     base::BindOnce(
                         [](const cppgc::WeakPersistent<Animation>& animation) {
                           if (animation) {
                             animation->RemoveReplacedAnimation();
                           }
                         },
                         weak_animation));
  }
}

}  // namespace mitto
