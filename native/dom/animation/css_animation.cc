// Copyright 2019 The Chromium Authors
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file of Chromium's source tree.

#include "mitto/dom/animation/css_animation.h"

#include <functional>
#include <utility>

#include "base/check.h"
#include "base/notreached.h"
#include "mitto/bindings/exception_state.h"
#include "mitto/bindings/v8_css_animation.h"
#include "mitto/dom/animation/css_animations.h"
#include "mitto/dom/document.h"
#include "mitto/dom/element.h"
#include "mitto/dom/node.h"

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
    case kPseudoIdBackdrop:
      return 3;
    case kPseudoIdAfter:
      return 4;
    default:
      // CssAnimations::Supports() has no others.
      NOTREACHED();
  }
}

}  // namespace

CSSAnimation::CSSAnimation(Document& document,
                           AnimationTimeline* timeline,
                           AnimationEffect* effect,
                           Element& owning_element,
                           PseudoId pseudo_id,
                           size_t index,
                           std::u16string name)
    : Animation(document, timeline, effect),
      owning_element_(&owning_element),
      pseudo_id_(pseudo_id),
      index_(index),
      name_(std::move(name)) {}

CSSAnimation::~CSSAnimation() = default;

const bindings::WrapperTypeInfo* CSSAnimation::GetWrapperTypeInfo() const {
  return &bindings::V8CSSAnimation::kWrapperTypeInfo;
}

void CSSAnimation::Trace(cppgc::Visitor* visitor) const {
  Animation::Trace(visitor);
  visitor->Trace(owning_element_);
}

std::u16string CSSAnimation::PlayState() const {
  FlushPendingUpdates();
  return Animation::PlayState();
}

bool CSSAnimation::Pending() const {
  FlushPendingUpdates();
  return Animation::Pending();
}

void CSSAnimation::Pause(bindings::ExceptionState& exception_state) {
  Animation::Pause(exception_state);
  ignores_css_play_state_ |= !exception_state.HadException();
}

void CSSAnimation::Play(bindings::ExceptionState& exception_state) {
  Animation::Play(exception_state);
  ignores_css_play_state_ |= !exception_state.HadException();
}

void CSSAnimation::Reverse(bindings::ExceptionState& exception_state) {
  const bool was_paused = Paused();
  Animation::Reverse(exception_state);
  ignores_css_play_state_ |= Paused() != was_paused;
}

void CSSAnimation::SetTimeline(AnimationTimeline* timeline) {
  Animation::SetTimeline(timeline);
  ignores_css_timeline_ = true;
}

void CSSAnimation::SetStartTime(
    const std::optional<bindings::DoubleOrCSSNumericValue>& start_time,
    bindings::ExceptionState& exception_state) {
  const bool was_paused = Paused();
  Animation::SetStartTime(start_time, exception_state);
  ignores_css_play_state_ |= Paused() != was_paused;
}

void CSSAnimation::PlayByStyle() {
  PlayWithoutException(AutoRewind::kEnabled);
}

void CSSAnimation::PauseByStyle() {
  PauseWithoutException();
}

void CSSAnimation::UnpauseByStyle() {
  DCHECK(Paused());
  PlayWithoutException(AutoRewind::kDisabled);
}

void CSSAnimation::SetTimelineByStyle(AnimationTimeline* timeline) {
  DCHECK(!ignores_css_timeline_);
  Animation::SetTimeline(timeline);
}

// static
bool CSSAnimation::HasLowerCompositeOrdering(const CSSAnimation& left,
                                             const CSSAnimation& right,
                                             ElementOrder element_order) {
  Element* const left_element = left.owning_element_.Get();
  Element* const right_element = right.owning_element_.Get();
  DCHECK(left_element && right_element);
  if (left_element != right_element) {
    if (element_order == ElementOrder::kAddress) {
      return std::less<>()(left_element, right_element);
    }
    // A script can give the effects of elements of different trees targets in
    // one tree. In Blink such elements go by their addresses, which can make a
    // circle with the order in each tree. Those of the trees can't.
    const Node& left_root = left_element->TreeRoot();
    const Node& right_root = right_element->TreeRoot();
    if (&left_root != &right_root) {
      return std::less<>()(&left_root, &right_root);
    }
    return left_element->CompareDocumentPosition(right_element) &
           Node::kDocumentPositionFollowing;
  }
  if (left.pseudo_id_ != right.pseudo_id_) {
    return PseudoPriority(left.pseudo_id_) < PseudoPriority(right.pseudo_id_);
  }
  return left.index_ < right.index_;
}

const CSSAnimation* CSSAnimation::AsCssAnimation() const {
  return this;
}

Element* CSSAnimation::OwningElement() const {
  return owning_element_.Get();
}

void CSSAnimation::FlushPendingUpdates() const {
  GetDocument().UpdateStyleAndLayoutTree();
}

bool CSSAnimation::IsEventDispatchAllowed() const {
  // https://drafts.csswg.org/css-animations-2/#event-dispatch
  return owning_element_ && Animation::IsEventDispatchAllowed();
}

AnimationEffect::EventDelegate* CSSAnimation::CreateEventDelegate(
    Element& target,
    const AnimationEffect::EventDelegate& old_delegate) {
  return CreateCssAnimationEventDelegate(target, pseudo_id_, name_,
                                         &old_delegate);
}

}  // namespace mitto
