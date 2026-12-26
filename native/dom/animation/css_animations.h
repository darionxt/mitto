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
//
// The CSS animations of an element or a pseudo-element: what a new style
// changes about them, which it works out while it is being made, and does once
// all styles are up to date.
//
// Left out: transitions, animation triggers, and the timelines and ranges of
// scrolling (docs/runtime.md, "Known Gaps").
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animations.h
// Upstream: third_party/blink/renderer/core/animation/css/css_animations.cc
// Upstream: third_party/blink/renderer/core/animation/css/css_animation_update.h
// Upstream: third_party/blink/renderer/core/animation/inert_effect.h
// Upstream: third_party/blink/renderer/core/animation/inert_effect.cc

#ifndef MITTO_DOM_ANIMATION_CSS_ANIMATIONS_H_
#define MITTO_DOM_ANIMATION_CSS_ANIMATIONS_H_

#include <stddef.h>

#include <array>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "mitto/css/css_property.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/dom/animation/css_animation_data.h"
#include "mitto/dom/animation/css_transitions.h"
#include "mitto/dom/animation/inert_effect.h"
#include "mitto/dom/animation/keyframe_effect_model.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "mitto/style/style_animation_data.h"
#include "mitto/style/writing_direction_mode.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ActiveInterpolations;
class Animation;
class Element;
class PseudoElement;
class RunningCssAnimation;
class StyleRuleKeyframes;

// What a style changes about the animations of its element.
struct CssAnimationUpdate {
  // An animation that is new, or that is there and becomes another.
  struct Entry {
    Entry(std::u16string name,
          size_t name_index,
          size_t position_index,
          WritingDirectionMode writing_direction);
    Entry(Entry&&);
    Entry& operator=(Entry&&);
    ~Entry();

    std::u16string name;
    // Which of those with that name it is, and its place among all.
    size_t name_index;
    size_t position_index;
    // The one that is there, by its place among those that run.
    size_t running_index = 0;

    // As the style has it, and as the effect does, whose easing is that of the
    // keyframes instead.
    Timing specified_timing;
    Timing effect_timing;
    std::unique_ptr<KeyframeEffectModel> model;

    // What all that is made from.
    scoped_refptr<const StyleRuleKeyframes> rule;
    scoped_refptr<const StyleAnimationData> data;
    WritingDirectionMode writing_direction;

    bool is_paused = false;
    // Whether the one that is there pauses or goes on.
    bool toggles_pause = false;
    // Whether it gets a timeline, always so for a new one, and which.
    bool sets_timeline = true;
    CssAnimationData::TimelineKind timeline =
        CssAnimationData::TimelineKind::kNone;

    // What it does until then.
    InertSample sample;
  };

  CssAnimationUpdate();
  CssAnimationUpdate(const CssAnimationUpdate&) = delete;
  CssAnimationUpdate& operator=(const CssAnimationUpdate&) = delete;
  ~CssAnimationUpdate();

  bool IsEmpty() const;

  std::vector<Entry> added;
  std::vector<Entry> updated;
  // By their places among those that run, in that order.
  std::vector<size_t> cancelled;
  // Whether all are cancelled, as the element has no box any more.
  bool cancels_all = false;
};

class CssAnimations final : public cppgc::GarbageCollected<CssAnimations> {
 public:
  // Those of `element`, or of its pseudo-element that is not kPseudoIdNone.
  CssAnimations(Element& element, PseudoId pseudo_id);
  CssAnimations(const CssAnimations&) = delete;
  CssAnimations& operator=(const CssAnimations&) = delete;
  ~CssAnimations();

  void Trace(cppgc::Visitor* visitor) const;

  // The pseudo-elements that can have any here.
  static constexpr std::array kPseudoIds = {kPseudoIdMarker, kPseudoIdBefore,
                                            kPseudoIdAfter, kPseudoIdBackdrop};
  // Whether that is one of them, or the element for kPseudoIdNone.
  static bool Supports(PseudoId pseudo_id);

  PseudoId GetPseudoId() const { return pseudo_id_; }
  // Whether none runs or is about to, and no transition either.
  bool IsEmpty() const;

