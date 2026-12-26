// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
// 1. Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
// 2. Redistributions in binary form must reproduce the above copyright
//    notice, this list of conditions and the following disclaimer in the
//    documentation and/or other materials provided with the distribution.
//
// THIS SOFTWARE IS PROVIDED BY APPLE COMPUTER, INC. ``AS IS'' AND ANY
// EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
// IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
// PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL APPLE COMPUTER, INC. OR
// CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
// EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
// PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
// PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY
// OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
// (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
// OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
//
// The CSS Animations module's AnimationEvent, which tells an element that an
// animation of its style, or of the style of one of its pseudo-elements,
// starts, ends, repeats or is cancelled:
// https://drafts.csswg.org/css-animations-2/#interface-animationevent
//
// Upstream: third_party/blink/renderer/core/events/animation_event.h
// Upstream: third_party/blink/renderer/core/events/animation_event.cc

#ifndef MITTO_DOM_ANIMATION_EVENT_H_
#define MITTO_DOM_ANIMATION_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Animation;
class CSSPseudoElement;

class AnimationEvent final : public Event {
 public:
  static AnimationEvent* Create(const std::u16string& type,
                                const bindings::AnimationEventInit& init);
  // A trusted event of `animation`, which bubbles and can be canceled.
  // `elapsed_time` is in seconds, and `pseudo_element` empty for the element's
  // own style.
  static AnimationEvent* CreateTrusted(const std::u16string& type,
                                       const std::u16string& animation_name,
                                       double elapsed_time,
                                       const std::u16string& pseudo_element,
                                       mitto::Animation* animation);

  AnimationEvent(const std::u16string& type,
                 const bindings::AnimationEventInit& init);
  ~AnimationEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& AnimationName() const { return animation_name_; }
  double ElapsedTime() const { return elapsed_time_; }
  const std::u16string& PseudoElement() const { return pseudo_element_; }
  // Null, as in Chrome: the event has the element as its target, and only one
  // whose target is a pseudo-element itself has it here.
  CSSPseudoElement* PseudoTarget() const { return nullptr; }
  mitto::Animation* Animation() const { return animation_.Get(); }

 private:
  const std::u16string animation_name_;
  const double elapsed_time_;
  const std::u16string pseudo_element_;
  const cppgc::Member<mitto::Animation> animation_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_EVENT_H_
