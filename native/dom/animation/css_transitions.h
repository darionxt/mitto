// Copyright 2013 The Chromium Authors
// Copyright 2015 The Chromium Authors
// Copyright 2017 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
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
// The CSS transitions of an element, or of one of its pseudo-elements: a new
// style is compared with the last one, and what has another value now goes over
// into that. As CssAnimations does, the calculation only notes what changes,
// which happens once all styles are up to date.
// https://drafts.csswg.org/css-transitions-2/#starting
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animations.h
// Upstream: third_party/blink/renderer/core/animation/css/css_animations.cc
// Upstream: third_party/blink/renderer/core/animation/css/css_animation_update.h
// Upstream: third_party/blink/renderer/core/animation/css/css_animation_update.cc

#ifndef MITTO_DOM_ANIMATION_CSS_TRANSITIONS_H_
#define MITTO_DOM_ANIMATION_CSS_TRANSITIONS_H_

#include <stdint.h>

#include <memory>
#include <vector>

#include "base/memory/scoped_refptr.h"
#include "base/memory/stack_allocated.h"
#include "mitto/css/css_property.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/dom/animation/inert_effect.h"
#include "mitto/dom/animation/keyframe_effect_model.h"
#include "mitto/dom/animation/property_map.h"
#include "mitto/dom/animation/timing.h"
#include "mitto/dom/heap_vector.h"
#include "mitto/style/computed_style.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/macros.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class ActiveInterpolations;
class Animation;
class Element;
class RunningCssTransition;
struct PositioningContext;

// What a style changes about the transitions of its element.
struct CssTransitionUpdate {
  struct NewTransition {
    NewTransition();
    NewTransition(NewTransition&&);
    NewTransition& operator=(NewTransition&&);
    ~NewTransition();

    // The styles before and after the change.
    scoped_refptr<const ComputedStyle> from;
    scoped_refptr<const ComputedStyle> to;
    // One that turns back halfway takes only as long as it took to get there:
    // https://drafts.csswg.org/css-transitions/#reversing
    scoped_refptr<const ComputedStyle> reversing_adjusted_start_value;
    double reversing_shortening_factor = 1;

    Timing timing;
    std::unique_ptr<KeyframeEffectModel> model;
    // What it does until then.
    InertSample sample;
  };

  CssTransitionUpdate();
  CssTransitionUpdate(const CssTransitionUpdate&) = delete;
  CssTransitionUpdate& operator=(const CssTransitionUpdate&) = delete;
  ~CssTransitionUpdate();

  bool IsEmpty() const {
    return added.empty() && cancelled.empty() && finished.empty();
  }

  PropertyMap<NewTransition> added;
  // Of those that run. One can be in both.
  PropertySet cancelled;
  PropertySet finished;
};

// A part of CssAnimations.
class CssTransitions final {
  CPPGC_DISALLOW_NEW();

 public:
  // A new style of the element.
  struct StyleChange {
    STACK_ALLOCATED();

   public:
    // What it had before, or null if no transition starts from that.
    const ComputedStyle* old_style;
    // Whether it had none, and `old_style` is what @starting-style gives it.
    bool is_starting_style;
    // Whether only what animates the element made this one, which then starts
    // and cancels none.
    bool is_only_animated;
    // The new one, without any animation.
    const ComputedStyle& base_style;
    // What layout made it with, or null outside of layout.
    const PositioningContext* positioning;
    // What its animations but for transitions do to it, and what they did
    // something to when a style was last made. No transition starts for those.
    const ActiveInterpolations& animations;
    const std::vector<CssPropertyName>& previously_animated;
  };

  // Those of `element`, or of its pseudo-element that is not kPseudoIdNone.
  CssTransitions(Element& element, PseudoId pseudo_id);
  CssTransitions(const CssTransitions&) = delete;
  CssTransitions& operator=(const CssTransitions&) = delete;
  ~CssTransitions();

  void Trace(cppgc::Visitor* visitor) const;

  // Whether none runs or is about to.
  bool IsEmpty() const { return running_.empty() && !pending_update_; }

  // CalculateTransitionUpdate()
  void CalculateUpdate(const StyleChange& change);
  void DropUpdate() { pending_update_ = nullptr; }
  // The update that waits for ApplyPendingUpdate(), or null.
  const CssTransitionUpdate* PendingUpdate() const {
    return pending_update_.get();
  }
  // Whether `animation` is one of these that runs, and whether the pending
  // update cancels it.
  bool Has(const Animation& animation) const;
  bool IsCancelledInUpdate(const Animation& animation) const;

  void ApplyPendingUpdate();
  // Cancels them all, and drops the update.
  void Cancel();

 private:
  class Calculator;

  // Null for a property without one.
  RunningCssTransition* Find(const CssPropertyName& property) const;
  // The same, which is not among those that run any more.
  RunningCssTransition* Take(const CssPropertyName& property);
  void Start(const CssPropertyName& property,
             uint64_t generation,
             size_t place,
             CssTransitionUpdate::NewTransition& transition);

  const cppgc::Member<Element> element_;
  const PseudoId pseudo_id_;
  HeapVector<RunningCssTransition> running_;
  // The properties of those.
  PropertySet properties_;
  std::unique_ptr<CssTransitionUpdate> pending_update_;
};

// TransitionEventDelegate: what fires the events of the transition of
// `property` at `target`, for its pseudo-element that is not kPseudoIdNone. It
// goes on from `old_delegate` if that is one of these, or starts anew.
// https://drafts.csswg.org/css-transitions-2/#event-dispatch
AnimationEffect::EventDelegate* CreateTransitionEventDelegate(
    Element& target,
    PseudoId pseudo_id,
    const CssPropertyName& property,
    const AnimationEffect::EventDelegate* old_delegate);

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_TRANSITIONS_H_