  // The transitions of the same. An update of theirs comes after that of the
  // animations.
  CssTransitions& Transitions() { return transitions_; }
  const CssTransitions& Transitions() const { return transitions_; }

  // CalculateAnimationUpdate(): finds out what changes, by `base_style`, what
  // the style is without any animation, and `parent_style`, which it inherits
  // from. `name_tree` is the tree of the sheet that the animation-name is from,
  // or null.
  void CalculateUpdate(const ComputedStyle& base_style,
                       const ComputedStyle& parent_style,
                       const Node* name_tree);
  // Has the update cancel them all instead.
  void CancelInUpdate();
  // The update that waits for ApplyPendingUpdate(), or null.
  const CssAnimationUpdate* PendingUpdate() const {
    return pending_update_.get();
  }
  // Whether that cancels them all, and the transitions with them.
  bool IsCancelledInUpdate() const {
    return pending_update_ && pending_update_->cancels_all;
  }
  // Whether the pending updates leave `animation`, one of any kind, as it is.
  bool IsKeptInUpdate(const Animation& animation) const;

  // Which properties the new style has from animations of any kind.
  void SetActiveProperties(const ActiveInterpolations& interpolations);
  // Until ApplyPendingUpdate(), whether there is any, and whether `property` is
  // one of them. What is in the element goes by it.
  bool HasActiveProperties() const {
    return !animated_.empty() || !transitioned_.empty();
  }
  bool IsActiveProperty(const CssPropertyName& property) const;
  // Those that the style before had from animations but for transitions.
  const std::vector<CssPropertyName>& PreviouslyAnimated() const {
    return previously_animated_;
  }

  // Whether ApplyPendingUpdate() has something to do.
  bool NeedsToApply() const;
  // Says that it is to come, and returns false if that was so already.
  bool WaitToApply() { return !std::exchange(is_waiting_, true); }
  // MaybeApplyPendingUpdate(), also for the transitions. It does nothing unless
  // it is waited for.
  void ApplyPendingUpdate();
  // Cancels them all and the transitions, and drops the updates.
  void Cancel();

  // The last style of what this is for while an animation of its own hides it.
  // Null for none.
  const ComputedStyle* StyleWithoutBox() const {
    return style_without_box_.get();
  }
  void SetStyleWithoutBox(scoped_refptr<const ComputedStyle> style);

  // Whether a style that shows the element, or its pseudo-element, was the last
  // one without what its animations do. One with `display: none` of theirs does
  // not end them.
  bool IsShownWithoutAnimations() const { return is_shown_; }

 private:
  void AddOrUpdate(const ComputedStyle& base_style,
                   const ComputedStyle& parent_style,
                   const Node* name_tree,
                   std::vector<bool>& is_cancelled);
  void ApplyUpdate(CssAnimationUpdate& update);
  void Update(CssAnimationUpdate::Entry& entry);
  void Start(CssAnimationUpdate::Entry& entry);

  const cppgc::Member<Element> element_;
  const PseudoId pseudo_id_;
  HeapVector<RunningCssAnimation> running_;
  // The pseudo-element that those run on, if it is one with an element, which
  // may have been taken away and made again since.
  cppgc::WeakMember<PseudoElement> pseudo_element_;
  std::unique_ptr<CssAnimationUpdate> pending_update_;
  CssTransitions transitions_;
  std::vector<CssPropertyName> animated_;
  std::vector<CssPropertyName> transitioned_;
  std::vector<CssPropertyName> previously_animated_;
  scoped_refptr<const ComputedStyle> style_without_box_;
  bool is_waiting_ = false;
  bool is_shown_ = false;
};

// AnimationEventDelegate: what fires the events of the animation `name` at
// `target`, for its pseudo-element that is not kPseudoIdNone. It goes on from
// `old_delegate`, one of these, or starts anew for null.
// https://drafts.csswg.org/css-animations-2/#event-dispatch
AnimationEffect::EventDelegate* CreateCssAnimationEventDelegate(
    Element& target,
    PseudoId pseudo_id,
    const std::u16string& name,
    const AnimationEffect::EventDelegate* old_delegate);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_ANIMATIONS_H_
