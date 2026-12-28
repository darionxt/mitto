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

#include "mitto/dom/animation/animation.h"

#include <algorithm>
#include <cmath>
#include <compare>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/memory/scoped_refptr.h"
#include "base/notreached.h"
#include "base/strings/strcat.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/script_promise.h"
#include "mitto/bindings/v8_animation.h"
#include "mitto/bindings/v8_conversions.h"
#include "mitto/css/css_parser.h"
#include "mitto/css/css_parser_context.h"
#include "mitto/css/css_property.h"
#include "mitto/css/css_property_value_set.h"
#include "mitto/css/css_token.h"
#include "mitto/css/css_value.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/dom/animation/animation_playback_event.h"
#include "mitto/dom/animation/animation_timeline.h"
#include "mitto/dom/animation/animation_utils.h"
#include "mitto/dom/animation/css_animation.h"
#include "mitto/dom/animation/css_transition.h"
#include "mitto/dom/animation/document_animations.h"
#include "mitto/dom/animation/document_timeline.h"
#include "mitto/dom/animation/keyframe_effect.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/dom/animation/timing_calculations.h"
#include "mitto/dom/box_tree.h"
#include "mitto/dom/cssom/css_numeric_value.h"
#include "mitto/dom/cssom/css_unit_value.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/event_loop.h"
#include "mitto/dom/miscellaneous_operations.h"
#include "mitto/dom/node.h"
#include "mitto/dom/pseudo_element.h"
#include "mitto/dom/script_forbidden_scope.h"
#include "mitto/dom/window.h"
#include "mitto/dom/window_task.h"
#include "mitto/style/computed_style.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/persistent.h"
#include "v8/include/v8-exception.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-promise.h"

