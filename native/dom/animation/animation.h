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
// An animation: an effect, the timeline that it goes by, and how it plays.
//
// Upstream: third_party/blink/renderer/core/animation/animation.h
// Upstream: third_party/blink/renderer/core/animation/animation.cc

#ifndef MITTO_DOM_ANIMATION_ANIMATION_H_
#define MITTO_DOM_ANIMATION_ANIMATION_H_

#include <stdint.h>

#include <compare>
#include <optional>
#include <string>
#include <string_view>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/dom/animation/animation_time_delta.h"
#include "mitto/dom/event_target.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class AnimationTimeline;
class CSSAnimation;
class CSSTransition;
class Document;
class Element;
class KeyframeEffect;

// What has an animation worked out again.
enum class TimingUpdateReason {
  // Something that depends on it, or changed it, outside a frame.
  kOnDemand,
  // A frame, which alone ends an animation as its time runs out.
  kForAnimationFrame,
  // commitStyles(), for which the end of the active interval is still in it.
  kForCommitStyles,
};

// https://drafts.csswg.org/web-animations-1/#the-animation-interface
class Animation : public EventTarget {
 public:
  // https://drafts.csswg.org/web-animations-1/#play-states
  enum class AnimationPlayState { kIdle, kRunning, kPaused, kFinished };
  // CompareAnimationsOrdering: what orders the animations that the styles of
  // different elements own.
  enum class ElementOrder { kTree, kAddress };

  // The constructor of the interface, whose default timeline is that of the
  // current window's document.
  static Animation* Create(AnimationEffect* effect,
                           std::optional<AnimationTimeline*> timeline,
                           bindings::ExceptionState& exception_state);

  // `document` is that of `timeline`, and for an animation of no timeline the
  // one that it is made for.
  Animation(Document& document,
            AnimationTimeline* timeline,
            AnimationEffect* effect);
  ~Animation() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  AnimationEffect* Effect() const { return content_.Get(); }
  void SetEffect(AnimationEffect* effect);
  AnimationTimeline* Timeline() const { return timeline_.Get(); }
  virtual void SetTimeline(AnimationTimeline* timeline);
  v8::Local<v8::Value> StartTime() const;
  virtual void SetStartTime(
      const std::optional<bindings::DoubleOrCSSNumericValue>& start_time,
      bindings::ExceptionState& exception_state);
  v8::Local<v8::Value> CurrentTime() const;
  void SetCurrentTime(
      const std::optional<bindings::DoubleOrCSSNumericValue>& current_time,
      bindings::ExceptionState& exception_state);
  std::optional<double> OverallProgress() const;
  double PlaybackRate() const { return playback_rate_; }
  void SetPlaybackRate(double playback_rate,
                       bindings::ExceptionState& exception_state);
  // "normal", as the animation of a document's timeline has no range.
  v8::Local<v8::Value> RangeStart() const;
  v8::Local<v8::Value> RangeEnd() const;
  virtual std::u16string PlayState() const;
  std::u16string ReplaceState() const;
  virtual bool Pending() const;
  // Pending() of it as it is.
  bool PendingInternal() const { return pending_play_ || pending_pause_; }
  const std::u16string& Id() const { return id_; }
  void SetId(const std::u16string& id) { id_ = id; }
  v8::Local<v8::Promise> Finished();
  v8::Local<v8::Promise> Ready();
  void Cancel();
  void CommitStyles(bindings::ExceptionState& exception_state);
  void Finish(bindings::ExceptionState& exception_state);
  virtual void Pause(bindings::ExceptionState& exception_state);
  void Persist();
  virtual void Play(bindings::ExceptionState& exception_state);
  virtual void Reverse(bindings::ExceptionState& exception_state);
  void UpdatePlaybackRate(double playback_rate,
                          bindings::ExceptionState& exception_state);

  // The document whose animation it is, which stays that of its first
  // timeline.
  Document& GetDocument() const { return *document_; }
  AnimationTimeline* TimelineInternal() const { return timeline_.Get(); }
  // Its effect, which is always one of keyframes, or null.
  KeyframeEffect* GetKeyframeEffect() const;

