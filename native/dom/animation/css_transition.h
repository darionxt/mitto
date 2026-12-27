// Copyright 2014 The Chromium Authors
// Copyright 2019 The Chromium Authors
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
// The CSS Transitions module's CSSTransition: an animation that the
// transition-property of a style makes, which belongs to the element with that
// style as long as nothing else changes the property there:
// https://drafts.csswg.org/css-transitions-2/#the-CSSTransition-interface
//
// Upstream: third_party/blink/renderer/core/animation/css/css_transition.h
// Upstream: third_party/blink/renderer/core/animation/css/css_transition.cc
// Upstream: third_party/blink/renderer/core/animation/animation.cc

#ifndef MITTO_DOM_ANIMATION_CSS_TRANSITION_H_
#define MITTO_DOM_ANIMATION_CSS_TRANSITION_H_

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "mitto/css/css_property.h"
#include "mitto/dom/animation/animation.h"
#include "mitto/dom/animation/animation_effect.h"
#include "mitto/style/computed_style_constants.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"

namespace mitto {

class Document;
class Element;

class CSSTransition final : public Animation {
 public:
  // The style of `owning_element`, or of its pseudo-element that is not
  // kPseudoIdNone, has `property` go over into another value. `generation` is
  // the same for all that one update of a style starts, and `place` the one
  // among those in the composite order.
  CSSTransition(Document& document,
                AnimationEffect* effect,
                Element& owning_element,
                PseudoId pseudo_id,
                uint64_t generation,
                size_t place,
                CssPropertyName property);
  ~CSSTransition() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  std::u16string TransitionProperty() const { return property_.ToString(); }

  // What changes that style must have been taken in before a script reads the
  // state of the transition. As in Blink, nothing else that it reads does so:
  // https://drafts.csswg.org/css-transitions-2/#requirements-on-pending-style-changes
  std::u16string PlayState() const override;

  // Starts it, once its style is there.
  void PlayByStyle();

  // Whether `right` animates over `left`. Both have an owning element.
  static bool HasLowerCompositeOrdering(const CSSTransition& left,
                                        const CSSTransition& right,
                                        ElementOrder element_order);

  // Animation:
  const CSSTransition* AsCssTransition() const override;
  Element* OwningElement() const override;
  PseudoId OwningPseudoId() const override;

  // It was cancelled by the style. A script that plays it again gets its events
  // all the same, unlike those of a CSS animation.
  void ClearOwningElement() { owning_element_ = nullptr; }

 protected:
  AnimationEffect::EventDelegate* CreateEventDelegate(
      Element& target,
      const AnimationEffect::EventDelegate* old_delegate) override;

 private:
  cppgc::Member<Element> owning_element_;
  const PseudoId pseudo_id_;
  const uint64_t generation_;
  const size_t place_;
  const CssPropertyName property_;
};

}  // namespace mitto

#endif  // MITTO_DOM_ANIMATION_CSS_TRANSITION_H_