namespace mitto {

namespace {

// The place of an element's own animations and of those of its pseudo-elements.
int PseudoPriority(PseudoId pseudo_id) {
  switch (pseudo_id) {
    case kPseudoIdNone:
      return 0;
    case kPseudoIdMarker:
      return 1;
    case kPseudoIdBefore:
      return 2;
    case kPseudoIdCheckMark:
    case kPseudoIdPickerIcon:
    case kPseudoIdBackdrop:
      return 3;
    case kPseudoIdAfter:
      return 4;
    default:
      // CssAnimations::Supports() has no others.
      NOTREACHED();
  }
}

constexpr double kTimeToleranceMs = 0.001;

constexpr char kInfiniteEffectEnd[] =
    "Cannot play reversed Animation with infinite target effect end.";

uint32_t NextSequenceNumber() {
  static uint32_t last = 0;
  return ++last;
}

bool GreaterThanOrEqualWithinTimeTolerance(AnimationTimeDelta a,
                                           AnimationTimeDelta b) {
  const double a_ms = a.InMillisecondsF();
  const double b_ms = b.InMillisecondsF();
  return std::abs(a_ms - b_ms) < kTimeToleranceMs || a_ms > b_ms;
}

std::optional<double> ToMilliseconds(std::optional<AnimationTimeDelta> time) {
  return time ? std::optional(time->InMillisecondsF()) : std::nullopt;
}

v8::Local<v8::Value> ToV8Time(std::optional<AnimationTimeDelta> time) {
  return bindings::ToV8NullableNumber(v8::Isolate::GetCurrent(),
                                      ToMilliseconds(time));
}

// The time that a script gives the member `name`: a number of milliseconds, or
// a value of the Typed OM that is a number or a time. Nullopt with a TypeError
// pending for any other.
std::optional<AnimationTimeDelta> ParseTime(
    const bindings::DoubleOrCSSNumericValue& time,
    std::string_view name,
    bindings::ExceptionState& exception_state) {
  if (const double* const milliseconds = std::get_if<double>(&time)) {
    return AnimationTimeDelta::FromMilliseconds(*milliseconds);
  }
  const CSSNumericValue& value = *std::get<CSSNumericValue*>(time);
  if (const CSSUnitValue* const number = value.ToUnit(CssUnit::kNumber)) {
    return AnimationTimeDelta::FromMilliseconds(number->Value());
  }
  if (const CSSUnitValue* const milliseconds =
          value.ToUnit(CssUnit::kMilliseconds)) {
    return AnimationTimeDelta::FromMilliseconds(milliseconds->Value());
  }
  if (const CSSUnitValue* const seconds = value.ToUnit(CssUnit::kSeconds)) {
    return AnimationTimeDelta::FromSeconds(seconds->Value());
  }
  exception_state.ThrowTypeError(base::StrCat(
      {"Invalid ", name,
       ". CSSNumericValue must be either a number or a time value for time "
       "based animations."}));
  return std::nullopt;
}

}  // namespace

// ScriptPromiseProperty: a promise that a script may not have asked for yet,
// and which takes a new one's place once it is reset. No rejection of it is
// reported.
class Animation::AnimationPromise final
    : public cppgc::GarbageCollected<Animation::AnimationPromise> {
 public:
  explicit AnimationPromise(Animation& animation) : animation_(&animation) {}

  void Trace(cppgc::Visitor* visitor) const {
    visitor->Trace(animation_);
    visitor->Trace(resolver_);
  }

  bool IsResolved() const { return is_resolved_; }

  v8::Local<v8::Promise> Promise(v8::Isolate* isolate) {
    if (!resolver_) {
      resolver_ =
          bindings::MakeGarbageCollected<bindings::ScriptPromiseResolver>(
              isolate);
      resolver_->Promise(isolate)->MarkAsHandled();
      if (is_resolved_) {
        resolver_->Resolve(isolate, animation_->ToV8(isolate));
      }
    }
    return resolver_->Promise(isolate);
  }

  void Resolve() {
    DCHECK(!ScriptForbiddenScope::IsScriptForbidden());
    if (is_resolved_) {
      return;
    }
    is_resolved_ = true;
    if (resolver_) {
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      resolver_->Resolve(isolate, animation_->ToV8(isolate));
    }
  }

  // Rejects the promise with an AbortError, and starts anew.
  void RejectAndReset() {
    DCHECK(!ScriptForbiddenScope::IsScriptForbidden());
    if (resolver_ && !is_resolved_) {
      v8::Isolate* const isolate = v8::Isolate::GetCurrent();
      resolver_->Reject(isolate,
                        CreateDOMException(isolate, "AbortError",
                                           "The user aborted a request."));
    }
    Reset();
  }

  void Reset() {
    is_resolved_ = false;
    resolver_ = nullptr;
  }

 private:
  const cppgc::Member<Animation> animation_;
  cppgc::Member<bindings::ScriptPromiseResolver> resolver_;
  bool is_resolved_ = false;
};

// static
Animation* Animation::Create(AnimationEffect* effect,
                             std::optional<AnimationTimeline*> timeline,
                             bindings::ExceptionState& exception_state) {
  // Blink refuses a timeline of any other kind than a document's or a
  // scroller's, and a script can have none here but a document's.
  Document& document = Window::Current().GetDocument();
  AnimationTimeline* const given =
      timeline ? *timeline : &document.GetDocumentAnimations().Timeline();
  Document& document_of_animation = given ? given->GetDocument() : document;
  document_of_animation.StyleAnimationUse()->DidUseAnimation();
  return bindings::MakeGarbageCollected<Animation>(document_of_animation, given,
                                                   effect);
}

Animation::Animation(Document& document,
                     AnimationTimeline* timeline,
                     AnimationEffect* effect)
    : document_(&document),
      sequence_number_(NextSequenceNumber()),
      content_(effect),
      timeline_(timeline) {
  if (content_) {
    if (Animation* const previous = content_->GetAnimation()) {
      previous->SetEffect(nullptr);
    }
    content_->Attach(*this);
  }
  AttachedTimeline().AnimationAttached(*this);
}

Animation::~Animation() = default;

const bindings::WrapperTypeInfo* Animation::GetWrapperTypeInfo() const {
  return &bindings::V8Animation::kWrapperTypeInfo;
}

void Animation::Trace(cppgc::Visitor* visitor) const {
  EventTarget::Trace(visitor);
  visitor->Trace(document_);
  visitor->Trace(content_);
  visitor->Trace(timeline_);
  visitor->Trace(finished_promise_);
  visitor->Trace(ready_promise_);
}

AnimationTimeline& Animation::AttachedTimeline() const {
  return timeline_ ? *timeline_ : document_->GetDocumentAnimations().Timeline();
}

bool Animation::HasFiniteTimeline() const {
  return timeline_ && !timeline_->IsMonotonicallyIncreasing();
}

KeyframeEffect* Animation::GetKeyframeEffect() const {
  return static_cast<KeyframeEffect*>(content_.Get());
}

// static
bool Animation::HasLowerCompositeOrdering(const Animation* left,
                                          const Animation* right) {
  return HasLowerOrdering(*left, *right, ElementOrder::kTree);
}

// static
bool Animation::HasLowerCompositeOrderingByAddress(const Animation* left,
                                                   const Animation* right) {
  return HasLowerOrdering(*left, *right, ElementOrder::kAddress);
}

// static
bool Animation::HasLowerOrdering(const Animation& left,
                                 const Animation& right,
                                 ElementOrder element_order) {
  // AnimationClassPriority
  enum class Class { kTransition, kCssAnimation, kDefault };
  const auto class_of = [](const Animation& animation) {
    return !animation.OwningElement()    ? Class::kDefault
           : animation.AsCssTransition() ? Class::kTransition
                                         : Class::kCssAnimation;
  };
  const Class left_class = class_of(left);
  if (const Class right_class = class_of(right); left_class != right_class) {
    return left_class < right_class;
  }
  switch (left_class) {
    case Class::kTransition:
      return CSSTransition::HasLowerCompositeOrdering(
          *left.AsCssTransition(), *right.AsCssTransition(), element_order);
    case Class::kCssAnimation:
      return CSSAnimation::HasLowerCompositeOrdering(
          *left.AsCssAnimation(), *right.AsCssAnimation(), element_order);
    case Class::kDefault:
      return left.sequence_number_ < right.sequence_number_;
  }
  NOTREACHED();
}

// static
std::weak_ordering Animation::CompareOwners(Element& left,
                                            PseudoId left_pseudo_id,
                                            Element& right,
                                            PseudoId right_pseudo_id,
                                            ElementOrder element_order) {
  if (&left == &right) {
    const int left_priority = PseudoPriority(left_pseudo_id);
    const int right_priority = PseudoPriority(right_pseudo_id);
    if (left_priority != right_priority || left_pseudo_id == right_pseudo_id) {
      return left_priority <=> right_priority;
    }
    // Those of one place go by their names.
    return PseudoElementTagName(left_pseudo_id) <=>
           PseudoElementTagName(right_pseudo_id);
  }
  if (element_order == ElementOrder::kAddress) {
    return std::compare_three_way()(&left, &right);
  }
  // A script can give the effects of elements of different trees targets in one
  // tree. In Blink such elements go by their addresses, which can make a circle
  // with the order in each tree. Those of the trees can't.
  const Node& left_root = left.TreeRoot();
  const Node& right_root = right.TreeRoot();
  if (&left_root != &right_root) {
    return std::compare_three_way()(&left_root, &right_root);
  }
  return left.CompareDocumentPosition(&right) & Node::kDocumentPositionFollowing
             ? std::weak_ordering::less
             : std::weak_ordering::greater;
}

AnimationTimeDelta Animation::EffectEnd() const {
  return content_ ? content_->NormalizedTiming().end_time
                  : AnimationTimeDelta();
}

bool Animation::Limited() const {
  const std::optional<AnimationTimeDelta> current_time = CurrentTimeInternal();
  if (!current_time) {
    return false;
  }
  return (EffectivePlaybackRate() < 0 &&
          *current_time <= AnimationTimeDelta()) ||
         (EffectivePlaybackRate() > 0 &&
          GreaterThanOrEqualWithinTimeTolerance(*current_time, EffectEnd()));
}

v8::Local<v8::Value> Animation::CurrentTime() const {
  return ToV8Time(CurrentTimeInternal());
}

void Animation::SetCurrentTime(
    const std::optional<bindings::DoubleOrCSSNumericValue>& current_time,
    bindings::ExceptionState& exception_state) {
  if (!current_time) {
    if (CurrentTimeInternal()) {
      exception_state.ThrowTypeError(
          "currentTime may not be changed from resolved to unresolved");
    }
    return;
  }
  auto_align_start_time_ = false;
  const std::optional<AnimationTimeDelta> new_current_time =
      ParseTime(*current_time, "currentTime", exception_state);
  if (new_current_time) {
    SetCurrentTimeInternal(*new_current_time);
  }
}

void Animation::SetCurrentTimeInternal(AnimationTimeDelta current_time) {
  SilentlySetCurrentTime(current_time);

  // The pending pause is done at once.
  if (pending_pause_) {
    hold_time_ = current_time;
    ApplyPendingPlaybackRate();
    start_time_ = std::nullopt;
    pending_pause_ = false;
    if (ready_promise_) {
      ResolvePromiseMaybeAsync(*ready_promise_);
    }
  }
  UpdateFinishedState(UpdateType::kDiscontinuous, NotificationType::kAsync);
  WaitAmongPendingAnimations();
}

void Animation::SilentlySetCurrentTime(AnimationTimeDelta current_time) {
  const std::optional<AnimationTimeDelta> previous_start_time = start_time_;
  const std::optional<AnimationTimeDelta> previous_hold_time = hold_time_;

  const bool has_active_timeline = timeline_ && timeline_->IsActive();
  if (hold_time_ || !start_time_ || !has_active_timeline ||
      playback_rate_ == 0) {
    hold_time_ = current_time;
  } else {
    start_time_ = CalculateStartTime(current_time);
  }
  // Without an active timeline there is a start time or a hold time, and not
  // both.
  if (!has_active_timeline) {
    start_time_ = std::nullopt;
  }
  previous_current_time_ = std::nullopt;

  if (previous_start_time != start_time_ || previous_hold_time != hold_time_) {
    SetOutdated();
  }
}

v8::Local<v8::Value> Animation::StartTime() const {
  return ToV8Time(start_time_);
}

// https://drafts.csswg.org/web-animations-1/#setting-the-start-time-of-an-animation
void Animation::SetStartTime(
    const std::optional<bindings::DoubleOrCSSNumericValue>& start_time,
    bindings::ExceptionState& exception_state) {
  std::optional<AnimationTimeDelta> new_start_time;
  if (start_time) {
    new_start_time = ParseTime(*start_time, "startTime", exception_state);
    if (!new_start_time) {
      return;
    }
  }
  auto_align_start_time_ = false;
  const bool had_start_time = start_time_.has_value();
  const std::optional<AnimationTimeDelta> timeline_time =
      timeline_ ? timeline_->CurrentTimeInternal() : std::nullopt;
  if (!timeline_time && new_start_time) {
    hold_time_ = std::nullopt;
  }
  const std::optional<AnimationTimeDelta> previous_current_time =
      CurrentTimeInternal();
  ApplyPendingPlaybackRate();
  // One that is the timeline's time but for its last digits is that time, so
  // that the phase does not hang on them.
  if (new_start_time && timeline_time &&
      IsWithinAnimationTimeEpsilon(timeline_time->InSecondsF(),
                                   new_start_time->InSecondsF())) {
    new_start_time = timeline_time;
  }
  start_time_ = new_start_time;
  if (!start_time_) {
    hold_time_ = previous_current_time;
  } else if (playback_rate_ != 0) {
    hold_time_ = std::nullopt;
  }
  if (PendingInternal()) {
    pending_pause_ = false;
    pending_play_ = false;
    if (ready_promise_ && !ready_promise_->IsResolved()) {
      ResolvePromiseMaybeAsync(*ready_promise_);
    }
  }
  UpdateFinishedState(UpdateType::kDiscontinuous, NotificationType::kAsync);

  // An animation that has a start time now is one that time changes, though
  // its current time may be what it was.
  if (previous_current_time != CurrentTimeInternal() ||
      (!had_start_time && start_time_)) {
    SetOutdated();
  }
}

std::optional<AnimationTimeDelta> Animation::CurrentTimeInternal() const {
  return hold_time_ ? hold_time_ : CalculateCurrentTime();
}

std::optional<AnimationTimeDelta> Animation::UnlimitedCurrentTime() const {
  return Paused() || !start_time_ ? CurrentTimeInternal()
                                  : CalculateCurrentTime();
}

std::optional<AnimationTimeDelta> Animation::CalculateCurrentTime() const {
  if (!start_time_ || !timeline_) {
    return std::nullopt;
  }
  const std::optional<AnimationTimeDelta> timeline_time =
      timeline_->CurrentTimeInternal();
  if (!timeline_time) {
    return std::nullopt;
  }
  return (*timeline_time - *start_time_) * playback_rate_;
}

std::optional<AnimationTimeDelta> Animation::CalculateStartTime(
    AnimationTimeDelta current_time) const {
  const std::optional<AnimationTimeDelta> timeline_time =
      timeline_ ? timeline_->CurrentTimeInternal() : std::nullopt;
  if (!timeline_time) {
    return std::nullopt;
  }
  return *timeline_time - current_time / playback_rate_;
}

std::optional<double> Animation::OverallProgress() const {
  const std::optional<AnimationTimeDelta> current_time = CurrentTimeInternal();
  if (!content_ || !current_time) {
    return std::nullopt;
  }
  const AnimationTimeDelta effect_end = EffectEnd();
  if (effect_end.is_zero()) {
    return *current_time < AnimationTimeDelta() ? 0 : 1;
  }
  if (effect_end.is_inf()) {
    return 0;
  }
  return std::clamp<double>(*current_time / effect_end, 0, 1);
}

v8::Local<v8::Value> Animation::RangeStart() const {
  return bindings::ToV8String(v8::Isolate::GetCurrent(), u"normal");
}

v8::Local<v8::Value> Animation::RangeEnd() const {
  return RangeStart();
}

// https://drafts.csswg.org/web-animations-1/#setting-the-timeline
void Animation::SetTimeline(AnimationTimeline* timeline) {
  if (timeline_ == timeline) {
    return;
  }
  UpdateIfNecessary();
  const AnimationPlayState old_play_state = CalculatePlayState();
  const bool had_finite_timeline = HasFiniteTimeline();
  // How far it is, which it keeps when it goes to a finite timeline or leaves
  // one.
  std::optional<double> progress;
  if (const std::optional<AnimationTimeDelta> current_time =
          CurrentTimeInternal();
      current_time && !EffectEnd().is_zero() && !EffectEnd().is_inf()) {
    progress = *current_time / EffectEnd();
  }
  AttachedTimeline().AnimationDetached(*this);
  timeline_ = timeline;
  AttachedTimeline().AnimationAttached(*this);
  SetOutdated();

  if (HasFiniteTimeline()) {
    if (progress && old_play_state != AnimationPlayState::kIdle) {
      start_time_ = std::nullopt;
      hold_time_ = EffectEnd() * *progress;
    }
    if (old_play_state == AnimationPlayState::kRunning ||
        old_play_state == AnimationPlayState::kFinished) {
      PlayWithoutException(AutoRewind::kEnabled);
      return;
    }
  } else if (had_finite_timeline && progress) {
    SetCurrentTimeInternal(EffectEnd() * *progress);
  }
  // It waited for a start time that the timeline before was to give it.
  if (!start_time_ && !hold_time_ && pending_play_) {
    PlayWithoutException(AutoRewind::kEnabled);
  }
  if (start_time_) {
    hold_time_ = std::nullopt;
  }
  UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
  if (content_ && !timeline_) {
    content_->Invalidate();
    Update(TimingUpdateReason::kOnDemand);
  }
  WaitAmongPendingAnimations();
}

// https://drafts.csswg.org/web-animations-1/#setting-the-associated-effect
void Animation::SetEffect(AnimationEffect* effect) {
  if (content_ == effect) {
    return;
  }
  // A pending play or pause goes on to wait for the new effect.
  if (effect) {
    if (Animation* const previous = effect->GetAnimation()) {
      previous->SetEffect(nullptr);
    }
  }
  AnimationEffect* const old_effect = content_.Get();
  if (old_effect) {
    old_effect->Detach();
  }
  content_ = effect;
  if (content_) {
    content_->Attach(*this);
  }
  EffectInvalidated();

  // From now on its style says nothing about it.
  if (effect) {
    effect->SetIgnoreCssTiming();
    static_cast<KeyframeEffect*>(effect)->SetIgnoreCssKeyframes();
  }

  if (!old_effect) {
    return;
  }
  AnimationEffect::EventDelegate* const old_delegate =
      old_effect->GetEventDelegate();
  if (!effect) {
    if (!old_delegate) {
      return;
    }
    // Nothing else updates the phase, which goes by the time alone.
    const std::optional<AnimationTimeDelta> current_time =
        CurrentTimeInternal();
    old_delegate->OnEventCondition(*old_effect,
                                   !current_time ? Timing::Phase::kNone
                                   : *current_time < AnimationTimeDelta()
                                       ? Timing::Phase::kBefore
                                       : Timing::Phase::kAfter);
    return;
  }
  // The new effect goes on firing the events, so that each start has its end.
  if (Element* const target =
          static_cast<KeyframeEffect*>(old_effect)->Target()) {
    effect->SetEventDelegate(CreateEventDelegate(*target, old_delegate));
    // Keeps the events in order.
    Update(TimingUpdateReason::kOnDemand);
  }
}

const CSSAnimation* Animation::AsCssAnimation() const {
  return nullptr;
}

const CSSTransition* Animation::AsCssTransition() const {
  return nullptr;
}

Element* Animation::OwningElement() const {
  return nullptr;
}

PseudoId Animation::OwningPseudoId() const {
  return kPseudoIdNone;
}

bool Animation::IsEventDispatchAllowed() const {
  return Paused() || start_time_.has_value();
}

AnimationEffect::EventDelegate* Animation::CreateEventDelegate(
    Element& target,
    const AnimationEffect::EventDelegate* old_delegate) {
  return nullptr;
}

// https://drafts.csswg.org/web-animations-1/#play-states
Animation::AnimationPlayState Animation::CalculatePlayState() const {
  if (!CurrentTimeInternal() && !start_time_ && !PendingInternal()) {
    return AnimationPlayState::kIdle;
  }
  if (pending_pause_ || (!start_time_ && !pending_play_)) {
    return AnimationPlayState::kPaused;
  }
  return Limited() ? AnimationPlayState::kFinished
                   : AnimationPlayState::kRunning;
}

std::u16string Animation::PlayState() const {
  switch (CalculatePlayState()) {
    case AnimationPlayState::kIdle:
      return u"idle";
    case AnimationPlayState::kRunning:
      return u"running";
    case AnimationPlayState::kPaused:
      return u"paused";
    case AnimationPlayState::kFinished:
      return u"finished";
  }
  NOTREACHED();
}

bool Animation::Pending() const {
  return PendingInternal();
}

std::u16string Animation::ReplaceState() const {
  switch (replace_state_) {
    case AnimationReplaceState::kActive:
      return u"active";
    case AnimationReplaceState::kRemoved:
      return u"removed";
    case AnimationReplaceState::kPersisted:
      return u"persisted";
  }
  NOTREACHED();
}

// https://drafts.csswg.org/web-animations-1/#reset-an-animations-pending-tasks
void Animation::ResetPendingTasks() {
  if (!PendingInternal()) {
    return;
  }
  pending_play_ = false;
  pending_pause_ = false;
  ApplyPendingPlaybackRate();
  if (ready_promise_) {
    RejectAndResetPromiseMaybeAsync(*ready_promise_);
  }
}

// https://drafts.csswg.org/web-animations-1/#pausing-an-animation-section
void Animation::Pause(bindings::ExceptionState& exception_state) {
  if (pending_pause_ || CalculatePlayState() == AnimationPlayState::kPaused) {
    return;
  }
  if (!CurrentTimeInternal() && !HasFiniteTimeline()) {
    if (playback_rate_ >= 0) {
      hold_time_ = AnimationTimeDelta();
    } else {
      if (EffectEnd().is_inf()) {
        exception_state.ThrowDOMException("InvalidStateError",
                                          kInfiniteEffectEnd);
        return;
      }
      hold_time_ = EffectEnd();
    }
  }
  if (!hold_time_ && !start_time_) {
    auto_align_start_time_ = true;
  }
  // The ready promise of a pending play is that of the pause too.
  if (pending_play_) {
    pending_play_ = false;
  } else if (ready_promise_) {
    ready_promise_->Reset();
  }
  pending_pause_ = true;

  SetOutdated();
  WaitAmongPendingAnimations();
  UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
}

void Animation::Play(bindings::ExceptionState& exception_state) {
  PlayInternal(AutoRewind::kEnabled, exception_state);
}

// https://drafts.csswg.org/web-animations-1/#playing-an-animation-section
void Animation::PlayInternal(AutoRewind auto_rewind,
                             bindings::ExceptionState& exception_state) {
  const bool aborted_pause = pending_pause_;
  // Its start time hangs on the layout, so that playing it seeks nothing.
  const bool has_finite_timeline = HasFiniteTimeline();
  const bool enable_seek =
      auto_rewind == AutoRewind::kEnabled && !has_finite_timeline;
  const double effective_playback_rate = EffectivePlaybackRate();
  const std::optional<AnimationTimeDelta> current_time = CurrentTimeInternal();
  const AnimationTimeDelta effect_end = EffectEnd();
  if (effective_playback_rate > 0 && enable_seek &&
      (!current_time || *current_time < AnimationTimeDelta() ||
       *current_time >= effect_end)) {
    hold_time_ = AnimationTimeDelta();
  } else if (effective_playback_rate < 0 && enable_seek &&
             (!current_time || *current_time <= AnimationTimeDelta() ||
              *current_time > effect_end)) {
    if (effect_end.is_inf()) {
      exception_state.ThrowDOMException("InvalidStateError",
                                        kInfiniteEffectEnd);
      return;
    }
    hold_time_ = effect_end;
  } else if (effective_playback_rate == 0 && !current_time) {
    hold_time_ = AnimationTimeDelta();
  }

  if (has_finite_timeline && auto_rewind == AutoRewind::kEnabled) {
    auto_align_start_time_ = true;
    hold_time_ = CurrentTimeInternal();
  }

  // Only a finished animation has both a start time and a hold time.
  if (hold_time_) {
    start_time_ = std::nullopt;
  }
  const bool has_pending_ready_promise = PendingInternal();
  pending_play_ = false;
  pending_pause_ = false;

  // It plays already, and goes on as it did.
  if (!hold_time_ && !has_finite_timeline && !aborted_pause &&
      !pending_playback_rate_) {
    return;
  }
  if (ready_promise_ && !has_pending_ready_promise) {
    ready_promise_->Reset();
  }
  pending_play_ = true;
  inactive_ = false;
  committed_finish_notification_ = false;
  SetOutdated();
  WaitAmongPendingAnimations();
  UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
}

void Animation::PlayWithoutException(AutoRewind auto_rewind) {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  PlayInternal(auto_rewind, exception_state);
}

void Animation::PauseWithoutException() {
  v8::Isolate* const isolate = v8::Isolate::GetCurrent();
  const v8::TryCatch try_catch(isolate);
  bindings::ExceptionState exception_state(isolate);
  Animation::Pause(exception_state);
}

// https://drafts.csswg.org/web-animations-1/#reversing-an-animation-section
void Animation::Reverse(bindings::ExceptionState& exception_state) {
  if (!timeline_ || !timeline_->IsActive()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "Cannot reverse an animation with no active timeline");
    return;
  }
  const std::optional<double> original_pending_playback_rate =
      pending_playback_rate_;
  pending_playback_rate_ = -EffectivePlaybackRate();
  // -0 is 0.
  if (*pending_playback_rate_ == 0) {
    pending_playback_rate_ = 0;
  }
  PlayInternal(AutoRewind::kEnabled, exception_state);
  if (exception_state.HadException()) {
    pending_playback_rate_ = original_pending_playback_rate;
  }
}

