// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.
//
// An animation that an animation-name made:
// https://drafts.csswg.org/css-animations-2/#the-CSSAnimation-interface
//
// Upstream: third_party/blink/renderer/core/animation/css/css_animation.h
// Upstream: third_party/blink/renderer/core/animation/css/css_animation.cc

#ifndef MITTO_DOM_ANIMATION_CSS_ANIMATION_H_
#define MITTO_DOM_ANIMATION_CSS_ANIMATION_H_

#include <stddef.h>

#include <optional>
#include <string>

#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class AnimationTimeline;
class Document;
class Element;

class CSSAnimation final : public Animation {
 public:
  // The style of `owning_element`, or of its pseudo-element that is not
  // kPseudoIdNone, names the animation `name` at `index` of its list.
  CSSAnimation(Document& document,
               AnimationTimeline* timeline,
               AnimationEffect* effect,
               Element& owning_element,
               PseudoId pseudo_id,
               size_t index,
               std::u16string name);
  ~CSSAnimation() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& AnimationName() const { return name_; }

  // What changes that style must have been taken in before a script reads the
  // state of the animation:
  // https://drafts.csswg.org/css-animations-2/#requirements-on-pending-style-changes
  std::u16string PlayState() const override;
  bool Pending() const override;

  // Once one of these has changed whether it is paused, or has set the
  // timeline, the style no longer does.
  void Pause(bindings::ExceptionState& exception_state) override;
  void Play(bindings::ExceptionState& exception_state) override;
  void Reverse(bindings::ExceptionState& exception_state) override;
  void SetTimeline(AnimationTimeline* timeline) override;
  void SetStartTime(
      const std::optional<bindings::DoubleOrCSSNumericValue>& start_time,
      bindings::ExceptionState& exception_state) override;

  bool IgnoresCssPlayState() const { return ignores_css_play_state_; }
  bool IgnoresCssTimeline() const { return ignores_css_timeline_; }

  // The same by the style, which goes on having its say.
  void PlayByStyle();
  void PauseByStyle();
  void UnpauseByStyle();
  void SetTimelineByStyle(AnimationTimeline* timeline);

  // The place of its name in the list of the owning element's style, which
  // orders the animations of one element.
  void SetIndex(size_t index) { index_ = index; }

  // Whether `right` animates over `left`. Both have an owning element.
  static bool HasLowerCompositeOrdering(const CSSAnimation& left,
                                        const CSSAnimation& right,
                                        ElementOrder element_order);

  // Animation:
  const CSSAnimation* AsCssAnimation() const override;
  Element* OwningElement() const override;
  PseudoId OwningPseudoId() const override;
  void FlushPendingUpdates() const override;
  bool IsEventDispatchAllowed() const override;

  // The style no longer names it.
  void ClearOwningElement() { owning_element_ = nullptr; }

 protected:
  AnimationEffect::EventDelegate* CreateEventDelegate(
      Element& target,
      const AnimationEffect::EventDelegate* old_delegate) override;

 private:
  cppgc::Member<Element> owning_element_;
  const PseudoId pseudo_id_;
  size_t index_;
  const std::u16string name_;
  bool ignores_css_play_state_ = false;
  bool ignores_css_timeline_ = false;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_ANIMATION_H_