  // This, if it is one that an animation-name has made, or null.
  virtual const CSSAnimation* AsCssAnimation() const;
  // The same for one that a transition-property has made.
  virtual const CSSTransition* AsCssTransition() const;
  // The element that owns it, whose style it goes by, or the one that has the
  // pseudo-element which does. Null for an animation that no style owns.
  virtual Element* OwningElement() const;
  // Which pseudo-element of it that is, or kPseudoIdNone for itself.
  virtual PseudoId OwningPseudoId() const;
  // Has the style that it goes by, if any, up to date, and it with that.
  virtual void FlushPendingUpdates() const {}
  // Whether its effect may tell the owning element of what happens to it.
  virtual bool IsEventDispatchAllowed() const;

  std::optional<AnimationTimeDelta> StartTimeInternal() const {
    return start_time_;
  }
  std::optional<AnimationTimeDelta> CurrentTimeInternal() const;
  // The current time without the bounds of the effect.
  std::optional<AnimationTimeDelta> UnlimitedCurrentTime() const;
  AnimationPlayState CalculatePlayState() const;
  bool Playing() const {
    return CalculatePlayState() == AnimationPlayState::kRunning;
  }
  bool Paused() const {
    return CalculatePlayState() == AnimationPlayState::kPaused;
  }

  // Whether `right` animates over `left`: the transitions that a style owns
  // come first, and then its animations, both by their elements and their
  // places in it, and then the others as they were made.
  // https://drafts.csswg.org/web-animations-1/#the-effect-stack
  // https://drafts.csswg.org/css-transitions-2/#animation-composite-order
  // https://drafts.csswg.org/css-animations-2/#animation-composite-order
  static bool HasLowerCompositeOrdering(const Animation* left,
                                        const Animation* right);
  // The same with elements by their addresses, as Blink has it where a walk
  // through the tree would take too long, such as in each frame.
  static bool HasLowerCompositeOrderingByAddress(const Animation* left,
                                                 const Animation* right);

  // Whether what it comes to has changed since the last Update().
  bool Outdated() const { return outdated_; }
  // Brings the effect to the animation's time, and returns whether it needs
  // that again as time goes on.
  bool Update(TimingUpdateReason reason);
  void UpdateIfNecessary();
  // For its effect, which a script changed.
  void EffectInvalidated();
  // How long it is until the effect needs a frame, or nullopt if time does not
  // change it.
  std::optional<AnimationTimeDelta> TimeToEffectChange();
  // Whether it runs backwards and is right at the end of its start delay, where
  // TimeToEffectChange() has no time, as in Blink, though it goes on to 0.
  bool IsReversedAtEndOfDelay();

  // For its timeline: whether it is among those that time may change.
  bool NeedsTimelineUpdate() const { return needs_timeline_update_; }
  void SetNeedsTimelineUpdate(bool needs_update) {
    needs_timeline_update_ = needs_update;
  }

  // For DocumentAnimations: it no longer waits there, and its pending play or
  // pause is done as of `ready_time`.
  void DidLeavePendingAnimations() { waits_among_pending_ = false; }
  void NotifyReady(AnimationTimeDelta ready_time);
  // The rate that it has once it is ready.
  double EffectivePlaybackRate() const {
    return pending_playback_rate_.value_or(playback_rate_);
  }

  // https://drafts.csswg.org/web-animations-1/#replacing-animations
  bool IsReplaceable() const;
  bool IsReplaceStateActive() const {
    return replace_state_ == AnimationReplaceState::kActive;
  }
  bool IsReplaceStateRemoved() const {
    return replace_state_ == AnimationReplaceState::kRemoved;
  }
  void RemoveReplacedAnimation();

  // Whether a frame has seen it idle or finished since it last played.
  bool Inactive() const { return inactive_; }

 protected:
  enum class AutoRewind { kDisabled, kEnabled };

  // The order of what owns an animation: the element, or its pseudo-element
  // that is not kPseudoIdNone.
  static std::weak_ordering CompareOwners(Element& left,
                                          PseudoId left_pseudo_id,
                                          Element& right,
                                          PseudoId right_pseudo_id,
                                          ElementOrder element_order);

  // Plays or pauses it where no script asks for that, so that nothing can be
  // thrown: as in Blink, one that cannot play stays as it is.
  void PlayWithoutException(AutoRewind auto_rewind);
  void PauseWithoutException();
  // What fires the events of the owning element at `target` from another
  // effect, in place of `old_delegate`, which is null if the last one fired
  // none. Null for an animation without such events.
  virtual AnimationEffect::EventDelegate* CreateEventDelegate(
      Element& target,
      const AnimationEffect::EventDelegate* old_delegate);