// https://drafts.csswg.org/web-animations-1/#finishing-an-animation-section
void Animation::Finish(bindings::ExceptionState& exception_state) {
  if (EffectivePlaybackRate() == 0) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "Cannot finish Animation with a playbackRate of 0.");
    return;
  }
  if (EffectivePlaybackRate() > 0 && EffectEnd().is_inf()) {
    exception_state.ThrowDOMException(
        "InvalidStateError",
        "Cannot finish Animation with an infinite target effect end.");
    return;
  }
  auto_align_start_time_ = false;
  ApplyPendingPlaybackRate();

  const AnimationTimeDelta current_time =
      playback_rate_ < 0 ? AnimationTimeDelta() : EffectEnd();
  SilentlySetCurrentTime(current_time);
  if (!start_time_) {
    start_time_ = CalculateStartTime(current_time);
  }
  if (pending_pause_ && start_time_) {
    hold_time_ = std::nullopt;
    pending_pause_ = false;
    if (ready_promise_) {
      ResolvePromiseMaybeAsync(*ready_promise_);
    }
  }
  if (pending_play_ && start_time_) {
    pending_play_ = false;
    if (ready_promise_) {
      ResolvePromiseMaybeAsync(*ready_promise_);
    }
  }
  SetOutdated();
  UpdateFinishedState(UpdateType::kDiscontinuous, NotificationType::kSync);
}

