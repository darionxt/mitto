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
// Copyright 2015 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/css_animations.h"

#include <algorithm>
#include <ranges>
#include <utility>

#include "base/check.h"
#include "base/check_op.h"
#include "base/notreached.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/css/style_rule.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/animation_timeline.h"
#include "mitto/dom/animation/css_animation.h"
#include "mitto/dom/animation/css_keyframes.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation/document_timeline.h"
#include "mitto/dom/animation/keyframe_effect.h"
#include "mitto/dom/animation_event.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/style_engine.h"
#include "mitto/dom/window.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/interpolation/active_interpolations.h"
#include "mitto/style/interpolation/interpolation.h"
#include "mitto/style/style_animation_data.h"
#include "mitto/style/timing_function.h"
#include "v8/include/cppgc/macros.h"

namespace mitto {

namespace {

using AnimationPlayState = Animation::AnimationPlayState;
using TimelineKind = CssAnimationData::TimelineKind;

class CssAnimationEventDelegate final : public AnimationEffect::EventDelegate {
 public:
  static constexpr Kind kKind = Kind::kCssAnimation;

  CssAnimationEventDelegate(Element& target,
                            PseudoId pseudo_id,
                            const std::u16string& name,
                            const CssAnimationEventDelegate* old)
      : EventDelegate(kKind),
        target_(&target),
        pseudo_id_(pseudo_id),
        name_(name) {
    if (old) {
      previous_phase_ = old->previous_phase_;
      previous_iteration_ = old->previous_iteration_;
    }
  }

  void Trace(cppgc::Visitor* visitor) const override {
    EventDelegate::Trace(visitor);
    visitor->Trace(target_);
  }

  bool RequiresIterationEvents() const override {
    return target_->GetDocument().HasAnimationListener(
        AnimationListener::kAnimationIteration);
  }

  void OnEventCondition(const AnimationEffect& effect,
                        Timing::Phase phase) override;

 private:
  void MaybeDispatch(AnimationListener listener,
                     const std::u16string& type,
                     AnimationTimeDelta elapsed_time,
                     Animation* animation);