  // EventTarget:
  std::optional<ExecutionContext*> OwnerContext() override;
  void ListenersChanged(std::u16string_view type) override;

 private:
  class AnimationPromise;

  enum class AnimationReplaceState { kActive, kRemoved, kPersisted };
  // Whether the time changed other than by passing, the "did seek flag".
  enum class UpdateType { kContinuous, kDiscontinuous };
  // The "synchronously notify flag".
  enum class NotificationType { kAsync, kSync };

  static bool HasLowerOrdering(const Animation& left,
                               const Animation& right,
                               ElementOrder element_order);

  // The timeline that knows the animation: one of no timeline is known to its
  // document's, so that getAnimations() finds it.
  AnimationTimeline& AttachedTimeline() const;
  // IsInDisplayLockedSubtree(): whether it is in content that is hidden, by the
  // element or the pseudo-element that owns it.
  bool IsHidden() const;
  // Whether it has a timeline whose time does not only grow.
  bool HasFiniteTimeline() const;

  // The associated effect end.
  AnimationTimeDelta EffectEnd() const;
  bool Limited() const;
  // The current time as the timeline alone gives it, without a hold time.
  std::optional<AnimationTimeDelta> CalculateCurrentTime() const;
  std::optional<AnimationTimeDelta> CalculateStartTime(
      AnimationTimeDelta current_time) const;
  // https://drafts.csswg.org/web-animations-1/#setting-the-current-time-of-an-animation
  void SetCurrentTimeInternal(AnimationTimeDelta current_time);
  // The steps for silently setting it.
  void SilentlySetCurrentTime(AnimationTimeDelta current_time);

  void ApplyPendingPlaybackRate();

  void PlayInternal(AutoRewind auto_rewind,
                    bindings::ExceptionState& exception_state);
  void CommitPendingPlay(AnimationTimeDelta ready_time);
  void CommitPendingPause(AnimationTimeDelta ready_time);
  void ResetPendingTasks();
  // Has a pending play or pause done at the end of the next frame.
  void WaitAmongPendingAnimations();

  void UpdateFinishedState(UpdateType update_type,
                           NotificationType notification_type);
  void ScheduleAsyncFinish();
  void AsyncFinishMicrotask();
  void CommitFinishNotification();

  // The next frame, or the one that runs now, brings it up to date.
  void SetOutdated();
  void ClearOutdated();

  // Fires `type` at it in the next frame, or in the one that runs now, if
  // something listens for it.
  void QueuePlaybackEvent(const std::u16string& type,
                          std::optional<AnimationTimeDelta> current_time);

  void ResolvePromiseMaybeAsync(AnimationPromise& promise);
  void RejectAndResetPromiseMaybeAsync(AnimationPromise& promise);

  // Gives the inline style of `target` what the animated properties come to.
  void CommitStylesTo(Element& target);

  // HasPendingActivity(): whether a script may yet hear from it.
  bool HasPendingActivity() const;
  void UpdateKeptAlive();

  const cppgc::Member<Document> document_;
  const uint32_t sequence_number_;
  std::u16string id_;
  cppgc::Member<AnimationEffect> content_;
  cppgc::Member<AnimationTimeline> timeline_;

  double playback_rate_ = 1;
  std::optional<double> pending_playback_rate_;
  std::optional<AnimationTimeDelta> start_time_;
  std::optional<AnimationTimeDelta> hold_time_;
  std::optional<AnimationTimeDelta> previous_current_time_;
  AnimationReplaceState replace_state_ = AnimationReplaceState::kActive;

  // Null until a script asks for them.
  cppgc::Member<AnimationPromise> finished_promise_;
  cppgc::Member<AnimationPromise> ready_promise_;

  bool pending_play_ = false;
  bool pending_pause_ = false;
  bool waits_among_pending_ = false;
  bool pending_finish_notification_ = false;
  bool committed_finish_notification_ = false;
  bool has_queued_microtask_ = false;
  bool outdated_ = false;
  bool needs_timeline_update_ = false;
  // Whether a finite timeline is to give it a start time once it is active,
  // as no script has given it a time.
  bool auto_align_start_time_ = true;
  bool inactive_ = true;
  bool is_kept_alive_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_ANIMATION_H_