void Animation::WaitAmongPendingAnimations() {
  if (PendingInternal() && !waits_among_pending_) {
    waits_among_pending_ = true;
    document_->GetDocumentAnimations().AddPending(*this);
  }
}

void Animation::NotifyReady(AnimationTimeDelta ready_time) {
  if (pending_play_) {
    CommitPendingPlay(ready_time);
  } else if (pending_pause_) {
    CommitPendingPause(ready_time);
  }
}

// The pending play task of
// https://drafts.csswg.org/web-animations-1/#playing-an-animation-section
void Animation::CommitPendingPlay(AnimationTimeDelta ready_time) {
  // It has neither a start time nor a hold time where Play() could not play
  // it. It is idle then, as in Chrome.
  DCHECK(pending_play_);
  pending_play_ = false;

  if (hold_time_) {
    ApplyPendingPlaybackRate();
    if (playback_rate_ == 0) {
      start_time_ = ready_time;
    } else {
      start_time_ = ready_time - *hold_time_ / playback_rate_;
      hold_time_ = std::nullopt;
    }
  } else if (start_time_ && pending_playback_rate_) {
    const AnimationTimeDelta current_time_to_match =
        (ready_time - *start_time_) * playback_rate_;
    ApplyPendingPlaybackRate();
    if (playback_rate_ == 0) {
      hold_time_ = current_time_to_match;
      start_time_ = ready_time;
    } else {
      start_time_ = ready_time - current_time_to_match / playback_rate_;
    }
  }
  if (ready_promise_ && !ready_promise_->IsResolved()) {
    ResolvePromiseMaybeAsync(*ready_promise_);
  }
  UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
  // No event fires while it is pending. One that needs no frames gets one that
  // makes up for that.
  if (content_ && content_->GetEventDelegate()) {
    document_->GetDocumentAnimations().ScheduleFrame();
  }
}