  const cppgc::Member<Element> target_;
  const PseudoId pseudo_id_;
  const std::u16string name_;
  Timing::Phase previous_phase_ = Timing::Phase::kNone;
  std::optional<double> previous_iteration_;
};

AnimationTimeDelta IntervalStart(const AnimationEffect& effect) {
  const Timing::NormalizedTiming& timing = effect.NormalizedTiming();
  AnimationTimeDelta start_delay = timing.start_delay;
  // Not -0.
  if (!start_delay.is_zero()) {
    start_delay = -start_delay;
  }
  return std::max(std::min(start_delay, timing.active_duration),
                  AnimationTimeDelta());
}

AnimationTimeDelta IntervalEnd(const AnimationEffect& effect) {
  const Timing::NormalizedTiming& timing = effect.NormalizedTiming();
  const AnimationTimeDelta target_effect_end =
      std::max(timing.start_delay + timing.active_duration + timing.end_delay,
               AnimationTimeDelta());
  return std::max(
      std::min(target_effect_end - timing.start_delay, timing.active_duration),
      AnimationTimeDelta());
}

AnimationTimeDelta IterationElapsedTime(const AnimationEffect& effect,
                                        double previous_iteration) {
  const double current_iteration = *effect.LastCalculated().current_iteration;
  const double iteration_boundary = previous_iteration > current_iteration
                                        ? current_iteration + 1
                                        : current_iteration;
  return effect.NormalizedTiming().iteration_duration *
         (iteration_boundary - effect.SpecifiedTiming().iteration_start);
}

void CssAnimationEventDelegate::OnEventCondition(const AnimationEffect& effect,
                                                 Timing::Phase phase) {
  using Phase = Timing::Phase;
  const std::optional<double> iteration =
      effect.LastCalculated().current_iteration;
  Animation* const animation = effect.GetAnimation();
  const Phase previous_phase = previous_phase_;
  const bool phase_change = previous_phase != phase;

  // The start comes before the end where both do.
  const bool was_idle_or_before =
      previous_phase == Phase::kNone || previous_phase == Phase::kBefore;
  const bool is_active_or_after =
      phase == Phase::kActive || phase == Phase::kAfter;
  const bool is_active_or_before =
      phase == Phase::kActive || phase == Phase::kBefore;
  const bool was_after = previous_phase == Phase::kAfter;
  if (phase_change && ((was_idle_or_before && is_active_or_after) ||
                       (was_after && is_active_or_before))) {
    MaybeDispatch(AnimationListener::kAnimationStart, u"animationstart",
                  was_after ? IntervalEnd(effect) : IntervalStart(effect),
                  animation);
  }

  const bool was_active_or_after =
      previous_phase == Phase::kActive || was_after;
  const bool is_after = phase == Phase::kAfter;
  if (phase_change &&
      (is_after || (was_active_or_after && phase == Phase::kBefore))) {
    MaybeDispatch(AnimationListener::kAnimationEnd, u"animationend",
                  is_after ? IntervalEnd(effect) : IntervalStart(effect),
                  animation);
  }

  if (phase_change && phase == Phase::kNone && !was_after) {
    MaybeDispatch(AnimationListener::kAnimationCancel, u"animationcancel",
                  effect.CancelTime(), animation);
  }

  // One event for all iterations that ended since the last look, as of the
  // first of them.
  if (!phase_change && phase == Phase::kActive &&
      previous_iteration_ != iteration) {
    DCHECK(previous_iteration_ && iteration);
    MaybeDispatch(AnimationListener::kAnimationIteration, u"animationiteration",
                  IterationElapsedTime(effect, *previous_iteration_),
                  animation);
  }

  previous_iteration_ = iteration;
  previous_phase_ = phase;
}

void CssAnimationEventDelegate::MaybeDispatch(AnimationListener listener,
                                              const std::u16string& type,
                                              AnimationTimeDelta elapsed_time,
                                              Animation* animation) {
  Document& document = target_->GetDocument();
  Window* const window = document.DefaultView();
  if (!window || !document.HasAnimationListener(listener)) {
    return;
  }
  window->EnqueueAnimationFrameEvent(
      *target_, *AnimationEvent::CreateTrusted(
                    type, name_, elapsed_time.InSecondsF(),
                    pseudo_id_ == kPseudoIdNone
                        ? std::u16string()
                        : std::u16string(PseudoElementTagName(pseudo_id_)),
                    animation));
}

TimelineKind KindOf(const AnimationTimeline* timeline) {
  if (!timeline) {
    return TimelineKind::kNone;
  }
  return timeline->IsMonotonicallyIncreasing() ? TimelineKind::kDocument
                                               : TimelineKind::kScroll;
}

AnimationTimeline* TimelineOfKind(TimelineKind kind, Document& document) {
  switch (kind) {
    case TimelineKind::kDocument:
      return &document.GetDocumentAnimations().Timeline();
    case TimelineKind::kNone:
      return nullptr;
    case TimelineKind::kScroll:
      return AnimationTimeline::CreateInactive(document);
  }
  NOTREACHED();
}

// CSSAnimationProxy::CalculateInheritedTime(): the time that an animation has
// once it is updated, or a new one for null, with a timeline of `kind`.
std::optional<AnimationTimeDelta> InheritedTime(const CSSAnimation* animation,
                                                TimelineKind kind,
                                                bool is_paused) {
  std::optional<AnimationTimeDelta> time;
  if (animation) {
    // One that was cancelled does not become active again.
    if (animation->CalculatePlayState() == AnimationPlayState::kIdle) {
      return std::nullopt;
    }
    time = animation->UnlimitedCurrentTime();
  }
  if (kind == TimelineKind::kDocument) {
    // One without a time yet is about to start or to pause.
    return time.value_or(AnimationTimeDelta());
  }
  if (kind == TimelineKind::kScroll) {
    // It gets no time from the timeline, but may keep the one that it has.
    return is_paused || (animation && KindOf(animation->TimelineInternal()) ==
                                          TimelineKind::kScroll)
               ? time
               : std::nullopt;
  }
  if (animation && animation->TimelineInternal() && !is_paused &&
      animation->StartTimeInternal() && animation->Playing()) {
    return std::nullopt;
  }
  // A new one without a timeline stays pending.
  return time || animation ? time : AnimationTimeDelta();
}

}  // namespace

// An animation that runs, or that has ended while its name stays.
class RunningCssAnimation final
    : public cppgc::GarbageCollected<RunningCssAnimation> {
 public:
  RunningCssAnimation(CSSAnimation& animation, CssAnimationUpdate::Entry& entry)
      : animation(&animation),
        name(entry.name),
        name_index(entry.name_index),
        writing_direction(entry.writing_direction) {
    Update(entry);
  }

  void Trace(cppgc::Visitor* visitor) const { visitor->Trace(animation); }

  void Update(const CssAnimationUpdate::Entry& entry) {
    rule = entry.rule;
    data = entry.data;
    specified_timing = entry.specified_timing;
    writing_direction = entry.writing_direction;
  }

  const cppgc::Member<CSSAnimation> animation;
  const std::u16string name;
  const size_t name_index;
  scoped_refptr<const StyleRuleKeyframes> rule;
  scoped_refptr<const StyleAnimationData> data;
  Timing specified_timing;
  WritingDirectionMode writing_direction;
};

CssAnimationUpdate::Entry::Entry(std::u16string name,
                                 size_t name_index,
                                 size_t position_index,
                                 WritingDirectionMode writing_direction)
    : name(std::move(name)),
      name_index(name_index),
      position_index(position_index),
      writing_direction(writing_direction) {}

CssAnimationUpdate::Entry::Entry(Entry&&) = default;

CssAnimationUpdate::Entry& CssAnimationUpdate::Entry::operator=(Entry&&) =
    default;

CssAnimationUpdate::Entry::~Entry() = default;

CssAnimationUpdate::CssAnimationUpdate() = default;

CssAnimationUpdate::~CssAnimationUpdate() = default;

bool CssAnimationUpdate::IsEmpty() const {
  return added.empty() && updated.empty() && cancelled.empty() && !cancels_all;
}

CssAnimations::CssAnimations(Element& element, PseudoId pseudo_id)
    : element_(&element),
      pseudo_id_(pseudo_id),
      transitions_(element, pseudo_id) {
  DCHECK(Supports(pseudo_id));
}

CssAnimations::~CssAnimations() = default;

void CssAnimations::Trace(cppgc::Visitor* visitor) const {
  visitor->Trace(element_);
  visitor->Trace(pseudo_element_);
  visitor->Trace(running_);
  visitor->Trace(transitions_);
}

// static
bool CssAnimations::Supports(PseudoId pseudo_id) {
  return pseudo_id == kPseudoIdNone ||
         std::ranges::contains(kPseudoIds, pseudo_id);
}

bool CssAnimations::IsEmpty() const {
  return running_.empty() && !pending_update_ && transitions_.IsEmpty();
}

void CssAnimations::CalculateUpdate(const ComputedStyle& base_style,
                                    const ComputedStyle& parent_style) {
  pending_update_ = std::make_unique<CssAnimationUpdate>();
  is_shown_ = base_style.Display() != EDisplay::kNone;
  std::vector<bool> is_cancelled(running_.size(), true);
  const scoped_refptr<const ComputedStyle> old_style =
      element_->GetDocument().GetStyleEngine()->OldStyleOf(*element_,
                                                           pseudo_id_);
  if (base_style.Animations() &&
      (is_shown_ || (old_style && old_style->Display() != EDisplay::kNone))) {
    AddOrUpdate(base_style, parent_style, is_cancelled);
  }
  for (size_t i = 0; i < is_cancelled.size(); ++i) {
    if (is_cancelled[i]) {
      pending_update_->cancelled.push_back(i);
    }
  }
  if (pending_update_->IsEmpty()) {
    pending_update_ = nullptr;
  }
}

void CssAnimations::AddOrUpdate(const ComputedStyle& base_style,
                                const ComputedStyle& parent_style,
                                std::vector<bool>& is_cancelled) {
  Document& document = element_->GetDocument();
  StyleEngine& engine = *document.GetStyleEngine();
  const Node* const name_tree = engine.FindTreeRoot(
      StyleAnimationData::NameTree(base_style.Animations()), *element_);
  const WritingDirectionMode writing_direction =
      base_style.GetWritingDirection();
  const CssAnimationData data(base_style.Animations());
  // Those of a pseudo-element that has gone do not go on in the one that has
  // come in its place.
  CPPGC_PLUGIN_IGNORE("|running_| holds them.")
  const std::vector<RunningCssAnimation*> running =
      pseudo_element_.Get() == element_->GetPseudoElement(pseudo_id_)
          ? running_.ToStdVector()
          : std::vector<RunningCssAnimation*>();
  std::vector<std::u16string> names;
  for (size_t i = 0; i < data.Count(); ++i) {
    const std::optional<std::u16string> name = data.Name(i);
    if (!name) {
      continue;
    }
    const size_t name_index = std::ranges::count(names, *name);
    names.push_back(*name);

    // A name without a rule makes none, and cancels one.
    const StyleEngine::KeyframesMatch match = engine.FindKeyframesRule(
        *element_, *name, data.HasStringForName(i) ? &document : name_tree);
    if (!match.rule) {
      continue;
    }

    CssAnimationUpdate::Entry entry(*name, name_index, i, writing_direction);
    entry.specified_timing = data.ConvertToTiming(i);
    entry.effect_timing = entry.specified_timing;
    entry.effect_timing.timing_function = Timing().timing_function;
    entry.rule = match.rule;
    entry.data = base_style.Animations();
    entry.is_paused = data.IsPaused(i);
    entry.timeline = data.Timeline(i);
    const auto make_model = [&] {
      return CreateCssKeyframeEffectModel(
          *match.rule, match.tree, document, parent_style, writing_direction,
          entry.specified_timing.timing_function, data.Composition(i));
    };

    const auto existing =
        std::ranges::find_if(running, [&](const RunningCssAnimation* other) {
          return other->name == *name && other->name_index == name_index;
        });
    if (existing == running.end()) {
      entry.model = make_model();
      entry.sample =
          InertSample(*entry.model, entry.effect_timing,
                      InheritedTime(/*animation=*/nullptr, entry.timeline,
                                    entry.is_paused));
      pending_update_->added.push_back(std::move(entry));
      continue;
    }

    const RunningCssAnimation& old = **existing;
    CSSAnimation& animation = *old.animation;
    entry.running_index = existing - running.begin();
    is_cancelled[entry.running_index] = false;
    animation.SetIndex(i);

    // A script that has paused it or had it go on has the last word.
    const bool was_paused = CssAnimationData(old.data.get()).IsPaused(i);
    const AnimationPlayState play_state = animation.CalculatePlayState();
    bool will_be_playing;
    if (animation.IgnoresCssPlayState()) {
      will_be_playing = play_state == AnimationPlayState::kRunning ||
                        play_state == AnimationPlayState::kFinished;
    } else {
      will_be_playing =
          !entry.is_paused && play_state != AnimationPlayState::kIdle;
      entry.toggles_pause =
          entry.is_paused != was_paused &&
          play_state != AnimationPlayState::kIdle &&
          (play_state == AnimationPlayState::kPaused) != entry.is_paused;
    }

    const TimelineKind old_timeline = KindOf(animation.TimelineInternal());
    if (animation.IgnoresCssTimeline()) {
      entry.timeline = old_timeline;
    }
    entry.sets_timeline = entry.timeline != old_timeline;

    // The rules never change, so that another one has other keyframes.
    if (match.rule != old.rule ||
        entry.specified_timing != old.specified_timing ||
        entry.is_paused != was_paused ||
        writing_direction != old.writing_direction || entry.sets_timeline) {
      entry.model = make_model();
      entry.sample = InertSample(
          *entry.model, entry.effect_timing,
          InheritedTime(&animation, entry.timeline, !will_be_playing),
          animation.PlaybackRate());
      pending_update_->updated.push_back(std::move(entry));
    }
  }
}

void CssAnimations::CancelInUpdate() {
  pending_update_ = std::make_unique<CssAnimationUpdate>();
  pending_update_->cancels_all = true;
  transitions_.DropUpdate();
  animated_.clear();
  transitioned_.clear();
}

bool CssAnimations::IsKeptInUpdate(const Animation& animation) const {
  if (transitions_.IsCancelledInUpdate(animation)) {
    return false;
  }
  if (!pending_update_) {
    return true;
  }
  const auto is_at = [&](size_t index) {
    return running_[index]->animation.Get() == &animation;
  };
  if (pending_update_->cancels_all) {
    for (size_t i = 0; i < running_.size(); ++i) {
      if (is_at(i)) {
        return false;
      }
    }
    return !transitions_.Has(animation);
  }
  return std::ranges::none_of(pending_update_->cancelled, is_at) &&
         std::ranges::none_of(pending_update_->updated, is_at,
                              &CssAnimationUpdate::Entry::running_index);
}

void CssAnimations::SetActiveProperties(
    const ActiveInterpolations& interpolations) {
  animated_.clear();
  transitioned_.clear();
  const std::vector<ActiveInterpolations::Stack>& stacks =
      interpolations.Stacks();
  for (size_t i = 0; i < stacks.size(); ++i) {
    (interpolations.IsTransition(i) ? transitioned_ : animated_)
        .push_back(stacks[i].front()->property);
  }
}

bool CssAnimations::IsActiveProperty(const CssPropertyName& property) const {
  return std::ranges::contains(animated_, property) ||
         std::ranges::contains(transitioned_, property);
}

void CssAnimations::SetStyleWithoutBox(
    scoped_refptr<const ComputedStyle> style) {
  style_without_box_ = std::move(style);
}

bool CssAnimations::NeedsToApply() const {
  return pending_update_ || transitions_.PendingUpdate() ||
         HasActiveProperties() || !previously_animated_.empty();
}

void CssAnimations::ApplyPendingUpdate() {
  if (!std::exchange(is_waiting_, false)) {
    return;
  }
  previously_animated_ = std::exchange(animated_, {});
  transitioned_.clear();
  if (!pending_update_ && !transitions_.PendingUpdate()) {
    return;
  }
  const bool is_missing =
      pseudo_id_ != kPseudoIdNone && !element_->GetPseudoElement(pseudo_id_);
  if (IsCancelledInUpdate() || is_missing) {
    Cancel();
    return;
  }
  if (const std::unique_ptr<CssAnimationUpdate> update =
          std::move(pending_update_)) {
    ApplyUpdate(*update);
  }
  transitions_.ApplyPendingUpdate();
}

void CssAnimations::ApplyUpdate(CssAnimationUpdate& update) {
  for (const CssAnimationUpdate::Entry& entry : update.updated) {
    if (!entry.toggles_pause) {
      continue;
    }
    CSSAnimation& animation = *running_[entry.running_index]->animation;
    if (animation.Paused()) {
      animation.UnpauseByStyle();
    } else {
      animation.PauseByStyle();
    }
    if (animation.Outdated()) {
      animation.Update(TimingUpdateReason::kOnDemand);
    }
  }
  for (CssAnimationUpdate::Entry& entry : update.updated) {
    Update(entry);
  }
  for (const size_t index : std::views::reverse(update.cancelled)) {
    CSSAnimation& animation = *running_[index]->animation;
    animation.ClearOwningElement();
    animation.Cancel();
    running_.erase(index);
  }
  pseudo_element_ = element_->GetPseudoElement(pseudo_id_);
  for (CssAnimationUpdate::Entry& entry : update.added) {
    Start(entry);
  }
}

void CssAnimations::Update(CssAnimationUpdate::Entry& entry) {
  RunningCssAnimation& running = *running_[entry.running_index];
  CSSAnimation& animation = *running.animation;
  if (KeyframeEffect* const effect = animation.GetKeyframeEffect()) {
    if (!effect->IgnoresCssKeyframes()) {
      effect->SetModel(std::move(entry.model));
    }
    effect->UpdateSpecifiedTiming(entry.effect_timing);
  }
  if (entry.sets_timeline) {
    animation.SetTimelineByStyle(
        TimelineOfKind(entry.timeline, element_->GetDocument()));
  }
  running.Update(entry);
  animation.Update(TimingUpdateReason::kOnDemand);
}

void CssAnimations::Start(CssAnimationUpdate::Entry& entry) {
  Document& document = element_->GetDocument();
  auto* const effect = KeyframeEffect::CreateForStyle(
      *element_, pseudo_id_, std::move(entry.model), entry.effect_timing);
  effect->SetEventDelegate(CreateCssAnimationEventDelegate(
      *element_, pseudo_id_, entry.name, /*old_delegate=*/nullptr));
  auto* const animation = bindings::MakeGarbageCollected<CSSAnimation>(
      document, TimelineOfKind(entry.timeline, document), effect, *element_,
      pseudo_id_, entry.position_index, entry.name);
  animation->PlayByStyle();
  if (entry.is_paused) {
    animation->PauseByStyle();
  }
  animation->Update(TimingUpdateReason::kOnDemand);
  running_.push_back(
      bindings::MakeGarbageCollected<RunningCssAnimation>(*animation, entry));
}

void CssAnimations::Cancel() {
  pending_update_ = nullptr;
  // They stay the element's, should a script play one again.
  for (size_t i = 0; i < running_.size(); ++i) {
    running_[i]->animation->Cancel();
  }
  running_.clear();
  transitions_.Cancel();
  style_without_box_ = nullptr;
}

AnimationEffect::EventDelegate* CreateCssAnimationEventDelegate(
    Element& target,
    PseudoId pseudo_id,
    const std::u16string& name,
    const AnimationEffect::EventDelegate* old_delegate) {
  return bindings::MakeGarbageCollected<CssAnimationEventDelegate>(
      target, pseudo_id, name,
      old_delegate &&
              old_delegate->GetKind() == CssAnimationEventDelegate::kKind
          ? static_cast<const CssAnimationEventDelegate*>(old_delegate)
          : nullptr);
}

}  // namespace mitto
