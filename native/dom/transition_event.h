// Copyright (C) 2007, 2008 Apple Inc. All rights reserved.
// Copyright (C) 2013 Intel Corporation. All rights reserved.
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
// The CSS Transitions module's TransitionEvent, which tells an element that a
// property of its style, or of the style of one of its pseudo-elements, begins
// to go over into another value, starts to change, ends or is cancelled:
// https://drafts.csswg.org/css-transitions-2/#interface-transitionevent
//
// Upstream: third_party/blink/renderer/core/events/transition_event.h
// Upstream: third_party/blink/renderer/core/events/transition_event.cc

#ifndef MITTO_DOM_TRANSITION_EVENT_H_
#define MITTO_DOM_TRANSITION_EVENT_H_

#include <string>

#include "mitto/bindings/dictionaries.h"
#include "mitto/dom/event.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Animation;
class CSSPseudoElement;

class TransitionEvent final : public Event {
 public:
  static TransitionEvent* Create(const std::u16string& type,
                                 const bindings::TransitionEventInit& init);
  // A trusted event of `animation`, which bubbles and can be canceled.
  // `elapsed_time` is in seconds, and `pseudo_element` empty for the element's
  // own style.
  static TransitionEvent* CreateTrusted(const std::u16string& type,
                                        const std::u16string& property_name,
                                        double elapsed_time,
                                        const std::u16string& pseudo_element,
                                        mitto::Animation* animation);

  TransitionEvent(const std::u16string& type,
                  const bindings::TransitionEventInit& init);
  ~TransitionEvent() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  const std::u16string& PropertyName() const { return property_name_; }
  double ElapsedTime() const { return elapsed_time_; }
  const std::u16string& PseudoElement() const { return pseudo_element_; }
  // Null, as for an AnimationEvent.
  CSSPseudoElement* PseudoTarget() const { return nullptr; }
  mitto::Animation* Animation() const { return animation_.Get(); }

 private:
  const std::u16string property_name_;
  const double elapsed_time_;
  const std::u16string pseudo_element_;
  const cppgc::Member<mitto::Animation> animation_;
};

}  // namespace mitto

#endif  // MITTO_DOM_TRANSITION_EVENT_H_