// The pending pause task of
// https://drafts.csswg.org/web-animations-1/#pausing-an-animation-section
void Animation::CommitPendingPause(AnimationTimeDelta ready_time) {
  DCHECK(pending_pause_);
  pending_pause_ = false;

  if (start_time_ && !hold_time_) {
    hold_time_ = (ready_time - *start_time_) * playback_rate_;
  }
  ApplyPendingPlaybackRate();
  start_time_ = std::nullopt;
  if (ready_promise_ && !ready_promise_->IsResolved()) {
    ResolvePromiseMaybeAsync(*ready_promise_);
  }
  UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
}

// https://drafts.csswg.org/web-animations-1/#updating-the-finished-state
void Animation::UpdateFinishedState(UpdateType update_type,
                                    NotificationType notification_type) {
  // One that waits for its start time is not finished, whatever time it holds.
  if (HasFiniteTimeline() && pending_play_ && auto_align_start_time_) {
    inactive_ = false;
    pending_finish_notification_ = false;
    committed_finish_notification_ = false;
    UpdateKeptAlive();
    return;
  }
  const bool did_seek = update_type == UpdateType::kDiscontinuous;
  const std::optional<AnimationTimeDelta> unconstrained_current_time =
      did_seek ? CurrentTimeInternal() : CalculateCurrentTime();

  if (unconstrained_current_time && start_time_ && !PendingInternal()) {
    const double playback_rate = EffectivePlaybackRate();
    if (playback_rate > 0 && GreaterThanOrEqualWithinTimeTolerance(
                                 *unconstrained_current_time, EffectEnd())) {
      if (did_seek) {
        hold_time_ = unconstrained_current_time;
      } else if (previous_current_time_ > EffectEnd()) {
        hold_time_ = previous_current_time_;
      } else {
        hold_time_ = EffectEnd();
      }
    } else if (playback_rate < 0 &&
               *unconstrained_current_time <= AnimationTimeDelta()) {
      if (did_seek) {
        hold_time_ = unconstrained_current_time;
      } else if (previous_current_time_ <= AnimationTimeDelta()) {
        // As in Blink, no hold time where there is no previous one either.
        hold_time_ = previous_current_time_;
      } else {
        hold_time_ = AnimationTimeDelta();
      }
      if (hold_time_ &&
          IsWithinAnimationTimeEpsilon(hold_time_->InSecondsF(), 0)) {
        hold_time_ = AnimationTimeDelta();
      }
    } else if (playback_rate != 0) {
      if (did_seek && hold_time_) {
        start_time_ = CalculateStartTime(*hold_time_);
      }
      hold_time_ = std::nullopt;
    }
  }
  previous_current_time_ = CurrentTimeInternal();

  if (CalculatePlayState() == AnimationPlayState::kFinished) {
    if (!committed_finish_notification_) {
      if (notification_type == NotificationType::kSync) {
        CommitFinishNotification();
      } else {
        ScheduleAsyncFinish();
      }
    }
  } else {
    inactive_ = false;
    pending_finish_notification_ = false;
    committed_finish_notification_ = false;
    if (finished_promise_ && finished_promise_->IsResolved()) {
      finished_promise_->Reset();
    }
  }
  UpdateKeptAlive();
}

void Animation::ScheduleAsyncFinish() {
  if (!document_->ExecutionContextWindow()) {
    return;
  }
  // The animation may be finished for a moment only, so all but finish() leave
  // the promise and the event to a microtask.
  pending_finish_notification_ = true;
  if (has_queued_microtask_) {
    return;
  }
  has_queued_microtask_ = true;
  EnqueueMicrotask(v8::Isolate::GetCurrent(),
                   base::BindOnce(
                       [](const cppgc::WeakPersistent<Animation>& animation) {
                         if (animation) {
                           animation->AsyncFinishMicrotask();
                         }
                       },
                       cppgc::WeakPersistent<Animation>(this)));
}

void Animation::AsyncFinishMicrotask() {
  if (pending_finish_notification_) {
    // A pending play or pause is done before the animation finishes.
    if (PendingInternal() && timeline_) {
      NotifyReady(
          timeline_->CurrentTimeInternal().value_or(AnimationTimeDelta()));
    }
    CommitFinishNotification();
  }
  has_queued_microtask_ = false;
}

// The finish notification steps of
// https://drafts.csswg.org/web-animations-1/#updating-the-finished-state
void Animation::CommitFinishNotification() {
  if (committed_finish_notification_) {
    return;
  }
  pending_finish_notification_ = false;
  if (CalculatePlayState() == AnimationPlayState::kFinished) {
    if (finished_promise_ && !finished_promise_->IsResolved()) {
      ResolvePromiseMaybeAsync(*finished_promise_);
    }
    QueuePlaybackEvent(u"finish", CurrentTimeInternal());
    committed_finish_notification_ = true;
  }
  UpdateKeptAlive();
}

// https://drafts.csswg.org/web-animations-1/#seamlessly-updating-the-playback-rate-of-an-animation
void Animation::UpdatePlaybackRate(double playback_rate,
                                   bindings::ExceptionState& exception_state) {
  const AnimationPlayState play_state = CalculatePlayState();
  pending_playback_rate_ = playback_rate;
  if (PendingInternal()) {
    return;
  }
  switch (play_state) {
    case AnimationPlayState::kIdle:
    case AnimationPlayState::kPaused:
      ApplyPendingPlaybackRate();
      return;
    case AnimationPlayState::kFinished: {
      const std::optional<AnimationTimeDelta> unconstrained_current_time =
          CalculateCurrentTime();
      const std::optional<AnimationTimeDelta> timeline_time =
          timeline_ ? timeline_->CurrentTimeInternal() : std::nullopt;
      if (playback_rate == 0) {
        start_time_ = timeline_time;
      } else if (timeline_time) {
        // As in Blink, whose division takes in the timeline's time too.
        start_time_ =
            unconstrained_current_time
                ? std::optional((*timeline_time - *unconstrained_current_time) /
                                playback_rate)
                : std::nullopt;
      }
      ApplyPendingPlaybackRate();
      UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
      SetOutdated();
      return;
    }
    case AnimationPlayState::kRunning:
      PlayInternal(AutoRewind::kDisabled, exception_state);
      return;
  }
  NOTREACHED();
}

v8::Local<v8::Promise> Animation::Finished() {
  if (!finished_promise_) {
    finished_promise_ = bindings::MakeGarbageCollected<AnimationPromise>(*this);
    // While the notification waits, the animation may yet play on.
    if (CalculatePlayState() == AnimationPlayState::kFinished &&
        !pending_finish_notification_) {
      finished_promise_->Resolve();
    }
    UpdateKeptAlive();
  }
  return finished_promise_->Promise(v8::Isolate::GetCurrent());
}

v8::Local<v8::Promise> Animation::Ready() {
  // Asked first, as it updates the style of a CSS animation, whose new
  // `animation-play-state` resets the promise.
  const bool is_pending = Pending();
  if (!ready_promise_) {
    ready_promise_ = bindings::MakeGarbageCollected<AnimationPromise>(*this);
    if (!is_pending) {
      ready_promise_->Resolve();
    }
  }
  return ready_promise_->Promise(v8::Isolate::GetCurrent());
}

std::optional<ExecutionContext*> Animation::OwnerContext() {
  return document_->ExecutionContextWindow();
}

void Animation::ListenersChanged(std::u16string_view type) {
  if (type == u"finish") {
    UpdateKeptAlive();
  }
}

bool Animation::HasPendingActivity() const {
  // cancel() makes a new finished promise, which an idle animation never
  // settles. The frame's queue keeps an animation alive for an event.
  return (finished_promise_ && !finished_promise_->IsResolved() &&
          CalculatePlayState() != AnimationPlayState::kIdle) ||
         pending_finish_notification_ ||
         (!inactive_ && HasEventListeners(u"finish"));
}

void Animation::UpdateKeptAlive() {
  const bool is_kept_alive = HasPendingActivity();
  if (is_kept_alive_ != is_kept_alive) {
    is_kept_alive_ = is_kept_alive;
    document_->GetDocumentAnimations().SetKeptAlive(*this, is_kept_alive);
  }
}

void Animation::ApplyPendingPlaybackRate() {
  if (pending_playback_rate_) {
    playback_rate_ = *pending_playback_rate_;
    pending_playback_rate_ = std::nullopt;
  }
}

// https://drafts.csswg.org/web-animations-1/#setting-the-playback-rate-of-an-animation
void Animation::SetPlaybackRate(double playback_rate,
                                bindings::ExceptionState& exception_state) {
  pending_playback_rate_ = std::nullopt;
  const std::optional<double> previous_current_time =
      ToMilliseconds(CurrentTimeInternal());
  playback_rate_ = playback_rate;
  if (previous_current_time && timeline_) {
    SetCurrentTimeInternal(
        AnimationTimeDelta::FromMilliseconds(*previous_current_time));
  }
  WaitAmongPendingAnimations();
  SetOutdated();
}

void Animation::ClearOutdated() {
  if (!outdated_) {
    return;
  }
  outdated_ = false;
  if (timeline_) {
    timeline_->ClearOutdatedAnimation();
  }
}

void Animation::SetOutdated() {
  if (outdated_) {
    return;
  }
  outdated_ = true;
  if (timeline_) {
    timeline_->SetOutdatedAnimation(*this);
  }
  // No frame's steps bring an animation of no timeline up to date, nor one
  // whose target's document is not its timeline's before that document's
  // styles need it.
  const KeyframeEffect* const effect = GetKeyframeEffect();
  const Element* const target = effect ? effect->EffectTarget() : nullptr;
  if (!timeline_ ||
      (target && &target->GetDocument() != &timeline_->GetDocument())) {
    Update(TimingUpdateReason::kOnDemand);
  }
}

bool Animation::Update(TimingUpdateReason reason) {
  const bool is_for_frame = reason == TimingUpdateReason::kForAnimationFrame;
  if (is_for_frame && !outdated_ && IsHidden()) {
    // No event fires, and nothing finishes as time goes by.
    return true;
  }
  ClearOutdated();
  const bool is_idle = CalculatePlayState() == AnimationPlayState::kIdle;
  if (!is_idle && is_for_frame) {
    UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
  }
  if (content_) {
    content_->UpdateInheritedTime(
        is_idle ? std::nullopt : CurrentTimeInternal(), playback_rate_, reason);
  }
  if (is_for_frame &&
      (is_idle || CalculatePlayState() == AnimationPlayState::kFinished)) {
    inactive_ = true;
    UpdateKeptAlive();
  }
  DCHECK(!outdated_);
  return !inactive_ || TimeToEffectChange();
}

bool Animation::IsHidden() const {
  Element* const owning_element = OwningElement();
  return owning_element &&
         WasHiddenByAncestor(*owning_element, OwningPseudoId());
}

void Animation::UpdateIfNecessary() {
  if (outdated_) {
    Update(TimingUpdateReason::kOnDemand);
  }
}

void Animation::EffectInvalidated() {
  SetOutdated();
  UpdateFinishedState(UpdateType::kContinuous, NotificationType::kAsync);
  WaitAmongPendingAnimations();
}

std::optional<AnimationTimeDelta> Animation::TimeToEffectChange() {
  DCHECK(!outdated_);
  if (!start_time_ || hold_time_ || playback_rate_ == 0) {
    return std::nullopt;
  }
  if (!content_) {
    const std::optional<AnimationTimeDelta> current_time =
        CurrentTimeInternal();
    return current_time ? std::optional(-*current_time / playback_rate_)
                        : std::nullopt;
  }
  const Timing::CalculatedTiming& timing = content_->Calculated();
  if (timing.phase == Timing::Phase::kActive &&
      GetKeyframeEffect()->NeedsFrames(IsHidden())) {
    return AnimationTimeDelta();
  }
  return playback_rate_ > 0
             ? timing.time_to_forwards_effect_change / playback_rate_
             : timing.time_to_reverse_effect_change / -playback_rate_;
}

bool Animation::IsReversedAtEndOfDelay() {
  if (!content_ || !start_time_ || hold_time_ || playback_rate_ >= 0) {
    return false;
  }
  const Timing::CalculatedTiming& timing = content_->Calculated();
  return timing.phase == Timing::Phase::kBefore &&
         timing.time_to_reverse_effect_change.is_max();
}

// https://drafts.csswg.org/web-animations-1/#canceling-an-animation-section
void Animation::Cancel() {
  const AnimationTimeDelta current_time_before =
      CurrentTimeInternal().value_or(AnimationTimeDelta());
  if (CalculatePlayState() != AnimationPlayState::kIdle) {
    ResetPendingTasks();
    if (finished_promise_) {
      if (finished_promise_->IsResolved()) {
        finished_promise_->Reset();
      } else {
        RejectAndResetPromiseMaybeAsync(*finished_promise_);
      }
    }
    QueuePlaybackEvent(u"cancel", std::nullopt);
  } else {
    pending_playback_rate_ = std::nullopt;
    pending_pause_ = false;
    pending_play_ = false;
  }
  hold_time_ = std::nullopt;
  start_time_ = std::nullopt;
  SetOutdated();
  if (content_) {
    content_->SetCancelTime(current_time_before);
  }
  Update(TimingUpdateReason::kOnDemand);
  UpdateKeptAlive();
}

void Animation::QueuePlaybackEvent(
    const std::u16string& type,
    std::optional<AnimationTimeDelta> current_time) {
  Window* const window = document_->ExecutionContextWindow();
  if (!window || !HasEventListeners(type)) {
    return;
  }
  window->EnqueueAnimationFrameEvent(
      *this, *AnimationPlaybackEvent::CreateTrusted(
                 type, ToMilliseconds(current_time),
                 ToMilliseconds(timeline_ ? timeline_->CurrentTimeInternal()
                                          : std::nullopt)));
}

void Animation::ResolvePromiseMaybeAsync(AnimationPromise& promise) {
  if (!ScriptForbiddenScope::IsScriptForbidden()) {
    promise.Resolve();
    return;
  }
  // The task settles the promise that the animation has by then, as Blink's
  // does: one that a script saw before it called pause() in between never
  // settles, and that of the pause does early.
  if (Window* const window = document_->ExecutionContextWindow()) {
    PostTaskInContext(
        window, TaskType::kDOMManipulation,
        base::BindOnce(
            [](const cppgc::Persistent<AnimationPromise>& pending) {
              pending->Resolve();
            },
            cppgc::Persistent<AnimationPromise>(&promise)));
  }
}

void Animation::RejectAndResetPromiseMaybeAsync(AnimationPromise& promise) {
  if (!ScriptForbiddenScope::IsScriptForbidden()) {
    promise.RejectAndReset();
    return;
  }
  if (Window* const window = document_->ExecutionContextWindow()) {
    PostTaskInContext(
        window, TaskType::kDOMManipulation,
        base::BindOnce(
            [](const cppgc::Persistent<AnimationPromise>& pending) {
              pending->RejectAndReset();
            },
            cppgc::Persistent<AnimationPromise>(&promise)));
  }
}

bool Animation::IsReplaceable() const {
  const KeyframeEffect* const effect = GetKeyframeEffect();
  return !OwningElement() &&
         CalculatePlayState() == AnimationPlayState::kFinished &&
         replace_state_ != AnimationReplaceState::kRemoved && timeline_ &&
         effect && content_->Calculated().is_in_effect &&
         effect->EffectTarget();
}

// https://drafts.csswg.org/web-animations-1/#removing-replaced-animations
// https://drafts.csswg.org/web-animations-1/#dom-animation-commitstyles
void Animation::CommitStyles(bindings::ExceptionState& exception_state) {
  KeyframeEffect* const effect = GetKeyframeEffect();
  Element* const target = effect ? effect->Target() : nullptr;
  if (!target || !target->IsStyledElement() || effect->PseudoElement()) {
    exception_state.ThrowDOMException(
        "NoModificationAllowedError",
        "Animation not associated with a styled element");
    return;
  }

  Document& document = target->GetDocument();
  const scoped_refptr<const ComputedStyle> old_style =
      target->LastComputedStyle();
  // ScopedCommitStylesTiming
  effect->Invalidate();
  Update(TimingUpdateReason::kForCommitStyles);
  document.UpdateStyleAndLayout();
  if (target->GetLayoutObject()) {
    // CSSAnimations::CalculateAnimationUpdate() has the keyframes with logical
    // properties go by the direction of the element's first style, and of one
    // with another direction. It updates their animations for that, but not for
    // this call, so that one which has ended does nothing here.
    const bool has_new_direction =
        old_style ? old_style->GetWritingDirection() !=
                        target->LastComputedStyle()->GetWritingDirection()
                  : document.FlatTreeChangedInTask();
    if (has_new_direction && effect->Model().HasLogicalProperty()) {
      effect->Invalidate();
      Update(TimingUpdateReason::kOnDemand);
      document.UpdateStyleAndLayout();
    }
    CommitStylesTo(*target);
  } else {
    exception_state.ThrowDOMException("InvalidStateError",
                                      "Target element is not rendered.");
  }
  effect->Invalidate();
  Update(TimingUpdateReason::kOnDemand);
}

void Animation::CommitStylesTo(Element& target) {
  // The style comes first, as its writing direction may change which properties
  // these are.
  const scoped_refptr<const ComputedStyle> style =
      GetKeyframeEffect()->StyleToCommit();
  const std::vector<CssPropertyName> properties =
      GetKeyframeEffect()->Model().Properties();
  const scoped_refptr<const CssParserContext> context =
      target.GetDocument().ElementSheetParserContext();
  // StyleAttributeMutationScope: all of them are one change of the attribute.
  target.ChangeInlineStyle([&] {
    using SetResult = MutableCssPropertyValueSet::SetResult;
    MutableCssPropertyValueSet& declarations = target.InlineStyleToChange();
    SetResult result = SetResult::kUnchanged;
    for (const CssPropertyName& property : properties) {
      const scoped_refptr<const CssValue> value =
          KeyframeValueFromComputedStyle(property, *style,
                                         target.GetLayoutObject());
      if (!value) {
        continue;
      }
      result = std::max(
          result,
          property.IsCustomProperty()
              ? ParseCssValueForCustomProperty(
                    declarations, property.custom_property_name(),
                    value->CssText(), /*important=*/false, *context,
                    /*is_animation_tainted=*/false)
              : ParseCssValue(declarations, property.id(), value->CssText(),
                              /*important=*/false, *context));
    }
    return result;
  });
}

void Animation::RemoveReplacedAnimation() {
  DCHECK(IsReplaceable());
  replace_state_ = AnimationReplaceState::kRemoved;
  QueuePlaybackEvent(u"remove", CurrentTimeInternal());
  // The effect takes the animation's state in.
  content_->Invalidate();
  Update(TimingUpdateReason::kOnDemand);
}

void Animation::Persist() {
  if (replace_state_ == AnimationReplaceState::kPersisted) {
    return;
  }
  replace_state_ = AnimationReplaceState::kPersisted;
  if (content_) {
    content_->Invalidate();
  }
  Update(TimingUpdateReason::kOnDemand);
}

}  // namespace mitto
